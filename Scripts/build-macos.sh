#!/usr/bin/env bash
#
# Configures and builds Studio144 on macOS (universal arm64 + x86_64).
#
#   ./Scripts/build-macos.sh            # release application
#   ./Scripts/build-macos.sh dev        # debug app + engine tests + preview renderer
#   ./Scripts/build-macos.sh preview    # release app + tests + preview renderer
#   ./Scripts/build-macos.sh xcode      # Xcode project (Debug)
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
    ctest --preset "$preset" --output-on-failure
fi

echo "==> Done. Artefacts live in build/$preset/Studio144_artefacts/"
