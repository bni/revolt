/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2011  Joey Parrish  <joey.parrish@gmail.com>
 *   Copyright (C) 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#ifndef FONTMANAGER_H
#define FONTMANAGER_H

#include "fs-utils/common.h"
#include "fs-engine/gfx/font.h"

namespace fs_eng {

class SpriteManager;

/*!
 * Manager for all fonts used in the application.
 */
class FontManager {
public:
    /*! Size of font : 1 is the smaller.*/
    enum EFontSize {
        SIZE_1 = 0,  // smallest font
        SIZE_2 = 1,  // Regular buttons and labels
        SIZE_3 = 2,  // Big buttons in Main Menu
        SIZE_4 = 3   // For Menu titles
    };

    FontManager();
    ~FontManager();

    //! Creates all fonts
    void loadFonts(SpriteManager *pMenuSprites, Palette &menuPalette, bool loadIntroFont);

    /*!
     * Returns the font used in menus.
     * \param size Size of the font
     */
    MenuFont * getMenuFont(EFontSize size) { return menuFonts_[size]; }

    /*!
     * Returns the font used in the gameplay menu.
     */
    GameFont *gameFont() {
        return pGameFont_;
    }

    /*!
     * Returns the thin control-panel font (hreq.dat) used for the mission
     * banner and action hints.
     */
    PanelFont *panelFont() {
        return pPanelFont_.get();
    }

    /*!
     * Returns the font used in the intro animation.
     */
    Font * introFont() {
        return pIntroFont_.get();
    }

    /*!
     * Returns the intro font style (mfnt-0) baked with the intro subtitle
     * colours: bright blue ink with a darker blue outline. Used to draw the
     * in-mission clock in the top-right corner.
     */
    Font * clockFont() {
        return pClockFont_.get();
    }

    /*!
     * Returns the intro-style font used for the strategic-menu clock: the
     * menu's light green ink with a dark green outline.
     */
    Font * menuClockFont() {
        return pMenuClockFont_.get();
    }

    /*!
     * Returns the intro-style font used for the agent names above the cards:
     * orange ink with a darker orange outline.
     */
    Font * nameFont() {
        return pNameFont_.get();
    }

    /*!
     * Returns the intro-style font used for the squad leader's name when it
     * flashes: yellow ink with a darker yellow outline.
     */
    Font * nameLeaderFont() {
        return pNameLeaderFont_.get();
    }

private:
    //! Create a menu font for the given size
    MenuFont * createMenuFontForSize(SpriteManager *sprites, int darkOffset, int lightOffset,
            char base, const std::string& valid_chars);

    void createGameFont(Palette &menuPalette);
    void createIntroFont();
    void createClockFont();
    void createMenuClockFont();
    void createNameFonts();

    //! Creates an intro-style (mfnt-0) font baked with the given palette.
    //! The sprite manager is stored in \p sprites so it outlives the font.
    std::unique_ptr<Font> createIntroStyleFont(std::unique_ptr<SpriteManager> &sprites,
                                               const Palette &palette);


    /*!
     * Menu fonts have different sizes.
     */
    MenuFont * menuFonts_[4];
    /*! Sprite manager for intro font. */
    std::unique_ptr<SpriteManager> pGameFontSprites_;
    // TODO : use unique pointer
    GameFont *pGameFont_;
    /*! Thin original panel font (hreq.dat). */
    std::unique_ptr<PanelFont> pPanelFont_;
    std::unique_ptr<Font> pIntroFont_;
    /*! Sprite manager for intro font. */
    std::unique_ptr<SpriteManager> pIntroFontSprites_;
    /*! Intro-style font with the fixed intro subtitle colours (clock). */
    std::unique_ptr<Font> pClockFont_;
    /*! Sprite manager for the clock font. */
    std::unique_ptr<SpriteManager> pClockFontSprites_;
    /*! Intro-style font with light/dark green colours (strategic clock). */
    std::unique_ptr<Font> pMenuClockFont_;
    /*! Sprite manager for the menu clock font. */
    std::unique_ptr<SpriteManager> pMenuClockFontSprites_;
    /*! Intro-style font with orange/dark-orange colours (agent names). */
    std::unique_ptr<Font> pNameFont_;
    /*! Sprite manager for the agent-name font. */
    std::unique_ptr<SpriteManager> pNameFontSprites_;
    /*! Intro-style font with yellow/dark-yellow colours (leader name). */
    std::unique_ptr<Font> pNameLeaderFont_;
    /*! Sprite manager for the leader-name font. */
    std::unique_ptr<SpriteManager> pNameLeaderFontSprites_;
};

}

#endif
