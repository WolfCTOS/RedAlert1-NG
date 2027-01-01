#include "../common/soundpan.h"
#include <stdio.h>
#include <string.h>

static int Errors = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "Line %d: %s is false\n", __LINE__, #condition);                                           \
            Errors++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static bool Near(float a, float b)
{
    float diff = a - b;
    if (diff < 0.0f) {
        diff = -diff;
    }
    return diff < 0.0001f;
}

static int16_t S16(const void* data, size_t index)
{
    int16_t value;
    memcpy(&value, static_cast<const uint8_t*>(data) + index * 2, sizeof(value));
    return value;
}

static void Test_Gains()
{
    /*
    ** Centred is full on both sides.
    */
    SoundPanGains centre = SoundPan_Gains(0);
    CHECK(centre.Left == 1.0f);
    CHECK(centre.Right == 1.0f);

    /*
    ** Half way to either side leaves the near speaker at 1.0 and the far one at about half.
    */
    SoundPanGains halfRight = SoundPan_Gains(0x4000);
    CHECK(Near(halfRight.Left, 1.0f - (float)0x4000 / 32767.0f));
    CHECK(halfRight.Right == 1.0f);

    SoundPanGains halfLeft = SoundPan_Gains(-0x4000);
    CHECK(halfLeft.Left == 1.0f);
    CHECK(Near(halfLeft.Right, 1.0f - (float)0x4000 / 32767.0f));

    /*
    ** The extremes put the sound fully on one side.
    */
    SoundPanGains right = SoundPan_Gains(0x7FFF);
    CHECK(right.Left == 0.0f);
    CHECK(right.Right == 1.0f);

    SoundPanGains left = SoundPan_Gains(-0x7FFF);
    CHECK(left.Left == 1.0f);
    CHECK(left.Right == 0.0f);

    /*
    ** -0x8000 clamps to full left, and values past the range clamp to the extremes.
    */
    SoundPanGains extraLeft = SoundPan_Gains(-0x8000);
    CHECK(extraLeft.Left == 1.0f);
    CHECK(extraLeft.Right == 0.0f);

    SoundPanGains extraRight = SoundPan_Gains(0x123456);
    CHECK(extraRight.Left == 0.0f);
    CHECK(extraRight.Right == 1.0f);
}

static void Test_U8_Silence()
{
    /*
    ** Unsigned 8 bit silence is 128 and must stay 128 at every pan, on both speakers.
    */
    uint8_t mono[] = {128, 128, 128};
    uint8_t stereo[] = {128, 128, 128, 128};
    uint8_t out[8];

    int pans[] = {0, 0x4000, -0x4000, 0x7FFF, -0x7FFF, -0x8000};

    for (int i = 0; i < 6; i++) {
        SoundPanGains gains = SoundPan_Gains(pans[i]);

        size_t mono_len = SoundPan_Convert(mono, sizeof(mono), out, false, 8, gains);
        CHECK(mono_len == 6);
        for (size_t j = 0; j < mono_len; j++) {
            CHECK(out[j] == 128);
        }

        size_t stereo_len = SoundPan_Convert(stereo, sizeof(stereo), out, true, 8, gains);
        CHECK(stereo_len == 4);
        for (size_t j = 0; j < stereo_len; j++) {
            CHECK(out[j] == 128);
        }
    }
}

