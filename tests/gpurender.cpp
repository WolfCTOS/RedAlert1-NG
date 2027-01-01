#include "common/drawbuff.h"
#include "common/font.h"
#include "common/gbuffer.h"
#include "common/gpurender.h"
#include "common/gpurender_sdl3.h"
#include "common/interpal.h"
#include "common/linear.h"
#include "common/shape.h"
#include "common/wwkeyboard.h"
#include "common/winasm.h"

#include <SDL3/SDL.h>

#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <algorithm>
#include <string>
#include <vector>

// Globals needed to compile GraphicBufferClass.
bool GameInFocus = true;
int ScreenWidth;
int WindowList[9][9];
char* _ShapeBuffer = 0;
WWKeyboardClass* Keyboard;

void Process_Network()
{
}

void Focus_Restore()
{
}

void Focus_Loss()
{
}

void Buffer_Frame_To_Page(int x,
                          int y,
                          int w,
                          int h,
                          void* Buffer,
                          GraphicViewPortClass& view,
                          int flags,
                          ...);
void Buffer_Frame_Rotate_To_Page(int x,
                                 int y,
                                 int w,
                                 int h,
                                 void* Buffer,
                                 GraphicViewPortClass& view,
                                 int flags,
                                 int rotation,
                                 ...);
void Fat_Put_Pixel(int x, int y, int value, int size, GraphicViewPortClass& gvp);

void Mem_Copy(void const* source, void* dest, unsigned int size)
{
    memcpy(dest, source, size);
}

void Memory_Error_Handler(void)
{
}

GraphicViewPortClass SeenBuff;

int Get_Resolution_Factor(void)
{
    return 1;
}

void Prog_End(char const*, bool)
{
}

bool Force_CD_Available(int)
{
    return false;
}

int RequiredCD = 0;
bool RunningAsDLL = false;

#ifndef SHAPE_TRANS
#define SHAPE_TRANS 0x40
#endif

static const int SKIP_EXIT_CODE = 77;
static const GpuRenderBackend* gpuBackend = nullptr;

static void Fill_Pattern(GraphicBufferClass& gb, unsigned seed)
{
    int width = gb.Get_Width();
    int height = gb.Get_Height();
    unsigned char* buffer = static_cast<unsigned char*>(gb.Get_Buffer());
    for (int y = 0; y < height; ++y) {
        unsigned char* row = buffer + (size_t)y * width;
        for (int x = 0; x < width; ++x) {
            unsigned value = (unsigned)(x * 13 + y * 7 + (int)seed * 29);
            if (((x ^ y) & 7) == 0) {
                row[x] = 0;
            } else {
                row[x] = (unsigned char)(1 + (value % 255));
            }
        }
    }
}

static void Fill_Pattern(std::vector<unsigned char>& buffer, int width, int height, unsigned seed)
{
    buffer.resize((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned value = (unsigned)(x * 17 + y * 11 + (int)seed * 31);
            if (((x * 3 + y) % 7) == 0) {
                buffer[(size_t)y * width + x] = 0;
            } else {
                buffer[(size_t)y * width + x] = (unsigned char)(1 + (value % 255));
            }
        }
    }
}

static void Read_Buffer(GraphicBufferClass& gb, std::vector<unsigned char>& out)
{
    int width = gb.Get_Width();
    int height = gb.Get_Height();
    const unsigned char* source = static_cast<const unsigned char*>(gb.Get_Shadow_Data());
    int pitch = gb.Get_Shadow_Pitch();
    out.resize((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        memcpy(&out[(size_t)y * width], source + (size_t)y * pitch, width);
    }
}

static bool Compare_Bytes(const char* name,
                          std::vector<unsigned char> const& gpu,
                          std::vector<unsigned char> const& ref,
                          int width,
                          int height)
{
    size_t different = 0;
    int firstX = -1;
    int firstY = -1;
    unsigned char firstGpu = 0;
    unsigned char firstRef = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            size_t index = (size_t)y * width + x;
            if (gpu[index] != ref[index]) {
                if (different == 0) {
                    firstX = x;
                    firstY = y;
                    firstGpu = gpu[index];
                    firstRef = ref[index];
                }
                ++different;
            }
        }
    }
    if (different != 0) {
        printf("FAIL %-34s %zu of %d pixels differ (first at %d,%d: gpu %u, cpu %u)\n",
               name,
               different,
               width * height,
               firstX,
               firstY,
               (unsigned)firstGpu,
               (unsigned)firstRef);
        return false;
    }
    printf("ok   %s\n", name);
    return true;
}

template <typename Draw>
static bool Check(const char* name, int width, int height, Draw draw, unsigned seed = 1)
{
    std::vector<unsigned char> gpuResult;
    std::vector<unsigned char> cpuResult;
    {
        GraphicBufferClass gpu(width, height);
        Fill_Pattern(gpu, seed);
        GpuRender_SetBackend(gpuBackend);
        draw(gpu);
        GpuRender_SyncToCPU(&gpu);
        Read_Buffer(gpu, gpuResult);
    }
    {
        GraphicBufferClass cpu(width, height);
        Fill_Pattern(cpu, seed);
        GpuRender_SetBackend(nullptr);
        draw(cpu);
        Read_Buffer(cpu, cpuResult);
    }
    GpuRender_SetBackend(gpuBackend);
    return Compare_Bytes(name, gpuResult, cpuResult, width, height);
}

struct ShapeData
{
    int width;
    int height;
    std::vector<unsigned char> pixels;
    std::vector<unsigned char> ghost;
    std::vector<unsigned char> fade;
    std::vector<unsigned char> remap;
};

static ShapeData Make_Shape_Data(int width, int height, unsigned seed)
{
    ShapeData data;
    data.width = width;
    data.height = height;
    data.pixels.resize((size_t)width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned value = (unsigned)(x * 19 + y * 23 + (int)seed * 37);
            if (((x + y * 3) % 6) == 0 || ((x ^ y) & 31) == 0) {
                data.pixels[(size_t)y * width + x] = 0;
            } else {
                data.pixels[(size_t)y * width + x] = (unsigned char)(1 + (value % 255));
            }
        }
    }
    data.ghost.resize(256 + 1024);
    for (int i = 0; i < 256; ++i) {
        data.ghost[i] = (i % 5 == 0) ? 0xFF : (unsigned char)(i % 4);
    }
    for (int i = 256; i < 256 + 1024; ++i) {
        data.ghost[i] = (unsigned char)((i * 37 + 11) & 0xFF);
    }
    data.fade.resize(256);
    for (int i = 0; i < 256; ++i) {
        data.fade[i] = (unsigned char)((i * 89 + 17) & 0xFF);
    }
    data.remap.resize(256);
    for (int i = 0; i < 256; ++i) {
        data.remap[i] = (unsigned char)((i * 53 + 7) & 0xFF);
    }
    return data;
}

