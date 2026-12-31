#ifndef GPURENDER_H
#define GPURENDER_H

#include <cstdint>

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
                      const unsigned char* ghost_table);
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
void GpuRender_SetPalette(const unsigned char* palette);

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
                         const unsigned char* ghost_table);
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