static void Test_Convert_U8()
{
    /*
    ** Mono 8 bit becomes interleaved stereo.
    */
    uint8_t mono[] = {128, 228, 28, 255, 0};
    uint8_t out[10];

    SoundPanGains centre = SoundPan_Gains(0);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 8, centre) == 10);
    CHECK(out[0] == 128 && out[1] == 128);
    CHECK(out[2] == 228 && out[3] == 228);
    CHECK(out[4] == 28 && out[5] == 28);
    CHECK(out[6] == 255 && out[7] == 255);
    CHECK(out[8] == 0 && out[9] == 0);

    SoundPanGains right = SoundPan_Gains(0x7FFF);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 8, right) == 10);
    CHECK(out[0] == 128 && out[1] == 128);
    CHECK(out[2] == 128 && out[3] == 228);
    CHECK(out[4] == 128 && out[5] == 28);
    CHECK(out[6] == 128 && out[7] == 255);
    CHECK(out[8] == 128 && out[9] == 0);

    SoundPanGains left = SoundPan_Gains(-0x8000);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 8, left) == 10);
    CHECK(out[0] == 128 && out[1] == 128);
    CHECK(out[2] == 228 && out[3] == 128);
    CHECK(out[4] == 28 && out[5] == 128);
    CHECK(out[6] == 255 && out[7] == 128);
    CHECK(out[8] == 0 && out[9] == 128);

    SoundPanGains halfRight = SoundPan_Gains(0x4000);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 8, halfRight) == 10);
    CHECK(out[0] == 128 && out[1] == 128);
    CHECK(out[2] == 178 && out[3] == 228);
    CHECK(out[4] == 78 && out[5] == 28);

    /*
    ** Stereo 8 bit stays stereo, with the gains applied to the matching sides.
    */
    uint8_t stereo[] = {228, 28, 0, 255};
    uint8_t stereo_out[4];

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 8, centre) == 4);
    CHECK(memcmp(stereo_out, stereo, sizeof(stereo)) == 0);

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 8, right) == 4);
    CHECK(stereo_out[0] == 128 && stereo_out[1] == 28);
    CHECK(stereo_out[2] == 128 && stereo_out[3] == 255);

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 8, left) == 4);
    CHECK(stereo_out[0] == 228 && stereo_out[1] == 128);
    CHECK(stereo_out[2] == 0 && stereo_out[3] == 128);

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 8, halfRight) == 4);
    CHECK(stereo_out[0] == 178 && stereo_out[1] == 28);
    CHECK(stereo_out[2] == 64 && stereo_out[3] == 255);
}

static void Test_Convert_S16()
{
    /*
    ** Mono 16 bit becomes interleaved stereo.
    */
    int16_t mono[] = {10000, -20000, 20000, -10000};
    int16_t mono_extremes[] = {32767, -32768};
    uint8_t out[sizeof(mono) * 2];

    SoundPanGains centre = SoundPan_Gains(0);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 16, centre) == sizeof(out));
    for (int i = 0; i < 4; i++) {
        CHECK(S16(out, i * 2) == mono[i]);
        CHECK(S16(out, i * 2 + 1) == mono[i]);
    }

    SoundPanGains right = SoundPan_Gains(0x7FFF);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 16, right) == sizeof(out));
    for (int i = 0; i < 4; i++) {
        CHECK(S16(out, i * 2) == 0);
        CHECK(S16(out, i * 2 + 1) == mono[i]);
    }

    SoundPanGains left = SoundPan_Gains(-0x8000);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 16, left) == sizeof(out));
    for (int i = 0; i < 4; i++) {
        CHECK(S16(out, i * 2) == mono[i]);
        CHECK(S16(out, i * 2 + 1) == 0);
    }

    SoundPanGains halfRight = SoundPan_Gains(0x4000);
    CHECK(SoundPan_Convert(mono, sizeof(mono), out, false, 16, halfRight) == sizeof(out));
    CHECK(S16(out, 0) == 5000 && S16(out, 1) == 10000);
    CHECK(S16(out, 2) == -10000 && S16(out, 3) == -20000);
    CHECK(S16(out, 4) == 10000 && S16(out, 5) == 20000);
    CHECK(S16(out, 6) == -5000 && S16(out, 7) == -10000);

    /*
    ** Full gain leaves the largest samples alone.
    */
    CHECK(SoundPan_Convert(mono_extremes, sizeof(mono_extremes), out, false, 16, centre) == 8);
    CHECK(S16(out, 0) == 32767 && S16(out, 1) == 32767);
    CHECK(S16(out, 2) == -32768 && S16(out, 3) == -32768);

    /*
    ** Stereo 16 bit stays stereo, with the gains applied to the matching sides.
    */
    int16_t stereo[] = {10000, -20000, 20000, -10000};
    uint8_t stereo_out[sizeof(stereo) * 2];

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 16, centre) == sizeof(stereo));
    CHECK(memcmp(stereo_out, stereo, sizeof(stereo)) == 0);

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 16, right) == sizeof(stereo));
    CHECK(S16(stereo_out, 0) == 0 && S16(stereo_out, 1) == -20000);
    CHECK(S16(stereo_out, 2) == 0 && S16(stereo_out, 3) == -10000);

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 16, left) == sizeof(stereo));
    CHECK(S16(stereo_out, 0) == 10000 && S16(stereo_out, 1) == 0);
    CHECK(S16(stereo_out, 2) == 20000 && S16(stereo_out, 3) == 0);

    CHECK(SoundPan_Convert(stereo, sizeof(stereo), stereo_out, true, 16, halfRight) == sizeof(stereo));
    CHECK(S16(stereo_out, 0) == 5000 && S16(stereo_out, 1) == -20000);
    CHECK(S16(stereo_out, 2) == 10000 && S16(stereo_out, 3) == -10000);
}

