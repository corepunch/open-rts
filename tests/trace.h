#ifndef __TRACE__
#define __TRACE__

#include <errno.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int64_t case_id, frame, tick, script, pc, wait, rng_source, rng_value;
    int64_t animation, pose, x, y, sound, damage, order, hash;
} trace_sample_t;

static const char *const trace_fields[] = {
    "case_id", "frame", "tick", "script", "pc", "wait", "rng_source",
    "rng_value", "animation", "pose", "x", "y", "sound", "damage", "order", "hash"
};

enum { TRACE_LINE_MAX = 1024, TRACE_FIELDS = sizeof(trace_fields) / sizeof(*trace_fields) };
#define TRACE_PREFIX "open-rts-trace\t1\t"

static inline bool trace_source_valid(const char *source) {
    if (!source || strlen(source) + sizeof(TRACE_PREFIX) > TRACE_LINE_MAX) return false;
    bool content = false;
    for (const unsigned char *p = (const unsigned char *)source; *p; ++p) {
        if (*p < 32 || *p == 127) return false;
        if (*p != ' ') content = true;
    }
    return content;
}

static inline bool trace_write_header(FILE *out, const char *source) {
    if (!out || !trace_source_valid(source)) return false;
    if (fprintf(out, TRACE_PREFIX "%s\n", source) < 0) return false;
    for (size_t i = 0; i < sizeof(trace_fields) / sizeof(trace_fields[0]); ++i)
        if (fprintf(out, "%s%c", trace_fields[i], i == TRACE_FIELDS - 1 ? '\n' : '\t') < 0) return false;
    return !ferror(out);
}

static inline bool trace_write_sample(FILE *out, const trace_sample_t *sample) {
    if (!out || !sample) return false;
    const int64_t v[TRACE_FIELDS] = {sample->case_id, sample->frame, sample->tick, sample->script,
        sample->pc, sample->wait, sample->rng_source, sample->rng_value,
        sample->animation, sample->pose, sample->x, sample->y, sample->sound,
        sample->damage, sample->order, sample->hash};
    for (size_t i = 0; i < TRACE_FIELDS; ++i)
        if (fprintf(out, "%s%" PRId64, i ? "\t" : "", v[i]) < 0) return false;
    return fputc('\n', out) != EOF && !ferror(out);
}

static inline int trace_read_line(FILE *in, char line[TRACE_LINE_MAX]) {
    size_t n = 0;
    int c;
    while ((c = fgetc(in)) != EOF) {
        if (c == '\n') { line[n] = '\0'; return 1; }
        if (c == 0 || n + 1 >= TRACE_LINE_MAX) return -1;
        line[n++] = (char)c;
    }
    if (ferror(in) || n) return -1;
    return 0;
}

static inline bool trace_parse_header(FILE *in, char *error, size_t error_size) {
    char line[TRACE_LINE_MAX];
    int r = trace_read_line(in, line);
    if (r != 1) { snprintf(error, error_size, "missing or partial header"); return false; }
    if (strncmp(line, TRACE_PREFIX, sizeof(TRACE_PREFIX) - 1) ||
        !trace_source_valid(line + sizeof(TRACE_PREFIX) - 1)) {
        snprintf(error, error_size, "invalid header or empty provenance");
        return false;
    }
    r = trace_read_line(in, line);
    if (r != 1) { snprintf(error, error_size, "missing or partial field header"); return false; }
    char expected[TRACE_LINE_MAX];
    size_t used = 0;
    for (size_t i = 0; i < TRACE_FIELDS; ++i) {
        int n = snprintf(expected + used, sizeof(expected) - used, "%s%s", i ? "\t" : "", trace_fields[i]);
        if (n < 0 || (size_t)n >= sizeof(expected) - used) return false;
        used += (size_t)n;
    }
    if (strcmp(line, expected)) { snprintf(error, error_size, "invalid field header"); return false; }
    return true;
}

