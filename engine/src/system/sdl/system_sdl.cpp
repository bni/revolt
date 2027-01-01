/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "system_sdl.h"

#include <SDL3_image/SDL_image.h>

#ifdef HAVE_SDL_MIXER

#include "mixer/sdlmixeraudio.h"

#endif // HAVE_SDL_MIXER

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include "utf8.h"

#include "fs-engine/appcontext.h"
#include "fs-engine/config.h"
#include "fs-engine/sound/audio.h"
#include "fs-utils/common.h"
#include "fs-utils/io/file.h"
#include "fs-utils/log/log.h"
#include "fstexture_sdl.h"

namespace fs_eng {

const int SystemSDL::kCursorWidth = 32;

namespace {
// The authentic mouse cursors are the original hpointer.tab / hpointer.dat
// sprite pair: six 32x32 sprites stored as one mask byte plus four bitplanes
// per 8-pixel run (the same format as hspr-0.dat). Each slot is preceded by an
// 8-pixel header row that the original engine skips in
// ApSpriteSetup_ForceHeight (offset + 0x14, height forced to 32).

// Tab entry index inside hpointer.tab for each pointer type. The original
// game's change_mouse_pointer() selects these sprites directly.
enum CursorSprite : int {
    kCursorSpriteYellow = 1,    // yellow pointer (left half of the screen)
    kCursorSpriteWhite = 2,     // default / menu pointer
    kCursorSpriteHand = 4,      // weapon pickup
    kCursorSpriteTarget = 5,    // target not yet in range
    kCursorSpriteTargetRed = 6  // target in range
};

// Palette the original pointer sprites are drawn with. They only use indices
// 0 (black), 4 (grey), 6 (dark red), 11 (yellow), 12 (white) and 14 (red);
// hpal02 is the original palette that reproduces those exact colours.
const char *kCursorPaletteFile = "hpal02.dat";

// The menu pointer is not part of hpointer: the original menu_select() points
// mouse_sprite at menu sprite 63 (m_sprites + 0x17a) and, unlike every other
// menu sprite, does not double its size. It is a small green arrow whose tip
// sits at its top-left corner, drawn with the menu palette (mselect.pal).
const int kMenuCursorSprite = 0x17a / 6;
const char *kMenuCursorPaletteFile = "mselect.pal";

inline uint8_t expand6bit(uint8_t value) {
    return static_cast<uint8_t>((value << 2) | (value >> 4));
}
}  // namespace

SystemSDL::SystemSDL() {
    keyModState_ = 0;

    pCursorTexture_ = nullptr;
    pWindow_ = nullptr;
    pRenderer_ = nullptr;
    pGameTexture_ = nullptr;
    viewportRect_ = {0, 0, 0, 0};
    nativeAspectRatio_ = false;
    gameHeight_ = kScreenHeight;
    gameWidth_ = kScreenWidth;
}

SystemSDL::~SystemSDL() {
    if (pCursorTexture_) {
        SDL_DestroyTexture(pCursorTexture_);
        pCursorTexture_ = nullptr;
    }

    if (audio_) {
        audio_->quit();
    }

    // Release the GPU render state/shader before the renderer and device.
    shader_.reset();

    if (pGameTexture_) {
        SDL_DestroyTexture(pGameTexture_);
        pGameTexture_ = nullptr;
    }

    if (pRenderer_) {
        SDL_DestroyRenderer(pRenderer_);
        pRenderer_ = nullptr;
    }

    if (pGpuDevice_) {
        SDL_DestroyGPUDevice(pGpuDevice_);
        pGpuDevice_ = nullptr;
    }

    if (pWindow_) {
        SDL_DestroyWindow( pWindow_ );
        pWindow_ = nullptr;
    }

    SDL_Quit();
}

void SystemSDL::initialize(bool fullscreen) {
    LOG(Log::k_FLG_INFO, "SystemSDL", "initialize", ("initializing System SDL"))

    fullscreen_ = fullscreen;

    if (!SDL_Init( SDL_INIT_VIDEO )) {
        throw InitializationFailedException(std::format("Critical error, SDL could not be initialized! SDL Error :  {}", SDL_GetError()));
    }

    pWindow_ = createWindow();

    if (pWindow_ == nullptr) {
        throw InitializationFailedException(std::format("Critical error, SDL could not be initialized! SDL Error :  {}", SDL_GetError()));
    }

    // Prefer the GPU renderer: it is the only one able to run the custom CRT
    // shader used to present the 320x200 intro/menu screens. We ship Metal
    // source (macOS) and precompiled SPIR-V (Vulkan on Windows/Linux); SDL
    // picks a backend supporting one of them. When it cannot be created, fall
    // back to the regular renderer and the integer/linear scaling presentation.
    pRenderer_ = nullptr;
    pGpuDevice_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
    if (pGpuDevice_ != nullptr) {
        FSINFO(Log::k_FLG_GFX, "SystemSDL", "initialize", ("GPU device created with the %s backend", SDL_GetGPUDeviceDriver(pGpuDevice_)))
        pRenderer_ = SDL_CreateGPURenderer(pGpuDevice_, pWindow_);
        if (pRenderer_ == nullptr) {
            FSERR(Log::k_FLG_GFX, "SystemSDL", "initialize", ("Could not create the GPU renderer, falling back: %s", SDL_GetError()))
            SDL_DestroyGPUDevice(pGpuDevice_);
            pGpuDevice_ = nullptr;
        }
    } else {
        FSINFO(Log::k_FLG_GFX, "SystemSDL", "initialize", ("Could not create a GPU device (no MSL/SPIR-V backend), falling back: %s", SDL_GetError()))
    }
    if (pRenderer_ == nullptr) {
        pRenderer_ = SDL_CreateRenderer(pWindow_, nullptr);
    }
    if (pRenderer_ == nullptr) {
        throw InitializationFailedException(std::format("Critical error, SDL could not be initialized! SDL Error :  {}", SDL_GetError()));
    }
    SDL_SetRenderVSync(pRenderer_, 1);

    // Initialise the CRT shader. When the renderer is not a GPU renderer (or
    // the shader is missing) this fails gracefully and the menus are scaled
    // with the plain integer/linear fallback instead.
    shader_ = std::make_unique<Shader>();
    if (!shader_->init(pRenderer_)) {
        FSINFO(Log::k_FLG_GFX, "SystemSDL", "initialize", ("CRT shader unavailable, using scaled presentation for menus"))
    }

    // initialize the screen to black
    SDL_SetRenderDrawColor(pRenderer_, 0, 0, 0, 255);
    SDL_RenderClear(pRenderer_);

    // Create offscreen game texture and calculate viewport
    calculateGameViewport();
    recreateGameTexture();

    SDL_SetWindowResizable(pWindow_, false);

    if (!loadCursorSprites()) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "initialize", ("Could not load the cursor sprites, using the default SDL cursor"))
    } else {
        SDL_HideCursor();
    }
    // At first the cursor is hidden
    hideCursor();
    useMenuCursor();

    // Audio initialization