static void Draw_Shape_At_Gpu(GraphicViewPortClass& vp,
                              ShapeData const& data,
                              int flags,
                              int x,
                              int y,
                              bool ghost,
                              bool fading,
                              bool predator,
                              int predator_frame)
{
    if (flags & SHAPE_GHOST) {
        if (flags & SHAPE_FADING) {
            Buffer_Frame_To_Page(x,
                                 y,
                                 data.width,
                                 data.height,
                                 const_cast<unsigned char*>(&data.pixels[0]),
                                 vp,
                                 flags,
                                 const_cast<unsigned char*>(&data.ghost[0]),
                                 const_cast<unsigned char*>(&data.fade[0]),
                                 2,
                                 predator_frame);
        } else if (flags & SHAPE_PREDATOR) {
            Buffer_Frame_To_Page(x,
                                 y,
                                 data.width,
                                 data.height,
                                 const_cast<unsigned char*>(&data.pixels[0]),
                                 vp,
                                 flags,
                                 const_cast<unsigned char*>(&data.ghost[0]),
                                 predator_frame);
        } else {
            Buffer_Frame_To_Page(x,
                                 y,
                                 data.width,
                                 data.height,
                                 const_cast<unsigned char*>(&data.pixels[0]),
                                 vp,
                                 flags,
                                 const_cast<unsigned char*>(&data.ghost[0]));
        }
    } else if (flags & SHAPE_FADING) {
        Buffer_Frame_To_Page(x,
                             y,
                             data.width,
                             data.height,
                             const_cast<unsigned char*>(&data.pixels[0]),
                             vp,
                             flags,
                             const_cast<unsigned char*>(&data.fade[0]),
                             2,
                             predator_frame);
    } else if (flags & SHAPE_PREDATOR) {
        Buffer_Frame_To_Page(x,
                             y,
                             data.width,
                             data.height,
                             const_cast<unsigned char*>(&data.pixels[0]),
                             vp,
                             flags,
                             predator_frame);
    } else {
        Buffer_Frame_To_Page(
            x, y, data.width, data.height, const_cast<unsigned char*>(&data.pixels[0]), vp, flags);
    }
    (void)ghost;
    (void)fading;
    (void)predator;
}

static bool Test_Shapes()
{
    bool ok = true;
    ShapeData const data = Make_Shape_Data(24, 18, 3);
    const int width = 160;
    const int height = 100;
    const int positions[4][2] = {
        {-data.width / 2, (height - data.height) / 2},
        {(width - data.width) / 2, -data.height / 2},
        {width - data.width / 2, (height - data.height) / 2},
        {(width - data.width) / 2, height - data.height / 2},
    };
    struct Case
    {
        const char* name;
        int flags;
        int predFrame;
    };
    Case cases[] = {
        {"shape plain", SHAPE_NORMAL, 0},
        {"shape transparent", SHAPE_TRANS, 0},
        {"shape ghost", SHAPE_GHOST | SHAPE_TRANS, 0},
        {"shape fading", SHAPE_FADING | SHAPE_TRANS, 0},
        {"shape ghost+fading", SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, 0},
        {"shape predator +3", SHAPE_PREDATOR | SHAPE_TRANS, 3},
        {"shape predator -3", SHAPE_PREDATOR | SHAPE_TRANS, -3},
        {"shape predator+ghost fallback", SHAPE_PREDATOR | SHAPE_GHOST | SHAPE_TRANS, 2},
    };
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        Case item = cases[c];
        ok &= Check(item.name,
                    width,
                    height,
                    [&data, &positions, item](GraphicBufferClass& gb) {
                        for (int i = 0; i < 4; ++i) {
                            Draw_Shape_At_Gpu(gb,
                                              data,
                                              item.flags,
                                              positions[i][0],
                                              positions[i][1],
                                              (item.flags & SHAPE_GHOST) != 0,
                                              (item.flags & SHAPE_FADING) != 0,
                                              (item.flags & SHAPE_PREDATOR) != 0,
                                              item.predFrame);
                        }
                    },
                    (unsigned)(10 + c));
    }

    // A whole shape that is wider than the shape texture forces the software fallback.
    {
        GraphicBufferClass gpu(1100, 24);
        GraphicBufferClass cpu(1100, 24);
        Fill_Pattern(gpu, 55);
        Fill_Pattern(cpu, 55);
        ShapeData big = Make_Shape_Data(1040, 8, 7);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Frame_To_Page(10, 4, big.width, big.height, &big.pixels[0], gpu, SHAPE_TRANS);
        GpuRender_SyncToCPU(&gpu);
        GpuRender_SetBackend(nullptr);
        Buffer_Frame_To_Page(10, 4, big.width, big.height, &big.pixels[0], cpu, SHAPE_TRANS);
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        Read_Buffer(gpu, gpuResult);
        Read_Buffer(cpu, cpuResult);
        GpuRender_SetBackend(gpuBackend);
        ok &= Compare_Bytes("shape fallback >1024", gpuResult, cpuResult, 1100, 24);
    }
    return ok;
}

