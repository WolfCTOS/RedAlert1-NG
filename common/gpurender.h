#ifndef GPURENDER_H
#define GPURENDER_H

#include <cstdint>
#include <stddef.h>

class GraphicViewPortClass;
class GraphicBufferClass;

struct GpuColorRect
{
    int x;
    int y;
    int w;
    int h;
    unsigned char color;
};

/*
** The interface the SDL3 GPU backend implements. The common layer only knows
** about this vtable so the software blitters keep working in builds without
** the GPU backend (tests, Remastered, other video backends).
*/
struct GpuRenderBackend
{
    void (*ReleaseBuffer)(GraphicBufferClass* buffer);
    void (*SyncToCPU)(GraphicBufferClass* buffer);
    void (*SyncFromCPU)(GraphicBufferClass* buffer);
    void (*SyncToCPURect)(GraphicBufferClass* buffer, int x, int y, int width, int height);
    void (*SyncFromCPURect)(GraphicBufferClass* buffer, int x, int y, int width, int height);
    void (*ResetShapes)(int shape_buffer);
    void (*ResetTileMemory)(const void* start, size_t size);
    unsigned long long (*GetShapeUploads)(void);
    unsigned long long (*GetTileUploads)(void);
    unsigned long long (*GetReadbacks)(void);
    unsigned long long (*GetPageUploads)(void);
    void (*SetPalette)(const unsigned char* palette);

    bool (*Clear)(GraphicViewPortClass& vp, unsigned char color);
    bool (*FillRect)(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color);
    bool (*PutPixel)(GraphicViewPortClass& vp, int x, int y, unsigned char color);
    int (*GetPixel)(GraphicViewPortClass& vp, int x, int y);
    bool (*DrawLine)(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color);
    bool (*DrawColorRects)(GraphicViewPortClass& vp, const GpuColorRect* rects, int count);
    bool (*Blit)(GraphicViewPortClass& src,
                 GraphicViewPortClass& dst,
                 int src_x,
                 int src_y,
                 int dst_x,
                 int dst_y,
                 int w,
                 int h,
                 bool trans);
    bool (*Scale)(GraphicViewPortClass& src,
                  GraphicViewPortClass& dst,
                  int src_x,
                  int src_y,
                  int dst_x,
                  int dst_y,
                  int src_w,
                  int src_h,
                  int dst_w,
                  int dst_h,
                  bool trans,
                  const unsigned char* remap);
    bool (*Remap)(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* remap);
    bool (*CoordinateRemap)(GraphicViewPortClass& vp,
                            int x,
                            int y,
                            int width,
                            int height,
                            const unsigned char* lut,
                            const unsigned char* tables,
                            int shades);
    bool (*DrawIndexed)(GraphicViewPortClass& dst,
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
                        bool trans);
    bool (*DrawFrame)(GraphicViewPortClass& dst,
                      const unsigned char* pixels,
                      int width,
                      int height,
                      int x,
                      int y,
                      unsigned int flags,
                      const unsigned char* fading_table,
                      int fade_count,
                      const unsigned char* ghost_lookup,
                      const unsigned char* ghost_table,
                      int pred_frame,
                      const void* stable_frame,
                      int shape_buffer,
                      int rotation);
    bool (*TextureFillRect)(GraphicViewPortClass& vp,
                            int xpos,
                            int ypos,
                            int width,
                            int height,
                            const unsigned char* shape,
                            int source_width,
                            int source_height);
    bool (*FromPage)(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* buffer);
};

void GpuRender_SetBackend(const GpuRenderBackend* backend);
bool GpuRender_Active();

