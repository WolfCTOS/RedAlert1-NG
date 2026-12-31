//
// SDL3 GPU renderer backend.
//
// The game buffers are exposed to the GPU as 32-bit RGBA render target
// textures. The palette index is stored in the RGB channels and the alpha
// channel is used as an opacity mask (index 0 is transparent). All blitters
// execute as GPU draw calls and the final frame is converted to real 32-bit
// colour by a fragment shader before it is scaled to the window.
//

#include "gpurender_sdl3.h"
#include "gpurender.h"
#include "gpurender_shaders.h"
#include "graphicsviewport.h"
#include "gbuffer.h"
#include "shape.h"
#include "debugstring.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>
#include <cstring>

#ifndef SHAPE_TRANS
#define SHAPE_TRANS 0x40
#endif

namespace
{

struct GpuBuffer
{
    SDL_Texture* texture;
    int width;
    int height;
    bool shadowSynced;
};

struct CopyUniform
{
    Uint32 flags;
    Uint32 pad[3];
    Uint32 remapBits[64];
};

struct ShapeUniform
{
    Uint32 flags;
    Uint32 fadeCount;
    Uint32 pad[2];
    Uint32 fadeBits[64];
    Uint32 ghostLookupBits[64];
    Uint32 ghostTableBits[256];
};

enum
{
    COPY_MASK_SRC_ZERO = 1,
    COPY_USE_REMAP = 2,
    COPY_SKIP_RESULT_ZERO = 4,
};

enum
{
    GPU_SHAPE_MASK_ZERO = 1,
    GPU_SHAPE_GHOST = 2,
    GPU_SHAPE_FADE = 4,
};

constexpr int POOL_SIZE = 64;
constexpr int SHAPE_POOL_SIZE = 32;
constexpr int SHAPE_TEXTURE_SIZE = 1024;
constexpr int SCRATCH_SIZE = 2048;

SDL_Renderer* renderer = nullptr;
SDL_GPUDevice* device = nullptr;
SDL_GPUShader* paletteShader = nullptr;
SDL_GPUShader* copyShader = nullptr;
SDL_GPUShader* shapeShader = nullptr;
SDL_GPURenderState* paletteState = nullptr;
SDL_GPUSampler* nearestSampler = nullptr;
SDL_GPUTexture* scratchRawTexture = nullptr;
SDL_Texture* scratchTexture = nullptr;
SDL_Texture* uploadStagingTexture = nullptr;
int uploadStagingWidth = 0;
int uploadStagingHeight = 0;
SDL_Texture* finalColorTexture = nullptr;
int finalColorWidth = 0;
int finalColorHeight = 0;
SDL_Texture* boundTarget = nullptr;
SDL_Palette* identityPalette = nullptr;

float paletteUniform[256 * 4];
CopyUniform copyUniformScratch;
ShapeUniform shapeUniformScratch;

struct PoolEntry
{
    SDL_Texture* texture;
    int width;
    int height;
};
PoolEntry pool[POOL_SIZE];
int poolNext = 0;
PoolEntry shapePool[SHAPE_POOL_SIZE];
int shapePoolNext = 0;
std::vector<unsigned char> shapeUpload;

std::unordered_map<GraphicBufferClass*, GpuBuffer*> buffers;
std::unordered_map<const void*, GpuBuffer*> shadowBuffers;
std::unordered_map<std::string, SDL_GPURenderState*> copyStates;
std::unordered_map<std::string, SDL_GPURenderState*> shapeStates;
std::unordered_map<std::string, SDL_Texture*> iconCache;
std::vector<unsigned char> uploadBuffer;

GpuRenderBackend backend;

static bool InitShaders();
static void ReleaseStates();

static void SetTarget(SDL_Texture* texture)
{
    if (boundTarget != texture) {
        boundTarget = texture;
    }
    if (!SDL_SetRenderTarget(renderer, texture)) {
        DBG_WARN("SDL_SetRenderTarget failed: %s", SDL_GetError());
    }
}

static void MarkDirty(GpuBuffer* buffer)
{
    if (buffer != nullptr) {
        buffer->shadowSynced = false;
    }
}

static void ExpandIndexRows(const unsigned char* source,
                            int sourcePitch,
                            int width,
                            int height,
                            unsigned char* dest)
{
    for (int y = 0; y < height; ++y) {
        const unsigned char* srcRow = source + (size_t)y * sourcePitch;
        unsigned char* dstRow = dest + (size_t)y * width * 4;
        for (int x = 0; x < width; ++x) {
            unsigned char index = srcRow[x];
            dstRow[x * 4 + 0] = index;
            dstRow[x * 4 + 1] = index;
            dstRow[x * 4 + 2] = index;
            dstRow[x * 4 + 3] = index != 0 ? 255 : 0;
        }
    }
}

static void UploadShadow(GpuBuffer* buffer, GraphicBufferClass* bufferClass)
{
    if (buffer == nullptr || bufferClass == nullptr || buffer->texture == nullptr) {
        return;
    }

    const unsigned char* shadow = static_cast<const unsigned char*>(bufferClass->Get_Shadow_Data());
    int shadowPitch = bufferClass->Get_Shadow_Pitch();
    if (shadow == nullptr || shadowPitch <= 0) {
        return;
    }

    size_t rowBytes = (size_t)buffer->width * 4;
    uploadBuffer.resize(rowBytes * buffer->height);
    ExpandIndexRows(shadow, shadowPitch, buffer->width, buffer->height, &uploadBuffer[0]);

    if (uploadStagingTexture == nullptr || uploadStagingWidth < buffer->width || uploadStagingHeight < buffer->height) {
        if (uploadStagingTexture != nullptr) {
            SDL_DestroyTexture(uploadStagingTexture);
            uploadStagingTexture = nullptr;
        }
        uploadStagingWidth = std::max(buffer->width, uploadStagingWidth);
        uploadStagingHeight = std::max(buffer->height, uploadStagingHeight);
        uploadStagingTexture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, uploadStagingWidth, uploadStagingHeight);
        if (uploadStagingTexture == nullptr) {
            return;
        }
        SDL_SetTextureBlendMode(uploadStagingTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(uploadStagingTexture, SDL_SCALEMODE_NEAREST);
    }

    SDL_Rect uploadRect = {0, 0, buffer->width, buffer->height};
    if (!SDL_UpdateTexture(uploadStagingTexture, &uploadRect, &uploadBuffer[0], (int)rowBytes)) {
        DBG_WARN("SDL_UpdateTexture failed: %s", SDL_GetError());
        return;
    }

    SetTarget(buffer->texture);
    SDL_SetTextureBlendMode(uploadStagingTexture, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(uploadStagingTexture, SDL_SCALEMODE_NEAREST);
    SDL_SetGPURenderState(renderer, nullptr);
    SDL_FRect srcRect = {0.0f, 0.0f, (float)buffer->width, (float)buffer->height};
    SDL_FRect dstRect = {0.0f, 0.0f, (float)buffer->width, (float)buffer->height};
    SDL_RenderTexture(renderer, uploadStagingTexture, &srcRect, &dstRect);
    buffer->shadowSynced = true;
}

static GpuBuffer* EnsureBuffer(GraphicBufferClass* bufferClass)
{
    if (renderer == nullptr || bufferClass == nullptr) {
        return nullptr;
    }

    GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
    int width = bufferClass->Get_Width();
    int height = bufferClass->Get_Height();

    if (buffer != nullptr && (buffer->width != width || buffer->height != height || buffer->texture == nullptr)) {
        SDL_DestroyTexture(buffer->texture);
        shadowBuffers.erase(bufferClass->Get_Shadow_Data());
        buffers.erase(bufferClass);
        bufferClass->Set_Gpu_State(nullptr);
        delete buffer;
        buffer = nullptr;
    }

    if (buffer != nullptr) {
        return buffer;
    }

    if (width <= 0 || height <= 0) {
        return nullptr;
    }

    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
    if (texture == nullptr) {
        DBG_ERROR("Can't create GPU buffer texture: %s", SDL_GetError());
        return nullptr;
    }

    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

    buffer = new GpuBuffer;
    buffer->texture = texture;
    buffer->width = width;
    buffer->height = height;
    buffer->shadowSynced = false;

    bufferClass->Set_Gpu_State(buffer);
    buffers[bufferClass] = buffer;
    if (bufferClass->Get_Shadow_Data() != nullptr) {
        shadowBuffers[bufferClass->Get_Shadow_Data()] = buffer;
    }

    UploadShadow(buffer, bufferClass);
    return buffer;
}

static GpuBuffer* EnsureViewport(GraphicViewPortClass& vp)
{
    return EnsureBuffer(vp.Get_Graphic_Buffer());
}

static void ReleaseBuffer(GraphicBufferClass* bufferClass)
{
    if (bufferClass == nullptr) {
        return;
    }

    GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
    if (buffer == nullptr) {
        return;
    }

    if (renderer != nullptr && buffer->texture != nullptr) {
        SDL_DestroyTexture(buffer->texture);
    }
    shadowBuffers.erase(bufferClass->Get_Shadow_Data());
    buffers.erase(bufferClass);
    bufferClass->Set_Gpu_State(nullptr);
    delete buffer;
}

static void SyncToCPU(GraphicBufferClass* bufferClass)
{
    if (bufferClass == nullptr || renderer == nullptr) {
        return;
    }

    GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
    if (buffer == nullptr || buffer->shadowSynced) {
        return;
    }

    SDL_SetRenderTarget(renderer, buffer->texture);
    boundTarget = buffer->texture;
    SDL_Rect rect = {0, 0, buffer->width, buffer->height};
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, &rect);
    if (surface != nullptr) {
        unsigned char* dest = static_cast<unsigned char*>(bufferClass->Get_Shadow_Data());
        int destPitch = bufferClass->Get_Shadow_Pitch();
        if (dest != nullptr && destPitch > 0) {
            const unsigned char* src = static_cast<const unsigned char*>(surface->pixels);
            for (int y = 0; y < buffer->height; ++y) {
                const unsigned char* srcRow = src + (size_t)y * surface->pitch;
                unsigned char* dstRow = dest + (size_t)y * destPitch;
                for (int x = 0; x < buffer->width; ++x) {
                    dstRow[x] = srcRow[x * 4];
                }
            }
        }
        SDL_DestroySurface(surface);
    } else {
        DBG_WARN("SDL_RenderReadPixels failed: %s", SDL_GetError());
    }

    SetTarget(nullptr);
    buffer->shadowSynced = true;
}

static void SyncFromCPU(GraphicBufferClass* bufferClass)
{
    if (bufferClass == nullptr || renderer == nullptr) {
        return;
    }

    GpuBuffer* buffer = static_cast<GpuBuffer*>(bufferClass->Get_Gpu_State());
    if (buffer == nullptr) {
        return;
    }

    UploadShadow(buffer, bufferClass);
}

static void SetPalette(const unsigned char* palette)
{
    if (palette == nullptr) {
        return;
    }

    for (int i = 0; i < 256; ++i) {
        paletteUniform[i * 4 + 0] = (float)(palette[i * 3 + 0] << 2) / 255.0f;
        paletteUniform[i * 4 + 1] = (float)(palette[i * 3 + 1] << 2) / 255.0f;
        paletteUniform[i * 4 + 2] = (float)(palette[i * 3 + 2] << 2) / 255.0f;
        paletteUniform[i * 4 + 3] = i == 0 ? 0.0f : 1.0f;
    }

    if (paletteState != nullptr) {
        SDL_SetGPURenderStateFragmentUniforms(paletteState, 0, paletteUniform, sizeof(paletteUniform));
    }
}

static SDL_GPUShader* CreateShader(const unsigned char* spirv,
                                   unsigned int spirvSize,
                                   const unsigned char* dxil,
                                   unsigned int dxilSize,
                                   int numSamplers)
{
    if (device == nullptr) {
        return nullptr;
    }

    SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device);
    const unsigned char* code = nullptr;
    size_t size = 0;
    SDL_GPUShaderFormat format = SDL_GPU_SHADERFORMAT_INVALID;