static void Test_Lengths_And_Alignment()
{
    /*
    ** A length of 0 writes nothing, even without an input buffer.
    */
    uint8_t out[16];
    memset(out, 0xAB, sizeof(out));
    CHECK(SoundPan_Convert(nullptr, 0, out, false, 16, SoundPan_Gains(0x7FFF)) == 0);
    CHECK(SoundPan_Convert(nullptr, 0, out, true, 8, SoundPan_Gains(-0x7FFF)) == 0);
    CHECK(out[0] == 0xAB);

    /*
    ** A trailing partial frame is left out: only complete input frames are converted.
    */
    uint8_t mono16[3] = {0x10, 0x27, 0xFF}; // One 16 bit sample and a stray byte.
    CHECK(SoundPan_Convert(mono16, sizeof(mono16), out, false, 16, SoundPan_Gains(0)) == 4);
    CHECK(S16(out, 0) == (int16_t)0x2710 && S16(out, 1) == (int16_t)0x2710);

    uint8_t stereo8[3] = {200, 100, 50}; // One stereo 8 bit frame and a stray byte.
    CHECK(SoundPan_Convert(stereo8, sizeof(stereo8), out, true, 8, SoundPan_Gains(0)) == 2);
    CHECK(out[0] == 200 && out[1] == 100);

    int16_t stereo16[2] = {10000, -10000};
    uint8_t partial16[5];
    memcpy(partial16, stereo16, sizeof(stereo16));
    partial16[4] = 0xEE;
    CHECK(SoundPan_Convert(partial16, sizeof(partial16), out, true, 16, SoundPan_Gains(0)) == 4);
    CHECK(S16(out, 0) == 10000 && S16(out, 1) == -10000);

    /*
    ** 16 bit input only needs to be aligned for a byte.
    */
    int16_t samples[2] = {10000, -10000};
    uint8_t raw[1 + sizeof(samples)];
    raw[0] = 0xEE;
    memcpy(raw + 1, samples, sizeof(samples));
    CHECK(SoundPan_Convert(raw + 1, sizeof(samples), out, false, 16, SoundPan_Gains(0)) == 8);
    CHECK(S16(out, 0) == 10000 && S16(out, 1) == 10000);
    CHECK(S16(out, 2) == -10000 && S16(out, 3) == -10000);
}

int main()
{
    Test_Gains();
    Test_U8_Silence();
    Test_Convert_U8();
    Test_Convert_S16();
    Test_Lengths_And_Alignment();
    if (Errors == 0) {
        printf("All sound pan tests passed\n");
    }
    return Errors != 0;
}