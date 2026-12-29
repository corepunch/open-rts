/* Game identity is local to games/<id>. Track the remaining shared
 * directives by file and symbol so removing an exception is permanent. */
#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    const char *path, *name;
    int remaining;
} legacy[] = {
    {"driver/d_main.c", "RTS_MODULE_DARK_COLONY", 1},
    {"driver/d_main.c", "RTS_MODULE_WARCRAFT_2", 16},
    {"game/g_cmd.c", "RTS_MODULE_DARK_COLONY", 3},
    {"game/g_cmd.c", "RTS_MODULE_STARCRAFT", 1},
    {"game/g_cmd.c", "RTS_MODULE_WARCRAFT_2", 3},
    {"game/g_demo.c", "RTS_MODULE_WARCRAFT_2", 7},
    {"game/g_game.c", "RTS_MODULE_DARK_COLONY", 1},
    {"game/g_game.c", "RTS_MODULE_WARCRAFT_2", 7},
    {"game/g_outcome.c", "RTS_MODULE_WARCRAFT_2", 2},
    {"game/g_save.c", "RTS_MODULE_STARCRAFT", 3},
    {"game/g_save.c", "RTS_MODULE_WARCRAFT_2", 7},
    {"hud/m_menu.c", "RTS_MODULE_WARCRAFT_2", 2},
    {"hud/m_net.c", "RTS_MODULE_WARCRAFT_2", 8},
    {"include/engine.h", "RTS_MODULE_WARCRAFT_2", 4},
    {"play/p_ai.c", "RTS_MODULE_DARK_COLONY", 1},
    {"play/p_ai.c", "RTS_MODULE_WARCRAFT_2", 2},
    {"play/p_build.c", "RTS_MODULE_7LEGION", 2},
    {"play/p_build.c", "RTS_MODULE_STARCRAFT", 6},
    {"play/p_build.c", "RTS_MODULE_WARCRAFT_2", 3},
    {"play/p_map.c", "RTS_MODULE_STARCRAFT", 6},
    {"play/p_map.c", "RTS_MODULE_WARCRAFT_2", 5},
    {"play/p_nav.c", "RTS_MODULE_WARCRAFT_2", 2},
    {"play/p_setup.c", "RTS_MODULE_WARCRAFT_2", 1},
    {"play/p_sight.c", "RTS_MODULE_STARCRAFT", 2},
    {"play/p_sight.c", "RTS_MODULE_WARCRAFT_2", 12},
    {"play/p_steer.c", "RTS_MODULE_DARK_COLONY", 2},
    {"play/p_steer.c", "RTS_MODULE_WARCRAFT_2", 17},
    {"play/p_transport.c", "RTS_MODULE_WARCRAFT_2", 6},
    {"play/p_waypoint.c", "RTS_MODULE_STARCRAFT", 1},
    {"play/p_waypoint.c", "RTS_MODULE_WARCRAFT_2", 1},
    {"render/r_draw.c", "RTS_MODULE_DARK_COLONY", 7},
    {"render/r_draw.c", "RTS_MODULE_STARCRAFT", 2},
    {"render/r_draw.c", "RTS_MODULE_WARCRAFT_2", 22},
};

static int inspect(const char *path, int line, const char *text) {
    int errors = 0;
    for (const char *p = text; *p;) {
        if (!isalnum((unsigned char)*p) && *p != '_') {
            ++p;
            continue;
        }
        const char *word = p;
        while (isalnum((unsigned char)*p) || *p == '_') ++p;
        if (strncmp(word, "RTS_MODULE_", 11) && strncmp(word, "RTS_GAME_", 9)) continue;
        if (!path) return 1;
        size_t length = (size_t)(p - word);
        size_t i;
        for (i = 0; i < sizeof(legacy) / sizeof(*legacy); ++i) {
            if (legacy[i].remaining && !strcmp(path, legacy[i].path) &&
                strlen(legacy[i].name) == length && !memcmp(word, legacy[i].name, length)) {
                --legacy[i].remaining;
                break;
            }
        }
        if (i == sizeof(legacy) / sizeof(*legacy)) {
            fprintf(stderr, "%s:%d: %.*s belongs in the game module\n", path, line, (int)length, word);
            ++errors;
        }
    }
    return errors;
}

/* Ignore quoted headers, literals and comments, including block comments
 * spanning directives. Retain the logical line across continuations. */
static int scan(FILE *file, const char *path) {
    char *text = NULL;
    size_t size = 0;
    int line = 0, errors = 0, comment = 0, continued = 0, directive = 0;
    while (getline(&text, &size, file) >= 0) {
        ++line;
        int quote = 0;
        for (char *p = text; *p; ++p) {
            if (comment) {
                if (p[0] == '*' && p[1] == '/') {
                    *p++ = ' ';
                    comment = 0;
                }
            } else if (quote) {
                if (*p == '\\' && p[1]) *p++ = ' ';
                else if (*p == quote) quote = 0;
            } else if (*p == '"' || *p == '\'') {
                quote = *p;
            } else if (p[0] == '/' && p[1] == '/') {
                *p = 0;
                break;
            } else if (p[0] == '/' && p[1] == '*') {
                *p++ = ' ';
                comment = 1;
            } else continue;
            *p = ' ';
        }
        const char *p = text;
        while (isspace((unsigned char)*p)) ++p;
        if (!continued) directive = *p == '#';
        if (directive) errors += inspect(path, line, p);
        size_t end = strcspn(text, "\r\n");
        continued = end && text[end - 1] == '\\';
    }
    free(text);
    return errors + !!ferror(file);
}

int main(int argc, char **argv) {
    if (!inspect(NULL, 0, "#ifdef RTS_GAME_7LEGION") ||
        !inspect(NULL, 0, "#elif defined(RTS_MODULE_FUTURE_PORT)") ||
        inspect(NULL, 0, "#if defined(RTS_QUEUED_ORDERS) || OTHER_RTS_GAME_Z"))
        return 2;
    int errors = 0;
    for (int i = 1; i < argc; ++i) {
        FILE *file = fopen(argv[i], "r");
        if (!file) {
            perror(argv[i]);
            return 2;
        }
        errors += scan(file, argv[i]);
        fclose(file);
    }
    for (size_t i = 0; i < sizeof(legacy) / sizeof(*legacy); ++i) {
        if (!legacy[i].remaining) continue;
        fprintf(stderr, "%s: retire %d unused %s exception(s)\n",
                legacy[i].path, legacy[i].remaining, legacy[i].name);
        ++errors;
    }
    if (!errors) puts("check-ifdefs: ok");
    return errors != 0;
}
