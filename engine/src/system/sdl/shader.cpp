/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the 
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the 
 *  GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "shader.h"

#include <SDL3/SDL.h>

#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "fs-utils/io/file.h"
#include "fs-utils/log/log.h"

namespace fs_eng {

//! Original Syndicate intro/menu framebuffer size.
static const int kGameWidth = 320;
static const int kGameHeight = 200;

namespace {

//! A shipped shader variant and the file/entry point it lives in.
struct ShaderFormatCandidate {
    SDL_GPUShaderFormat format;
    const char *fileName;
    const char *entrypoint;
};

//! Shipped shader variants, in order of preference. The Metal source is only
//! accepted by SDL on the Metal backend; the other backends expect precompiled
//! bytecode (SPIR-V for Vulkan on Windows/Linux).
const ShaderFormatCandidate kShaderCandidates[] = {
    { SDL_GPU_SHADERFORMAT_MSL,   "shader.metal", "Fragment" },
    { SDL_GPU_SHADERFORMAT_SPIRV, "shader.spv",   "main"     },
};

//! Reads the given shader file from the first location that holds it. The
//! contents are returned verbatim: MSL is text and SPIR-V is binary.
std::optional<std::vector<uint8_t>> loadShaderData(const char *fileName) {
    std::vector<std::string> candidates;
    // On macOS SDL_GetBasePath() returns the .app Resources folder, elsewhere
    // it returns the directory of the executable.
    if (const char *base = SDL_GetBasePath()) {
        candidates.emplace_back(std::string(base) + fileName);
    }
    // Revolt data folder (Resources on macOS, <exe>/data on the other ports).
    candidates.push_back(fs_utl::File::getRevoltDataFullPath(fileName));
    // Current working directory, as a last resort.
    candidates.emplace_back(fileName);

    for (const std::string &path : candidates) {
        std::ifstream file(path, std::ios::binary);
        if (file.is_open()) {
            std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)),
                                      std::istreambuf_iterator<char>());
            if (!data.empty()) {
                return data;
            }
        }
    }

    return std::nullopt;
}

}  // namespace

Shader::Shader()
    : m_renderer(nullptr),
      m_device(nullptr),
      m_fragmentShader(nullptr),
      m_renderState(nullptr),
      m_params{},
      m_available(false) {
    m_params.res_x = static_cast<float>(kGameWidth);
    m_params.res_y = static_cast<float>(kGameHeight);
}

Shader::~Shader() {
    shutdown();
}

bool Shader::init(SDL_Renderer *renderer) {
    m_renderer = renderer;

    // The custom shader is only supported by the GPU renderer.
    m_device = SDL_GetGPURendererDevice(renderer);
    if (!m_device) {
        LOG(Log::k_FLG_GFX, "Shader", "init", ("Renderer is not a GPU renderer, CRT shader disabled"))
        return false;
    }

    // Pick the first shipped variant supported by this GPU device: Metal source
    // on macOS, precompiled SPIR-V (Vulkan) on Windows/Linux.
    const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(m_device);
    for (const ShaderFormatCandidate &candidate : kShaderCandidates) {
        if (!(formats & candidate.format)) {
            continue;
        }
        if (!loadShader(candidate.format, candidate.fileName, candidate.entrypoint)) {
            continue;
        }

        m_available = true;
        LOG(Log::k_FLG_GFX, "Shader", "init", ("CRT shader initialised from %s", candidate.fileName))
        return true;
    }

    LOG(Log::k_FLG_GFX, "Shader", "init", ("No supported CRT shader format, shader disabled"))
    return false;
}

bool Shader::loadShader(SDL_GPUShaderFormat format, const char *fileName, const char *entrypoint) {
    std::optional<std::vector<uint8_t>> code = loadShaderData(fileName);
    if (!code) {
        LOG(Log::k_FLG_GFX, "Shader", "loadShader", ("Could not find shader file %s", fileName))
        return false;
    }

    SDL_GPUShaderCreateInfo shaderInfo = {};
    shaderInfo.code = code->data();
    shaderInfo.code_size = code->size();
    shaderInfo.entrypoint = entrypoint;
    shaderInfo.format = format;
    shaderInfo.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    shaderInfo.num_samplers = 1;
    shaderInfo.num_storage_textures = 0;
    shaderInfo.num_storage_buffers = 0;
    shaderInfo.num_uniform_buffers = 1;

    m_fragmentShader = SDL_CreateGPUShader(m_device, &shaderInfo);
    if (!m_fragmentShader) {
        LOG(Log::k_FLG_GFX, "Shader", "loadShader", ("Failed to create fragment shader: %s", SDL_GetError()))
        return false;
    }

    SDL_GPURenderStateCreateInfo stateInfo = {};
    stateInfo.fragment_shader = m_fragmentShader;
    stateInfo.num_sampler_bindings = 0;
    stateInfo.sampler_bindings = nullptr;
    stateInfo.num_storage_textures = 0;
    stateInfo.storage_textures = nullptr;
    stateInfo.num_storage_buffers = 0;
    stateInfo.storage_buffers = nullptr;
    stateInfo.props = 0;

    m_renderState = SDL_CreateGPURenderState(m_renderer, &stateInfo);
    if (!m_renderState) {
        LOG(Log::k_FLG_GFX, "Shader", "loadShader", ("Failed to create render state: %s", SDL_GetError()))
        SDL_ReleaseGPUShader(m_device, m_fragmentShader);
        m_fragmentShader = nullptr;
        return false;
    }

    return true;
}

void Shader::shutdown() {
    if (m_renderState) {
        SDL_DestroyGPURenderState(m_renderState);
        m_renderState = nullptr;
    }

    if (m_fragmentShader && m_device) {
        SDL_ReleaseGPUShader(m_device, m_fragmentShader);
        m_fragmentShader = nullptr;
    }

    m_available = false;
    m_device = nullptr;
    m_renderer = nullptr;
}

void Shader::setUniforms(const SDL_FRect &outputRect, int screenWidth, int screenHeight) {
    if (!m_available || !m_renderState) {
        return;
    }

    m_params.trg_x = outputRect.x;
    m_params.trg_y = outputRect.y;
    m_params.trg_w = outputRect.w;
    m_params.trg_h = outputRect.h;
    m_params.scr_w = static_cast<float>(screenWidth);
    m_params.scr_h = static_cast<float>(screenHeight);

    SDL_SetGPURenderStateFragmentUniforms(m_renderState, 0, &m_params, sizeof(m_params));
}

void Shader::enable() const {
    if (!m_available || !m_renderState || !m_renderer) {
        return;
    }

    SDL_SetGPURenderState(m_renderer, m_renderState);
}

void Shader::disable() const {
    if (!m_renderer) {
        return;
    }

    SDL_SetGPURenderState(m_renderer, nullptr);
}

}
