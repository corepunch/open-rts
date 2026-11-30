#!/usr/bin/env bash
set -euo pipefail
film=$(cd -- "$(dirname -- "$0")" && pwd)
repo=$(cd -- "$film/../.." && pwd)
export OPEN_RTS_FILM_PROFILE="$film"
export OPEN_RTS_FILM_SIZE=854x480
export RIGHT_SIDE_CLEAR_BUILD=${ELI_WARD_BUILD:-"$repo/build/eli-ward"}
exec "$repo/cinematics/right-side-clear/render.sh" "$@"