    if ((formats & SDL_GPU_SHADERFORMAT_DXIL) && dxil != nullptr) {
        format = SDL_GPU_SHADERFORMAT_DXIL;
        code = dxil;
        size = dxilSize;
    } else if ((formats & SDL_GPU_SHADERFORMAT_SPIRV) && spirv != nullptr) {
        format = SDL_GPU_SHADERFORMAT_SPIRV;
        code = spirv;
        size = spirvSize;
    } else {
        return nullptr;
    }

    SDL_GPUShaderCreateInfo info;
    SDL_zero(info);
    info.code_size = size;
    info.code = code;
    info.entrypoint = "main";
    info.format = format;
    info.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    info.num_samplers = numSamplers;
    info.num_uniform_buffers = 1;
    info.num_storage_textures = 0;
    info.num_storage_buffers = 0;
    return SDL_CreateGPUShader(device, &info);
}

static bool InitShaders()
{
    device = SDL_GetGPURendererDevice(renderer);
    if (device == nullptr) {
        DBG_WARN("SDL3 GPU renderer has no GPU device");
        return false;
    }

    paletteShader =
        CreateShader(palette_frag_spirv, palette_frag_spirv_size, palette_frag_dxil, palette_frag_dxil_size, 1);
    copyShader = CreateShader(copy_frag_spirv, copy_frag_spirv_size, copy_frag_dxil, copy_frag_dxil_size, 1);
    shapeShader = CreateShader(shape_frag_spirv, shape_frag_spirv_size, shape_frag_dxil, shape_frag_dxil_size, 2);
    if (paletteShader == nullptr || copyShader == nullptr || shapeShader == nullptr) {
        DBG_WARN("Can't create GPU shaders: %s", SDL_GetError());
        return false;
    }

    SDL_GPUSamplerCreateInfo samplerInfo;
    SDL_zero(samplerInfo);
    samplerInfo.min_filter = SDL_GPU_FILTER_NEAREST;
    samplerInfo.mag_filter = SDL_GPU_FILTER_NEAREST;
    samplerInfo.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    samplerInfo.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    samplerInfo.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    samplerInfo.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    samplerInfo.max_lod = 0.0f;
    nearestSampler = SDL_CreateGPUSampler(device, &samplerInfo);
    if (nearestSampler == nullptr) {
        DBG_WARN("Can't create GPU sampler: %s", SDL_GetError());
        return false;
    }

    identityPalette = SDL_CreatePalette(256);
    if (identityPalette == nullptr) {
        return false;
    }
    for (int i = 0; i < 256; ++i) {
        SDL_Color color;
        color.r = (Uint8)i;
        color.g = (Uint8)i;
        color.b = (Uint8)i;
        color.a = i != 0 ? 255 : 0;
        SDL_SetPaletteColors(identityPalette, &color, i, 1);
    }

    scratchTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, SCRATCH_SIZE, SCRATCH_SIZE);
    if (scratchTexture == nullptr) {
        DBG_WARN("Can't create GPU scratch texture: %s", SDL_GetError());
        return false;
    }
    SDL_SetTextureBlendMode(scratchTexture, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(scratchTexture, SDL_SCALEMODE_NEAREST);
    scratchRawTexture = static_cast<SDL_GPUTexture*>(SDL_GetPointerProperty(
        SDL_GetTextureProperties(scratchTexture), SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
    if (scratchRawTexture == nullptr) {
        DBG_WARN("Can't get the scratch GPU texture");
        return false;
    }

    SDL_GPURenderStateCreateInfo stateInfo;
    SDL_zero(stateInfo);
    stateInfo.fragment_shader = paletteShader;
    stateInfo.num_sampler_bindings = 0;
    stateInfo.num_storage_textures = 0;
    stateInfo.num_storage_buffers = 0;
    paletteState = SDL_CreateGPURenderState(renderer, &stateInfo);
    if (paletteState == nullptr) {
        DBG_WARN("Can't create paletted GPU render state: %s", SDL_GetError());
        return false;
    }
    memset(paletteUniform, 0, sizeof(paletteUniform));
    SDL_SetGPURenderStateFragmentUniforms(paletteState, 0, paletteUniform, sizeof(paletteUniform));

    return true;
}

static void PackBytes(Uint32* dest, const unsigned char* source, int count)
{
    memset(dest, 0, sizeof(Uint32) * ((count + 3) / 4));
    if (source == nullptr) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        dest[i >> 2] |= (Uint32)source[i] << ((i & 3) * 8);
    }
}

static SDL_GPURenderState* GetCopyState(Uint32 flags, const unsigned char* remap)
{
    memset(&copyUniformScratch, 0, sizeof(copyUniformScratch));
    copyUniformScratch.flags = flags;
    if ((flags & COPY_USE_REMAP) && remap != nullptr) {
        PackBytes(copyUniformScratch.remapBits, remap, 256);
    }

    std::string key;
    key.resize(sizeof(CopyUniform));
    memcpy(&key[0], &copyUniformScratch, sizeof(CopyUniform));

    auto it = copyStates.find(key);
    if (it != copyStates.end()) {
        return it->second;
    }

    SDL_GPURenderStateCreateInfo stateInfo;
    SDL_zero(stateInfo);
    stateInfo.fragment_shader = copyShader;
    stateInfo.num_sampler_bindings = 0;
    stateInfo.num_storage_textures = 0;
    stateInfo.num_storage_buffers = 0;
    SDL_GPURenderState* state = SDL_CreateGPURenderState(renderer, &stateInfo);
    if (state == nullptr) {
        DBG_WARN("Can't create copy render state: %s", SDL_GetError());
        return nullptr;
    }
    SDL_SetGPURenderStateFragmentUniforms(state, 0, &copyUniformScratch, sizeof(copyUniformScratch));
    copyStates[key] = state;
    return state;
}

static SDL_GPURenderState* GetShapeState(Uint32 flags,
                                         int fadeCount,
                                         const unsigned char* fadeTable,
                                         const unsigned char* ghostLookup,
                                         const unsigned char* ghostTable)
{
    memset(&shapeUniformScratch, 0, sizeof(shapeUniformScratch));
    shapeUniformScratch.flags = flags;
    shapeUniformScratch.fadeCount = (Uint32)std::max(0, std::min(fadeCount, 63));
    if ((flags & GPU_SHAPE_FADE) && fadeTable != nullptr) {
        PackBytes(shapeUniformScratch.fadeBits, fadeTable, 256);
    }
    if ((flags & GPU_SHAPE_GHOST) && ghostLookup != nullptr && ghostTable != nullptr) {
        PackBytes(shapeUniformScratch.ghostLookupBits, ghostLookup, 256);
        PackBytes(shapeUniformScratch.ghostTableBits, ghostTable, 1024);
    }

    std::string key;
    key.resize(sizeof(ShapeUniform));
    memcpy(&key[0], &shapeUniformScratch, sizeof(ShapeUniform));

    auto it = shapeStates.find(key);
    if (it != shapeStates.end()) {
        return it->second;
    }

    SDL_GPUTextureSamplerBinding binding;
    SDL_zero(binding);
    binding.texture = scratchRawTexture;
    binding.sampler = nearestSampler;

    SDL_GPURenderStateCreateInfo stateInfo;
    SDL_zero(stateInfo);
    stateInfo.fragment_shader = shapeShader;
    stateInfo.num_sampler_bindings = 1;
    stateInfo.sampler_bindings = &binding;
    stateInfo.num_storage_textures = 0;
    stateInfo.num_storage_buffers = 0;
    SDL_GPURenderState* state = SDL_CreateGPURenderState(renderer, &stateInfo);
    if (state == nullptr) {
        DBG_WARN("Can't create shape render state: %s", SDL_GetError());
        return nullptr;
    }
    SDL_SetGPURenderStateFragmentUniforms(state, 0, &shapeUniformScratch, sizeof(shapeUniformScratch));
    shapeStates[key] = state;
    return state;
}

static void ReleaseStates()
{
    for (auto& item : copyStates) {
        SDL_DestroyGPURenderState(item.second);
    }
    copyStates.clear();
    for (auto& item : shapeStates) {
        SDL_DestroyGPURenderState(item.second);
    }
    shapeStates.clear();
    if (paletteState != nullptr) {
        SDL_DestroyGPURenderState(paletteState);
        paletteState = nullptr;
    }
    if (nearestSampler != nullptr) {
        SDL_ReleaseGPUSampler(device, nearestSampler);
        nearestSampler = nullptr;
    }
    if (paletteShader != nullptr) {
        SDL_ReleaseGPUShader(device, paletteShader);
        paletteShader = nullptr;
    }
    if (copyShader != nullptr) {
        SDL_ReleaseGPUShader(device, copyShader);
        copyShader = nullptr;
    }
    if (shapeShader != nullptr) {
        SDL_ReleaseGPUShader(device, shapeShader);
        shapeShader = nullptr;
    }
}

static SDL_Texture* PoolUpload(const unsigned char* pixels, int pitch, int width, int height)
{
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return nullptr;
    }

    PoolEntry& entry = pool[poolNext];
    poolNext = (poolNext + 1) % POOL_SIZE;

    if (entry.texture == nullptr || entry.width < width || entry.height < height) {
        if (entry.texture != nullptr) {
            SDL_DestroyTexture(entry.texture);
            entry.texture = nullptr;
        }
        int newWidth = std::max(width, entry.width);
        int newHeight = std::max(height, entry.height);
        entry.texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, newWidth, newHeight);
        if (entry.texture == nullptr) {
            return nullptr;
        }
        entry.width = newWidth;
        entry.height = newHeight;
        SDL_SetTexturePalette(entry.texture, identityPalette);
        SDL_SetTextureScaleMode(entry.texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_NONE);
    }

    SDL_Rect rect = {0, 0, width, height};
    if (!SDL_UpdateTexture(entry.texture, &rect, pixels, pitch)) {
        DBG_WARN("Can't upload an index texture: %s", SDL_GetError());
        return nullptr;
    }
    return entry.texture;
}