static bool Test_To_Buffer()
{
    const int width = 160;
    const int height = 100;
    const int rx = 10;
    const int ry = 12;
    const int rw = 120;
    const int rh = 70;
    std::vector<unsigned char> gpuOut((size_t)rw * rh);
    std::vector<unsigned char> cpuOut((size_t)rw * rh);
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, 21);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(&gb, 20, 20, 130, 90, 77);
        Buffer_Put_Pixel(&gb, 60, 50, 88);
        Buffer_Draw_Line(&gb, 15, 15, 150, 95, 99);
        Buffer_To_Buffer(&gb, rx, ry, rw, rh, &gpuOut[0], (int)gpuOut.size());
        GpuRender_SyncToCPU(&gb);
    }
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, 21);
        GpuRender_SetBackend(nullptr);
        Buffer_Fill_Rect(&gb, 20, 20, 130, 90, 77);
        Buffer_Put_Pixel(&gb, 60, 50, 88);
        Buffer_Draw_Line(&gb, 15, 15, 150, 95, 99);
        Buffer_To_Buffer(&gb, rx, ry, rw, rh, &cpuOut[0], (int)cpuOut.size());
    }
    GpuRender_SetBackend(gpuBackend);
    bool ok = Compare_Bytes("To_Buffer", gpuOut, cpuOut, rw, rh);

    const int bigW = 2600;
    const int bigH = 2200;
    const int bigX = 100;
    const int bigY = 100;
    const int bigRW = 2100;
    const int bigRH = 200;
    std::vector<unsigned char> bigGpu((size_t)bigRW * bigRH);
    std::vector<unsigned char> bigCpu((size_t)bigRW * bigRH);
    {
        GraphicBufferClass gb(bigW, bigH);
        Fill_Pattern(gb, 23);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(&gb, 200, 150, 2500, 900, 61);
        Buffer_Draw_Line(&gb, 10, 10, 2580, 2100, 72);
        Linear_Blit_To_Linear(&gb, &gb, 0, 0, 200, 100, 2300, 1800, 0);
        Buffer_To_Buffer(&gb, bigX, bigY, bigRW, bigRH, &bigGpu[0], (int)bigGpu.size());
        GpuRender_SyncToCPU(&gb);
    }
    {
        GraphicBufferClass gb(bigW, bigH);
        Fill_Pattern(gb, 23);
        GpuRender_SetBackend(nullptr);
        Buffer_Fill_Rect(&gb, 200, 150, 2500, 900, 61);
        Buffer_Draw_Line(&gb, 10, 10, 2580, 2100, 72);
        Linear_Blit_To_Linear(&gb, &gb, 0, 0, 200, 100, 2300, 1800, 0);
        Buffer_To_Buffer(&gb, bigX, bigY, bigRW, bigRH, &bigCpu[0], (int)bigCpu.size());
    }
    GpuRender_SetBackend(gpuBackend);
    ok &= Compare_Bytes("To_Buffer large", bigGpu, bigCpu, bigRW, bigRH);
    return ok;
}

static bool Test_Blit_Source_Edges()
{
    bool ok = true;
    const int SW = 80;
    const int SH = 60;
    const int DW = 160;
    const int DH = 100;

    // Two buffers, source rectangle past the right and bottom edges.
    for (int pass = 0; pass < 2; ++pass) {
        int trans = pass;
        int sx = 50;
        int sy = 40;
        int dx = 10;
        int dy = 12;
        int w = 120;
        int h = 70;
        int validW = std::min(w, SW - sx);
        int validH = std::min(h, SH - sy);
        std::vector<unsigned char> srcInitial;
        std::vector<unsigned char> dstInitial;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, (unsigned)(11 + pass));
            Fill_Pattern(dst, (unsigned)(21 + pass));
            Read_Buffer(src, srcInitial);
            Read_Buffer(dst, dstInitial);
        }
        std::vector<unsigned char> expected = dstInitial;
        for (int yy = 0; yy < validH; ++yy) {
            for (int xx = 0; xx < validW; ++xx) {
                unsigned char v = srcInitial[(sx + xx) + (sy + yy) * SW];
                if (!trans || v != 0) {
                    expected[(dx + xx) + (dy + yy) * DW] = v;
                }
            }
        }

        std::vector<unsigned char> gpuFinal;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, (unsigned)(11 + pass));
            Fill_Pattern(dst, (unsigned)(21 + pass));
            GpuRender_SetBackend(gpuBackend);
            Linear_Blit_To_Linear(&src, &dst, sx, sy, dx, dy, w, h, trans);
            GpuRender_SyncToCPU(&dst);
            Read_Buffer(dst, gpuFinal);
        }

        std::vector<unsigned char> cpuFinal;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, (unsigned)(11 + pass));
            Fill_Pattern(dst, (unsigned)(21 + pass));
            GpuRender_SetBackend(nullptr);
            Linear_Blit_To_Linear(&src, &dst, sx, sy, dx, dy, validW, validH, trans);
            Read_Buffer(dst, cpuFinal);
        }
        GpuRender_SetBackend(gpuBackend);

        char name[64];
        snprintf(name, sizeof(name), "blit past edges two buffers %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, gpuFinal, expected, DW, DH);
        snprintf(name, sizeof(name), "software valid part two buffers %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, cpuFinal, expected, DW, DH);
    }

    // One buffer, source rectangle past the right and bottom edges.
    for (int pass = 0; pass < 2; ++pass) {
        int trans = pass;
        int sx = 140;
        int sy = 80;
        int dx = 10;
        int dy = 12;
        int w = 60;
        int h = 50;
        int validW = std::min(w, DW - sx);
        int validH = std::min(h, DH - sy);
        std::vector<unsigned char> initial;
        {
            GraphicBufferClass gb(DW, DH);
            Fill_Pattern(gb, (unsigned)(31 + pass));
            Read_Buffer(gb, initial);
        }
        std::vector<unsigned char> expected = initial;
        for (int yy = 0; yy < validH; ++yy) {
            for (int xx = 0; xx < validW; ++xx) {
                unsigned char v = initial[(sx + xx) + (sy + yy) * DW];
                if (!trans || v != 0) {
                    expected[(dx + xx) + (dy + yy) * DW] = v;
                }
            }
        }
        std::vector<unsigned char> gpuFinal;
        {
            GraphicBufferClass gb(DW, DH);
            Fill_Pattern(gb, (unsigned)(31 + pass));
            GpuRender_SetBackend(gpuBackend);
            Linear_Blit_To_Linear(&gb, &gb, sx, sy, dx, dy, w, h, trans);
            GpuRender_SyncToCPU(&gb);
            Read_Buffer(gb, gpuFinal);
        }
        std::vector<unsigned char> cpuFinal;
        {
            GraphicBufferClass gb(DW, DH);
            Fill_Pattern(gb, (unsigned)(31 + pass));
            GpuRender_SetBackend(nullptr);
            Linear_Blit_To_Linear(&gb, &gb, sx, sy, dx, dy, validW, validH, trans);
            Read_Buffer(gb, cpuFinal);
        }
        GpuRender_SetBackend(gpuBackend);

        char name[64];
        snprintf(name, sizeof(name), "blit past edges one buffer %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, gpuFinal, expected, DW, DH);
        snprintf(name, sizeof(name), "software valid part one buffer %s", trans ? "trans" : "opaque");
        ok &= Compare_Bytes(name, cpuFinal, expected, DW, DH);
    }

    // Source viewport smaller than its buffer: the source can read past the viewport.
    {
        int sx = 20;
        int sy = 10;
        int dx = 10;
        int dy = 12;
        int w = 50;
        int h = 40;
        std::vector<unsigned char> srcInitial;
        std::vector<unsigned char> dstInitial;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, 41);
            Fill_Pattern(dst, 42);
            Read_Buffer(src, srcInitial);
            Read_Buffer(dst, dstInitial);
        }
        std::vector<unsigned char> expected = dstInitial;
        for (int yy = 0; yy < h; ++yy) {
            for (int xx = 0; xx < w; ++xx) {
                expected[(dx + xx) + (dy + yy) * DW] = srcInitial[(sx + xx) + (sy + yy) * SW];
            }
        }
        std::vector<unsigned char> gpuFinal;
        {
            GraphicBufferClass src(SW, SH);
            GraphicBufferClass dst(DW, DH);
            Fill_Pattern(src, 41);
            Fill_Pattern(dst, 42);
            GraphicViewPortClass view(&src, 0, 0, 40, 30);
            GpuRender_SetBackend(gpuBackend);
            Linear_Blit_To_Linear(&view, &dst, sx, sy, dx, dy, w, h, 0);
            GpuRender_SyncToCPU(&dst);
            Read_Buffer(dst, gpuFinal);
        }
        GpuRender_SetBackend(gpuBackend);
        ok &= Compare_Bytes("blit past viewport within source buffer", gpuFinal, expected, DW, DH);
    }
    return ok;
}

