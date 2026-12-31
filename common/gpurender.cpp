#include "gpurender.h"
#include <cstring>

static const GpuRenderBackend* backend = nullptr;

void GpuRender_SetBackend(const GpuRenderBackend* value)
{
    backend = value;
}

bool GpuRender_Active()
{
    return backend != nullptr;
}

void GpuRender_ReleaseBuffer(GraphicBufferClass* buffer)
{
    if (backend && backend->ReleaseBuffer) {
        backend->ReleaseBuffer(buffer);
    }
}

void GpuRender_SyncToCPU(GraphicBufferClass* buffer)
{
    if (backend && backend->SyncToCPU) {
        backend->SyncToCPU(buffer);
    }
}

void GpuRender_SyncFromCPU(GraphicBufferClass* buffer)
{
    if (backend && backend->SyncFromCPU) {
        backend->SyncFromCPU(buffer);
    }
}

void GpuRender_SetPalette(const unsigned char* palette)
{
    if (backend && backend->SetPalette) {
        backend->SetPalette(palette);
    }
}

bool GpuRender_Clear(GraphicViewPortClass& vp, unsigned char color)
{
    return backend && backend->Clear && backend->Clear(vp, color);
}

bool GpuRender_FillRect(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
{
    return backend && backend->FillRect && backend->FillRect(vp, sx, sy, dx, dy, color);
}

bool GpuRender_PutPixel(GraphicViewPortClass& vp, int x, int y, unsigned char color)
{
    return backend && backend->PutPixel && backend->PutPixel(vp, x, y, color);
}

int GpuRender_GetPixel(GraphicViewPortClass& vp, int x, int y)
{
    if (backend && backend->GetPixel) {
        return backend->GetPixel(vp, x, y);
    }
    return -1;
}

bool GpuRender_DrawLine(GraphicViewPortClass& vp, int sx, int sy, int dx, int dy, unsigned char color)
{
    return backend && backend->DrawLine && backend->DrawLine(vp, sx, sy, dx, dy, color);
}

bool GpuRender_DrawColorRects(GraphicViewPortClass& vp, const GpuColorRect* rects, int count)
{
    return backend && backend->DrawColorRects && backend->DrawColorRects(vp, rects, count);
}

bool GpuRender_Blit(GraphicViewPortClass& src,
                    GraphicViewPortClass& dst,
                    int src_x,
                    int src_y,
                    int dst_x,
                    int dst_y,
                    int w,
                    int h,
                    bool trans)
{
    return backend && backend->Blit
           && backend->Blit(src, dst, src_x, src_y, dst_x, dst_y, w, h, trans);
}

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
                     const unsigned char* remap)
{
    return backend && backend->Scale
           && backend->Scale(src, dst, src_x, src_y, dst_x, dst_y, src_w, src_h, dst_w, dst_h, trans, remap);
}

bool GpuRender_Remap(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* remap)
{
    return backend && backend->Remap && backend->Remap(vp, x, y, w, h, remap);
}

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
                           bool trans)
{
    return backend && backend->DrawIndexed
           && backend->DrawIndexed(dst, pixels, src_w, src_h, src_x, src_y, dst_x, dst_y, w, h, remap, trans);
}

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
                         const unsigned char* ghost_table)
{
    return backend && backend->DrawFrame
           && backend->DrawFrame(
               dst, pixels, width, height, x, y, flags, fading_table, fade_count, ghost_lookup, ghost_table);
}

bool GpuRender_TextureFillRect(GraphicViewPortClass& vp,
                               int xpos,
                               int ypos,
                               int width,
                               int height,
                               const unsigned char* shape,
                               int source_width,
                               int source_height)
{
    return backend && backend->TextureFillRect
           && backend->TextureFillRect(vp, xpos, ypos, width, height, shape, source_width, source_height);
}

bool GpuRender_FromPage(GraphicViewPortClass& vp, int x, int y, int w, int h, const unsigned char* buffer)
{
    return backend && backend->FromPage && backend->FromPage(vp, x, y, w, h, buffer);
}