static SDL_Texture* ShapePoolUpload(const unsigned char* pixels,
                                    int sourcePitch,
                                    int sourceX,
                                    int sourceY,
                                    int width,
                                    int height)
{
    if (pixels == nullptr || width <= 0 || height <= 0 || width > SHAPE_TEXTURE_SIZE || height > SHAPE_TEXTURE_SIZE
        || sourceX < 0 || sourceY < 0) {
        return nullptr;
    }

    PoolEntry& entry = shapePool[shapePoolNext];
    shapePoolNext = (shapePoolNext + 1) % SHAPE_POOL_SIZE;

    if (entry.texture == nullptr) {
        entry.texture = SDL_CreateTexture(renderer,
                                          SDL_PIXELFORMAT_INDEX8,
                                          SDL_TEXTUREACCESS_STREAMING,
                                          SHAPE_TEXTURE_SIZE,
                                          SHAPE_TEXTURE_SIZE);
        if (entry.texture == nullptr) {
            return nullptr;
        }
        entry.width = SHAPE_TEXTURE_SIZE;
        entry.height = SHAPE_TEXTURE_SIZE;
        SDL_SetTexturePalette(entry.texture, identityPalette);
        SDL_SetTextureScaleMode(entry.texture, SDL_SCALEMODE_NEAREST);
        SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_NONE);
    }

    shapeUpload.resize((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        const unsigned char* srcRow = pixels + (size_t)(sourceY + y) * sourcePitch + sourceX;
        memcpy(&shapeUpload[(size_t)y * width], srcRow, width);
    }

    SDL_Rect rect = {0, 0, width, height};
    if (!SDL_UpdateTexture(entry.texture, &rect, &shapeUpload[0], width)) {
        DBG_WARN("Can't upload a shape texture: %s", SDL_GetError());
        return nullptr;
    }
    return entry.texture;
}

