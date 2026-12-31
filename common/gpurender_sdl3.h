#ifndef GPURENDER_SDL3_H
#define GPURENDER_SDL3_H

#include <SDL3/SDL.h>

bool GpuSDL3_Init(SDL_Renderer* renderer, int screenWidth, int screenHeight);
void GpuSDL3_Shutdown();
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
                          int cursorY);
void GpuSDL3_UpdatePalette(const unsigned char* palette);

#endif