#ifdef HAVE_SDL_MIXER
    audio_ = std::make_unique<SdlMixerAudio>();
#else
    audio_ = std::make_unique<DefaultAudio>();
#endif

    if (!audio_->init()) {
        FSINFO(Log::k_FLG_SND, "SystemSDL", "Init", ("Couldn't initialize Sound System : no sound will be played."))
    }

    // Be sure that we don't receive unusefull text events
    // TextInput are activated when user clicks in a textfield
    SDL_StopTextInput(pWindow_);
}

SDL_Window * SystemSDL::createWindow() {
    // Create the window hidden and reveal it from showWindow() once the
    // original data folder is known (a native folder dialog may be shown
    // first). Creating it without the fullscreen flag and applying fullscreen
    // explicitly on reveal is more reliable on macOS, where a window created
    // fullscreen before the data dialog can end up as a regular window.
    return SDL_CreateWindow("Revolt",
                            kScreenWidth * 2, kScreenWidth * 3 / 2,
                            SDL_WINDOW_HIDDEN);
}

void SystemSDL::showWindow() {
    if (pWindow_ == nullptr) {
        return;
    }

    SDL_ShowWindow(pWindow_);
    if (fullscreen_) {
        SDL_SetWindowFullscreen(pWindow_, true);
    }
    // Block until the map/fullscreen changes have been processed so the window
    // is actually visible in the expected state. (macOS needs SDL_SyncWindow.)
    SDL_SyncWindow(pWindow_);
    SDL_RaiseWindow(pWindow_);

    // The viewport was computed for the hidden windowed size; adapt it to the
    // final (possibly fullscreen) size now that it is known.
    syncViewportToWindow();
}

void SystemSDL::showError(const char *errorMsg) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
                                "Error",
                                errorMsg,
                                pWindow_);
    FSERR(Log::k_FLG_IO, "SystemSDL", "showError", ("%s", errorMsg));
}

std::optional<std::string> SystemSDL::pickFolder(const char *defaultLocation) {
    // SDL_ShowOpenFolderDialog is asynchronous: it returns immediately and the
    // result is delivered to a callback that may run on another thread. Share
    // the outcome through a mutex-protected state and keep pumping events until
    // the answer arrives (the XDG-portal backend needs the event loop to run).
    struct DialogState {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        std::string path;
    } state;

    SDL_ShowOpenFolderDialog(
        [](void *userdata, const char * const *filelist, int /*filter*/) {
            auto *dialog = static_cast<DialogState *>(userdata);
            std::lock_guard<std::mutex> lock(dialog->mutex);
            if (filelist != nullptr && filelist[0] != nullptr) {
                dialog->path = filelist[0];
            }
            dialog->done = true;
            dialog->cv.notify_all();
        },
        &state, pWindow_, defaultLocation, false);

    std::unique_lock<std::mutex> lock(state.mutex);
    while (!state.done) {
        state.cv.wait_for(lock, std::chrono::milliseconds(16),
                          [&state] { return state.done; });
        lock.unlock();
        SDL_PumpEvents();
        lock.lock();
    }

    if (state.path.empty()) {
        return std::nullopt;
    }
    return state.path;
}

/*!
 * Clear the screen with the black color.
 * @return True if ok.
 */
bool SystemSDL::clearScreen() {
    SDL_SetRenderDrawColor(pRenderer_, 0x00, 0x00, 0x00, 0xFF);
    return SDL_RenderClear(pRenderer_);
}

void SystemSDL::updateScreen() {
    // The window may have been resized (fullscreen transition, user resize)
    // since the viewport was computed; keep it in sync before drawing.
    syncViewportToWindow();

    if (cursor_visible_) {
        SDL_FRect dst;

        dst.x = static_cast<float>(cursor_x_ - cursor_hs_x_ * cursor_scale_);
        dst.y = static_cast<float>(cursor_y_ - cursor_hs_y_ * cursor_scale_);
        dst.w = static_cast<float>(cursor_rect_.w * cursor_scale_);
        dst.h = static_cast<float>(cursor_rect_.h * cursor_scale_);

        SDL_FRect srcRect { static_cast<float>(cursor_rect_.x), static_cast<float>(cursor_rect_.y),
                            static_cast<float>(cursor_rect_.w), static_cast<float>(cursor_rect_.h) };
        SDL_RenderTexture( pRenderer_, pCursorTexture_, &srcRect, &dst );
        update_cursor_ = false;
    }

    // Switch to the screen, clear to black (fills letterbox borders), then
    // blit the game texture stretched to the 4:3 viewport.
    SDL_SetRenderTarget(pRenderer_, nullptr);
    SDL_SetRenderDrawColor(pRenderer_, 0, 0, 0, 255);
    SDL_RenderClear(pRenderer_);
    SDL_FRect viewport {
        static_cast<float>(viewportRect_.x), static_cast<float>(viewportRect_.y),
        static_cast<float>(viewportRect_.w), static_cast<float>(viewportRect_.h) };

    // The CRT shader presents the 320x200 intro/menu screens; the in-game
    // (native aspect) viewport is always drawn without it.
    const bool useCrtShader = !nativeAspectRatio_ && shader_ && shader_->isAvailable();
    if (!nativeAspectRatio_) {
        // The shader does its own filtering, so keep the source crisp for it.
        // The fallback uses nearest for the integer upscale and linear when the
        // window is too small for even 1x and the 4:3 rect is scaled to fit.
        const bool linear = !useCrtShader && menuLinearScale_;
        SDL_SetTextureScaleMode(pGameTexture_,
                                linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    }
    if (useCrtShader) {
        int winW = 0, winH = 0;
        SDL_GetWindowSize(pWindow_, &winW, &winH);
        shader_->setUniforms(viewport, winW, winH);
        shader_->enable();
    }

    SDL_RenderTexture(pRenderer_, pGameTexture_, nullptr, &viewport);

    if (useCrtShader) {
        shader_->disable();
    }

    // A screenshot requested this frame is taken from the presented window
    // content (so it includes the CRT shader and the cursor), before it is
    // swapped to the front buffer.
    if (screenshotRequested_) {
        screenshotRequested_ = false;
        saveScreenshot(viewportRect_);
    }

    SDL_RenderPresent(pRenderer_);

    // Restore game texture as render target for the next frame
    SDL_SetRenderTarget(pRenderer_, pGameTexture_);
}

bool SystemSDL::resetRenderTarget() {
    // Restore to the game texture (not the screen), so all rendering
    // continues into the offscreen buffer
    if (!SDL_SetRenderTarget(pRenderer_, pGameTexture_)) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "resetRenderTarget", ("Critical error, Could not reset target texture! SDL Error : %s", SDL_GetError()))
        return false;
    }

    return true;
}

