#!/usr/bin/env bash
#
# Revolt - Unix build helper for macOS and Linux.
#
# Configures a Release build with CMake + Ninja and builds every target.
# FS_ORIGINAL_DATA selects which original Syndicate data set is staged (it
# defaults to data_plus and can be overridden through the environment).
#
# Usage:
#   scripts/build.sh
#   FS_ORIGINAL_DATA=data_revolt scripts/build.sh
#   JOBS=8 scripts/build.sh
#
# Note: the build directory is created inside the repository root regardless of
# the current working directory.
#
set -euo pipefail

# --- Locate the repository. This script lives in <repo>/scripts/. -----------
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd -- "$SCRIPT_DIR/.." && pwd)"

if [[ ! -f "$ROOT_DIR/CMakeLists.txt" ]]; then
    echo "error: CMakeLists.txt not found in '$ROOT_DIR'." >&2
    echo "       build.sh must live in the <repository>/scripts/ folder." >&2
    exit 1
fi

# --- Configuration (override through the environment) -----------------------
BUILD_TYPE="${BUILD_TYPE:-Release}"
JOBS="${JOBS:-6}"
FS_ORIGINAL_DATA="${FS_ORIGINAL_DATA:-data_plus}"
BUILD_DIR="$ROOT_DIR/build"

# --- Check the required tools ----------------------------------------------
missing=()
for tool in cmake git ninja; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        missing+=("$tool")
    fi
done

if [[ ${#missing[@]} -gt 0 ]]; then
    echo "error: missing required tool(s): ${missing[*]}" >&2
    echo >&2
    echo "Install them first, for example:" >&2
    echo "  macOS (MacPorts):  sudo port install cmake ninja git" >&2
    echo "  macOS (Homebrew):  brew install cmake ninja git" >&2
    echo "  Debian/Ubuntu:     sudo apt install cmake ninja-build git" >&2
    echo "  Fedora:            sudo dnf install cmake ninja-build git" >&2
    exit 1
fi

# --- Check the SDL3 development libraries ----------------------------------
# CMake itself looks for SDL3, SDL3_image and SDL3_mixer; pkg-config just
# gives an earlier, friendlier error when they are missing.
if command -v pkg-config >/dev/null 2>&1; then
    missing_sdl=()
    for lib in sdl3 sdl3-image sdl3-mixer; do
        if ! pkg-config --exists "$lib"; then
            missing_sdl+=("$lib")
        fi
    done

    if [[ ${#missing_sdl[@]} -gt 0 ]]; then
        echo "error: missing SDL3 development library(ies): ${missing_sdl[*]}" >&2
        echo >&2
        echo "Install them first, for example:" >&2
        echo "  macOS (MacPorts):  sudo port install SDL3 SDL3_image SDL3_mixer" >&2
        echo "  macOS (Homebrew):  brew install sdl3 sdl3_image sdl3_mixer" >&2
        echo "  Debian/Ubuntu:     sudo apt install libsdl3-dev libsdl3-image-dev libsdl3-mixer-dev" >&2
        echo "  Fedora:            sudo dnf install SDL3-devel SDL3_image-devel SDL3_mixer-devel" >&2
        exit 1
    fi
else
    echo "warning: pkg-config not found; skipping the SDL3 check (CMake will verify)." >&2
fi

# --- Configure and build ----------------------------------------------------
echo "==> Configuring ($BUILD_TYPE, Ninja, FS_ORIGINAL_DATA=$FS_ORIGINAL_DATA)"
cmake -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
      -DCMAKE_MAKE_PROGRAM=ninja \
      -G Ninja \
      -B "$BUILD_DIR" \
      -DFS_ORIGINAL_DATA="$FS_ORIGINAL_DATA" \
      "$ROOT_DIR"

echo "==> Building (${JOBS} jobs)"
cmake --build "$BUILD_DIR" --target all -j "$JOBS"

echo
echo "==> Build complete."
echo "    Build directory: $BUILD_DIR"
if [[ "$(uname -s)" == "Darwin" ]]; then
    echo "    macOS bundle   : $BUILD_DIR/game/Revolt.app"
else
    echo "    Linux binary   : $BUILD_DIR/game/revolt"
fi