static SDL_Texture* GetIconTexture(const unsigned char* pixels, int width, int height)
{
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return nullptr;
    }

    Uint32 hash = 2166136261u;
    int total = width * height;
    for (int i = 0; i < total; ++i) {
        hash ^= pixels[i];
        hash *= 16777619u;
    }

    std::string key;
    key.resize(sizeof(const void*) + sizeof(int) * 3);
    const void* ptr = pixels;
    memcpy(&key[0], &ptr, sizeof(ptr));
    int values[3] = {width, height, (int)hash};
    memcpy(&key[sizeof(const void*)], values, sizeof(values));

    auto it = iconCache.find(key);
    if (it != iconCache.end()) {
        return it->second;
    }

    if (iconCache.size() >= 4096) {
        return PoolUpload(pixels, width, width, height);
    }

    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_INDEX8, SDL_TEXTUREACCESS_STREAMING, width, height);
    if (texture == nullptr) {
        return nullptr;
    }
    SDL_SetTexturePalette(texture, identityPalette);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE);
    if (!SDL_UpdateTexture(texture, nullptr, pixels, width)) {
        SDL_DestroyTexture(texture);
        return nullptr;
    }
    iconCache[key] = texture;
    return texture;
}

static void DrawTexture(GpuBuffer* dst,
                        SDL_Texture* src,
                        int srcX,
                        int srcY,
                        int srcW,
                        int srcH,
                        int dstX,
                        int dstY,
                        int dstW,
                        int dstH,
                        bool blend,
                        SDL_GPURenderState* state)
{
    if (dst == nullptr || src == nullptr || srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) {
        return;
    }

    SetTarget(dst->texture);
    SDL_SetTextureBlendMode(src, blend ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(src, SDL_SCALEMODE_NEAREST);
    SDL_SetGPURenderState(renderer, state);
    SDL_FRect srcRect = {(float)srcX, (float)srcY, (float)srcW, (float)srcH};
    SDL_FRect dstRect = {(float)dstX, (float)dstY, (float)dstW, (float)dstH};
    bool ok = SDL_RenderTexture(renderer, src, &srcRect, &dstRect);
    if (!ok) {
        DBG_WARN("SDL_RenderTexture failed: %s", SDL_GetError());
    }
    if (state != nullptr) {
        SDL_SetGPURenderState(renderer, nullptr);
    }
    MarkDirty(dst);
}

static bool CopyToScratch(SDL_Texture* src, int sx, int sy, int width, int height)
{
    if (src == nullptr || width <= 0 || height <= 0 || width > SCRATCH_SIZE || height > SCRATCH_SIZE) {
        return false;
    }

    SetTarget(scratchTexture);
    SDL_SetTextureBlendMode(src, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(src, SDL_SCALEMODE_NEAREST);
    SDL_SetGPURenderState(renderer, nullptr);
    SDL_FRect srcRect = {(float)sx, (float)sy, (float)width, (float)height};
    SDL_FRect dstRect = {0.0f, 0.0f, (float)width, (float)height};
    SDL_RenderTexture(renderer, src, &srcRect, &dstRect);
    return true;
}

static void DrawSolidRects(GpuBuffer* dst,
                           const GraphicViewPortClass& vp,
                           const GpuColorRect* rects,
                           int count,
                           int clipX,
                           int clipY,
                           int clipW,
                           int clipH)
{
    if (dst == nullptr || rects == nullptr || count <= 0) {
        return;
    }

    SetTarget(dst->texture);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetGPURenderState(renderer, nullptr);

    int vpX = vp.Get_XPos();
    int vpY = vp.Get_YPos();

    for (int i = 0; i < count; ++i) {
        int x0 = std::max(rects[i].x, clipX);
        int y0 = std::max(rects[i].y, clipY);
        int x1 = std::min(rects[i].x + rects[i].w, clipX + clipW);
        int y1 = std::min(rects[i].y + rects[i].h, clipY + clipH);
        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        unsigned char color = rects[i].color;
        SDL_SetRenderDrawColor(renderer, color, color, color, color != 0 ? 255 : 0);
        SDL_FRect rect = {(float)(vpX + x0), (float)(vpY + y0), (float)(x1 - x0), (float)(y1 - y0)};
        SDL_RenderFillRect(renderer, &rect);
    }

    MarkDirty(dst);
}

static bool Clear(GraphicViewPortClass& vp, unsigned char color)
{
    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }
    GpuColorRect rect = {0, 0, vp.Get_Width(), vp.Get_Height(), color};
    DrawSolidRects(dst, vp, &rect, 1, 0, 0, vp.Get_Width(), vp.Get_Height());

    /*
    ** Clearing a whole page is also reflected in the CPU shadow buffer. Movies
    ** and a few other paths write raw pixels into the shadow right after a clear.
    */
    GraphicBufferClass* bufferClass = vp.Get_Graphic_Buffer();
    if (bufferClass != nullptr && vp.Get_XPos() == 0 && vp.Get_YPos() == 0 && vp.Get_Width() == dst->width
        && vp.Get_Height() == dst->height) {
        unsigned char* shadow = static_cast<unsigned char*>(bufferClass->Get_Shadow_Data());
        int pitch = bufferClass->Get_Shadow_Pitch();
        if (shadow != nullptr && pitch >= dst->width) {
            for (int y = 0; y < dst->height; ++y) {
                memset(shadow + (size_t)y * pitch, color, dst->width);
            }
            dst->shadowSynced = true;
        }
    }
    return true;
}

static bool FillRect(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
{
    if (sx >= vp.Get_Width() || sy >= vp.Get_Height() || dx < 0 || dy < 0) {
        return true;
    }
    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }
    sx = std::max(sx, 0);
    sy = std::max(sy, 0);
    dx = std::min(dx, vp.Get_Width() - 1);
    dy = std::min(dy, vp.Get_Height() - 1);
    GpuColorRect rect = {sx, sy, dx - sx + 1, dy - sy + 1, color};
    DrawSolidRects(dst, vp, &rect, 1, 0, 0, vp.Get_Width(), vp.Get_Height());

    GraphicBufferClass* bufferClass = vp.Get_Graphic_Buffer();
    if (bufferClass != nullptr && sx == 0 && sy == 0 && dx == vp.Get_Width() - 1 && dy == vp.Get_Height() - 1
        && vp.Get_XPos() == 0 && vp.Get_YPos() == 0 && vp.Get_Width() == dst->width
        && vp.Get_Height() == dst->height) {
        unsigned char* shadow = static_cast<unsigned char*>(bufferClass->Get_Shadow_Data());
        int pitch = bufferClass->Get_Shadow_Pitch();
        if (shadow != nullptr && pitch >= dst->width) {
            for (int y = 0; y < dst->height; ++y) {
                memset(shadow + (size_t)y * pitch, color, dst->width);
            }
            dst->shadowSynced = true;
        }
    }
    return true;
}

static bool PutPixel(GraphicViewPortClass& vp, int x, int y, unsigned char color)
{
    if ((unsigned)x >= (unsigned)vp.Get_Width() || (unsigned)y >= (unsigned)vp.Get_Height()) {
        return true;
    }
    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }
    GpuColorRect rect = {x, y, 1, 1, color};
    DrawSolidRects(dst, vp, &rect, 1, 0, 0, vp.Get_Width(), vp.Get_Height());
    return true;
}

