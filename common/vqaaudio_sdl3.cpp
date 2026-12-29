// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection
#include "vqaaudio.h"
#include "audio.h"
#include "vqafile.h"
#include "vqaloader.h"
#include "vqatask.h"
#include "soundio_imp.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>

int AudioFlags;
int TimerIntCount;
int TimerMethod;
int VQATickCount;
int TickOffset;
unsigned VQAAudioPaused;
VQAHandle* AudioVQAHandle;

// Number of blocks to keep queued in the audio stream.
#define QUEUED_BLOCK_COUNT 2

static SDL_AudioStream* VQAStream = nullptr;

static bool Queue_Audio()
{
    VQAConfig* config = &AudioVQAHandle->Config;
    VQAAudio* audio = &AudioVQAHandle->VQABuf->Audio;

    if (audio->IsLoaded[audio->field_10] != 1) {
        ++audio->NumSkipped;
        config->DrawFlags &= ~VQACFGF_NOSKIP;
        return false;
    }

    // Without a stream the block is dropped, otherwise the loader would wait forever for space in the buffer.
    if (VQAStream != nullptr) {
        SDL_PutAudioStreamData(VQAStream, &audio->Buffer[audio->PlayPosition], config->HMIBufSize);
    }

    audio->IsLoaded[audio->field_10] = 0;
    audio->PlayPosition += config->HMIBufSize;
    ++audio->field_10;

    if (audio->PlayPosition >= config->AudioBufSize) {
        audio->PlayPosition = 0;
        audio->field_10 = 0;
    }

    return true;
}

static void Close_Stream()
{
    // This also closes the device that was opened with the stream.
    SDL_DestroyAudioStream(VQAStream);
    VQAStream = nullptr;
}

void VQA_AudioCallback()
{
    if (!VQAAudioPaused && AudioVQAHandle) {
        int space = (QUEUED_BLOCK_COUNT - 1) * AudioVQAHandle->Config.HMIBufSize;

        // Top up the stream whenever there is room for another block.
        while (SDL_GetAudioStreamQueued(VQAStream) <= space) {
            if (!Queue_Audio()) {
                break;
            }
        }
    }
}

int VQA_StartTimerInt(VQAHandle* handle, int a2)
{
    VQAData* data = handle->VQABuf;
    VQAAudio* audio = &data->Audio;

    if (!(AudioFlags & VQA_AUDIO_FLAG_INTERRUPT_TIMER)) {
        AudioFlags |= VQA_AUDIO_FLAG_UNKNOWN016;
    }

    audio->Flags |= VQA_AUDIO_FLAG_UNKNOWN016;
    ++TimerIntCount;
    return 0;
}

void VQA_StopTimerInt(VQAHandle* handle)
{
    if (TimerIntCount > 0) {
        --TimerIntCount;
    }

    AudioFlags &= ~VQA_AUDIO_FLAG_INTERRUPT_TIMER;
}

int VQA_OpenAudio(VQAHandle* handle, void* hwnd)
{
    VQAConfig* config = &handle->Config;
    VQAData* data = handle->VQABuf;
    VQAHeader* header = &handle->Header;
    VQAAudio* audio = &data->Audio;

    // We are assuming here that the main game already initialised the SDL audio subsystem.
    Start_Primary_Sound_Buffer(true);

    audio->field_10 = 0;
    audio->field_BC = 1;

    // Sampling rate (blocks per second)
    if (config->AudioRate == -1) {
        int rate = 0;

        if (header->FPS == config->FrameRate) {
            rate = audio->SampleRate;
        } else {
            rate = config->FrameRate * audio->SampleRate / header->FPS;
        }

        config->AudioRate = rate;
    }

    audio->field_C0 = 1;

    if (audio->field_BC) {
        audio->field_BC = 0;
    }

    audio->Flags |= VQA_AUDIO_FLAG_UNKNOWN001;
    AudioFlags |= VQA_AUDIO_FLAG_UNKNOWN001;
    return 0;
}

void VQA_CloseAudio(VQAHandle* handle)
{
    VQAConfig* config = &handle->Config;
    VQAData* data = handle->VQABuf;
    VQAAudio* audio = &data->Audio;

    VQA_StopAudio(handle);
    AudioFlags &= ~(VQA_AUDIO_FLAG_UNKNOWN004 | VQA_AUDIO_FLAG_UNKNOWN008);
    audio->Flags &= ~(VQA_AUDIO_FLAG_UNKNOWN004 | VQA_AUDIO_FLAG_UNKNOWN008);

    if (audio->field_C0) {
        audio->field_C0 = 0;
    }

    if (audio->field_BC) {
        audio->field_BC = 0;
    }

    audio->Flags &= ~(VQA_AUDIO_FLAG_UNKNOWN001 | VQA_AUDIO_FLAG_UNKNOWN002);
    AudioFlags &= ~(VQA_AUDIO_FLAG_UNKNOWN001 | VQA_AUDIO_FLAG_UNKNOWN002 | VQA_AUDIO_FLAG_AUDIO_DMA_TIMER);
}