static bool Test_Interpolate_Shadow()
{
    static struct InterpolationTable table;
    for (int i = 0; i < 256; ++i) {
        for (int j = 0; j < 256; ++j) {
            table.PaletteInterpolationTable[i][j] = (unsigned char)((i * 3 + j * 5) & 0xFF);
        }
    }
    InterpolationTable = &table;

    const int SW = 320;
    const int SH = 200;
    const int DW = 640;
    const int DH = 400;
    std::vector<unsigned char> raw((size_t)SW * SH);
    for (int y = 0; y < SH; ++y) {
        for (int x = 0; x < SW; ++x) {
            raw[(size_t)y * SW + x] = (unsigned char)((x * 29 + y * 17 + 3) & 0xFF);
        }
    }

    std::vector<unsigned char> gpuSourceBlit;
    std::vector<unsigned char> gpuScaledBlit;
    {
        GraphicBufferClass source(SW, SH);
        GraphicBufferClass scaled(DW, DH);
        GraphicBufferClass copySource(SW, SH);
        GraphicBufferClass copyScaled(DW, DH);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Clear(&source, 17);
        memcpy(source.Get_Buffer(), &raw[0], raw.size());
        GpuRender_SyncFromCPU(&source);
        Buffer_Clear(&scaled, 3);
        Interpolate_2X_Scale(&source, &scaled, nullptr, 1);
        Buffer_Clear(&copySource, 9);
        Buffer_Clear(&copyScaled, 9);
        Linear_Blit_To_Linear(&source, &copySource, 0, 0, 0, 0, SW, SH, 0);
        Linear_Blit_To_Linear(&scaled, &copyScaled, 0, 0, 0, 0, DW, DH, 0);
        GpuRender_SyncToCPU(&copySource);
        GpuRender_SyncToCPU(&copyScaled);
        Read_Buffer(copySource, gpuSourceBlit);
        Read_Buffer(copyScaled, gpuScaledBlit);
    }

    std::vector<unsigned char> cpuScaled;
    {
        GraphicBufferClass source(SW, SH);
        GraphicBufferClass scaled(DW, DH);
        GpuRender_SetBackend(nullptr);
        memcpy(source.Get_Buffer(), &raw[0], raw.size());
        Interpolate_2X_Scale(&source, &scaled, nullptr, 1);
        Read_Buffer(scaled, cpuScaled);
    }
    GpuRender_SetBackend(gpuBackend);

    bool ok = Compare_Bytes("raw shadow upload then source blit", gpuSourceBlit, raw, SW, SH);
    ok &= Compare_Bytes("Interpolate_2X_Scale then GPU blit", gpuScaledBlit, cpuScaled, DW, DH);
    return ok;
}

template <typename GpuDraw, typename CpuDraw>
static bool Check_Stable_Draw(const char* name,
                              int width,
                              int height,
                              unsigned seed,
                              GpuDraw gpuDraw,
                              CpuDraw cpuDraw)
{
    std::vector<unsigned char> gpuResult;
    std::vector<unsigned char> cpuResult;
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, seed);
        GpuRender_SetBackend(gpuBackend);
        gpuDraw(gb);
        GpuRender_SyncToCPU(&gb);
        Read_Buffer(gb, gpuResult);
    }
    {
        GraphicBufferClass gb(width, height);
        Fill_Pattern(gb, seed);
        GpuRender_SetBackend(nullptr);
        cpuDraw(gb);
        Read_Buffer(gb, cpuResult);
    }
    GpuRender_SetBackend(gpuBackend);
    return Compare_Bytes(name, gpuResult, cpuResult, width, height);
}

static void Draw_Frame_GPU(GraphicViewPortClass& vp,
                           ShapeData const& data,
                           int x,
                           int y,
                           int flags,
                           const void* stable_frame,
                           int shape_buffer = 0,
                           int rotation = 0)
{
    const unsigned char* ghost_lookup = (flags & SHAPE_GHOST) ? &data.ghost[0] : nullptr;
    const unsigned char* ghost_table = ghost_lookup != nullptr ? ghost_lookup + 256 : nullptr;
    const unsigned char* fade_table = (flags & SHAPE_FADING) ? &data.fade[0] : nullptr;
    int fade_count = (flags & SHAPE_FADING) ? 2 : 0;
    GpuRender_DrawFrame(vp,
                        &data.pixels[0],
                        data.width,
                        data.height,
                        x,
                        y,
                        (unsigned int)flags,
                        fade_table,
                        fade_count,
                        ghost_lookup,
                        ghost_table,
                        0,
                        stable_frame,
                        shape_buffer,
                        rotation);
}

