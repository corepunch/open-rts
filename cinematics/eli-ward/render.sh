#!/usr/bin/env bash
set -euo pipefail
film=$(cd -- "$(dirname -- "$0")" && pwd)
repo=$(cd -- "$film/../.." && pwd)
export OPEN_RTS_FILM_PROFILE="$film"
export OPEN_RTS_FILM_SIZE=854x480
export RIGHT_SIDE_CLEAR_BUILD=${ELI_WARD_BUILD:-"$repo/build/eli-ward"}
if [[ ${1:-} == combat-preview ]]; then
    shift
    export OPEN_RTS_ELI_COMBAT_PROOF=1 OPEN_RTS_FILM_NO_VOICES=1
    set -- render "$@"
else
    export OPEN_RTS_ELI_REVISED=1 OPEN_RTS_FILM_DIALOGUE="$film/revised-dialogue.tsv"
fi
exec "$repo/cinematics/right-side-clear/render.sh" "$@"