void GpuRender_ReleaseBuffer(GraphicBufferClass* buffer);
void GpuRender_SyncToCPU(GraphicBufferClass* buffer);
void GpuRender_SyncFromCPU(GraphicBufferClass* buffer);
void GpuRender_SyncToCPU(GraphicBufferClass* buffer, int x, int y, int width, int height);
void GpuRender_SyncFromCPU(GraphicBufferClass* buffer, int x, int y, int width, int height);
void GpuRender_SyncToCPU(GraphicViewPortClass& vp, int x, int y, int width, int height);
void GpuRender_SyncFromCPU(GraphicViewPortClass& vp, int x, int y, int width, int height);
void GpuRender_ResetShapes(int shape_buffer);
void GpuRender_ResetTileMemory(const void* start, size_t size);
unsigned long long GpuRender_GetShapeUploads();
unsigned long long GpuRender_GetTileUploads();
unsigned long long GpuRender_GetReadbacks();
unsigned long long GpuRender_GetPageUploads();
void GpuRender_SetPalette(const unsigned char* palette);

/*
** Keeps the CPU shadow of the GPU pages current while a software blitter
** runs as a fallback for a failed GPU draw. The constructor copies the
** source and destination rectangles to the CPU, the destructor uploads the
** destination rectangle back to the GPU. The rectangles are in viewport
** coordinates and are clipped to the viewport. Nothing happens when the GPU
** backend is not active.
*/
class GpuFallback
{
public:
    GpuFallback(GraphicViewPortClass& dst, int x, int y, int width, int height);
    GpuFallback(GraphicViewPortClass& src,
                int sx,
                int sy,
                int sw,
                int sh,
                GraphicViewPortClass& dst,
                int x,
                int y,
                int width,
                int height);
    ~GpuFallback();

private:
    GpuFallback(GpuFallback const&);
    GpuFallback& operator=(GpuFallback const&);

    void Sync(GraphicViewPortClass& vp, int x, int y, int width, int height);
    void SetDestination(GraphicViewPortClass& dst, int x, int y, int width, int height);

    GraphicBufferClass* dstBuffer;
    int dstX;
    int dstY;
    int dstWidth;
    int dstHeight;
};

bool GpuRender_Clear(GraphicViewPortClass& vp, unsigned char color);
bool GpuRender_FillRect(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color);
bool GpuRender_PutPixel(GraphicViewPortClass& vp, int x, int y, unsigned char color);
int GpuRender_GetPixel(GraphicViewPortClass& vp, int x, int y);
bool GpuRender_DrawLine(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color);
bool GpuRender_DrawColorRects(GraphicViewPortClass& vp, const GpuColorRect* rects, int count);
bool GpuRender_Blit(GraphicViewPortClass& src,
                    GraphicViewPortClass& dst,
                    int src_x,
                    int src_y,
                    int dst_x,
                    int dst_y,
                    int w,
                    int h,
                    bool trans);
bool GpuRender_Scale(GraphicViewPortClass& src,
                     GraphicViewPortClass& dst,
                     int src_x,
                     int src_y,
                     int dst_x,
                     int dst_y,
                     int src_w,
                     int src_h,
                     int dst_w,
                     int dst_h,
                     bool trans,
                     const unsigned char* remap);
bool GpuRender_Remap(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* remap);
bool GpuRender_CoordinateRemap(GraphicViewPortClass& vp,
                               int x,
                               int y,
                               int width,
                               int height,
                               const unsigned char* lut,
                               const unsigned char* tables,
                               int shades);
bool GpuRender_DrawIndexed(GraphicViewPortClass& dst,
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
                           bool trans);
bool GpuRender_DrawFrame(GraphicViewPortClass& dst,
                         const unsigned char* pixels,
                         int width,
                         int height,
                         int x,
                         int y,
                         unsigned int flags,
                         const unsigned char* fading_table,
                         int fade_count,
                         const unsigned char* ghost_lookup,
                         const unsigned char* ghost_table,
                         int pred_frame = 0,
                         const void* stable_frame = nullptr,
                         int shape_buffer = 0,
                         int rotation = 0);
bool GpuRender_TextureFillRect(GraphicViewPortClass& vp,
                               int xpos,
                               int ypos,
                               int width,
                               int height,
                               const unsigned char* shape,
                               int source_width,
                               int source_height);
bool GpuRender_FromPage(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* buffer);

#endif