static bool Test_Cached_Shapes()
{
    bool ok = true;
    ShapeData data = Make_Shape_Data(24, 18, 5);
    ShapeData data2 = Make_Shape_Data(20, 16, 6);

    ok &= Check_Stable_Draw(
        "cached shape clipped twice",
        160,
        100,
        71,
        [&data](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, data, -6, 5, SHAPE_TRANS, &data.pixels[0]);
            Draw_Frame_GPU(gb, data, 150, 95, SHAPE_TRANS, &data.pixels[0]);
        },
        [&data](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(gb, data, SHAPE_TRANS, -6, 5, false, false, false, 0);
            Draw_Shape_At_Gpu(gb, data, SHAPE_TRANS, 150, 95, false, false, false, 0);
        });

    ok &= Check_Stable_Draw(
        "cached ghost clipped twice",
        160,
        100,
        72,
        [&data2](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, data2, -5, 7, SHAPE_GHOST | SHAPE_TRANS, &data2.pixels[0]);
            Draw_Frame_GPU(gb, data2, 145, 88, SHAPE_GHOST | SHAPE_TRANS, &data2.pixels[0]);
        },
        [&data2](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(gb, data2, SHAPE_GHOST | SHAPE_TRANS, -5, 7, true, false, false, 0);
            Draw_Shape_At_Gpu(gb, data2, SHAPE_GHOST | SHAPE_TRANS, 145, 88, true, false, false, 0);
        });

    ok &= Check_Stable_Draw(
        "cached ghost+fading clipped twice",
        160,
        100,
        73,
        [&data2](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, data2, -4, 6, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, &data2.pixels[0]);
            Draw_Frame_GPU(gb, data2, 142, 86, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, &data2.pixels[0]);
        },
        [&data2](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(
                gb, data2, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, -4, 6, true, true, false, 0);
            Draw_Shape_At_Gpu(
                gb, data2, SHAPE_GHOST | SHAPE_FADING | SHAPE_TRANS, 142, 86, true, true, false, 0);
        });

    GpuRender_ResetShapes(0);
    return ok;
}

static bool Test_Reset_Same_Address()
{
    ShapeData shape = Make_Shape_Data(24, 18, 5);
    const void* identity = &shape.pixels[0];
    ShapeData replacement = Make_Shape_Data(24, 18, 9);

    // Put the old sprite in the atlas first, so that a stale entry would show.
    GpuRender_ResetShapes(0);
    {
        GraphicBufferClass gb(160, 100);
        Fill_Pattern(gb, 74);
        GpuRender_SetBackend(gpuBackend);
        unsigned long long before = GpuRender_GetShapeUploads();
        Draw_Frame_GPU(gb, shape, 20, 22, SHAPE_TRANS, identity);
        Draw_Frame_GPU(gb, shape, 80, 40, SHAPE_TRANS, identity);
        if (GpuRender_GetShapeUploads() != before + 1) {
            printf("FAIL reset same address: the old sprite was not cached\n");
            return false;
        }
    }
    memcpy(&shape.pixels[0], &replacement.pixels[0], shape.pixels.size());

    GpuRender_ResetShapes(0);
    bool ok = Check_Stable_Draw(
        "reset same address shows new sprite",
        160,
        100,
        74,
        [&shape, identity](GraphicBufferClass& gb) {
            Draw_Frame_GPU(gb, shape, 20, 22, SHAPE_TRANS, identity);
            Draw_Frame_GPU(gb, shape, 80, 40, SHAPE_GHOST | SHAPE_TRANS, identity);
        },
        [&shape](GraphicBufferClass& gb) {
            Draw_Shape_At_Gpu(gb, shape, SHAPE_TRANS, 20, 22, false, false, false, 0);
            Draw_Shape_At_Gpu(gb, shape, SHAPE_GHOST | SHAPE_TRANS, 80, 40, true, false, false, 0);
        });
    GpuRender_ResetShapes(0);
    return ok;
}

static bool Test_Atlas_Overflow()
{
    const int frameWidth = 400;
    const int frameHeight = 400;
    const int frameCount = 70; // Four fit on a page, and the atlas has 16 pages.
    std::vector<std::vector<unsigned char>> frames(frameCount);
    for (int i = 0; i < frameCount; ++i) {
        Fill_Pattern(frames[i], frameWidth, frameHeight, (unsigned)(100 + i));
    }

    int failures = 0;
    size_t differing = 0;
    for (int pass = 0; pass < frameCount + 2; ++pass) {
        int index = pass < frameCount ? pass : (pass == frameCount ? 0 : 5);
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        {
            GraphicBufferClass gb(512, 512);
            Fill_Pattern(gb, 75);
            GpuRender_SetBackend(gpuBackend);
            GpuRender_DrawFrame(gb,
                                &frames[index][0],
                                frameWidth,
                                frameHeight,
                                10,
                                10,
                                SHAPE_TRANS,
                                nullptr,
                                0,
                                nullptr,
                                nullptr,
                                0,
                                &frames[index][0],
                                0,
                                0);
            GpuRender_SyncToCPU(&gb);
            Read_Buffer(gb, gpuResult);
        }
        {
            GraphicBufferClass gb(512, 512);
            Fill_Pattern(gb, 75);
            GpuRender_SetBackend(nullptr);
            Buffer_Frame_To_Page(10, 10, frameWidth, frameHeight, &frames[index][0], gb, SHAPE_TRANS);
            Read_Buffer(gb, cpuResult);
        }
        GpuRender_SetBackend(gpuBackend);
        size_t diff = 0;
        for (size_t i = 0; i < gpuResult.size(); ++i) {
            if (gpuResult[i] != cpuResult[i]) {
                ++diff;
            }
        }
        if (diff != 0) {
            if (failures == 0) {
                printf("FAIL atlas overflow frame %d: %zu pixels differ\n", index, diff);
            }
            ++failures;
            differing += diff;
        }
    }
    GpuRender_ResetShapes(0);
    if (failures != 0) {
        return false;
    }
    printf("ok   atlas overflow (%d frames, %zu differing)\n", frameCount + 2, differing);
    return true;
}

struct Centroid
{
    double x;
    double y;
    int count;
};

static Centroid Get_Centroid(std::vector<unsigned char> const& data, int width, int height, int color)
{
    Centroid result = {0.0, 0.0, 0};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned char value = data[(size_t)y * width + x];
            if ((color == 0 && value != 0) || (color != 0 && value == color)) {
                result.x += x;
                result.y += y;
                result.count++;
            }
        }
    }
    if (result.count > 0) {
        result.x /= result.count;
        result.y /= result.count;
    }
    return result;
}

