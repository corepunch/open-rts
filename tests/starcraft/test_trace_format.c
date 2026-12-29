#include "../trace.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static FILE *text_file(const char *text) {
    FILE *f = tmpfile();
    if (!f) return NULL;
    if (fputs(text, f) == EOF || fflush(f) || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    return f;
}

/* Deliberately independent text fixtures also catch a change to the wire format. */
#define HEADER "open-rts-trace\t1\treference\ncase_id\tframe\ttick\tscript\tpc\twait\t" \
               "rng_source\trng_value\tanimation\tpose\tx\ty\tsound\tdamage\torder\thash\n"
#define REST "\t9\t2\t1\t-8\t4\t5\t-12\t21\t0\t6\t2\t991\n"
#define RECORD "7\t12\t41\t3" REST

static bool rejected(const char *expected, const char *actual, const char *reason) {
    FILE *e = text_file(expected), *a = text_file(actual), *d = tmpfile();
    bool result = false;
    if (e && a && d && !trace_compare(e, a, d)) {
        rewind(d);
        char message[256] = {0};
        if (fgets(message, sizeof(message), d)) result = strstr(message, reason) != NULL;
    }
    if (e) fclose(e);
    if (a) fclose(a);
    if (d) fclose(d);
    return result;
}

int main(void) {
    const trace_sample_t first = {7, 12, 41, 3, 9, 2, 1, -8, 4, 5, -12, 21, 0, 6, 2, 991};
    trace_sample_t second = first;
    second.case_id = 8; second.frame = 1; second.tick = 42; second.hash = 992;
    FILE *expected = text_file(HEADER RECORD), *actual = tmpfile();
    CHECK(expected && actual);
    CHECK(trace_write_header(actual, "engine capture"));
    CHECK(trace_write_sample(actual, &first));
    rewind(actual);
    CHECK(trace_compare(expected, actual, stderr));
    fclose(expected);
    expected = text_file(HEADER "7\t12\t41\t-" REST);
    CHECK(expected && !fseek(expected, 0, SEEK_END) && !fseek(actual, 0, SEEK_END));
    CHECK(trace_write_sample(expected, &second) && trace_write_sample(actual, &second));
    rewind(expected); rewind(actual);
    CHECK(trace_compare(expected, actual, stderr));
    fclose(expected); fclose(actual);

    CHECK(rejected(HEADER RECORD RECORD, HEADER "7\t12\t41\t5" REST RECORD,
                   "case 7 frame 12 tick 41 field script expected 3 actual 5"));
    CHECK(rejected(HEADER RECORD, HEADER RECORD "7\t12\t41\t-" REST, "expected <EOF>"));
    CHECK(rejected(HEADER RECORD, HEADER "7\t12\t41\t-" REST, "expected 3 actual -"));
    CHECK(rejected(HEADER "-\t12\t41\t3" REST, HEADER RECORD, "valid record"));
    CHECK(rejected(HEADER "7\t12\t41\t03" REST, HEADER RECORD, "valid record"));
    CHECK(rejected(HEADER "7\t12\t41\t9223372036854775808" REST, HEADER RECORD, "valid record"));
    CHECK(rejected(HEADER RECORD, HEADER "7\t12\t41", "partial"));
    CHECK(rejected(HEADER RECORD, HEADER, "actual <EOF>"));
    CHECK(rejected(HEADER, HEADER, "no records"));
    CHECK(rejected("open-rts-trace\t1\t \n", HEADER, "empty provenance"));
    CHECK(rejected("open-rts-trace\t1\tr\nwrong\n", HEADER, "invalid field header"));
    CHECK(rejected("open-rts-trace\t2\tr\n", HEADER, "invalid header"));
    CHECK(rejected(HEADER RECORD, HEADER "7\t12\t41\t3\t0\t0\n", "valid record"));
    char oversized[TRACE_LINE_MAX + 2];
    memset(oversized, 'x', sizeof(oversized) - 1);
    oversized[sizeof(oversized) - 1] = 0;
    CHECK(!trace_source_valid(oversized) && !trace_source_valid("a\tb"));
    actual = text_file(HEADER RECORD);
    expected = text_file(HEADER RECORD);
    CHECK(actual && expected && !fseek(actual, -1, SEEK_END));
    CHECK(fputc(0, actual) == 0 && fputs("hidden\n", actual) != EOF);
    rewind(actual);
    CHECK(!trace_compare(expected, actual, NULL));
    CHECK(!fseek(actual, 0, SEEK_SET) && trace_write_header(actual, "r"));
    CHECK(fputs(oversized, actual) != EOF && fputc('\n', actual) != EOF);
    rewind(expected); rewind(actual);
    CHECK(!trace_compare(expected, actual, NULL));
    fclose(expected); fclose(actual);
    puts("PASS: strict streaming trace format");
    return 0;
}
