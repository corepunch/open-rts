static FILE *dialogue_clip;
static int dialogue_cues;

void CaptureDialogue(int cue) {
    const char *directory = getenv("OPEN_RTS_SPEECH_DIR");
    if (!directory) return;
    if (dialogue_clip) fclose(dialogue_clip);
    char path[1024];
    int len = snprintf(path, sizeof path, "%s/%03d.pcm", directory, cue);
    if (len < 0 || (size_t)len >= sizeof path || !(dialogue_clip = fopen(path, "rb"))) {
        fprintf(stderr, "Cannot read dialogue cue %d\n", cue);
        exit(EXIT_FAILURE);
    }
    ++dialogue_cues;
}

static void MixDialogue(int16_t *stereo, int frames) {
    if (!dialogue_clip) return;
    int16_t mono[Samples];
    size_t count = fread(mono, sizeof(*mono), (size_t)frames, dialogue_clip);
    if (ferror(dialogue_clip)) exit(EXIT_FAILURE);
    for (size_t i = 0; i < count; ++i)
        for (int channel = 0; channel < 2; ++channel) {
            int mixed = (int)mono[i] + stereo[2 * i + (size_t)channel] * 3 / 10;
            stereo[2 * i + (size_t)channel] = (int16_t)(mixed < -32768 ? -32768 : mixed > 32767 ? 32767 : mixed);
        }
    if (count < (size_t)frames) {
        fclose(dialogue_clip);
        dialogue_clip = NULL;
    }
}