static bool Test_Rotation()
{
    const int RW = 32;
    const int RH = 24;
    ShapeData shape = Make_Shape_Data(RW, RH, 3);
    for (int y = 0; y < RH; ++y) {
        for (int x = 0; x < RW; ++x) {
            if (x < 5 && y < 5) {
                shape.pixels[(size_t)y * RW + x] = 0;
            } else if (x < RW / 2) {
                shape.pixels[(size_t)y * RW + x] = y < RH / 2 ? 1 : 2;
            } else {
                shape.pixels[(size_t)y * RW + x] = y < RH / 2 ? 3 : 4;
            }
        }
    }

    int const rotations[] = {0, 16, 32, 48, 64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240};
    const int pageWidth = 160;
    const int pageHeight = 160;
    const int centerX = 80;
    const int centerY = 80;
    bool ok = true;

    GpuRender_ResetShapes(0);
    for (size_t r = 0; r < sizeof(rotations) / sizeof(rotations[0]); ++r) {
        int rotation = rotations[r];
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        {
            GraphicBufferClass gb(pageWidth, pageHeight);
            Fill_Pattern(gb, 81);
            GpuRender_SetBackend(gpuBackend);
            if (rotation == 0) {
                Buffer_Frame_Rotate_To_Page(centerX,
                                            centerY,
                                            RW,
                                            RH,
                                            &shape.pixels[0],
                                            gb,
                                            SHAPE_CENTER | SHAPE_TRANS,
                                            0);
            } else {
                GpuRender_DrawFrame(gb,
                                    &shape.pixels[0],
                                    RW,
                                    RH,
                                    centerX,
                                    centerY,
                                    SHAPE_CENTER | SHAPE_TRANS,
                                    nullptr,
                                    0,
                                    nullptr,
                                    nullptr,
                                    0,
                                    &shape.pixels[0],
                                    0,
                                    rotation);
            }
            GpuRender_SyncToCPU(&gb);
            Read_Buffer(gb, gpuResult);
        }
        {
            GraphicBufferClass gb(pageWidth, pageHeight);
            Fill_Pattern(gb, 81);
            GpuRender_SetBackend(nullptr);
            Buffer_Frame_Rotate_To_Page(
                centerX, centerY, RW, RH, &shape.pixels[0], gb, SHAPE_CENTER | SHAPE_TRANS, rotation);
            Read_Buffer(gb, cpuResult);
        }
        GpuRender_SetBackend(gpuBackend);

        int differing = 0;
        for (size_t i = 0; i < gpuResult.size(); ++i) {
            if (gpuResult[i] != cpuResult[i]) {
                ++differing;
            }
        }

        Centroid gpuCenter = Get_Centroid(gpuResult, pageWidth, pageHeight, 0);
        Centroid cpuCenter = Get_Centroid(cpuResult, pageWidth, pageHeight, 0);
        double centerDx = gpuCenter.x - cpuCenter.x;
        double centerDy = gpuCenter.y - cpuCenter.y;
        double centerDistance = sqrt(centerDx * centerDx + centerDy * centerDy);

        double maxColorDistance = 0.0;
        for (int color = 1; color <= 4; ++color) {
            Centroid gpuColor = Get_Centroid(gpuResult, pageWidth, pageHeight, color);
            Centroid cpuColor = Get_Centroid(cpuResult, pageWidth, pageHeight, color);
            if (gpuColor.count > 0 && cpuColor.count > 0) {
                double dx = gpuColor.x - cpuColor.x;
                double dy = gpuColor.y - cpuColor.y;
                maxColorDistance = std::max(maxColorDistance, sqrt(dx * dx + dy * dy));
            } else {
                maxColorDistance = 100.0;
            }
        }

        printf("rotation %3d: %d differing pixels, center delta %.2f, color centroid max delta %.2f\n",
               rotation,
               differing,
               centerDistance,
               maxColorDistance);
        // The perimeter and colour boundaries are edge pixels that may differ by
        // the software stepping. A mirror or wrong turn moves the colour
        // centroids far more than this; a whole-image move of more than one
        // pixel is caught by the centre delta.
        if (centerDistance > 1.0 || maxColorDistance > 2.5) {
            printf("FAIL rotation %d moved, mirrored or turned wrong\n", rotation);
            ok = false;
        }
    }
    GpuRender_ResetShapes(0);
    return ok;
}

static bool Test_Shape_Upload_Count()
{
    const int frameCount = 10;
    const int width = 32;
    const int height = 32;
    std::vector<std::vector<unsigned char>> frames(frameCount);
    for (int i = 0; i < frameCount; ++i) {
        Fill_Pattern(frames[i], width, height, (unsigned)(120 + i));
    }

    GpuRender_ResetShapes(0);
    bool ok = true;
    GraphicBufferClass page(160, 100);
    Fill_Pattern(page, 82);
    GpuRender_SetBackend(gpuBackend);

    unsigned long long before = GpuRender_GetShapeUploads();
    for (int i = 0; i < 200; ++i) {
        int frame = i % frameCount;
        GpuRender_DrawFrame(page,
                            &frames[frame][0],
                            width,
                            height,
                            10 + (i % 5) * 8,
                            10 + (i % 4) * 6,
                            SHAPE_TRANS,
                            nullptr,
                            0,
                            nullptr,
                            nullptr,
                            0,
                            &frames[frame][0],
                            0,
                            0);
    }
    GpuRender_SyncToCPU(&page);
    unsigned long long uploads = GpuRender_GetShapeUploads() - before;
    printf("shape uploads for 200 draws of 10 cached frames: %llu\n", uploads);
    if (uploads > 10) {
        printf("FAIL cache did not keep the 10 frames\n");
        ok = false;
    } else {
        printf("ok   cached draw uploads at most 10\n");
    }

    GpuRender_ResetShapes(1);
    unsigned long long invariantBefore = GpuRender_GetShapeUploads();
    GpuRender_DrawFrame(page,
                        &frames[0][0],
                        width,
                        height,
                        20,
                        20,
                        SHAPE_TRANS,
                        nullptr,
                        0,
                        nullptr,
                        nullptr,
                        0,
                        &frames[0][0],
                        0,
                        0);
    unsigned long long afterOtherReset = GpuRender_GetShapeUploads();
    if (afterOtherReset != invariantBefore) {
        printf("FAIL theater reset dropped big shape buffer entries\n");
        ok = false;
    }
    GpuRender_ResetShapes(0);
    GpuRender_DrawFrame(page,
                        &frames[0][0],
                        width,
                        height,
                        20,
                        20,
                        SHAPE_TRANS,
                        nullptr,
                        0,
                        nullptr,
                        nullptr,
                        0,
                        &frames[0][0],
                        0,
                        0);
    if (GpuRender_GetShapeUploads() == afterOtherReset) {
        printf("FAIL big shape buffer reset did not drop its entries\n");
        ok = false;
    }
    GpuRender_ResetShapes(0);
    return ok;
}