int VQA_StartAudio(VQAHandle* handle)
{
    VQAConfig* config = &handle->Config;
    VQAData* data = handle->VQABuf;
    VQAAudio* audio = &data->Audio;

    AudioVQAHandle = handle;

    // Audio already started, abort.
    if (AudioFlags & VQA_AUDIO_FLAG_AUDIO_DMA_TIMER) {
        return -1;
    }

    Close_Stream();

    SDL_AudioSpec spec;
    spec.format = audio->BitsPerSample == 16 ? SDL_AUDIO_S16 : SDL_AUDIO_U8;
    spec.channels = audio->Channels;
    spec.freq = audio->SampleRate;

    // Movies get their own device so that pausing the game's sounds doesn't affect them.
    VQAStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    VQAAudioPaused = 0;

    for (int i = 0; i < QUEUED_BLOCK_COUNT; ++i) {
        Queue_Audio();
    }

    SDL_SetAudioStreamGain(VQAStream, SDL3_MIX_GAIN * config->Volume / 256.0f);
    SDL_ResumeAudioStreamDevice(VQAStream);

    audio->Flags |= VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    AudioFlags |= VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    return 0;
}

void VQA_StopAudio(VQAHandle* handle)
{
    VQAAudio* audio = &handle->VQABuf->Audio;

    Close_Stream();

    audio->Flags &= ~VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    AudioFlags &= ~VQA_AUDIO_FLAG_AUDIO_DMA_TIMER;
    AudioVQAHandle = nullptr;
}

void VQA_PauseAudio()
{
    if (AudioVQAHandle && AudioFlags & VQA_AUDIO_FLAG_AUDIO_DMA_TIMER && !VQAAudioPaused) {
        SDL_PauseAudioStreamDevice(VQAStream);
        VQAAudioPaused = VQA_GetTime(AudioVQAHandle);
    }
}

void VQA_ResumeAudio()
{
    if (AudioVQAHandle && AudioFlags & VQA_AUDIO_FLAG_AUDIO_DMA_TIMER && VQAAudioPaused) {
        SDL_ResumeAudioStreamDevice(VQAStream);
        TickOffset -= VQA_GetTime(AudioVQAHandle) - VQAAudioPaused;
        VQAAudioPaused = 0;
    }
}

int VQA_CopyAudio(VQAHandle* handle)
{
    VQAConfig* config = &handle->Config;
    VQAData* data = handle->VQABuf;
    VQAAudio* audio = &data->Audio;

    VQA_AudioCallback();

    if (config->OptionFlags & 1) {
        if (audio->Buffer != nullptr) {
            if (audio->TempBufSize > 0) {
                int current_block = audio->AudBufPos / config->HMIBufSize;
                int next_block = (audio->TempBufSize + audio->AudBufPos) / config->HMIBufSize;

                if ((unsigned)next_block >= audio->NumAudBlocks) {
                    next_block -= audio->NumAudBlocks;
                }

                if (audio->IsLoaded[next_block] == 1) {
                    return -10;
                }

                // Need to loop back and treat like circular buffer?
                if (next_block < current_block) {
                    int end_space = config->AudioBufSize - audio->AudBufPos;
                    int remaining = audio->TempBufSize - end_space;
                    memcpy(&audio->Buffer[audio->AudBufPos], audio->TempBuf, end_space);
                    memcpy(audio->Buffer, &audio->TempBuf[end_space], remaining);
                    audio->AudBufPos = remaining;
                    audio->TempBufSize = 0;

                    for (unsigned i = current_block; i < audio->NumAudBlocks; ++i) {
                        audio->IsLoaded[i] = 1;
                    }

                    for (int i = 0; i < next_block; ++i) {
                        audio->IsLoaded[i] = 1;
                    }
                } else {
                    memcpy(&audio->Buffer[audio->AudBufPos], audio->TempBuf, audio->TempBufSize);
                    audio->AudBufPos += audio->TempBufSize;
                    audio->TempBufSize = 0;

                    for (int i = current_block; i < next_block; ++i) {
                        audio->IsLoaded[i] = 1;
                    }
                }
            }
        }
    }
    return 0;
}

void VQA_SetTimer(VQAHandle* handle, int time, int method)
{
    if (method == -1) {
        if (AudioFlags & VQA_AUDIO_FLAG_AUDIO_DMA_TIMER) {
            method = VQA_AUDIO_TIMER_METHOD_DMA;
        } else if (AudioFlags & (VQA_AUDIO_FLAG_UNKNOWN016 | VQA_AUDIO_FLAG_UNKNOWN032)) {
            method = VQA_AUDIO_TIMER_METHOD_INTERRUPT;
        } else {
            method = VQA_AUDIO_TIMER_METHOD_DOS;
        }
    } else {
        if (!(AudioFlags & VQA_AUDIO_FLAG_AUDIO_DMA_TIMER) && method == 3) {
            method = VQA_AUDIO_TIMER_METHOD_INTERRUPT;
        }

        if (!(AudioFlags & (VQA_AUDIO_FLAG_UNKNOWN016 | VQA_AUDIO_FLAG_UNKNOWN032))
            && method == VQA_AUDIO_TIMER_METHOD_INTERRUPT) {
            method = VQA_AUDIO_TIMER_METHOD_DOS;
        }
    }

    TimerMethod = method;
    TickOffset = 0;
    TickOffset = time - VQA_GetTime(handle);
}

unsigned VQA_GetTime(VQAHandle* handle)
{
    auto now = std::chrono::steady_clock::now().time_since_epoch();
    unsigned result_time =
        unsigned(TickOffset + 60 * (std::chrono::duration_cast<std::chrono::milliseconds>(now).count()) / 1000);

    return result_time;
}

int VQA_TimerMethod()
{
    return TimerMethod;
}
