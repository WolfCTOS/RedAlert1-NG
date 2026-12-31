# SDL3 GPU renderer

The `gpu-renderer` branch renders the game on the graphics card through the SDL3
`gpu` renderer. When SDL3 can create that renderer, the CPU blitters are replaced
by GPU draw calls and the game surfaces become 32-bit RGBA render targets.

## Pipeline

- Every `GraphicBufferClass` game page is backed by an `SDL_Texture` with
  `SDL_TEXTUREACCESS_TARGET` and the `RGBA32` pixel format. The palette index is
  stored in the RGB channels and the alpha channel is the opacity marker used for
  colour-key transparency (index 0 has alpha 0).
- `common/gpurender.h` is the small interface between the game/common code and a
  rendering backend. `common/gpurender.cpp` forwards calls to the registered
  backend, so builds and configurations without the backend keep using the
  original software blitters.
- `common/gpurender_sdl3.cpp` implements the backend:
  - `Blit`, `Scale`, `FillRect`, `Clear`, `Draw_Line`, `Draw_Stamp`, `Remap`,
    texture fills, shape frames and font printing issue SDL3 GPU draw calls.
  - The GPU shaders in `common/shaders/` handle palette presentation, remapping
    and the ghost/fading effects of shape drawing. `common/gpurender_shaders.h`
    contains the compiled SPIR-V and DXIL bytecode used by `SDL_CreateGPUShader`.
  - The final visible page is resolved from palette indices to real 32-bit RGBA
    colour by the palette shader and then scaled to the window.
- Game code that still reads or writes raw pixels uses `Lock_CPU()`/`Unlock_CPU()`
  or `GpuRender_SyncToCPU`/`GpuRender_SyncFromCPU` to keep the CPU shadow copy and
  the GPU target in sync.

The renderer is enabled automatically when SDL3 uses its `gpu` driver. If the
`gpu` driver is unavailable, or a specific SDL driver is configured in the video
settings, the video code falls back to the previous software path.

## Shaders

The HLSL sources are compiled to SPIR-V and DXIL with SDL_shadercross and embedded
as C arrays:

```sh
shadercross shape.frag.hlsl -s hlsl -d spirv -t fragment -e main -o shape.frag.spv
shadercross shape.frag.hlsl -s hlsl -d dxil -t fragment -e main -o shape.frag.dxil
```

The palette, copy/remap and shape shader blobs are stored in
`common/gpurender_shaders.h`.