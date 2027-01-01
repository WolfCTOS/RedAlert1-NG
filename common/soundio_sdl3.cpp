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
#include "soundio_imp.h"
#include "soundpan.h"
#include <SDL3/SDL.h>

enum
{
    // The shared sound code hands over data in chunks of this size, a smaller chunk is the last one of a sample.
    CHUNK_SIZE = 8192,
    CHUNK_COUNT = 2,
};

struct SampleTrackerTypeImp
{
    // Converts and queues the sample data. It is only bound to the device while the sample is playing.
    SDL_AudioStream* Stream;

    // The format of the data passed in.
    SDL_AudioSpec Spec;

    bool Playing;

    // The sample's own format, before panning widens mono data to stereo.
    int BitsPerSample;
    bool Stereo;
    int Frequency;

    // Kept in the tracker so the later chunks of a long sample stay panned the same way.
    int Pan;

    // Room for a panned chunk, which is twice the size of a mono one.
    unsigned char PanBuffer[CHUNK_SIZE * 2];
};

static SDL_AudioDeviceID AudioDevice = 0;

static SDL_AudioSpec Get_SDL_Spec(int bits, bool stereo, int rate)
{
    SDL_AudioSpec spec;

    spec.format = bits == 16 ? SDL_AUDIO_S16 : SDL_AUDIO_U8;
    spec.channels = stereo ? 2 : 1;
    spec.freq = rate;

    return spec;
}

// A panned mono sample is widened to stereo before it enters the stream, so the stream's
// source format depends on both the sample and its pan.
static void Set_Sample_Format(SampleTrackerTypeImp* st)
{
    SDL_AudioSpec spec = Get_SDL_Spec(st->BitsPerSample, st->Stereo || st->Pan != 0, st->Frequency);

    if (st->Spec.format == spec.format && st->Spec.channels == spec.channels && st->Spec.freq == spec.freq) {
        return;
    }

    st->Spec = spec;
    SDL_SetAudioStreamFormat(st->Stream, &st->Spec, nullptr);
}

// A panned mono chunk is widened to stereo, so it holds twice as many source bytes.
static int Get_Sample_Chunk_Unit(SampleTrackerTypeImp* st)
{
    return CHUNK_SIZE * (st->Pan != 0 && !st->Stereo ? 2 : 1);
}

void SoundImp_Buffer_Sample_Data(SampleTrackerTypeImp* st, const void* data, size_t datalen)
{
    if (st->Pan == 0) {
        SDL_PutAudioStreamData(st->Stream, data, (int)datalen);
    } else {
        SoundPanGains gains = SoundPan_Gains(st->Pan);
        size_t out_len = SoundPan_Convert(data, datalen, st->PanBuffer, st->Stereo, st->BitsPerSample, gains);
        SDL_PutAudioStreamData(st->Stream, st->PanBuffer, (int)out_len);
    }

    // The resampler holds back the end of the data unless it is told that nothing follows.
    // This uses the original length, also when the data was widened to stereo.
    if (datalen < CHUNK_SIZE) {
        SDL_FlushAudioStream(st->Stream);
    }
}

int SoundImp_Get_Sample_Free_Buffer_Count(SampleTrackerTypeImp* st)
{
    int unit = Get_Sample_Chunk_Unit(st);
    int used = (SDL_GetAudioStreamQueued(st->Stream) + unit - 1) / unit;

    return used < CHUNK_COUNT ? CHUNK_COUNT - used : 0;
}

bool SoundImp_Init(int bits_per_sample, bool stereo, int rate, bool reverse_channels)
{
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        return false;
    }

    AudioDevice = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (AudioDevice == 0) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }

    return true;
}

void SoundImp_PauseSound()
{
    if (AudioDevice != 0) {
        SDL_PauseAudioDevice(AudioDevice);
    }
}

bool SoundImp_ResumeSound()
{
    if (AudioDevice == 0) {
        return false;
    }

    SDL_ResumeAudioDevice(AudioDevice);

    return true;
}

SampleTrackerTypeImp* SoundImp_Init_Sample(int bits_per_sample, bool stereo, int rate)
{
    SDL_AudioSpec spec = Get_SDL_Spec(bits_per_sample, stereo, rate);
    SDL_AudioStream* stream = SDL_CreateAudioStream(&spec, &spec);

    if (stream == nullptr) {
        return nullptr;
    }

    SampleTrackerTypeImp* st = new SampleTrackerTypeImp;
    st->Stream = stream;
    st->Spec = spec;
    st->Playing = false;
    st->BitsPerSample = bits_per_sample;
    st->Stereo = stereo;
    st->Frequency = rate;
    st->Pan = 0;

    return st;
}

void SoundImp_Set_Sample_Attributes(SampleTrackerTypeImp* st, int bits_per_sample, bool stereo, int rate)
{
    st->BitsPerSample = bits_per_sample;
    st->Stereo = stereo;
    st->Frequency = rate;
    Set_Sample_Format(st);
}

void SoundImp_Set_Sample_Pan(SampleTrackerTypeImp* st, int pan)
{
    st->Pan = pan;
    Set_Sample_Format(st);
}

void SoundImp_Set_Sample_Volume(SampleTrackerTypeImp* st, unsigned int volume)
{
    SDL_SetAudioStreamGain(st->Stream, SDL3_MIX_GAIN * volume / 65536.0f);
}

void SoundImp_Shutdown()
{
    if (AudioDevice != 0) {
        SDL_CloseAudioDevice(AudioDevice);
        AudioDevice = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
}

void SoundImp_Shutdown_Sample(SampleTrackerTypeImp* st)
{
    if (st != nullptr) {
        SDL_DestroyAudioStream(st->Stream);
        delete st;
    }
}

void SoundImp_Start_Sample(SampleTrackerTypeImp* st)
{
    if (!st->Playing) {
        st->Playing = SDL_BindAudioStream(AudioDevice, st->Stream);
    }
}

void SoundImp_Stop_Sample(SampleTrackerTypeImp* st)
{
    SDL_UnbindAudioStream(st->Stream);
    SDL_ClearAudioStream(st->Stream);
    st->Playing = false;
}

bool SoundImp_Sample_Status(SampleTrackerTypeImp* st)
{
    return st->Playing && SDL_GetAudioStreamAvailable(st->Stream) > 0;
}
