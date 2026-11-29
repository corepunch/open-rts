#include "t_local.h"

#define CHECK(test) RTS_CHECK(test, "offline sound", #test)

int main(void) {
    /* Four mono PCM samples at the mixer rate. The normal WAV loader and
     * channel mixer serve both real-time output and offline capture. */
    static const uint8_t wave[] = {
        'R','I','F','F',44,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
        1,0,1,0,34,86,0,0,68,172,0,0,2,0,16,0,
        'd','a','t','a',8,0,0,0,
        0,64,0,32,0,192,0,224,
    };
    CHECK(I_InitSoundCapture());
    CHECK(I_SoundSampleRate() == 22050);
    sfxsample_t *sample = I_LoadSampleMemory(wave, sizeof(wave));
    CHECK(sample);
    int handle = I_StartSound(sample, 256, 128, false);
    CHECK(I_SoundIsPlaying(handle));
    int16_t out[10];
    CHECK(I_CaptureSound(out, 5));
    CHECK(out[0] == 16384 && out[1] == 8192);
    CHECK(out[2] == 8192 && out[3] == 4096);
    CHECK(out[4] == -16384 && out[5] == -8192);
    CHECK(out[6] == -8192 && out[7] == -4096);
    CHECK(out[8] == 0 && out[9] == 0);
    CHECK(!I_SoundIsPlaying(handle));
    I_FreeSample(sample);
    I_ShutdownSound();
    CHECK(!I_CaptureSound(out, 1));
    puts("PASS: offline capture uses the native mixer and drains one-shot sounds");
    return 0;
}
