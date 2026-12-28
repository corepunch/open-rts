#include "avi.h"

#if defined(RTS_MOVIES) && !defined(RTS_MOVIES_FFMPEG)

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* the retail layouts use video stream 00 and mono PCM stream 01.
 * Read in file order, including the empty 00dc chunks omitted by some indexes. */
enum { MAX_PACKET = 65536, PADDING = 64 };

struct avi_s {
    FILE *file;
    uint32_t movie, record; /* Bytes left in LIST movi and the current LIST rec. */
    uint32_t frames, samples;
    _Alignas(max_align_t) uint8_t bytes[MAX_PACKET + PADDING];
};

typedef struct {
    uint8_t id[4], list[4];
    uint32_t size;
} chunk_t;

static uint32_t le32(const uint8_t *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool tag(const uint8_t *p, const char *name) {
    return !memcmp(p, name, 4);
}

/* Charge the entire padded chunk to its parent before entering it. LIST
 * payloads contain a four-byte type and a sequence of even-sized records. */
static bool chunk(FILE *file, uint32_t *left, chunk_t *out) {
    uint8_t header[8];
    if (*left < sizeof(header) || fread(header, 1, sizeof(header), file) != sizeof(header)) return false;
    *left -= sizeof(header);
    uint32_t size = le32(header + 4);
    if (size > *left || (size & 1u) > *left - size) return false;
    *left -= size + (size & 1u);
    memcpy(out->id, header, 4);
    memset(out->list, 0, 4);
    if (tag(out->id, "LIST")) {
        if (size < 4 || (size & 1u) || fread(out->list, 1, 4, file) != 4) return false;
        size -= 4;
    }
    out->size = size;
    return true;
}

static bool skip(FILE *file, const chunk_t *part) {
    return fseek(file, (long)(part->size + (part->size & 1u)), SEEK_CUR) == 0;
}

static bool stream(avi_t *avi, uint32_t left, bool video, avi_codec_t *codec) {
    uint8_t data[64];
    bool header = false, format = false;
    while (left) {
        chunk_t part;
        if (!chunk(avi->file, &left, &part)) return false;
        if (tag(part.id, "strh")) {
            if (header || (part.size != 56 && part.size != 64) ||
                fread(data, 1, part.size, avi->file) != part.size) return false;
            if (le32(data + 20) != 1 || le32(data + 24) != (video ? 15u : 11025u)) return false;
            if (video) {
                // some localizations count an audio tail in avih. strh counts actual pictures.
                uint32_t pictures = le32(data + 32);
                if (!tag(data, "vids") || !pictures || pictures > avi->frames) {
                    return false;
                }
                avi->frames = pictures;
                if (tag(data + 4, "cvid")) *codec = AVI_CINEPAK;
                else if (tag(data + 4, "xvid")) *codec = AVI_XVID;
                else return false;
            } else {
                if (!tag(data, "auds") || le32(data + 44) != 1) return false;
                avi->samples = le32(data + 32);
            }
            header = true;
        } else if (tag(part.id, "strf")) {
            if (!header || format || part.size != (video ? 40u : 16u) ||
                fread(data, 1, part.size, avi->file) != part.size) return false;
            if (video) {
                /* BITMAPINFOHEADER with one plane, 24 bits and no private data. */
                if (le32(data) != 40 || le32(data + 4) != 320 || le32(data + 8) != 180 ||
                    le32(data + 12) != (1u | 24u << 16) ||
                    !tag(data + 16, *codec == AVI_CINEPAK ? "cvid" : "xvid")) return false;
            } else {
                /* PCM, one channel, 11025 samples and bytes per second, one byte per sample. */
                if (le32(data) != (1u | 1u << 16) || le32(data + 4) != 11025 ||
                    le32(data + 8) != 11025 || le32(data + 12) != (1u | 8u << 16)) return false;
            }
            format = true;
        } else if (!skip(avi->file, &part)) return false;
    }
    return format;
}

static bool headers(avi_t *avi, uint32_t left, avi_codec_t *codec) {
    unsigned streams = 0;
    while (left) {
        chunk_t part;
        if (!chunk(avi->file, &left, &part)) return false;
        if (tag(part.id, "avih")) {
            uint8_t data[56];
            if (avi->frames || part.size != sizeof(data) ||
                fread(data, 1, sizeof(data), avi->file) != sizeof(data)) return false;
            /* The two muxers round 1,000,000 / 15 in opposite directions. */
            uint32_t usec = le32(data);
            avi->frames = le32(data + 16);
            if ((usec != 66666 && usec != 66667) || !avi->frames || le32(data + 24) != 2 ||
                le32(data + 32) != 320 || le32(data + 36) != 180) return false;
        } else if (tag(part.list, "strl")) {
            if (!avi->frames || streams >= 2 || !stream(avi, part.size, streams == 0, codec)) return false;
            ++streams;
        } else if (!skip(avi->file, &part)) return false;
    }
    return streams == 2;
}

avi_t *AVI_Open(const char *path, avi_codec_t *codec) {
    if (!path || !codec) return NULL;
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    avi_t *avi = calloc(1, sizeof(*avi));
    if (!avi) {
        fclose(file);
        return NULL;
    }
    avi->file = file;
    if (fseek(file, 0, SEEK_END)) goto fail;
    long length = ftell(file);
    uint8_t riff[12];
    if (length < 12 || fseek(file, 0, SEEK_SET) ||
        fread(riff, 1, sizeof(riff), file) != sizeof(riff) ||
        !tag(riff, "RIFF") || !tag(riff + 8, "AVI ") ||
        le32(riff + 4) != (unsigned long)length - 8) goto fail;

    uint32_t left = le32(riff + 4) - 4;
    avi_codec_t detected;
    bool ready = false;
    while (left) {
        chunk_t part;
        if (!chunk(file, &left, &part)) goto fail;
        if (tag(part.list, "hdrl")) {
            if (ready || !headers(avi, part.size, &detected)) goto fail;
            ready = true;
        } else if (tag(part.list, "movi")) {
            if (!ready || avi->frames > part.size / 8 || avi->samples > part.size) goto fail;
            avi->movie = part.size;
            *codec = detected;
            return avi;
        } else if (!skip(file, &part)) goto fail;
    }
fail:
    AVI_Close(avi);
    return NULL;
}

void AVI_Close(avi_t *avi) {
    if (!avi) return;
    fclose(avi->file);
    free(avi);
}

avi_packet_t AVI_Next(avi_t *avi, const uint8_t **data, size_t *size) {
    if (!avi || !data || !size) return AVI_ERROR;
    *data = NULL;
    *size = 0;
    while (avi->movie || avi->record) {
        bool in_record = avi->record != 0;
        chunk_t part;
        if (!chunk(avi->file, in_record ? &avi->record : &avi->movie, &part)) return AVI_ERROR;
        if (!in_record && tag(part.list, "rec ")) {
            avi->record = part.size;
            continue;
        }
        if (tag(part.id, "JUNK")) {
            if (!skip(avi->file, &part)) return AVI_ERROR;
            continue;
        }
        bool video = tag(part.id, "00dc") || tag(part.id, "00db");
        if (video ? !avi->frames : (!tag(part.id, "01wb") || part.size > avi->samples)) return AVI_ERROR;
        if (part.size > MAX_PACKET || fread(avi->bytes, 1, part.size, avi->file) != part.size ||
            ((part.size & 1u) && fgetc(avi->file) == EOF)) return AVI_ERROR;
        if (video) --avi->frames;
        else avi->samples -= part.size;
        memset(avi->bytes + part.size, 0, PADDING);
        *data = avi->bytes;
        *size = part.size;
        return video ? AVI_VIDEO : AVI_AUDIO;
    }
    return avi->frames || avi->samples ? AVI_ERROR : AVI_END;
}

#endif /* RTS_MOVIES && !RTS_MOVIES_FFMPEG */