void SystemSDL::calculateGameViewport() {
    int winW, winH;
    SDL_GetWindowSize(pWindow_, &winW, &winH);

    if (nativeAspectRatio_) {
        // Gameplay: use the largest integer scale N where N*640 <= winW and N*400 <= winH.
        // Expand the game texture to fill the full window in both directions:
        // gameWidth = winW / N, gameHeight = winH / N (both >= their respective kScreen* minimums).
        int n = g_Ctx.getScaleFactor();
        if (n <= 0) {
            bool isFullscreen = (SDL_GetWindowFlags(pWindow_) & SDL_WINDOW_FULLSCREEN) != 0;
            if (isFullscreen) {
                // Default to ~2x at 1440p: use 1.5x native resolution as base unit
                // (960×600), yielding n=1 at 720p/1080p, n=2 at 1440p, n=3 at 4K.
                n = std::min(winW / (kScreenWidth * 3 / 2),
                             winH / (kScreenHeight * 3 / 2));
            } else {
                n = 2; // Default 2x scale in windowed mode
            }
        }
        if (n < 1) n = 1;
        // Never scale beyond what keeps the in-game UI fully on screen: at
        // high scales the game texture (winW/n x winH/n) would become smaller
        // than the fixed HUD column and clip it.
        int maxScale = getMaxGameScale();
        if (n > maxScale) n = maxScale;
        gameScale_ = n;
        gameWidth_  = winW / n;
        gameHeight_ = winH / n;
        viewportRect_ = {0, 0, n * gameWidth_, n * gameHeight_};
    } else {
        // Menus/intro: the original 320x200 screens. They were displayed on a
        // 4:3 monitor, i.e. with a 1:1.2 pixel aspect ratio, so present them
        // centred in the largest 4:3 area of the window rather than 1:1 in the
        // upper-left corner. The 4:3 equivalent of 320x200 is 320x240.
        gameWidth_  = kMenuWidth;
        gameHeight_ = kMenuHeight;

        const int aspectW = kMenuWidth;              // 320
        const int aspectH = kMenuWidth * 3 / 4;      // 240 (4:3)

        int outW, outH;
        const bool shaderAvailable = shader_ && shader_->isAvailable();
        if (shaderAvailable) {
            // The CRT shader does its own filtering/scaling, so it can fill
            // the exact 4:3 area of the window.
            if (winW * aspectH >= winH * aspectW) {
                outH = winH;
                outW = winH * aspectW / aspectH;
            } else {
                outW = winW;
                outH = winW * aspectH / aspectW;
            }
            menuLinearScale_ = false;
        } else {
            // Fallback: prefer a pixel-perfect integer upscale of the 320x240
            // (4:3) grid. If even 1x does not fit, use linear scaling instead.
            const int n = std::min(winW / aspectW, winH / aspectH);
            if (n >= 1) {
                outW = aspectW * n;
                outH = aspectH * n;
                menuLinearScale_ = false;
            } else {
                if (winW * aspectH >= winH * aspectW) {
                    outH = winH;
                    outW = winH * aspectW / aspectH;
                } else {
                    outW = winW;
                    outH = winW * aspectH / aspectW;
                }
                menuLinearScale_ = true;
            }
        }
        viewportRect_ = {(winW - outW) / 2, (winH - outH) / 2, outW, outH};
    }

    viewportWindowWidth_ = winW;
    viewportWindowHeight_ = winH;
}

void SystemSDL::syncViewportToWindow() {
    if (pWindow_ == nullptr) {
        return;
    }

    int winW, winH;
    SDL_GetWindowSize(pWindow_, &winW, &winH);
    if (winW == viewportWindowWidth_ && winH == viewportWindowHeight_) {
        return;
    }

    int oldGameWidth = gameWidth_;
    int oldGameHeight = gameHeight_;
    calculateGameViewport();
    if (gameWidth_ != oldGameWidth || gameHeight_ != oldGameHeight) {
        recreateGameTexture();
    }
}

void SystemSDL::recreateGameTexture() {
    if (pGameTexture_) {
        SDL_DestroyTexture(pGameTexture_);
        pGameTexture_ = nullptr;
    }
    pGameTexture_ = SDL_CreateTexture(pRenderer_, SDL_PIXELFORMAT_RGBA8888,
                                      SDL_TEXTUREACCESS_TARGET,
                                      gameWidth_, gameHeight_);
    if (pGameTexture_ == nullptr) {
        throw InitializationFailedException(std::format("Critical error, could not create game texture! SDL Error: {}", SDL_GetError()));
    }
    SDL_SetTextureScaleMode(pGameTexture_, SDL_SCALEMODE_NEAREST);
    SDL_SetRenderTarget(pRenderer_, pGameTexture_);
}

bool SystemSDL::saveScreenshot(const SDL_Rect &viewport) {
    fs::path folder;
    if (!fs_utl::File::getOrCreateScreenshotFolder(folder)) {
        FSERR(Log::k_FLG_IO, "SystemSDL", "saveScreenshot", ("Could not create the screenshots folder"))
        return false;
    }

    // Local timestamp down to the millisecond, e.g. 2026-02-14_09.31.07.482.
    // Dots are used as the time separator so the name is valid on every
    // platform (Windows forbids ':').
    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()) % 1000;
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    std::string filename = std::format(
        "{:04d}-{:02d}-{:02d}_{:02d}.{:02d}.{:02d}.{:03d}.png",
        tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
        tm.tm_hour, tm.tm_min, tm.tm_sec, static_cast<int>(ms.count()));

    const fs::path filePath = folder / filename;

    // Read back the window render target: this holds the fully presented frame
    // (game/menu, cursor and CRT effect). The viewport is reset first so the
    // read is not clipped to a sub-area (e.g. left over by the minimap
    // renderer); the crop rect then selects the game area, excluding the black
    // letterbox borders.
    SDL_SetRenderViewport(pRenderer_, nullptr);
    SDL_Surface *surface = SDL_RenderReadPixels(pRenderer_, &viewport);
    if (surface == nullptr) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "saveScreenshot", ("Could not read the frame pixels: %s", SDL_GetError()))
        return false;
    }

    const bool saved = IMG_SavePNG(surface, filePath.string().c_str());
    SDL_DestroySurface(surface);

    if (!saved) {
        FSERR(Log::k_FLG_IO, "SystemSDL", "saveScreenshot", ("Could not save screenshot %s: %s", filePath.string().c_str(), SDL_GetError()))
        return false;
    }

    FSINFO(Log::k_FLG_IO, "SystemSDL", "saveScreenshot", ("Screenshot saved to %s", filePath.string().c_str()))
    return true;
}

