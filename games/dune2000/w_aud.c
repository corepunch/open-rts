#include "d2k_local.h"
#include "w_aud.h"

/* This edition uses mono 22050 Hz, type 99 throughout. Its voices are
 * stored S16LE blocks, while the soundtrack carries IMA data. */
bool D2K_OpenAUD(d2k_aud_t *stream, const char *root, const char *name) {
    char path[1024];
    M_PathJoin(path, sizeof(path), root, name);
    if (!D2K_ResolvePath(path, false)) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    uint8_t header[12];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) ||
        read_u16_le(header) != 22050 || header[10] != 2 || header[11] != 99) {
        fclose(file);
        return false;
    }
    *stream = (d2k_aud_t){.file = file, .remaining = read_u32_le(header + 2),
                          .decoded = read_u32_le(header + 6)};
    return true;
}

/* Return frames, zero at EOF or -1 on a malformed block. A trailing odd
 * sample may be present in the length but has no corresponding nibble. */
int D2K_ReadAUD(d2k_aud_t *stream, int16_t pcm[D2K_AUD_SAMPLES]) {
    uint8_t header[8], data[2 * D2K_AUD_SAMPLES];
    if (!stream->remaining) return stream->decoded ? -1 : 0;
    if (stream->remaining < sizeof(header) ||
        fread(header, 1, sizeof(header), stream->file) != sizeof(header) ||
        read_u32_le(header + 4) != 0xdeaf) return -1;
    unsigned packed = read_u16_le(header);
    unsigned output = read_u16_le(header + 2);
    if (packed > sizeof(data) || sizeof(header) + packed > stream->remaining ||
        output > stream->decoded || output > sizeof(data) || (output & 1)) return -1;
    stream->remaining -= sizeof(header) + packed;
    stream->decoded -= output;
    if (!packed) return output || stream->remaining || stream->decoded ? -1 : 0;
    if (fread(data, 1, packed, stream->file) != packed) return -1;
    if (packed == output) {
        for (unsigned i = 0; i < output / 2; ++i) pcm[i] = (int16_t)read_u16_le(data + 2 * i);
        return (int)(output / 2);
    }
    if (output != 4 * packed && (stream->remaining || output != 4 * packed + 2)) return -1;
    if (!AUD_DecodeIMA(&stream->state, data, packed, pcm, D2K_AUD_SAMPLES)) return -1;
    return (int)packed * 2;
}