static int GetPixel(GraphicViewPortClass& vp, int x, int y)
{
    if ((unsigned)x >= (unsigned)vp.Get_Width() || (unsigned)y >= (unsigned)vp.Get_Height()) {
        return 0;
    }
    GpuBuffer* gb = EnsureViewport(vp);
    if (gb == nullptr) {
        return 0;
    }
    GraphicBufferClass* bufferClass = vp.Get_Graphic_Buffer();
    SyncToCPU(bufferClass);
    const unsigned char* shadow = static_cast<const unsigned char*>(bufferClass->Get_Shadow_Data());
    int pitch = bufferClass->Get_Shadow_Pitch();
    if (shadow == nullptr) {
        return 0;
    }
    return shadow[(vp.Get_YPos() + y) * pitch + vp.Get_XPos() + x];
}

static unsigned Line_Get_Clipping(const GraphicViewPortClass& view, int x, int y)
{
    unsigned flags = 0;
    if (y < 0) {
        flags |= 0x1;
    }
    if (y > view.Get_Height() - 1) {
        flags |= 0x2;
    }
    if (x < 0) {
        flags |= 0x4;
    }
    if (x > view.Get_Width() - 1) {
        flags |= 0x8;
    }
    return flags;
}

static void Line_Clip_Top(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
{
    x1 += (x2 - x1) * (0 - y1) / (y2 - y1);
    y1 = 0;
}

static void Line_Clip_Bottom(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
{
    x1 += (x2 - x1) * (y1 - view.Get_Height() - 1) / (y1 - y2);
    y1 = view.Get_Height() - 1;
}

static void Line_Clip_Left(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
{
    y1 += (y2 - y1) * (0 - x1) / (x2 - x1);
    x1 = 0;
}

static void Line_Clip_Right(const GraphicViewPortClass& view, int& x1, int& y1, int x2, int y2)
{
    y1 += (y2 - y1) * (x1 - view.Get_Width() - 1) / (x1 - x2);
    x1 = view.Get_Width() - 1;
}

static bool DrawLine(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
{
    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }

    int increment = 1;

    if (unsigned(sx) >= unsigned(vp.Get_Width()) || unsigned(sy) >= unsigned(vp.Get_Height())
        || unsigned(dx) >= unsigned(vp.Get_Width()) || unsigned(dy) >= unsigned(vp.Get_Height())) {
        while (true) {
            unsigned clip1 = Line_Get_Clipping(vp, sx, sy);
            unsigned clip2 = Line_Get_Clipping(vp, dx, dy);
            if (clip1 == 0 && clip2 == 0) {
                break;
            }
            if ((clip1 & clip2) != 0) {
                return true;
            }
            switch (clip1) {
            case 1:
            case 9:
                Line_Clip_Top(vp, sx, sy, dx, dy);
                break;
            case 2:
            case 6:
                Line_Clip_Bottom(vp, sx, sy, dx, dy);
                break;
            case 4:
            case 5:
                Line_Clip_Left(vp, sx, sy, dx, dy);
                break;
            case 8:
            case 10:
                Line_Clip_Right(vp, sx, sy, dx, dy);
                break;
            default:
                switch (clip2) {
                case 1:
                case 9:
                    Line_Clip_Top(vp, dx, dy, sx, sy);
                    break;
                case 2:
                case 6:
                    Line_Clip_Bottom(vp, dx, dy, sx, sy);
                    break;
                case 4:
                case 5:
                    Line_Clip_Left(vp, dx, dy, sx, sy);
                    break;
                case 8:
                case 10:
                    Line_Clip_Right(vp, dx, dy, sx, sy);
                    break;
                default:
                    break;
                }
                break;
            }
        }
    }

    std::vector<GpuColorRect> rects;
    auto add = [&rects, color](int x, int y) {
        GpuColorRect rect = {x, y, 1, 1, color};
        rects.push_back(rect);
    };

    dy -= sy;

    if (dy == 0) {
        if (sx >= dx) {
            std::swap(sx, dx);
        }
        rects.push_back({sx, sy, dx - sx + 1, 1, color});
        DrawSolidRects(dst, vp, &rects[0], (int)rects.size(), 0, 0, vp.Get_Width(), vp.Get_Height());
        return true;
    }

    if (dy < 0) {
        std::swap(sx, dx);
        dy = -dy;
        sy -= dy;
    }

    dx -= sx;

    if (dx == 0) {
        int y = sy;
        for (int i = 0; i <= dy; ++i) {
            add(sx, y);
            y++;
        }
        DrawSolidRects(dst, vp, &rects[0], (int)rects.size(), 0, 0, vp.Get_Width(), vp.Get_Height());
        return true;
    }

    if (dx < 0) {
        dx = -dx;
        increment = -1;
    }

    if (dx < dy) {
        int full = dy;
        int half = dy / 2;
        int x = sx;
        int y = sy;
        while (true) {
            add(x, y);
            if (dy-- == 0) {
                break;
            }
            y++;
            half -= dx;
            if (half < 0) {
                half += full;
                x += increment;
            }
        }
    } else {
        int full = dx;
        int half = dx / 2;
        int x = sx;
        int y = sy;
        while (true) {
            add(x, y);
            if (dx-- == 0) {
                break;
            }
            x += increment;
            half -= dy;
            if (half < 0) {
                half += full;
                y++;
            }
        }
    }

    DrawSolidRects(dst, vp, &rects[0], (int)rects.size(), 0, 0, vp.Get_Width(), vp.Get_Height());
    return true;
}

static bool DrawColorRects(GraphicViewPortClass& vp, const GpuColorRect* rects, int count)
{
    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }
    DrawSolidRects(dst, vp, rects, count, 0, 0, vp.Get_Width(), vp.Get_Height());
    return true;
}

static bool Blit(GraphicViewPortClass& srcVp,
                 GraphicViewPortClass& dstVp,
                 int src_x,
                 int src_y,
                 int dst_x,
                 int dst_y,
                 int w,
                 int h,
                 bool trans)
{
    if (src_x >= srcVp.Get_Width() || src_y >= srcVp.Get_Height() || dst_x >= dstVp.Get_Width()
        || dst_y >= dstVp.Get_Height() || h < 0 || w < 1) {
        return true;
    }

    src_x = std::max(0, src_x);
    src_y = std::max(0, src_y);
    dst_x = std::max(0, dst_x);
    dst_y = std::max(0, dst_y);
    h = (dst_y + h) > dstVp.Get_Height() ? dstVp.Get_Height() - 1 - dst_y : h;
    w = (dst_x + w) > dstVp.Get_Width() ? dstVp.Get_Width() - 1 - dst_x : w;

    if (w <= 0 || h <= 0) {
        return true;
    }

    GpuBuffer* srcBuf = EnsureViewport(srcVp);
    GpuBuffer* dstBuf = EnsureViewport(dstVp);
    if (srcBuf == nullptr || dstBuf == nullptr) {
        return false;
    }
    int srcBufX = srcVp.Get_XPos() + src_x;
    int srcBufY = srcVp.Get_YPos() + src_y;
    int dstBufX = dstVp.Get_XPos() + dst_x;
    int dstBufY = dstVp.Get_YPos() + dst_y;

    if (srcBuf == dstBuf) {
        if (!CopyToScratch(srcBuf->texture, srcBufX, srcBufY, w, h)) {
            return false;
        }
        DrawTexture(dstBuf, scratchTexture, 0, 0, w, h, dstBufX, dstBufY, w, h, trans, nullptr);
    } else {
        DrawTexture(dstBuf, srcBuf->texture, srcBufX, srcBufY, w, h, dstBufX, dstBufY, w, h, trans, nullptr);
    }
    return true;
}

static bool Scale(GraphicViewPortClass& srcVp,
                  GraphicViewPortClass& dstVp,
                  int src_x,
                  int src_y,
                  int dst_x,
                  int dst_y,
                  int src_width,
                  int src_height,
                  int dst_width,
                  int dst_height,
                  bool trans,
                  const unsigned char* remap)
{
    if (src_width <= 0 || src_height <= 0 || dst_width <= 0 || dst_height <= 0) {
        return true;
    }

    int src_x0 = src_x;
    int src_y0 = src_y;
    int dst_x0 = dst_x;
    int dst_y0 = dst_y;
    int dst_x1 = dst_width + dst_x;
    int dst_y1 = dst_height + dst_y;

    if (src_x < 0) {
        src_x0 = 0;
        dst_x0 = dst_x + ((dst_width * -src_x) / src_width);
    }
    if (src_y < 0) {
        src_y0 = 0;
        dst_y0 = dst_y + ((dst_height * -src_y) / src_height);
    }
    if (src_x + src_width > srcVp.Get_Width() + 1) {
        dst_x1 = dst_x + (dst_width * (srcVp.Get_Width() - src_x) / src_width);
    }
    if (src_y + src_height > srcVp.Get_Height() + 1) {
        dst_y1 = dst_y + (dst_height * (srcVp.Get_Height() - src_y) / src_height);
    }
    if (dst_x0 < 0) {
        dst_x0 = 0;
        src_x0 = src_x + ((src_width * -dst_x) / dst_width);
    }
    if (dst_y0 < 0) {
        dst_y0 = 0;
        src_y0 = src_y + ((src_height * -dst_y) / dst_height);
    }
    if (dst_x1 > dstVp.Get_Width() + 1) {
        dst_x1 = dstVp.Get_Width();
    }
    if (dst_y1 > dstVp.Get_Height() + 1) {
        dst_y1 = dstVp.Get_Height();
    }
    if (dst_y0 > dst_y1 || dst_x0 > dst_x1) {
        return true;
    }

    int outW = dst_x1 - dst_x0;
    int outH = dst_y1 - dst_y0;
    if (outW <= 0 || outH <= 0) {
        return true;
    }

    GpuBuffer* srcBuf = EnsureViewport(srcVp);
    GpuBuffer* dstBuf = EnsureViewport(dstVp);
    if (srcBuf == nullptr || dstBuf == nullptr) {
        return false;
    }

    int srcBufX = srcVp.Get_XPos() + src_x0;
    int srcBufY = srcVp.Get_YPos() + src_y0;
    int srcW = std::min(src_width, srcBuf->width - srcBufX);
    int srcH = std::min(src_height, srcBuf->height - srcBufY);
    if (srcW <= 0 || srcH <= 0) {
        return true;
    }

    int dstBufX = dstVp.Get_XPos() + dst_x0;
    int dstBufY = dstVp.Get_YPos() + dst_y0;

    SDL_GPURenderState* state = nullptr;
    if (remap != nullptr) {
        Uint32 flags = COPY_USE_REMAP | (trans ? COPY_MASK_SRC_ZERO : 0);
        state = GetCopyState(flags, remap);
        if (state == nullptr) {
            return false;
        }
    }

    SDL_Texture* sourceTexture = srcBuf->texture;
    int sourceX = srcBufX;
    int sourceY = srcBufY;

    if (srcBuf == dstBuf) {
        if (!CopyToScratch(srcBuf->texture, srcBufX, srcBufY, srcW, srcH)) {
            return false;
        }
        sourceTexture = scratchTexture;
        sourceX = 0;
        sourceY = 0;
    }

    DrawTexture(dstBuf, sourceTexture, sourceX, sourceY, srcW, srcH, dstBufX, dstBufY, outW, outH, remap == nullptr && trans, state);
    return true;
}

static bool Remap(GraphicViewPortClass& vp, int x, int y, int width, int height, const unsigned char* remap)
{
    if (remap == nullptr) {
        return true;
    }

    int xstart = x;
    int ystart = y;
    int xend = x + width - 1;
    int yend = y + height - 1;
    if (xstart >= vp.Get_Width() || ystart >= vp.Get_Height() || xend < 0 || yend < 0) {
        return true;
    }
    xstart = std::max(xstart, 0);
    ystart = std::max(ystart, 0);
    xend = std::min(xend, vp.Get_Width() - 1);
    yend = std::min(yend, vp.Get_Height() - 1);
    int w = xend - xstart + 1;
    int h = yend - ystart + 1;
    if (w <= 0 || h <= 0) {
        return true;
    }

    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }

    int bufX = vp.Get_XPos() + xstart;
    int bufY = vp.Get_YPos() + ystart;

    if (!CopyToScratch(dst->texture, bufX, bufY, w, h)) {
        return false;
    }

    SDL_GPURenderState* state = GetCopyState(COPY_USE_REMAP, remap);
    if (state == nullptr) {
        return false;
    }
    DrawTexture(dst, scratchTexture, 0, 0, w, h, bufX, bufY, w, h, false, state);
    return true;
}

static bool DrawIndexed(GraphicViewPortClass& dstVp,
                        const unsigned char* pixels,
                        int src_w,
                        int src_h,
                        int src_x,
                        int src_y,
                        int dst_x,
                        int dst_y,
                        int w,
                        int h,
                        const unsigned char* remap,
                        bool trans)
{
    if (pixels == nullptr || w <= 0 || h <= 0) {
        return true;
    }

    if (dst_x < 0) {
        int cut = -dst_x;
        src_x += cut;
        w -= cut;
        dst_x = 0;
    }
    if (dst_y < 0) {
        int cut = -dst_y;
        src_y += cut;
        h -= cut;
        dst_y = 0;
    }
    if (dst_x + w > dstVp.Get_Width()) {
        w = dstVp.Get_Width() - dst_x;
    }
    if (dst_y + h > dstVp.Get_Height()) {
        h = dstVp.Get_Height() - dst_y;
    }
    if (w <= 0 || h <= 0) {
        return true;
    }
    if (src_x < 0 || src_y < 0) {
        return true;
    }
    if (src_x + w > src_w || src_y + h > src_h) {
        w = std::min(w, src_w - src_x);
        h = std::min(h, src_h - src_y);
        if (w <= 0 || h <= 0) {
            return true;
        }
    }

    GpuBuffer* dst = EnsureViewport(dstVp);
    if (dst == nullptr) {
        return false;
    }

    SDL_Texture* source = GetIconTexture(pixels, src_w, src_h);
    if (source == nullptr) {
        return false;
    }

    int bufX = dstVp.Get_XPos() + dst_x;
    int bufY = dstVp.Get_YPos() + dst_y;

    if (remap != nullptr) {
        SDL_GPURenderState* state = GetCopyState(COPY_USE_REMAP | COPY_SKIP_RESULT_ZERO, remap);
        if (state == nullptr) {
            return false;
        }
        DrawTexture(dst, source, src_x, src_y, w, h, bufX, bufY, w, h, false, state);
    } else {
        DrawTexture(dst, source, src_x, src_y, w, h, bufX, bufY, w, h, trans, nullptr);
    }
    return true;
}

static bool DrawFrame(GraphicViewPortClass& dstVp,
                      const unsigned char* pixels,
                      int width,
                      int height,
                      int x,
                      int y,
                      unsigned int flags,
                      const unsigned char* fading_table,
                      int fade_count,
                      const unsigned char* ghost_lookup,
                      const unsigned char* ghost_table)
{
    if (pixels == nullptr || width <= 0 || height <= 0) {
        return true;
    }

    if (flags & SHAPE_CENTER) {
        x -= width / 2;
        y -= height / 2;
    }

    int xstart = x;
    int ystart = y;
    int xend = x + width - 1;
    int yend = y + height - 1;

    if (xstart >= dstVp.Get_Width() || ystart >= dstVp.Get_Height() || xend <= 0 || yend <= 0) {
        return true;
    }

    int src_offset_x = 0;
    int src_offset_y = 0;

    if (xstart < 0) {
        src_offset_x = -xstart;
        xstart = 0;
    }
    if (ystart < 0) {
        src_offset_y = -ystart;
        ystart = 0;
    }
    if (xend >= dstVp.Get_Width() - 1) {
        xend = dstVp.Get_Width() - 1;
    }
    if (yend >= dstVp.Get_Height() - 1) {
        yend = dstVp.Get_Height() - 1;
    }

    int blit_width = xend - xstart + 1;
    int blit_height = yend - ystart + 1;
    if (blit_width <= 0 || blit_height <= 0 || src_offset_x >= width || src_offset_y >= height) {
        return true;
    }

    GpuBuffer* dst = EnsureViewport(dstVp);
    if (dst == nullptr) {
        return false;
    }

    SDL_Texture* source =
        ShapePoolUpload(pixels, width, src_offset_x, src_offset_y, blit_width, blit_height);
    if (source == nullptr) {
        return false;
    }

    bool maskZero = (flags & SHAPE_TRANS) != 0;
    bool ghost = (flags & SHAPE_GHOST) != 0 && ghost_lookup != nullptr && ghost_table != nullptr;
    bool fade = (flags & SHAPE_FADING) != 0 && fade_count > 0 && fading_table != nullptr;

    int dstBufX = dstVp.Get_XPos() + xstart;
    int dstBufY = dstVp.Get_YPos() + ystart;

    if (!ghost && !fade) {
        DrawTexture(dst,
                    source,
                    0,
                    0,
                    blit_width,
                    blit_height,
                    dstBufX,
                    dstBufY,
                    blit_width,
                    blit_height,
                    maskZero,
                    nullptr);
        return true;
    }

    if (ghost) {
        if (!CopyToScratch(dst->texture, dstBufX, dstBufY, blit_width, blit_height)) {
            return false;
        }
    }

    Uint32 gpuFlags = 0;
    if (maskZero) {
        gpuFlags |= GPU_SHAPE_MASK_ZERO;
    }
    if (ghost) {
        gpuFlags |= GPU_SHAPE_GHOST;
    }
    if (fade) {
        gpuFlags |= GPU_SHAPE_FADE;
    }

    SDL_GPURenderState* state = GetShapeState(gpuFlags, fade ? fade_count : 0, fading_table, ghost_lookup, ghost_table);
    if (state == nullptr) {
        return false;
    }

    DrawTexture(dst,
                source,
                0,
                0,
                blit_width,
                blit_height,
                dstBufX,
                dstBufY,
                blit_width,
                blit_height,
                false,
                state);
    return true;
}

static bool TextureFillRect(GraphicViewPortClass& vp,
                            int xpos,
                            int ypos,
                            int width,
                            int height,
                            const unsigned char* shape,
                            int source_width,
                            int source_height)
{
    if (shape == nullptr || source_width <= 0 || source_height <= 0 || width <= 0 || height <= 0) {
        return true;
    }

    int x0 = std::max(xpos, 0);
    int y0 = std::max(ypos, 0);
    int x1 = std::min(xpos + width, vp.Get_Width());
    int y1 = std::min(ypos + height, vp.Get_Height());
    if (x1 <= x0 || y1 <= y0) {
        return true;
    }

    int outW = x1 - x0;
    int outH = y1 - y0;
    std::vector<unsigned char> pattern((size_t)outW * outH);
    for (int yy = 0; yy < outH; ++yy) {
        int y = y0 + yy;
        for (int xx = 0; xx < outW; ++xx) {
            int x = x0 + xx;
            pattern[(size_t)yy * outW + xx] = shape[((y % source_height) * source_width) + (x % source_width)];
        }
    }

    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }

    SDL_Texture* source = PoolUpload(&pattern[0], outW, outW, outH);
    if (source == nullptr) {
        return false;
    }

    DrawTexture(dst,
                source,
                0,
                0,
                outW,
                outH,
                vp.Get_XPos() + x0,
                vp.Get_YPos() + y0,
                outW,
                outH,
                false,
                nullptr);
    return true;
}