void SystemSDL::setMinGameViewport(int width, int height) {
    minGameWidth_ = width;
    minGameHeight_ = height;
}

int SystemSDL::getMaxGameScale() const {
    if (minGameWidth_ <= 0 || minGameHeight_ <= 0) {
        // No minimum area declared: fall back to the absolute cap.
        return kMaxGameScale;
    }

    int winW, winH;
    SDL_GetWindowSize(pWindow_, &winW, &winH);
    // Largest integer scale whose resulting game area still contains the
    // minimum viewport (the in-game HUD) in both directions, never above the
    // absolute cap.
    int byWidth = winW / minGameWidth_;
    int byHeight = winH / minGameHeight_;
    return std::clamp(std::min(byWidth, byHeight), 1, kMaxGameScale);
}

void SystemSDL::setNativeAspectRatio(bool native) {
    int oldGameWidth  = gameWidth_;
    int oldGameHeight = gameHeight_;
    nativeAspectRatio_ = native;
    calculateGameViewport();
    if (gameWidth_ != oldGameWidth || gameHeight_ != oldGameHeight) {
        recreateGameTexture();
    }
}

Point2D SystemSDL::windowToGame(int x, int y) const {
    if (viewportRect_.w == 0 || viewportRect_.h == 0) {
        return {x, y};
    }
    int gx = (x - viewportRect_.x) * gameWidth_  / viewportRect_.w;
    int gy = (y - viewportRect_.y) * gameHeight_ / viewportRect_.h;
    gx = std::clamp(gx, 0, gameWidth_  - 1);
    gy = std::clamp(gy, 0, gameHeight_ - 1);
    return {gx, gy};
}

/*!
 * Set the viewport
 * @param x Origin of the viewport on the screen
 * @param y Origin of the viewport on the screen
 * @param width Width of the viewport
 * @param height Height of the viewport
 * @return True if setting the viewport is ok
 */
bool SystemSDL::setViewport(int x, int y, int width, int height) {
    SDL_Rect rect {x, y, width, height};
    if (!SDL_SetRenderViewport(pRenderer_, &rect)) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "setViewport", ("Critical error, Could not set viewport! SDL Error : %s", SDL_GetError()))
        return false;
    }

    return true;
}
    
/*!
 * Reset the viewport to the default one
 * @return True if ok
 */
bool SystemSDL::resetViewport() {
    if (!SDL_SetRenderViewport(pRenderer_, nullptr)) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "resetViewport", ("Critical error, Could not reset viewport! SDL Error : %s", SDL_GetError()))
        return false;
    }

    return true;
}

/*!
 * Using the key code parameter, verify if the given key is a function key (ie
 * a not printable key) returns the corresponding entry in the KeyFunc enumeration.
 * \returns If key code is not a function key, returns KEY_UNKNOWN.
 */
void SystemSDL::fillKeyEvent(SDL_Keycode keyCode, SDL_Scancode scancode, int keyMods, FS_Event &evtOut) {
    evtOut.type = EVT_KEY_DOWN;
    FS_Key key;
    key.keyCode = kKeyCode_Unknown;
    // The physical top-left key is matched by scancode: its character depends on
    // the keyboard layout (`, ~, §, ±, ^, ², º, \, ...) so the layout-dependent
    // keycode cannot identify it reliably (and some layouts make it a dead key).
    if (scancode == SDL_SCANCODE_GRAVE) {
        key.keyCode = kKeyCode_Grave;
        evtOut.key.key = key;
        evtOut.key.keyMods = keyMods;
        return;
    }
    // Function keys are matched by scancode as well: the OS can remap their
    // keycode (macOS reports the top row as media keys unless Fn is held), while
    // the physical scancode stays F1..F12. This keeps F1-F8 (inventory
    // selection) and the other function-key shortcuts reliable on every
    // platform and keyboard layout.
    if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12) {
        key.keyCode = static_cast<FS_KeyCode>(kKeyCode_F1 + (scancode - SDL_SCANCODE_F1));
        evtOut.key.key = key;
        evtOut.key.keyMods = keyMods;
        return;
    }
    switch(keyCode) {
        case SDLK_ESCAPE: key.keyCode = kKeyCode_Escape; break;
        case SDLK_BACKSPACE: key.keyCode = kKeyCode_Backspace;break;
        case SDLK_SPACE: key.keyCode = kKeyCode_Space;break;
        case SDLK_RETURN: key.keyCode = kKeyCode_Return; break;
        case SDLK_DELETE: key.keyCode = kKeyCode_Delete;break;
        case SDLK_UP: key.keyCode = kKeyCode_Up;break;
        case SDLK_DOWN: key.keyCode = kKeyCode_Down;break;
        case SDLK_RIGHT: key.keyCode = kKeyCode_Right;break;
        case SDLK_LEFT: key.keyCode = kKeyCode_Left;break;
        case SDLK_INSERT: key.keyCode = kKeyCode_Insert;break;
        case SDLK_HOME: key.keyCode = kKeyCode_Home;break;
        case SDLK_END: key.keyCode = kKeyCode_End;break;
        case SDLK_PAGEUP: key.keyCode = kKeyCode_PageUp;break;
        case SDLK_PAGEDOWN: key.keyCode = kKeyCode_PageDown;break;
        case SDLK_F1: case SDLK_F2: case SDLK_F3: case SDLK_F4:
        case SDLK_F5: case SDLK_F6: case SDLK_F7: case SDLK_F8:
        case SDLK_F9: case SDLK_F10: case SDLK_F11: case SDLK_F12:
            key.keyCode = static_cast < FS_KeyCode > (kKeyCode_F1 + (keyCode - SDLK_F1));
            break;
        case SDLK_0:case SDLK_1:case SDLK_2:case SDLK_3:case SDLK_4:
            key.keyCode = static_cast < FS_KeyCode > (kKeyCode_0 + (keyCode - SDLK_0));
            break;
        case SDLK_A: case SDLK_B: case SDLK_C: case SDLK_D: case SDLK_E:
        case SDLK_F: case SDLK_G: case SDLK_H: case SDLK_I: case SDLK_J:
        case SDLK_K: case SDLK_L: case SDLK_M: case SDLK_N: case SDLK_O:
        case SDLK_P: case SDLK_Q: case SDLK_R: case SDLK_S: case SDLK_T:
        case SDLK_U: case SDLK_V: case SDLK_W: case SDLK_X: case SDLK_Y:
        case SDLK_Z:
            key.keyCode = static_cast < FS_KeyCode > (kKeyCode_A + (keyCode - SDLK_A));
            break;
        case SDLK_TAB: key.keyCode = kKeyCode_Tab; break;
        case SDLK_KP_PLUS: key.keyCode = kKeyCode_Plus; break;
        case SDLK_KP_MINUS: key.keyCode = kKeyCode_Minus; break;
        default:
            // unused key
            break;
    }

    evtOut.key.key = key;
    evtOut.key.keyMods = keyMods;
}

