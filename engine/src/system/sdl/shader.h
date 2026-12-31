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

#ifndef SDL_SHADER_H
#define SDL_SHADER_H

#include <SDL3/SDL.h>

namespace fs_eng {

/*!
 * \brief Parameters passed to the CRT fragment shader.
 *
 * The layout must match the `Params` struct declared in resources/shaders/
 * shader.metal exactly.
 */
struct Params {
    float trg_x;    //!< Target rectangle X position on screen (pixels)
    float trg_y;    //!< Target rectangle Y position on screen (pixels)
    float trg_w;    //!< Target rectangle width on screen (pixels)
    float trg_h;    //!< Target rectangle height on screen (pixels)
    float scr_w;    //!< Screen width (pixels)
    float scr_h;    //!< Screen height (pixels)
    float res_x;    //!< Emulated resolution X (320)
    float res_y;    //!< Emulated resolution Y (200)
};

/*!
 * \brief Thin wrapper around a custom SDL GPU render state running the CRT
 * fragment shader.
 *
 * The shader can only be used with a GPU renderer. Two variants are shipped:
 * the Metal Shading Language source (shader.metal) used on macOS and the
 * precompiled SPIR-V bytecode (shader.spv) used by the Vulkan backend on
 * Windows and Linux. init() picks whichever variant the GPU device supports;
 * when none is available it fails and the system falls back to a plain
 * integer/linear scaled presentation.
 */
class Shader {
public:
    Shader();
    ~Shader();

    //! Tries to load and compile the CRT shader for the given renderer.
    //! \return True if the shader is ready to be used.
    bool init(SDL_Renderer *renderer);

    //! Releases all the GPU resources held by the shader.
    void shutdown();

    //! Updates the shader parameters for the next draw.
    void setUniforms(const SDL_FRect &outputRect, int screenWidth, int screenHeight);

    //! Activates the custom CRT render state for subsequent draws.
    void enable() const;

    //! Restores the default render state.
    void disable() const;

    //! Returns true if the shader was successfully initialised.
    bool isAvailable() const { return m_available; }

private:
    //! Loads the given shader file from disk and creates the GPU shader/state.
    bool loadShader(SDL_GPUShaderFormat format, const char *fileName, const char *entrypoint);

    SDL_Renderer *m_renderer;
    SDL_GPUDevice *m_device;
    SDL_GPUShader *m_fragmentShader;
    SDL_GPURenderState *m_renderState;
    Params m_params;
    bool m_available;
};

}

#endif  // SDL_SHADER_H
