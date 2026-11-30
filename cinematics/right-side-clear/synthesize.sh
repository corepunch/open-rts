#!/usr/bin/env bash
set -euo pipefail

shared=$(cd -- "$(dirname -- "$0")" && pwd)
film=${4:-$shared}
piper=$1 model=$2 output=$3
mkdir "$output"
cc -std=c11 -O2 "$shared/voice.c" -lm -o "$output/filter"
export OMP_NUM_THREADS=2

voice_settings() {
    local settings
    settings=$(awk -F '\t' -v actor="$1" '$1 == actor { print $2, $3, $4 }' "$film/voices.tsv")
    read -r speaker pace tone <<< "$settings"
}

speak() {
    local id=$1 speaker=$2 pace=$3 tone=$4 line=$5
    printf '%s\n' "$line" | "$piper" -m "$model" -s "$speaker" \
        --length-scale "$pace" --sentence-silence 0.13 --volume 0.76 -f "$output/$id.wav"
    "$output/filter" "$output/$id.wav" "$output/$id.pcm" "$tone"
    rm -- "$output/$id.wav"
}

if [[ $film == "$shared" ]]; then
    "$output/filter" --cough "$output/cough.pcm"
    voice_settings CHECK
    speak east "$speaker" "$pace" "$tone" 'East crossing.'
    speak clear "$speaker" "$pace" "$tone" 'Right side clear.'
    { cat "$output/east.pcm"; dd if=/dev/zero bs=8820 count=1 2>/dev/null; cat "$output/clear.pcm"; } > "$output/005.pcm"
    cp "$output/005.pcm" "$output/007.pcm"
    mv "$output/clear.pcm" "$output/037.pcm"
    rm -- "$output/east.pcm"
fi

cue=0
while IFS=$'\t' read -r start duration actor line; do
    cue=$((cue + 1))
    printf -v id '%03d' "$cue"
    if [[ $actor != CHECK ]]; then
        voice_settings "$actor"
        if [[ $film == "$shared" ]] && (( (start>=89 && start<=103) || (start>=164 && start<=208) || (start>=232 && start<=301) )); then
            pace=$(LC_ALL=C awk -v pace="$pace" 'BEGIN { print pace * 0.95 }')
        fi
        line=${line//Ivo/Eevo}
        speak "$id" "$speaker" "$pace" "$tone" "$line"
    fi
    bytes=$(wc -c < "$output/$id.pcm")
    max=$((duration * 44100 - 8820))
    if ((bytes > max)) && [[ $actor != CHECK ]]; then
        pace=$(LC_ALL=C awk -v pace="$pace" -v bytes="$bytes" -v max="$max" 'BEGIN { print pace * max / bytes * 0.92 }')
        speak "$id" "$speaker" "$pace" "$tone" "$line"
        bytes=$(wc -c < "$output/$id.pcm")
    fi
    if ((bytes > max || bytes < 4400 || bytes % 2)); then
        printf 'Cue %s cannot fit in %d seconds (%d PCM bytes).\n' "$id" "$duration" "$bytes" >&2
        exit 1
    fi
done < "${OPEN_RTS_FILM_DIALOGUE:-$film/dialogue.tsv}"
((cue > 0))
rm -- "$output/filter"
