#define _POSIX_C_SOURCE 200809L
#include "engine.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { Rate = 30, AudioRate = 22050, Samples = AudioRate / Rate };
static FILE *picture;
static FILE *sound;
static uint32_t *bgra;
static isize2_t frame_size;
static int frame_number;

#include "voice_mix.inc"
#include "signal_mix.inc"

static void capture_error(const char *reason)
{
    fprintf(stderr, "Capture frame %d: %s\n", frame_number, reason);
    exit(EXIT_FAILURE);
}

void CaptureFrame(const char *path, int width, int height, const uint8_t *pixels,
                  const uint32_t *palette)
{
    if (!picture) {
        const char *audio_path = getenv("OPEN_RTS_CAPTURE_PCM");
        if (!audio_path || I_SoundSampleRate() != AudioRate)
            capture_error("missing PCM output or incorrect mixer sample rate");
        if (width <= 0 || height <= 0) capture_error("empty framebuffer");
        frame_size = (isize2_t){width, height};
        bgra = malloc((size_t)width * height * sizeof(*bgra));
        if (!bgra) capture_error("could not allocate capture framebuffer");
        picture = !strcmp(path, "-") ? fdopen(3, "wb") : fopen(path, "wb");
        sound = fopen(audio_path, "wb");
        if (!picture || !sound) {
            perror("capture output");
            capture_error("cannot open capture outputs");
        }
    }
    if (width != frame_size.w || height != frame_size.h)
        capture_error("framebuffer dimensions changed during capture");

    size_t pixels_count = (size_t)width * height;
    for (size_t i = 0; i < pixels_count; ++i)
        bgra[i] = palette[pixels[i]] | 0xff000000u;
    if (fwrite(bgra, sizeof(*bgra), pixels_count, picture) != pixels_count)
        capture_error("could not write BGRA frame");

    int16_t pcm[Samples * 2];
    if (!I_CaptureSound(pcm, Samples)) capture_error("could not read engine mixer");
    MixSignal(pcm, Samples);
    MixTread(pcm, Samples);
    MixDialogue(pcm, Samples);
    if (fwrite(pcm, sizeof pcm, 1, sound) != 1)
        capture_error("could not write stereo PCM");
    ++frame_number;
}

void CaptureFinish(void)
{
    if (!picture || fclose(picture) || fclose(sound))
        capture_error("could not finish capture streams");
    free(bgra);
    fprintf(stderr, "Mixed %d spoken cues and %d repeats of the same cough (%zu samples).\n",
            dialogue_cues, cough_calls, cough_length);
    fprintf(stderr, "Captured %d frames with game audio at %d fps.\n", frame_number, Rate);
}