static bool FromPage(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* buffer)
{
    if (buffer == nullptr || w <= 0 || h <= 0) {
        return true;
    }

    int xstart = x;
    int ystart = y;
    int xend = x + w - 1;
    int yend = y + h - 1;
    if (xstart >= vp.Get_Width() || ystart >= vp.Get_Height() || xend < 0 || yend < 0) {
        return true;
    }

    int src_x = 0;
    int src_y = 0;
    if (xstart < 0) {
        src_x = -xstart;
        xstart = 0;
    }
    if (ystart < 0) {
        src_y = -ystart;
        ystart = 0;
    }
    xend = std::min(xend, vp.Get_Width() - 1);
    yend = std::min(yend, vp.Get_Height() - 1);
    int copy_w = xend - xstart + 1;
    int copy_h = yend - ystart + 1;
    if (copy_w <= 0 || copy_h <= 0) {
        return true;
    }

    GpuBuffer* dst = EnsureViewport(vp);
    if (dst == nullptr) {
        return false;
    }

    SDL_Texture* source = PoolUpload(buffer, w, w, h);
    if (source == nullptr) {
        return false;
    }

    DrawTexture(dst,
                source,
                src_x,
                src_y,
                copy_w,
                copy_h,
                vp.Get_XPos() + xstart,
                vp.Get_YPos() + ystart,
                copy_w,
                copy_h,
                false,
                nullptr);
    return true;
}

} // namespace

