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

#ifndef SYSTEM_SDL_H
#define SYSTEM_SDL_H

#include <SDL3/SDL.h>

#include <memory>

#include "fs-engine/system/system.h"
#include "fs-engine/io/keys.h"
#include "shader.h"

namespace fs_eng {

/*! \brief Implementation of the System interface for SDL.
 *
 * This class implements the System interface based on the SDL3 library.
 *  - Display
 *    Every object in the game is drawn on a simple uint8 array in the Screen
 *    class. Then in SystemSDL::updateScreen(), we copy this array into a
 *    Uint32 array that matches the display format and this array is then copied
 *    to an SDL Texture. This texture is then copied on the back buffer before
 *    presenting the scree.
 *  - Mouse Cursor
 *    In order to display colorfull cursors, the SDL cursor display is disabled
 *    and is manually managed by this class with a SDL_Texture.
 *    A surface is loaded with a collection of sprites, and every time the
 *    mouse moves, the corresponding sprite is blit on screen at the
 *    mouse coordinates.\n
 *    If the SDLSystem fails to load the cursor surface, the default SDL cursor
 *    will be used, but not change will affect the cursor, except hide/show.
 */
class SystemSDL : public System {
public:
    SystemSDL();
    ~SystemSDL();

    //! Initialize the SDL resources
    void initialize(bool fullscreen) override;
    //! @copydoc System::showError()
    void showError(const char *errorMsg) override;
    //! @copydoc System::pickFolder()
    std::optional<std::string> pickFolder(const char *defaultLocation) override;
    //! @copydoc System::showWindow()
    void showWindow() override;
    bool clearScreen() override;
    //! Render back buffer to the screen
    void updateScreen() override;
    //! @copydoc System::resetRenderTarget()
    bool resetRenderTarget() override;
    //! @copydoc System::setViewport()
    bool setViewport(int x, int y, int width, int height) override;
    //! @copydoc System::resetViewport()
    bool resetViewport() override;
    //! @copydoc System::setNativeAspectRatio()
    void setNativeAspectRatio(bool native) override;
    //! @copydoc System::getGameHeight()
    int getGameHeight() const override { return gameHeight_; }
    //! @copydoc System::getGameWidth()
    int getGameWidth() const override { return gameWidth_; }
    //! @copydoc System::getGameScale()
    int getGameScale() const override { return gameScale_; }
    //! @copydoc System::setMinGameViewport()
    void setMinGameViewport(int width, int height) override;
    //! @copydoc System::getMaxGameScale()
    int getMaxGameScale() const override;
    
    //! Pumps an event from the event queue
    bool pumpEvents(FS_Event &evtOut) override;

    void delay(uint32_t msec) override;
    uint32_t getTicks() override;

    void drawPoint (Point2D start, FSColor color) override;
    void drawVLine(Point2D start, int length, FSColor color) override;
    void drawHLine(Point2D start, int length, FSColor color) override;
    void drawDashedVLine(Point2D start, int length, int dashLength, int dashOffset, FSColor color) override;
    void drawDashedHLine(Point2D start, int length, int dashLength, int dashOffset, FSColor color) override;

    void drawLine(Point2D start, Point2D end, FSColor color) override;
    void drawRect(Point2D pos, int width, int height, FSColor color) override;
    void drawFillRect(Point2D pos, int width, int height, FSColor color) override;

    //! Returns the mouse pointer coordinates
    uint32_t getMousePos(Point2D &point) override;

    void hideCursor() override;
    void showCursor() override;
    void setRelativeMouseMode(bool enabled) override;
    void warpMouseTo(int gameX, int gameY) override;
    void getLastMouseRelDelta(float &xrel, float &yrel) const override;
    void useMenuCursor() override;
    void usePointerCursor() override;
    void usePointerYellowCursor() override;
    void useTargetCursor() override;
    void useTargetRedCursor() override;
    void usePickupCursor() override;
    int getKeyModState() override {
        return keyModState_;
    }

    bool isKeyModStatePressed(const int keyMod) override {
        return (keyModState_ & keyMod) != 0;
    }

    bool isKeyDown(FS_KeyCode key) const override;

    //! Call this method to activate the text event
    void startReceiveText() override;
    //! Call this method to deactivate the text event
    void stopReceiveText() override;

