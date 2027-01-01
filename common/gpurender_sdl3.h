#ifndef GPURENDER_SDL3_H
#define GPURENDER_SDL3_H

#include <SDL3/SDL.h>

struct GpuRenderBackend;

bool GpuSDL3_Init(SDL_Renderer* renderer, int screenWidth, int screenHeight);
const GpuRenderBackend* GpuSDL3_Backend();
void GpuSDL3_Shutdown();
void GpuSDL3_SyncSurfaceToCPU(const void* shadowData);
bool GpuSDL3_RenderFrame(const void* shadowData,
                         int width,
                         int height,
                         const SDL_FRect& destRect,
                         SDL_ScaleMode scaleMode);
void GpuSDL3_UpdatePalette(const unsigned char* palette);

#endif