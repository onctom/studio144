#!/usr/bin/env bash
#
# Configures and builds Studio144 on Linux.
#
#   ./Scripts/build-linux.sh            # release application
#   ./Scripts/build-linux.sh dev        # debug app + engine tests + preview renderer
#   ./Scripts/build-linux.sh preview    # release app + tests + preview renderer
#
set -euo pipefail

preset="${1:-release}"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root"

if [[ -z "${JUCE_DIR:-}" && -d "$HOME/JUCE" ]]; then
    export JUCE_DIR="$HOME/JUCE"
fi

echo "==> Configuring preset '$preset' (JUCE_DIR=${JUCE_DIR:-FetchContent})"
cmake --preset "$preset"

echo "==> Building"
cmake --build --preset "$preset" --parallel

if [[ "$preset" == "dev" || "$preset" == "preview" ]]; then
    echo "==> Running tests"
    if [[ -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]] && command -v xvfb-run >/dev/null 2>&1; then
        xvfb-run -a ctest --preset "$preset" --output-on-failure
    else
        ctest --preset "$preset" --output-on-failure
    fi
fi

echo "==> Done. Artefacts live in build/$preset/Studio144_artefacts/"
