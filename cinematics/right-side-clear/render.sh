#!/usr/bin/env bash
set -euo pipefail

shared=$(cd -- "$(dirname -- "$0")" && pwd)
film=${OPEN_RTS_FILM_PROFILE:-$shared}
size=${OPEN_RTS_FILM_SIZE:-1280x720}
repo=$(cd -- "$shared/../.." && pwd)
engine_commit=0e0d68006210c8d85fc929f250020b6f10f317f3
work_root=${RIGHT_SIDE_CLEAR_BUILD:-"$repo/build/right-side-clear"}

usage() {
    printf '%s\n' 'Usage: render.sh check | render.sh render OUTPUT.mp4' >&2
    exit 2
}

case ${1:-} in
    check) [[ $# == 1 ]] || usage ;;
    render) [[ $# == 2 && $2 == *.mp4 ]] || usage ;;
    *) usage ;;
esac
mode=$1

if [[ $(uname -s) != Darwin ]]; then
    printf '%s\n' 'Right Side Clear uses macOS Core Text for its original dialogue typography.' >&2
    exit 1
fi
data=${DARK_COLONY_DATA:-"$repo/data/DCOLONY"}
data=$(cd -- "$data" && pwd)
map=SCENARIO/HUMAN/HUMAN07.MAP
if [[ ! -r "$data/$map" || ! -r "$data/${map%.MAP}.SCN" ]]; then
    printf 'Missing retail HUMAN07 map or scenario in %s\n' "$data" >&2
    exit 1
fi

if [[ $mode == render ]]; then
    output=$(cd -- "$(dirname -- "$2")" && pwd)/$(basename -- "$2")
    if [[ -e "$output" ]]; then
        printf 'Output already exists: %s\n' "$output" >&2
        exit 1
    fi
    piper=${PIPER_BIN:-piper}
    ffmpeg=${FFMPEG_BIN:-ffmpeg}
    command -v "$ffmpeg" >/dev/null
    if [[ ${OPEN_RTS_FILM_NO_VOICES:-0} != 1 && -z ${OPEN_RTS_FILM_VOICES:-} ]]; then
        command -v "$piper" >/dev/null
        model=${PIPER_MODEL:?Set PIPER_MODEL to the en_US-libritts-high.onnx file}
        [[ $(basename -- "$model") == en_US-libritts-high.onnx ]] || usage
        model=$(cd -- "$(dirname -- "$model")" && pwd)/$(basename -- "$model")
        (cd -- "$(dirname -- "$model")" && shasum -a 256 -c "$shared/model.sha256")
    fi
fi

mkdir -p "$work_root"
work_root=$(cd -- "$work_root" && pwd)
work=$(mktemp -d "$work_root/run.XXXXXXXX")
# Keep the build and logs on failure. Retain lightweight frame proofs for check.
trap 'rc=$?; [[ $rc == 0 ]] || printf "Production workspace: %s\n" "$work" >&2' EXIT

engine="$work/engine"
mkdir "$engine" "$work/config"
git -C "$repo" archive "$engine_commit" -- Makefile driver game games/dark-colony hud include interface play render sound |
    tar -xf - -C "$engine"
cp "$shared/capture.c" "$shared/film_font.c" "$shared/voice_mix.inc" "$shared/signal_mix.inc" "$engine/driver/"
cp "$film"/*.inc "$engine/driver/"
(
    cd "$engine"
    patch -s -p1 < "$shared/engine.patch"
    make -s -j "${JOBS:-4}" build/bin/dark-colony \
        SDL_LIBS="$(pkg-config --libs sdl2) -framework CoreFoundation -framework CoreGraphics -framework CoreText"
) > "$work/build.log" 2>&1 || { tail -n 45 "$work/build.log" >&2; exit 1; }

speech=${OPEN_RTS_FILM_VOICES:-$work/speech}
if [[ $mode == render && ${OPEN_RTS_FILM_NO_VOICES:-0} != 1 && -z ${OPEN_RTS_FILM_VOICES:-} ]]; then
    "$shared/synthesize.sh" "$piper" "$model" "$work/speech" "$film"
fi
run_film() {
    env -u OPEN_RTS_FILM_PROOFS -u OPEN_RTS_FILM_PREVIEW \
        SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy OPEN_RTS_USER_DIR="$work/config" \
        OPEN_RTS_FILM_CUES="${OPEN_RTS_FILM_DIALOGUE:-$film/dialogue.tsv}" "$@" "$engine/build/bin/dark-colony" \
        --software --window "$size" --data "$data" --map "$map"
}

if [[ $mode == check ]]; then
    mkdir "$work/proofs"
    run_film OPEN_RTS_CAPTURE=/dev/null OPEN_RTS_FILM_PROOFS="$work/proofs" 2>&1 |
        tee "$work/check.log"
    printf 'Proof frames: %s/proofs\n' "$work"
    exit 0
fi

# Keep the frame stream on a pipe. Only PCM and compressed tracks use disk.
run_film OPEN_RTS_CAPTURE=- OPEN_RTS_CAPTURE_PCM="$work/mix.pcm" \
    OPEN_RTS_SPEECH_DIR="$speech" 3>&1 > "$work/render.log" 2>&1 |
    "$ffmpeg" -nostdin -hide_banner -loglevel error -f rawvideo -pixel_format bgra \
        -video_size "$size" -framerate 30 -i pipe:0 -c:v libx264 -preset veryfast \
        -b:v 1550k -g 30 -bf 0 -pix_fmt yuv420p "$work/picture.mp4"
"$ffmpeg" -nostdin -hide_banner -loglevel error -f s16le -ar 22050 -ac 2 \
    -i "$work/mix.pcm" -c:a aac -b:a 64k "$work/audio.m4a"
rm -- "$work/mix.pcm"
"$ffmpeg" -nostdin -hide_banner -loglevel error -i "$work/picture.mp4" \
    -i "$work/audio.m4a" -c copy \
    -movflags +faststart "$work/final.mp4"
if ! ln "$work/final.mp4" "$output" 2>/dev/null; then
    publish=$(mktemp "$(dirname -- "$output")/.right-side-clear.XXXXXXXX")
    if ! cp "$work/final.mp4" "$publish" || ! ln "$publish" "$output"; then
        rm -- "$publish"
        exit 1
    fi
    rm -- "$publish"
fi
cat "$work/render.log"
rm -- "$work/picture.mp4" "$work/audio.m4a" "$work/final.mp4"
printf 'Saved %s\n' "$output"