//! Pumps an event from the event queue
/*!
 * Watch the event queue and dispatch events.
 * - keyboard events : when a modifier key is pressed,
 * the system does not dispatch the event to the application:
 * it stores the key state and then passes the complete state
 * when a regular key is pressed. So that the application knows
 * if multiple modifier keys are pressed at the same time (ie Ctrl/Shift)
 */
bool SystemSDL::pumpEvents(FS_Event &evtOut) {
    SDL_Event evtIn;

    evtOut.type = EVT_NONE;

    if (SDL_PollEvent(&evtIn)) {
        switch (evtIn.type) {
        case SDL_EVENT_QUIT:
            evtOut.quit.type = EVT_QUIT;
            break;
        case SDL_EVENT_TEXT_INPUT:
            {
            evtOut.key.type = EVT_KEY_DOWN;
            evtOut.key.key.keyCode = kKeyCode_Text;
            // ensure we have only one character in the event as SDL_EVENT_TEXT_INPUT can have a long text
            // which should not be the case in our game
            std::string text(evtIn.text.text);
            char *w = text.data();
            evtOut.key.key.codePoint = utf8::next(w, text.data() + text.size());
            evtOut.key.keyMods = keyModState_;
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            {
            // Q is the screenshot shortcut: flag the frame so that it is
            // captured by the next updateScreen(), and do not forward the
            // event to the game.
            if (evtIn.key.key == SDLK_Q) {
                if (!evtIn.key.repeat) {
                    screenshotRequested_ = true;
                }
                break;
            }
            // Check if key pressed is a modifier
            switch(evtIn.key.key) {
                case SDLK_RSHIFT:
                    keyModState_ = keyModState_ | KMD_RSHIFT;
                    break;
                case SDLK_LSHIFT:
                    keyModState_ = keyModState_ | KMD_LSHIFT;
                    break;
                case SDLK_RCTRL:
                    keyModState_ = keyModState_ | KMD_RCTRL;
                    break;
                case SDLK_LCTRL:
                    keyModState_ = keyModState_ | KMD_LCTRL;
                    break;
                case SDLK_RALT:
                    keyModState_ = keyModState_ | KMD_RALT;
                    break;
                case SDLK_LALT:
                    keyModState_ = keyModState_ | KMD_LALT;
                    break;
                default:
                    // We pass the event only if it's not a allowed modifier key
                    // Plus, the application receives event only when key is pressed
                    // not released.
                    fillKeyEvent(evtIn.key.key, evtIn.key.scancode, keyModState_, evtOut);
                    break;
                } // end switch
            } // end case SDL_EVENT_KEY_DOWN
            break;
        case SDL_EVENT_KEY_UP:
            {
            switch(evtIn.key.key) {
                case SDLK_RSHIFT:
                    keyModState_ = keyModState_ & ~KMD_RSHIFT;
                    break;
                case SDLK_LSHIFT:
                    keyModState_ = keyModState_ & ~KMD_LSHIFT;
                    break;
                case SDLK_RCTRL:
                    keyModState_ = keyModState_ & ~KMD_RCTRL;
                    if (!(keyModState_ & KMD_CTRL)) {
                        evtOut.key.type = EVT_KEY_UP;
                        evtOut.key.key.keyCode = kKeyCode_Ctrl;
                        evtOut.key.keyMods = keyModState_;
                    }
                    break;
                case SDLK_LCTRL:
                    keyModState_ = keyModState_ & ~KMD_LCTRL;
                    if (!(keyModState_ & KMD_CTRL)) {
                        evtOut.key.type = EVT_KEY_UP;
                        evtOut.key.key.keyCode = kKeyCode_Ctrl;
                        evtOut.key.keyMods = keyModState_;
                    }
                    break;
                case SDLK_RALT:
                    keyModState_ = keyModState_ & ~KMD_RALT;
                    break;
                case SDLK_LALT:
                    keyModState_ = keyModState_ & ~KMD_LALT;
                    break;
                default:
                    fillKeyEvent(evtIn.key.key, evtIn.key.scancode, keyModState_, evtOut);
                    evtOut.type = EVT_KEY_UP;
                    break;
            }
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            {
            Point2D p = windowToGame(static_cast<int>(evtIn.button.x), static_cast<int>(evtIn.button.y));
            evtOut.button.type = EVT_MSE_UP;
            evtOut.button.x = p.x;
            evtOut.button.y = cursor_y_ = p.y;
            evtOut.button.button = evtIn.button.button;
            evtOut.button.keyMods = keyModState_;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            {
            Point2D p = windowToGame(static_cast<int>(evtIn.button.x), static_cast<int>(evtIn.button.y));
            evtOut.button.type = EVT_MSE_DOWN;
            evtOut.button.x = p.x;
            evtOut.button.y = cursor_y_ = p.y;
            evtOut.button.button = evtIn.button.button;
            evtOut.button.keyMods = keyModState_;
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            {
            update_cursor_ = true;
            evtOut.motion.type = EVT_MSE_MOTION;
            evtOut.motion.state = static_cast<uint32_t>(evtIn.motion.state);
            evtOut.motion.keyMods = keyModState_;
            if (SDL_GetWindowRelativeMouseMode(pWindow_)) {
                // In relative mode: report a fake absolute position = centre +
                // scaled delta.  The game code computes delta as (point -
                // last_motion_), and last_motion_ is reset to centre after each
                // panning step, so this transparently delivers the raw delta
                // without any screen-edge or Dock friction.
                // Store the untruncated float deltas so the game can use them
                // with a sub-pixel accumulator for perfectly smooth scrolling.
                float scaleX = viewportRect_.w > 0
                    ? (float)gameWidth_  / (float)viewportRect_.w : 1.0f;
                float scaleY = viewportRect_.h > 0
                    ? (float)gameHeight_ / (float)viewportRect_.h : 1.0f;
                lastRelX_ = evtIn.motion.xrel * scaleX;
                lastRelY_ = evtIn.motion.yrel * scaleY;
                evtOut.motion.x = gameWidth_  / 2 + (int)lastRelX_;
                evtOut.motion.y = gameHeight_ / 2 + (int)lastRelY_;
            } else {
                lastRelX_ = 0.0f;
                lastRelY_ = 0.0f;
                Point2D p = windowToGame(static_cast<int>(evtIn.motion.x), static_cast<int>(evtIn.motion.y));
                evtOut.motion.x = cursor_x_ = p.x;
                evtOut.motion.y = cursor_y_ = p.y;
            }
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            {
            Point2D p = windowToGame(static_cast<int>(evtIn.wheel.mouse_x),
                                     static_cast<int>(evtIn.wheel.mouse_y));
            evtOut.wheel.type = EVT_MSE_WHEEL;
            evtOut.wheel.x = p.x;
            evtOut.wheel.y = p.y;
            // SDL reports positive Y as scrolling away from the user (wheel up).
            evtOut.wheel.scrollY = evtIn.wheel.y;
            evtOut.wheel.keyMods = keyModState_;
            }
            break;
        default:
            break;
        }
    }

    return evtOut.type != EVT_NONE;
}

void SystemSDL::delay(uint32_t msec) {
    SDL_Delay(msec);
}

uint32_t SystemSDL::getTicks() {
    return static_cast<uint32_t>(SDL_GetTicks());
}

bool like(int a, int b) {
    return a == b || a == b - 1 || a == b + 1;
}

/*!
 * Draw a point on the screen at given position
 * @param position 
 * @param color 
 */
/*!
 * Sets the color used by the drawing primitives.
 * The colors coming from the game palettes have no meaningful alpha value
 * (it is usually 0), and SDL3 multiplies the draw color by its alpha, so a
 * primitive drawn with such a color would be invisible on accelerated
 * renderers. The game primitives are always opaque (SDL2 ignored the alpha
 * channel), so the alpha is forced here.
 * @param color The color to use
 */
void SystemSDL::setDrawColor(FSColor color) {
    SDL_SetRenderDrawColor(pRenderer_, color.r, color.g, color.b, 0xFF);
}

void SystemSDL::drawPoint (Point2D position, FSColor color) {
    setDrawColor(color);
    SDL_RenderPoint(pRenderer_, static_cast<float>(position.x), static_cast<float>(position.y));
}

/*!
 * Draw a vertical line with given length and color
 * @param start The starting point of the line
 * @param length The length of the line
 * @param color Color of the line
 */
void SystemSDL::drawVLine(Point2D start, int length, FSColor color) {
    setDrawColor(color);
    SDL_RenderLine( pRenderer_, static_cast<float>(start.x), static_cast<float>(start.y),
                    static_cast<float>(start.x), static_cast<float>(start.y + length) );
}

/*!
 * Draw a horizontal line with given length and color
 * @param start The starting point of the line
 * @param length The length of the line
 * @param color Color of the line
 */
void SystemSDL::drawHLine(Point2D start, int length, FSColor color) {
    setDrawColor(color);
    SDL_RenderLine( pRenderer_, static_cast<float>(start.x), static_cast<float>(start.y),
                    static_cast<float>(start.x + length), static_cast<float>(start.y) );
}

/*!
 * Draw a vertical line of the given length which is composed of segments of dashLength and space of same size.
 * @param start The starting point of the line
 * @param length The length of the line
 * @param dashLength This is the length of a segment. Drawn segments and not drawn segment have the same size
 * @param dashOffset This value is used to animate the dashline. Its maximum is twice of dashLength.
 * @param color Color of the line
 */
void SystemSDL::drawDashedVLine(Point2D start, int length, int dashLength, int dashOffset, FSColor color) {
    // dashOffset cannot be longer than 2 times the length of a segment
    // knowing that drawn and non drawn segments are equals
    dashOffset %= 2 * dashLength;
    Point2D end = start.add(0, length);

    setDrawColor(color);
   
    Point2D segmentStart = start;
    Point2D segmentEnd = start;

    if (dashOffset <= dashLength) {
        segmentEnd.y += dashOffset;
    } else {
        segmentStart.y += dashOffset - dashLength;
        segmentEnd.y = segmentStart.y + dashLength;
    }
    SDL_RenderLine(pRenderer_, static_cast<float>(segmentStart.x), static_cast<float>(segmentStart.y),
                   static_cast<float>(segmentEnd.x), static_cast<float>(segmentEnd.y));
    // distance done is the accumulation of draw segment and non drawn segment
    int distanceDone = dashOffset;

    int i=0;
    while (distanceDone < length && i < 100) {
        if (segmentEnd.y + dashLength > end.y) {
            break;
        }
        segmentStart.y = segmentEnd.y + dashLength;
        segmentEnd.y = segmentStart.y + dashLength > end.y ? end.y : segmentStart.y + dashLength;
        SDL_RenderLine(pRenderer_, static_cast<float>(segmentStart.x), static_cast<float>(segmentStart.y),
                       static_cast<float>(segmentEnd.x), static_cast<float>(segmentEnd.y));
        distanceDone += dashLength + (segmentEnd.y - segmentStart.y);
        i++;
    }
}

/*!
 * Draw a horizontal line of the given length which is composed of segments of dashLength and space of same size.
 * @param start The starting point of the line
 * @param length The length of the line
 * @param dashLength This is the length of a segment. Drawn segments and not drawn segment have the same size
 * @param dashOffset This value is used to animate the dashline. Its maximum is twice of dashLength.
 * @param color Color of the line
 */
void SystemSDL::drawDashedHLine(Point2D start, int length, int dashLength, int dashOffset, FSColor color) {
    // dashOffset cannot be longer than 2 times the length of a segment
    // knowing that drawn and non drawn segments are equals
    dashOffset %= 2 * dashLength;
    Point2D end = start.add(length, 0);

    setDrawColor(color);
   
    Point2D segmentStart = start;
    Point2D segmentEnd = start;

    if (dashOffset <= dashLength) {
        segmentEnd.x += dashOffset;
    } else {
        segmentStart.x += dashOffset - dashLength;
        segmentEnd.x = segmentStart.x + dashLength;
    }
    SDL_RenderLine(pRenderer_, static_cast<float>(segmentStart.x), static_cast<float>(segmentStart.y),
                   static_cast<float>(segmentEnd.x), static_cast<float>(segmentEnd.y));
    // distance done is the accumulation of draw segment and non drawn segment
    int distanceDone = dashOffset;

    int i=0;
    while (distanceDone < length && i < 100) {
        if (segmentEnd.x + dashLength > end.x) {
            break;
        }
        segmentStart.x = segmentEnd.x + dashLength;
        segmentEnd.x = segmentStart.x + dashLength > end.x ? end.x : segmentStart.x + dashLength;
        SDL_RenderLine(pRenderer_, static_cast<float>(segmentStart.x), static_cast<float>(segmentStart.y),
                       static_cast<float>(segmentEnd.x), static_cast<float>(segmentEnd.y));
        distanceDone += dashLength + (segmentEnd.x - segmentStart.x);
        i++;
    }
}

/*!
 * Draw a line from start to end points with given color.
 * @param start 
 * @param end 
 * @param color 
 */
void SystemSDL::drawLine(Point2D start, Point2D end, FSColor color) {
    setDrawColor(color);
    SDL_RenderLine( pRenderer_, static_cast<float>(start.x), static_cast<float>(start.y),
                    static_cast<float>(end.x), static_cast<float>(end.y) );
}

/*!
 * Draw a rect with given color
 * @param pos
 * @param width 
 * @param height 
 * @param color 
 */
void SystemSDL::drawRect(Point2D pos, int width, int height, FSColor color) {
    SDL_FRect outlineRect = { static_cast<float>(pos.x), static_cast<float>(pos.y),
                              static_cast<float>(width), static_cast<float>(height)};
    setDrawColor(color);
    SDL_RenderRect( pRenderer_, &outlineRect );
}

/*!
 * Draw a rect filled with given color
 * @param pos 
 * @param width 
 * @param height 
 * @param color 
 */
void SystemSDL::drawFillRect(Point2D pos, int width, int height, FSColor color) {
    SDL_FRect outlineRect = { static_cast<float>(pos.x), static_cast<float>(pos.y),
                              static_cast<float>(width), static_cast<float>(height)};
    setDrawColor(color);
    SDL_RenderFillRect( pRenderer_, &outlineRect );
}

/*!
 * Loads the authentic mouse cursors. The in-game pointers come from the
 * original hpointer.tab/hpointer.dat sprite pair, while the menu pointer is
 * menu sprite 63 of mspr-0.tab/dat (the green arrow). All are uploaded into a
 * single texture atlas (one 32x32 cell per hpointer sprite plus one extra cell
 * for the menu arrow). Falls back to the default SDL cursor when the original
 * data is not available.
 * \return False if the loading has failed. If it's the case, pCursorTexture_
 * will be NULL.
 */
bool SystemSDL::loadCursorSprites() {
    LOG(Log::k_FLG_GFX, "SystemSDL", "loadCursorSprites", ("loading authentic cursor sprites from hpointer.tab/dat"))

    size_t tabSize = 0, dataSize = 0, paletteSize = 0;
    uint8_t *tabData = fs_utl::File::loadOriginalFile("hpointer.tab", tabSize);
    uint8_t *data = fs_utl::File::loadOriginalFile("hpointer.dat", dataSize);
    uint8_t *palette = fs_utl::File::loadOriginalFile(kCursorPaletteFile, paletteSize);

    if (tabData == nullptr || data == nullptr || palette == nullptr || paletteSize < 16 * 3) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "loadCursorSprites", ("Cannot load the original cursor data"))
        delete[] tabData;
        delete[] data;
        delete[] palette;
        return false;
    }

    // One atlas cell per tab entry (hpointer.tab holds 7 entries: a dummy one
    // plus the six pointer sprites), plus one extra cell for the green menu
    // arrow decoded below.
    const int spriteCount = int(tabSize) / 6;
    const int menuCell = spriteCount;
    const int atlasWidth = kCursorWidth * (spriteCount + 1);
    std::vector<uint8_t> pixels(size_t(atlasWidth) * kCursorWidth * 4, 0);

    for (int sprite = 0; sprite < spriteCount; ++sprite) {
        const uint8_t *entry = tabData + sprite * 6;
        const uint32_t offset = fs_utl::READ_LE_UINT32(entry);
        const int width = entry[4];
        const int height = entry[5];
        if (width <= 0 || height <= 0 || width > kCursorWidth) {
            continue;
        }

        const int blocksPerRow = width / 8;
        // Skip the per-sprite header row the original engine ignores.
        const uint8_t *src = data + offset + blocksPerRow * 5;
        for (int y = 0; y < height - 1; ++y) {
            for (int block = 0; block < blocksPerRow; ++block) {
                const uint8_t mask = src[0];
                for (int i = 0; i < 8; ++i) {
                    const int x = block * 8 + i;
                    if (x >= width || (mask & (1 << (7 - i)))) {
                        continue;   // transparent pixel
                    }
                    int index = 0;
                    for (int plane = 0; plane < 4; ++plane) {
                        index |= ((src[1 + plane] >> (7 - i)) & 1) << plane;
                    }
                    uint8_t *dst = &pixels[(size_t(y) * atlasWidth + sprite * kCursorWidth + x) * 4];
                    dst[0] = expand6bit(palette[index * 3]);
                    dst[1] = expand6bit(palette[index * 3 + 1]);
                    dst[2] = expand6bit(palette[index * 3 + 2]);
                    dst[3] = 255;
                }
                src += 5;
            }
        }
    }

    delete[] tabData;
    delete[] data;
    delete[] palette;

    // Decode the green menu arrow (mspr-0 sprite 63). Menu sprites use a
    // per-row RLE format: a byte < 128 is a run of literal palette indices, a
    // byte >= 128 is a run of that many transparent pixels and 0 ends the row.
    size_t menuTabSize = 0, menuDataSize = 0, menuPaletteSize = 0;
    uint8_t *menuTab = fs_utl::File::loadOriginalFile("mspr-0.tab", menuTabSize);
    uint8_t *menuData = fs_utl::File::loadOriginalFile("mspr-0.dat", menuDataSize);
    uint8_t *menuPalette = fs_utl::File::loadOriginalFile(kMenuCursorPaletteFile, menuPaletteSize);
    if (menuTab != nullptr && menuData != nullptr && menuPalette != nullptr &&
        menuPaletteSize >= 16 * 3 && menuTabSize >= size_t(kMenuCursorSprite + 1) * 6) {
        const uint8_t *entry = menuTab + kMenuCursorSprite * 6;
        const uint32_t offset = fs_utl::READ_LE_UINT32(entry);
        const int width = entry[4];
        const int height = entry[5];
        if (width > 0 && height > 0 && width <= kCursorWidth && height <= kCursorWidth) {
            const uint8_t *src = menuData + offset;
            for (int y = 0; y < height; ++y) {
                int x = 0;
                while (true) {
                    const uint8_t b = *src++;
                    int run = b < 128 ? b : -(256 - b);
                    if (run == 0) {
                        break;  // end of row
                    }
                    if (run > 0) {
                        for (int j = 0; j < run; ++j) {
                            const int index = *src++;
                            if (x < width) {
                                uint8_t *dst = &pixels[(size_t(y) * atlasWidth + menuCell * kCursorWidth + x) * 4];
                                dst[0] = expand6bit(menuPalette[index * 3]);
                                dst[1] = expand6bit(menuPalette[index * 3 + 1]);
                                dst[2] = expand6bit(menuPalette[index * 3 + 2]);
                                dst[3] = 255;
                            }
                            ++x;
                        }
                    } else {
                        x += -run;  // transparent run
                    }
                }
            }
            menuCursorRect_ = { menuCell * kCursorWidth, 0, width, height };
        }
    }
    delete[] menuTab;
    delete[] menuData;
    delete[] menuPalette;

    pCursorTexture_ = SDL_CreateTexture(pRenderer_, SDL_PIXELFORMAT_RGBA32,
                                        SDL_TEXTUREACCESS_STATIC, atlasWidth, kCursorWidth);
    if (pCursorTexture_ == nullptr) {
        FSERR(Log::k_FLG_GFX, "SystemSDL", "loadCursorSprites", ("Cannot create cursor texture : %s", SDL_GetError()))
        return false;
    }

    SDL_UpdateTexture(pCursorTexture_, nullptr, pixels.data(), atlasWidth * 4);
    SDL_SetTextureBlendMode(pCursorTexture_, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(pCursorTexture_, SDL_SCALEMODE_NEAREST);

    return true;
}

/*!
 * Returns the mouse pointer coordinates using SDL_GetMouseState.
 * \param point The mouse coordinate.
 * \return See SDL_GetMouseState.
 */
uint32_t SystemSDL::getMousePos(Point2D &point) {
    float x, y;
    uint32_t buttons = SDL_GetMouseState(&x, &y);
    point = windowToGame(static_cast<int>(x), static_cast<int>(y));
    return buttons;
}

void SystemSDL::hideCursor() {
    if (pCursorTexture_!= nullptr) {
        cursor_visible_ = false;
    } else {
        // Custom cursor surface doesn't
        // exists so use the default SDL Cursor
        SDL_HideCursor();
    }
}

void SystemSDL::showCursor() {
    if (pCursorTexture_ != nullptr) {
        cursor_visible_ = true;
    } else {
        // Custom cursor surface doesn't
        // exists so use the default SDL Cursor
        SDL_ShowCursor();
    }
}

void SystemSDL::setRelativeMouseMode(bool enabled) {
    // SDL3 made the relative mouse mode a per window property
    SDL_SetWindowRelativeMouseMode(pWindow_, enabled);
}

void SystemSDL::getLastMouseRelDelta(float &xrel, float &yrel) const {
    xrel = lastRelX_;
    yrel = lastRelY_;
}

void SystemSDL::warpMouseTo(int gameX, int gameY) {
    if (viewportRect_.w == 0 || viewportRect_.h == 0) return;
    int wx = gameX * viewportRect_.w / gameWidth_  + viewportRect_.x;
    int wy = gameY * viewportRect_.h / gameHeight_ + viewportRect_.y;
    SDL_WarpMouseInWindow(pWindow_, static_cast<float>(wx), static_cast<float>(wy));
    SDL_FlushEvents(SDL_EVENT_MOUSE_MOTION, SDL_EVENT_MOUSE_MOTION);
}

/*!
 * Selects a sprite rect from the cursor atlas and sets its hotspot. The
 * original cursors are positioned by their tip, so the hotspot is the point of
 * the sprite that must sit under the mouse: the centre of the 32x32 hpointer
 * frames and the top-left corner of the green menu arrow.
 */
void SystemSDL::setCursorSprite(int atlasX, int atlasY, int width, int height,
                                int hotspotX, int hotspotY, int scale) {
    update_cursor_ = true;
    cursor_rect_ = { atlasX, atlasY, width, height };
    cursor_hs_x_ = hotspotX;
    cursor_hs_y_ = hotspotY;
    cursor_scale_ = scale;
}

void SystemSDL::useMenuCursor() {
    if (menuCursorRect_.w > 0) {
        // Original green menu arrow (mspr-0 sprite 63), tip at its top-left.
        // Menu screens are drawn in their original 320x200 space, so the
        // cursor is drawn at 1x like the menu sprites and fonts.
        setCursorSprite(menuCursorRect_.x, menuCursorRect_.y,
                        menuCursorRect_.w, menuCursorRect_.h, 0, 0, 1);
    } else {
        // Fallback: white hpointer arrow, centred like the in-game pointer.
        setCursorSprite(kCursorSpriteWhite * kCursorWidth, 0, kCursorWidth, kCursorWidth,
                        kCursorWidth / 2, kCursorWidth / 2, 1);
    }
}

void SystemSDL::usePointerCursor() {
    setCursorSprite(kCursorSpriteWhite * kCursorWidth, 0, kCursorWidth, kCursorWidth,
                    kCursorWidth / 2, kCursorWidth / 2, 1);
}

void SystemSDL::usePointerYellowCursor() {
    setCursorSprite(kCursorSpriteYellow * kCursorWidth, 0, kCursorWidth, kCursorWidth,
                    kCursorWidth / 2, kCursorWidth / 2, 1);
}

void SystemSDL::useTargetCursor() {
    setCursorSprite(kCursorSpriteTarget * kCursorWidth, 0, kCursorWidth, kCursorWidth,
                    kCursorWidth / 2, kCursorWidth / 2, 1);
}

void SystemSDL::useTargetRedCursor() {
    setCursorSprite(kCursorSpriteTargetRed * kCursorWidth, 0, kCursorWidth, kCursorWidth,
                    kCursorWidth / 2, kCursorWidth / 2, 1);
}

void SystemSDL::usePickupCursor() {
    setCursorSprite(kCursorSpriteHand * kCursorWidth, 0, kCursorWidth, kCursorWidth,
                    kCursorWidth / 2, kCursorWidth / 2, 1);
}

/*!
 * Returns true if the given key is currently held down.
 * Uses SDL_GetKeyboardState for polling (not event-based), so it works
 * correctly for keys held across multiple frames (e.g. WASD panning).
 */
bool SystemSDL::isKeyDown(FS_KeyCode key) const {
    const bool *state = SDL_GetKeyboardState(nullptr);
    if (key >= kKeyCode_A && key <= kKeyCode_Z) {
        int letter = key - kKeyCode_A;  // 0 = 'a', 25 = 'z'
        return state[SDL_SCANCODE_A + letter];
    }
    switch (key) {
        case kKeyCode_Up:    return state[SDL_SCANCODE_UP];
        case kKeyCode_Down:  return state[SDL_SCANCODE_DOWN];
        case kKeyCode_Left:  return state[SDL_SCANCODE_LEFT];
        case kKeyCode_Right: return state[SDL_SCANCODE_RIGHT];
        default: break;
    }
    return false;
}

/*!
 * Calls SDL_StartTextInput() will tell SDL3 to send SDL_EVENT_TEXT_INPUT events.
 * This method is called when a textfield widget receives focus.
 */
void SystemSDL::startReceiveText() {
    SDL_StartTextInput(pWindow_);
}

/*!
 * Calls SDL_StopTextInput() will tell SDL3 to stop sending SDL_EVENT_TEXT_INPUT events.
 * This method is called when a textfield widget loses focus.
 */
void SystemSDL::stopReceiveText() {
    SDL_StopTextInput(pWindow_);
}

std::unique_ptr<FSTexture> SystemSDL::createTexture() {
    return std::make_unique<FSTextureSDL>(pRenderer_);
}

}
