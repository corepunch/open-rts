#!/bin/sh
set -eu
if [ "$#" -eq 1 ]; then
    selector=$1
else
    tmp=$(mktemp -d)
    trap 'rm -rf "$tmp"' EXIT
    selector=$tmp/android-matrix
    cc -std=c99 -Wall -Wextra -Werror "$(dirname "$0")/android-matrix.c" -o "$selector"
fi

select_paths() { printf '%s\0' "$@" | "$selector"; }
games() { tr '{' '\n' | sed -n 's/^"game":"\([^"]*\)".*/\1/p' | paste -sd, -; }
expect_games() {
    expected=$1
    shift
    actual=$(select_paths "$@" | games)
    if [ "$actual" != "$expected" ]; then
        printf 'expected %s, got %s for %s\n' "$expected" "$actual" "$*" >&2
        exit 1
    fi
}

all=dark-reign,dark-colony,7legion,kknd,warcraft-2,starcraft,z
full=$("$selector" --full)
test "$(printf '%s\n' "$full" | games)" = "$all"
test "$("$selector" </dev/null)" = "$full"
test "$(select_paths docs/guide.md AGENTS.md)" = 'games=[]'
expect_games kknd games/kknd/units.c tests/kknd/test_unit.c
expect_games 7legion,z games/z/a.c tests/7legion/b.c
expect_games starcraft third_party/libsmacker/smacker.c
expect_games "$all" games/unknown/x.c
expect_games "$all" games/kknd/foo.c play/p_tick.c
expect_games "$all" engine.md.c
expect_games "$all" android/app/build.gradle
# Deletions and both sides of renames arrive as ordinary paths with --no-renames.
expect_games warcraft-2 games/warcraft-2/deleted.c
expect_games starcraft,z games/z/old.c games/starcraft/new.c
expect_games kknd 'games/kknd/$(touch nope)
games/z/not-a-real-path.c'
test "$(select_paths games/7legion/unit.c)" = 'games=[{"game":"7legion","flavor":"Legion","directory":"legion","package":"legion","repetitions":1}]'
for path in .github/workflows/android.yml .github/scripts/android-smoke.sh driver/d_main.c \
            tests/video/test_lifecycle.c interface/i_video.c android/app/src/debug/java/org/openrts/SmokeActivity.java; do
    select_paths "$path" | grep -F '"package":"starcraft","repetitions":10' >/dev/null
done
if printf 'games/kknd/broken' | "$selector" >/dev/null; then exit 1; fi
echo 'Android matrix selector tests passed'