    std::unique_ptr<FSTexture> createTexture() override;

protected:
    //! Creates the SDL window (hidden; revealed by showWindow())
    SDL_Window * createWindow();
    //! Sets the opaque color used by the drawing primitives
    void setDrawColor(FSColor color);
    //! Loads the authentic cursor sprites from the original data files.
    bool loadCursorSprites();
    //! Selects a sprite rect from the cursor atlas and sets its hotspot.
    //! @param scale integer upscale applied when drawing (menu screens are
    //!        drawn 1:1, so their cursor needs 1).
    void setCursorSprite(int atlasX, int atlasY, int width, int height,
                         int hotspotX, int hotspotY, int scale);

    //! Sets the key arguments with some key codes
    void fillKeyEvent(SDL_Keycode keyCode, SDL_Scancode scancode, int keyMods, FS_Event &evtOut);
    //! Compute the centered 4:3 integer-scaled destination rect for the game texture
    void calculateGameViewport();
    //! (Re)create the offscreen game texture at 640 x gameHeight_
    void recreateGameTexture();
    //! Saves the presented frame (CRT effect included) to
    //! ~/.revolt/screenshots as a PNG, cropped to the given viewport.
    //! @return true if the screenshot was written.
    bool saveScreenshot(const SDL_Rect &viewport);
    //! Recompute the viewport/texture when the window size has changed
    //! (e.g. after the fullscreen transition that follows showWindow()).
    void syncViewportToWindow();
    //! Transform a window-space point to game coordinates
    Point2D windowToGame(int x, int y) const;


    /*! A constant that holds the cursor icon width and height.*/
    static const int kCursorWidth;
    /*! Cursor visibility.*/
    bool cursor_visible_;
    /*! Cursor screen coordinates (in game space). */
    int32_t cursor_x_;
    /*! Cursor screen coordinates (in game space). */
    int32_t cursor_y_;
    /*! Current cursor hotspot.*/
    int cursor_hs_x_;
    /*! Current cursor hotspot.*/
    int cursor_hs_y_;
    /*! Integer upscale applied to the current cursor when drawing.*/
    int cursor_scale_ = 1;

    //! The main window
    SDL_Window *pWindow_;
    //! Whether the window should be fullscreen once revealed
    bool fullscreen_ = false;
    //! The renderer is necessary to manipulate SDL_Texture and use graphic acceleration
    SDL_Renderer *pRenderer_;
    //! GPU device backing pRenderer_ when it is a GPU renderer (nullptr otherwise).
    SDL_GPUDevice *pGpuDevice_ = nullptr;
    //! CRT shader used to present the 320x200 intro/menu screens in fullscreen.
    std::unique_ptr<Shader> shader_;
    //! When true the menu fallback uses linear scaling instead of integer scaling.
    bool menuLinearScale_ = false;
    //! Offscreen render target: all game rendering goes here (640x400)
    SDL_Texture *pGameTexture_;
    //! Destination rect on screen for the game texture (integer-scaled, centered)
    SDL_Rect viewportRect_;
    //! When true use native 8:5 scaling (gameplay); when false draw the
    //! original 320x200 menu screens 1:1 in the upper-left corner.
    bool nativeAspectRatio_;
    //! Current game texture height: kMenuHeight in menu mode, dynamic in gameplay
    int gameHeight_;
    //! Current game texture width: kMenuWidth in menu mode, dynamic in gameplay
    int gameWidth_;
    //! Effective integer scale factor used for the gameplay viewport (1x-5x)
    int gameScale_ = 1;
    //! Minimum game width/height that must stay visible (in-game HUD). 0 = none.
    int minGameWidth_ = 0;
    int minGameHeight_ = 0;
    //! Window size the current viewport was computed for (0 = not computed yet)
    int viewportWindowWidth_ = 0;
    int viewportWindowHeight_ = 0;

    /*!
     * A texture that holds all cursors images.
     */
    SDL_Texture *pCursorTexture_;
    /*! A rect that identify the part of
     * the cursor surface for the current cursor.*/
    SDL_Rect cursor_rect_;
    /*! Source rect of the original green menu arrow inside the cursor atlas
     * (all-zero when it could not be loaded). */
    SDL_Rect menuCursorRect_ = {0, 0, 0, 0};
    /*! A flag that tells that cursor must be updated because
     the mouse has moved or the cursor has changed.*/
    bool update_cursor_;
    /*!
     * This field is a bit buffer storing the state of modifier buttons.
     * When a bit is set, that means a button is pressed.
     * See KeyMod enumeration to know all modifier buttons.
     */
    int keyModState_;
    //! Last relative mouse delta scaled to game coords (float, no truncation)
    float lastRelX_ = 0.0f;
    float lastRelY_ = 0.0f;
    //! Set when the user pressed the screenshot key; consumed by updateScreen().
    bool screenshotRequested_ = false;
};

}

#endif