static std::vector<unsigned char> Make_Test_Font()
{
    const int charCount = 128;
    const int headerSize = 20;
    const int datalistOffset = headerSize;
    const int widthOffset = datalistOffset + charCount * 2;
    const int lineOffset = widthOffset + charCount;
    const int glyphOffset = lineOffset + charCount * 2;
    const int glyphHeight = 4;
    const int glyphWidth = 4;
    const int glyphBytes = glyphHeight * 2;
    const int totalSize = glyphOffset + charCount * glyphBytes;
    std::vector<unsigned char> font(totalSize, 0);
    auto put16 = [&font](int offset, unsigned value) {
        font[offset] = (unsigned char)(value & 0xFF);
        font[offset + 1] = (unsigned char)((value >> 8) & 0xFF);
    };
    put16(0, (unsigned)totalSize);
    font[2] = 0;
    font[3] = 5;
    put16(4, 16);
    put16(6, (unsigned)datalistOffset);
    put16(8, (unsigned)widthOffset);
    put16(10, 0);
    put16(12, (unsigned)lineOffset);
    put16(14, 0x1012);
    font[16] = 0;
    font[17] = (unsigned char)(charCount - 1);
    font[18] = 6;
    font[19] = (unsigned char)glyphWidth;
    for (int c = 0; c < charCount; ++c) {
        int glyph = glyphOffset + c * glyphBytes;
        put16(datalistOffset + c * 2, (unsigned)glyph);
        font[widthOffset + c] = (unsigned char)glyphWidth;
        put16(lineOffset + c * 2, (unsigned)((glyphHeight << 8) | 1));
        for (int row = 0; row < glyphHeight; ++row) {
            for (int half = 0; half < 2; ++half) {
                unsigned char packed = 0;
                for (int p = 0; p < 2; ++p) {
                    int pixel = half * 2 + p;
                    int t = c * 7 + row * 11 + pixel * 3;
                    unsigned nibble = (t % 4 == 0) ? 0 : ((t % 5 == 0) ? 2 : 1);
                    packed |= (unsigned char)(nibble << (p * 4));
                }
                font[glyph + row * 2 + half] = packed;
            }
        }
    }
    return font;
}

