#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *game;
    const char *flavor;
    const char *directory;
    const char *package;
} game_t;

static const game_t games[] = {
    {"dark-reign", "DarkReign", "darkReign", "darkreign"},
    {"dark-colony", "DarkColony", "darkColony", "darkcolony"},
    {"7legion", "Legion", "legion", "legion"},
    {"kknd", "Kknd", "kknd", "kknd"},
    {"warcraft-2", "Warcraft2", "warcraft2", "warcraft2"},
    {"starcraft", "Starcraft", "starcraft", "starcraft"},
    {"z", "Z", "z", "z"},
};

enum { game_count = sizeof(games) / sizeof(*games) };
static bool selected[game_count];
static bool repeat_starcraft;

static void select_all(void) {
    for (int i = 0; i < game_count; ++i) selected[i] = true;
}

static void classify(const char *path) {
    const char *suffix = strrchr(path, '.');
    if (!strncmp(path, "docs/", 5) ||
        (!strchr(path, '/') && suffix && (!strcmp(suffix, ".md") || !strcmp(suffix, ".rst"))))
        return;

    /* Only these two subtrees map directly to a single Android flavor.
     * libsmacker is an additional StarCraft-only input in android/CMakeLists.txt. */
    const char *name = NULL;
    if (!strncmp(path, "games/", 6) || !strncmp(path, "tests/", 6)) name = path + 6;
    if (!strncmp(path, "third_party/libsmacker/", 23)) name = "starcraft/";
    if (name) {
        size_t length = strcspn(name, "/");
        for (int i = 0; i < game_count; ++i) {
            if (name[length] == '/' && strlen(games[i].game) == length &&
                !memcmp(games[i].game, name, length)) {
                selected[i] = true;
                return;
            }
        }
    }

    if (!strcmp(path, ".github/scripts/android-smoke.sh") ||
        !strcmp(path, ".github/workflows/android.yml") ||
        !strcmp(path, "interface/i_video.c") || !strcmp(path, "driver/d_main.c") ||
        !strcmp(path, "tests/video/test_lifecycle.c") || !strncmp(path, "android/app/src/", 16))
        repeat_starcraft = true;
    select_all();
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--full")) select_all();
    else if (argc == 1) {
        char *path = NULL;
        size_t capacity = 0;
        ssize_t length;
        bool any = false;
        while ((length = getdelim(&path, &capacity, '\0', stdin)) > 0) {
            if (length == 1 || path[length - 1] != '\0') {
                free(path);
                return 2;
            }
            classify(path);
            any = true;
        }
        free(path);
        if (!feof(stdin) || ferror(stdin)) return 2;
        if (!any) select_all();
    } else return 2;

    printf("games=[");
    const char *separator = "";
    for (int i = 0; i < game_count; ++i) {
        if (!selected[i]) continue;
        const game_t *g = &games[i];
        printf("%s{\"game\":\"%s\",\"flavor\":\"%s\",\"directory\":\"%s\","
               "\"package\":\"%s\",\"repetitions\":%d}", separator, g->game, g->flavor,
               g->directory, g->package, repeat_starcraft && !strcmp(g->game, "starcraft") ? 10 : 1);
        separator = ",";
    }
    puts("]");
    return ferror(stdout) ? 2 : 0;
}