bool GpuSDL3_Init(SDL_Renderer* sdlRenderer, int screenWidth, int screenHeight)
{
    screenWidth;
    screenHeight;

    if (sdlRenderer == nullptr || SDL_GetGPURendererDevice(sdlRenderer) == nullptr) {
        return false;
    }

    renderer = sdlRenderer;
    if (!InitShaders()) {
        renderer = nullptr;
        return false;
    }

    memset(&backend, 0, sizeof(backend));
    backend.ReleaseBuffer = ReleaseBuffer;
    backend.SyncToCPU = SyncToCPU;
    backend.SyncFromCPU = SyncFromCPU;
    backend.SetPalette = SetPalette;
    backend.Clear = Clear;
    backend.FillRect = FillRect;
    backend.PutPixel = PutPixel;
    backend.GetPixel = GetPixel;
    backend.DrawLine = DrawLine;
    backend.DrawColorRects = DrawColorRects;
    backend.Blit = Blit;
    backend.Scale = Scale;
    backend.Remap = Remap;
    backend.DrawIndexed = DrawIndexed;
    backend.DrawFrame = DrawFrame;
    backend.TextureFillRect = TextureFillRect;
    backend.FromPage = FromPage;

    boundTarget = nullptr;
    GpuRender_SetBackend(&backend);
    return true;
}