static bool Test_Text()
{
    std::vector<unsigned char> font = Make_Test_Font();
    FontPtr = &font[0];
    FontXSpacing = 1;
    FontYSpacing = 1;
    bool ok = true;

    ok &= Check("text foreground only", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Print(&gb, "ABC", 5, 5, 12, 0);
    }, 51);

    ok &= Check("text with background", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Print(&gb, "AB", 5, 5, 12, 7);
    }, 52);

    ok &= Check("text line breaks", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Print(&gb, "A\nBC", 10, 5, 12, 7);
        Buffer_Print(&gb, "D\rEF", 10, 40, 9, 0);
    }, 53);

    ok &= Check("text wrapping", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Print(&gb, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 100, 4, 12, 5);
    }, 54);

    ok &= Check("text bottom overflow", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Put_Pixel(&gb, 2, 2, 200);
        Buffer_Print(&gb, "AB\nCD", 5, 94, 12, 5);
        Buffer_Print(&gb, "EFGHIJKLMNOPQRSTUVWXYZ", 100, 94, 9, 4);
        Buffer_Print(&gb, "XY", 5, 95, 12, 5);
    }, 55);

    ok &= Check("text wrapping bottom edge", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Print(&gb, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", 20, 91, 9, 0);
    }, 56);

    FontPtr = nullptr;
    return ok;
}

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("test_gpurender: skipped: SDL_Init failed: %s\n", SDL_GetError());
        return SKIP_EXIT_CODE;
    }

    SDL_Window* window = SDL_CreateWindow("gpurender test", 160, 100, SDL_WINDOW_HIDDEN);
    if (window == nullptr) {
        printf("test_gpurender: skipped: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return SKIP_EXIT_CODE;
    }

    SDL_Renderer* renderer = SDL_CreateRenderer(window, "gpu");
    if (renderer == nullptr) {
        printf("test_gpurender: skipped: no SDL3 GPU renderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return SKIP_EXIT_CODE;
    }

    const char* driver = SDL_GetRendererName(renderer);
    if (driver == nullptr || strcmp(driver, "gpu") != 0 || SDL_GetGPURendererDevice(renderer) == nullptr) {
        printf("test_gpurender: skipped: no SDL3 GPU device (renderer '%s')\n", driver != nullptr ? driver : "none");
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return SKIP_EXIT_CODE;
    }

    if (!GpuSDL3_Init(renderer, 160, 100)) {
        printf("FAIL test_gpurender: GpuSDL3_Init failed: %s\n", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    gpuBackend = GpuSDL3_Backend();
    if (gpuBackend == nullptr) {
        printf("FAIL test_gpurender: GpuSDL3_Init did not register a backend\n");
        GpuSDL3_Shutdown();
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    printf("test_gpurender: SDL3 renderer '%s', device '%s'\n",
           driver,
           SDL_GetGPUDeviceDriver(SDL_GetGPURendererDevice(renderer)));

    bool ok = true;

    ok &= Check("clear", 160, 100, [](GraphicBufferClass& gb) { Buffer_Clear(&gb, 37); });

    ok &= Check("fill", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Fill_Rect(&gb, 10, 12, 80, 70, 99);
        Buffer_Fill_Rect(&gb, -5, -3, 20, 15, 44);
        Buffer_Fill_Rect(&gb, 140, 85, 200, 130, 55);
    });

    ok &= Check("pixel", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Put_Pixel(&gb, 5, 6, 77);
        Buffer_Put_Pixel(&gb, 0, 0, 1);
        Buffer_Put_Pixel(&gb, 159, 99, 2);
        Buffer_Put_Pixel(&gb, -1, 0, 3);
        Buffer_Put_Pixel(&gb, 160, 0, 4);
    });

    ok &= Check("fat pixel", 160, 100, [](GraphicBufferClass& gb) {
        Fat_Put_Pixel(10, 10, 55, 7, gb);
        Fat_Put_Pixel(-3, 5, 66, 7, gb);
        Fat_Put_Pixel(20, -4, 77, 7, gb);
    });

    ok &= Check("lines", 160, 100, [](GraphicBufferClass& gb) {
        Buffer_Draw_Line(&gb, 10, 10, 150, 90, 21);
        Buffer_Draw_Line(&gb, -20, 50, 60, 50, 22);
        Buffer_Draw_Line(&gb, 80, -10, 80, 150, 23);
        Buffer_Draw_Line(&gb, -30, -20, 200, 150, 24);
        Buffer_Draw_Line(&gb, 150, 10, 20, 95, 25);
        Buffer_Draw_Line(&gb, -10, 99, -5, 100, 26);
        Buffer_Draw_Line(&gb, 170, 10, 190, 90, 27);
    });

    ok &= Check("blit opaque", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(80, 60);
        Fill_Pattern(src, 9);
        Linear_Blit_To_Linear(&src, &gb, 3, 4, 10, 12, 50, 40, 0);
    });

    ok &= Check("blit transparent", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(80, 60);
        Fill_Pattern(src, 9);
        Linear_Blit_To_Linear(&src, &gb, 3, 4, 10, 12, 50, 40, 1);
    });

    ok &= Check("blit overlapping opaque", 160, 100, [](GraphicBufferClass& gb) {
        Linear_Blit_To_Linear(&gb, &gb, 0, 0, 10, 12, 140, 80, 0);
        Linear_Blit_To_Linear(&gb, &gb, 50, 40, 5, 5, 100, 50, 0);
    });

    ok &= Check("blit overlapping transparent", 160, 100, [](GraphicBufferClass& gb) {
        Linear_Blit_To_Linear(&gb, &gb, 10, 12, 0, 0, 140, 80, 1);
        Linear_Blit_To_Linear(&gb, &gb, 40, 30, 15, 10, 100, 60, 1);
    });

    ok &= Check("remap", 160, 100, [](GraphicBufferClass& gb) {
        static unsigned char remap[256];
        for (int i = 0; i < 256; ++i) {
            remap[i] = (unsigned char)((i * 73 + 19) & 0xFF);
        }
        Buffer_Remap(&gb, 10, 12, 120, 70, remap);
        Buffer_Remap(&gb, -5, -5, 30, 30, remap);
    });

    ok &= Check("scale 1:1", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(40, 30);
        Fill_Pattern(src, 13);
        Linear_Scale_To_Linear(&src, &gb, 0, 0, 12, 10, 40, 30, 40, 30, false, nullptr);
    });

    ok &= Check("scale 2:1", 160, 100, [](GraphicBufferClass& gb) {
        GraphicBufferClass src(40, 30);
        Fill_Pattern(src, 13);
        Linear_Scale_To_Linear(&src, &gb, 0, 0, 5, 4, 40, 30, 80, 60, false, nullptr);
    });

    ok &= Check("scale 2:1 transparent remap", 160, 100, [](GraphicBufferClass& gb) {
        static char remap[256];
        for (int i = 0; i < 256; ++i) {
            remap[i] = (char)((i * 41 + 3) & 0xFF);
        }
        GraphicBufferClass src(40, 30);
        Fill_Pattern(src, 13);
        Linear_Scale_To_Linear(&src, &gb, 0, 0, 5, 4, 40, 30, 80, 60, true, remap);
    });

    ok &= Check("to_page", 160, 100, [](GraphicBufferClass& gb) {
        std::vector<unsigned char> pixels;
        Fill_Pattern(pixels, 50, 40, 17);
        Buffer_To_Page(10, 12, 50, 40, &pixels[0], &gb);
        Buffer_To_Page(130, 80, 50, 40, &pixels[0], &gb);
    });

    ok &= Test_To_Buffer();

    ok &= Test_Shapes();

    // A page larger than the fixed scratch texture must copy through the growable scratch.
    ok &= Check(
        "large page operations",
        2600,
        2200,
        [](GraphicBufferClass& gb) {
            static unsigned char remap[256];
            for (int i = 0; i < 256; ++i) {
                remap[i] = (unsigned char)((i * 29 + 5) & 0xFF);
            }
            Buffer_Fill_Rect(&gb, 100, 100, 2599, 2199, 88);
            Buffer_Put_Pixel(&gb, 12, 14, 77);
            Fat_Put_Pixel(200, 300, 44, 9, gb);
            Buffer_Draw_Line(&gb, -100, 50, 2700, 2100, 33);
            Buffer_Remap(&gb, 500, 500, 2100, 200, remap);
            Linear_Blit_To_Linear(&gb, &gb, 0, 0, 50, 60, 2500, 2100, 0);
            Linear_Blit_To_Linear(&gb, &gb, 100, 100, 0, 0, 2400, 2000, 1);
            Linear_Scale_To_Linear(&gb, &gb, 50, 50, 100, 350, 2100, 200, 2100, 200, false, nullptr);
            std::vector<unsigned char> pixels;
            Fill_Pattern(pixels, 2100, 200, 19);
            Buffer_To_Page(100, 1900, 2100, 200, &pixels[0], &gb);
        },
        7);

    ok &= Check("large clear", 2600, 2200, [](GraphicBufferClass& gb) { Buffer_Clear(&gb, 21); }, 8);

    // Scaling by a non-integer factor may pick different source pixels; report it.
    {
        const int width = 160;
        const int height = 100;
        std::vector<unsigned char> gpuResult;
        std::vector<unsigned char> cpuResult;
        {
            GraphicBufferClass gpu(width, height);
            Fill_Pattern(gpu, 31);
            GraphicBufferClass src(37, 29);
            Fill_Pattern(src, 33);
            GpuRender_SetBackend(gpuBackend);
            Linear_Scale_To_Linear(&src, &gpu, 0, 0, 7, 9, 37, 29, 60, 50, false, nullptr);
            GpuRender_SyncToCPU(&gpu);
            Read_Buffer(gpu, gpuResult);
        }
        {
            GraphicBufferClass cpu(width, height);
            Fill_Pattern(cpu, 31);
            GraphicBufferClass src(37, 29);
            Fill_Pattern(src, 33);
            GpuRender_SetBackend(nullptr);
            Linear_Scale_To_Linear(&src, &cpu, 0, 0, 7, 9, 37, 29, 60, 50, false, nullptr);
            Read_Buffer(cpu, cpuResult);
        }
        GpuRender_SetBackend(gpuBackend);
        size_t different = 0;
        for (size_t i = 0; i < gpuResult.size(); ++i) {
            if (gpuResult[i] != cpuResult[i]) {
                ++different;
            }
        }
        printf("note scale 37x29 to 60x50: %zu of %d pixels differ by sampling position\n",
               different,
               width * height);
    }

    ok &= Test_Blit_Source_Edges();
    ok &= Test_Interpolate_Shadow();
    ok &= Test_Text();
    ok &= Test_Cached_Shapes();
    ok &= Test_Reset_Same_Address();
    ok &= Test_Atlas_Overflow();
    ok &= Test_Rotation();
    ok &= Test_Shape_Upload_Count();

    // Destroying a buffer after the backend shut down must be safe.
    {
        GraphicBufferClass* leftover = new GraphicBufferClass(32, 32);
        Fill_Pattern(*leftover, 77);
        GpuRender_SetBackend(gpuBackend);
        Buffer_Fill_Rect(leftover, 2, 3, 20, 18, 55);
        GpuRender_SetBackend(nullptr);
        GpuSDL3_Shutdown();
        delete leftover;
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    if (!ok) {
        printf("FAIL test_gpurender\n");
        return 1;
    }
    printf("PASS test_gpurender\n");
    return 0;
}