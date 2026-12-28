#define _POSIX_C_SOURCE 200809L
#include "engine.h"
#include "t_local.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(c) RTS_CHECK(c, "runtime lumps", #c)

int main(void) {
    char first[] = "/tmp/open-rts-lump-a-XXXXXX";
    char second[] = "/tmp/open-rts-lump-b-XXXXXX";
    int a = mkstemp(first), b = mkstemp(second);
    CHECK(a >= 0 && b >= 0);
    static const char container[] = "HEADoneTWOtail";
    static const char other[] = "independent";
    CHECK(write(a, container, sizeof(container)) == sizeof(container));
    CHECK(write(b, other, sizeof(other)) == sizeof(other));
    close(a);
    close(b);
    W_InitLumps();
    lumpnum_t one = W_AddLumpFile("unit", first, W_SOURCE_GAME, "FTG", 4, 3, 0);
    lumpnum_t two = W_AddLumpFile("unit", first, W_SOURCE_GAME, "FTG", 7, 3, 0);
    lumpnum_t other_id = W_LumpFile(second, W_SOURCE_ENGINE, "RAW");
    /* A second registration must share the original file even after unlink. */
    CHECK(unlink(first) == 0 && unlink(second) == 0);
    CHECK(one == 0 && two == 1 && other_id == 2);
    CHECK(W_GetNumForName("UNIT") == two);
    CHECK(W_AddLumpFile("unit", first, W_SOURCE_GAME, "FTG", 7, 3, 0) == two);
    CHECK(W_LumpSource(one) == W_SOURCE_GAME && !strcmp(W_LumpFormat(one), "FTG"));
    CHECK(W_LumpLength(one) == 3 && W_LumpOffset(two) == 7);
    CHECK(!memcmp(W_CacheLumpNum(one), "one", 3));
    CHECK(!memcmp(W_CacheLumpNum(two), "TWO", 3));
    CHECK(!memcmp(W_CacheLumpParent(two), container, sizeof(container)));
    lumpnum_t child = W_AddLumpFile("sprite", first, W_SOURCE_GAME, "MOBD", 7, 3, 4);
    CHECK(W_CacheLumpParent(child) == W_CacheLumpNum(one));
    CHECK(W_LumpOffset(child) == 3 && W_CacheLumpNum(child) == W_CacheLumpNum(two));
    CHECK(W_AddLumpFile("bad", first, W_SOURCE_GAME, "MOBD", 4, 3, 5) < 0);
    CHECK(W_LumpLength(other_id) == sizeof(other));
    CHECK(!memcmp(W_CacheLumpNum(other_id), other, sizeof(other)));
    CHECK(W_AddLumpFile("bad", first, W_SOURCE_GAME, "RAW", sizeof(container), 1, 0) < 0);
    char source[] = "abc", copy[4];
    lumpnum_t old = W_AddLumpData("tile", W_SOURCE_GENERATED, "RAW", source, sizeof(source));
    source[0] = 'z';
    lumpnum_t replacement = W_AddLumpData("tile", W_SOURCE_GENERATED, "RAW", source, sizeof(source));
    CHECK(old >= 0 && replacement != old && W_GetNumForName("TILE") == replacement);
    CHECK(W_ReadLump(old, copy) && !strcmp(copy, "abc"));
    CHECK(W_ReadLump(replacement, copy) && !strcmp(copy, "zbc"));
    CHECK(!W_ReadLump(-1, copy) && !W_ReadLump(old, NULL));
    /* Growing the directory must leave borrowed metadata and bytes valid. */
    const char *format = W_LumpFormat(one);
    const uint8_t *bytes = W_CacheLumpNum(two);
    for (int i = 0; i < 80; ++i)
        CHECK(W_AddLumpData("extra", W_SOURCE_ENGINE, "RAW", &i, sizeof(i)) >= 0);
    CHECK(format == W_LumpFormat(one) && !strcmp(format, "FTG"));
    CHECK(bytes == W_CacheLumpNum(two) && !memcmp(bytes, "TWO", 3));
    W_ShutdownLumps();
    CHECK(W_GetNumForName("tile") == -1 && !W_CacheLumpNum(one));
    puts("lump manager ok");
    return 0;
}