void GpuSDL3_Shutdown()
{
    if (renderer == nullptr) {
        return;
    }

    if (GpuRender_Active()) {
        GpuRender_SetBackend(nullptr);
    }

    if (renderer != nullptr) {
        SDL_SetRenderTarget(renderer, nullptr);
        SDL_FlushRenderer(renderer);
    }
    boundTarget = nullptr;

    for (auto& item : buffers) {
        GpuBuffer* buffer = item.second;
        item.first->Set_Gpu_State(nullptr);
        if (buffer->texture != nullptr) {
            SDL_DestroyTexture(buffer->texture);
        }
        delete buffer;
    }
    buffers.clear();
    shadowBuffers.clear();

    for (auto& item : iconCache) {
        if (item.second != nullptr) {
            SDL_DestroyTexture(item.second);
        }
    }
    iconCache.clear();

    for (int i = 0; i < POOL_SIZE; ++i) {
        if (pool[i].texture != nullptr) {
            SDL_DestroyTexture(pool[i].texture);
            pool[i].texture = nullptr;
        }
        pool[i].width = 0;
        pool[i].height = 0;
    }
    for (int i = 0; i < SHAPE_POOL_SIZE; ++i) {
        if (shapePool[i].texture != nullptr) {
            SDL_DestroyTexture(shapePool[i].texture);
            shapePool[i].texture = nullptr;
        }
        shapePool[i].width = 0;
        shapePool[i].height = 0;
    }

    if (uploadStagingTexture != nullptr) {
        SDL_DestroyTexture(uploadStagingTexture);
        uploadStagingTexture = nullptr;
        uploadStagingWidth = 0;
        uploadStagingHeight = 0;
    }
    if (scratchTexture != nullptr) {
        SDL_DestroyTexture(scratchTexture);
        scratchTexture = nullptr;
    }
    if (finalColorTexture != nullptr) {
        SDL_DestroyTexture(finalColorTexture);
        finalColorTexture = nullptr;
    }
    if (identityPalette != nullptr) {
        SDL_DestroyPalette(identityPalette);
        identityPalette = nullptr;
    }

    ReleaseStates();

    scratchRawTexture = nullptr;
    device = nullptr;
    renderer = nullptr;
    boundTarget = nullptr;
    finalColorWidth = 0;
    finalColorHeight = 0;
}

void GpuSDL3_UpdatePalette(const unsigned char* palette)
{
    if (renderer != nullptr) {
        SetPalette(palette);
    }
}

void GpuSDL3_PresentFrame(const void* shadowData,
                          int width,
                          int height,
                          const SDL_FRect& destRect,
                          SDL_ScaleMode scaleMode,
                          bool drawCursor,
                          const unsigned char* cursorPixels,
                          int cursorWidth,
                          int cursorHeight,
                          int cursorHotX,
                          int cursorHotY,
                          int cursorX,
                          int cursorY)
{
    if (renderer == nullptr || width <= 0 || height <= 0) {
        return;
    }

    auto it = shadowBuffers.find(shadowData);
    if (it == shadowBuffers.end() || it->second == nullptr || it->second->texture == nullptr) {
        return;
    }
    GpuBuffer* visible = it->second;

    if (finalColorTexture == nullptr || finalColorWidth != width || finalColorHeight != height) {
        if (finalColorTexture != nullptr) {
            SDL_DestroyTexture(finalColorTexture);
        }
        finalColorTexture =
            SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width, height);
        if (finalColorTexture == nullptr) {
            return;
        }
        SDL_SetTextureBlendMode(finalColorTexture, SDL_BLENDMODE_NONE);
        SDL_SetTextureScaleMode(finalColorTexture, SDL_SCALEMODE_NEAREST);
        finalColorWidth = width;
        finalColorHeight = height;
    }

    // Resolve the paletted 32-bit index frame to real 32-bit colour.
    SetTarget(finalColorTexture);
    SDL_SetGPURenderState(renderer, nullptr);
    SDL_SetTextureBlendMode(visible->texture, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(visible->texture, SDL_SCALEMODE_NEAREST);
    SDL_SetGPURenderState(renderer, paletteState);
    SDL_FRect srcRect = {0.0f, 0.0f, (float)width, (float)height};
    SDL_FRect frameRect = {0.0f, 0.0f, (float)width, (float)height};
    SDL_RenderTexture(renderer, visible->texture, &srcRect, &frameRect);
    SDL_SetGPURenderState(renderer, nullptr);

    if (drawCursor && cursorPixels != nullptr && cursorWidth > 0 && cursorHeight > 0) {
        SDL_Texture* cursorTexture = PoolUpload(cursorPixels, cursorWidth, cursorWidth, cursorHeight);
        if (cursorTexture != nullptr) {
            SDL_SetTextureBlendMode(cursorTexture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(cursorTexture, SDL_SCALEMODE_NEAREST);
            SDL_SetGPURenderState(renderer, paletteState);
            SDL_FRect csrc = {0.0f, 0.0f, (float)cursorWidth, (float)cursorHeight};
            SDL_FRect cdst = {(float)(cursorX - cursorHotX),
                              (float)(cursorY - cursorHotY),
                              (float)cursorWidth,
                              (float)cursorHeight};
            SDL_RenderTexture(renderer, cursorTexture, &csrc, &cdst);
            SDL_SetGPURenderState(renderer, nullptr);
        }
    }

    // Present the 32-bit colour frame scaled to the window.
    SetTarget(nullptr);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_SetTextureBlendMode(finalColorTexture, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(finalColorTexture, scaleMode);
    SDL_RenderTexture(renderer, finalColorTexture, &srcRect, &destRect);
    SDL_RenderPresent(renderer);
}