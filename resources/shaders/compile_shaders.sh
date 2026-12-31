#!/usr/bin/env bash
#
#  Revolt - a remaster of the classic Bullfrog game "Syndicate".
#
#  Compiles the portable GLSL shaders into the SPIR-V blobs used by the Vulkan
#  backend (Windows / Linux). macOS keeps using the runtime-compiled
#  shader.metal, so this script is not part of the normal build.
#
#  This is a maintainer tool: the generated *.spv files are committed to the
#  repository and shipped with the game, so neither players nor people simply
#  building the game need glslang installed. Only run this again after editing
#  a *.frag source.
#
#  Requirements:
#    - glslang (glslangValidator):  sudo port install glslang
#    - spirv-tools (spirv-val, optional but recommended):
#                                   sudo port install spirv-tools
#
#  Usage:
#    ./compile_shaders.sh

set -euo pipefail

cd "$(dirname "$0")"

if ! command -v glslangValidator >/dev/null 2>&1; then
    echo "error: glslangValidator not found." >&2
    echo "       Install glslang (macOS: sudo port install glslang)." >&2
    exit 1
fi

for frag in *.frag; do
    spv="${frag%.frag}.spv"
    echo "Compiling ${frag} -> ${spv}"
    glslangValidator -V "${frag}" -o "${spv}"

    if command -v spirv-val >/dev/null 2>&1; then
        spirv-val "${spv}"
        echo "  validated ${spv}"
    fi
done

echo "Done."