static inline bool trace_parse_sample(char *line, int64_t values[TRACE_FIELDS], bool wildcards[TRACE_FIELDS]) {
    for (size_t i = 0; i < TRACE_FIELDS; ++i) {
        char *end = i == TRACE_FIELDS - 1 ? NULL : strchr(line, '\t');
        if (i != TRACE_FIELDS - 1 && !end) return false;
        if (end) *end = '\0';
        wildcards[i] = !strcmp(line, "-");
        if (wildcards[i]) { if (i < 3) return false; values[i] = 0; }
        else {
            if (!*line) return false;
            errno = 0;
            char *tail;
            intmax_t value = strtoimax(line, &tail, 10);
            if (errno == ERANGE || *tail || value < INT64_MIN || value > INT64_MAX) return false;
            char canonical[32];
            snprintf(canonical, sizeof(canonical), "%" PRId64, (int64_t)value);
            if (strcmp(line, canonical)) return false;
            values[i] = (int64_t)value;
        }
        if (i < TRACE_FIELDS - 1) line = end + 1;
    }
    return true;
}

static inline bool trace_compare(FILE *expected, FILE *actual, FILE *diagnostic) {
    char error[128], eline[TRACE_LINE_MAX], aline[TRACE_LINE_MAX];
    if (!expected || !actual) {
        if (diagnostic) fprintf(diagnostic, "trace: null input\n");
        return false;
    }
    if (!trace_parse_header(expected, error, sizeof(error))) {
        if (diagnostic) fprintf(diagnostic, "expected trace: %s\n", error);
        return false;
    }
    if (!trace_parse_header(actual, error, sizeof(error))) {
        if (diagnostic) fprintf(diagnostic, "actual trace: %s\n", error);
        return false;
    }
    size_t row = 0;
    for (;;) {
        int er = trace_read_line(expected, eline), ar = trace_read_line(actual, aline);
        if (er < 0 || ar < 0) {
            if (diagnostic) fprintf(diagnostic, "trace row %zu: embedded NUL, oversized or partial line\n", row + 1);
            return false;
        }
        if (!er && !ar) {
            if (!row) { if (diagnostic) fprintf(diagnostic, "trace has no records\n"); return false; }
            return true;
        }
        int64_t ev[TRACE_FIELDS] = {0}, av[TRACE_FIELDS] = {0};
        bool ew[TRACE_FIELDS] = {0}, aw[TRACE_FIELDS] = {0};
        bool ep = er && trace_parse_sample(eline, ev, ew), ap = ar && trace_parse_sample(aline, av, aw);
        int64_t context_case = ep ? ev[0] : ap ? av[0] : 0;
        int64_t context_frame = ep ? ev[1] : ap ? av[1] : 0;
        int64_t context_tick = ep ? ev[2] : ap ? av[2] : 0;
        if (!ep || !ap) {
            if (diagnostic) fprintf(diagnostic, "case %" PRId64 " frame %" PRId64 " tick %" PRId64 " field row expected %s actual %s\n",
                                    context_case, context_frame, context_tick,
                                    er ? (ep ? "record" : "valid record") : "<EOF>",
                                    ar ? (ap ? "record" : "valid record") : "<EOF>");
            return false;
        }
        for (size_t i = 0; i < TRACE_FIELDS; ++i) {
            if (aw[i] || (!ew[i] && ev[i] != av[i])) {
                char expected_value[32], actual_value[32];
                if (ew[i]) strcpy(expected_value, "-"); else snprintf(expected_value, sizeof(expected_value), "%" PRId64, ev[i]);
                if (aw[i]) strcpy(actual_value, "-"); else snprintf(actual_value, sizeof(actual_value), "%" PRId64, av[i]);
                if (diagnostic) fprintf(diagnostic, "case %" PRId64 " frame %" PRId64 " tick %" PRId64 " field %s expected %s actual %s\n",
                                        ev[0], ev[1], ev[2], trace_fields[i], expected_value, actual_value);
                return false;
            }
        }
        ++row;
    }
}

#endif
