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

#include "fs-engine/gfx/fontmanager.h"

#include <cassert>

#include "fs-utils/log/log.h"

namespace fs_eng {

FontManager::FontManager()
{
    for (int i = 0; i < 4; i++)
        menuFonts_[i] = nullptr;

    pIntroFont_ = nullptr;
    pGameFont_ = nullptr;
}

FontManager::~FontManager()
{
    for (int i = 0; i < 4; i++) {
        delete menuFonts_[i];
    }

    if (pGameFont_)
        delete pGameFont_;
}

/*!
 * @brief 
 * @param pMenuSprites 
 * @param menuPalette 
 * @param loadIntroFont 
 * @throw InitializationFailedException if any problem when loading fonts
 */
void FontManager::loadFonts(SpriteManager *pMenuSprites, Palette &menuPalette, bool loadIntroFont) {
    assert(pMenuSprites);

    // Valid char : ' ,-/ A-Z backslash(Ox5c) ` 0x80-DCS
    menuFonts_[SIZE_4] = createMenuFontForSize(pMenuSprites, 1076, 939, 'A', "0x27,0x2c-0x2f,0x41-0x5a,0x5c,0x60,0x80-0x90,0x93-0x9a,0xa0-0xa7");
    menuFonts_[SIZE_3] = createMenuFontForSize(pMenuSprites, 802, 665, 'A', "0x21-0x5a,0x80-0x90,0x93-0x9a,0xa0-0xa8");
    menuFonts_[SIZE_2] = createMenuFontForSize(pMenuSprites, 528, 391, 'A', "0x21-0x60,0x80-0xa8");
    menuFonts_[SIZE_1] = createMenuFontForSize(pMenuSprites, 254, 117, 'A', "0x21-0x60,0x80-0xa8");

    createGameFont(menuPalette);

    // Original thin control-panel font used for the mission banner/hints.
    pPanelFont_ = std::make_unique<PanelFont>();
    pPanelFont_->load("hreq.dat");

    if (loadIntroFont) {
        createIntroFont();
    }

    // The in-mission HUD texts (clock, agent names) reuse the intro font
    // glyphs with fixed palettes. They are always loaded (the intro font
    // itself only exists when the intro is played, i.e. on the first launch).
    createClockFont();
    createMenuClockFont();
    createNameFonts();
}

/*!
 * Create Font used during the mission gameplay
 * @param menuPalette 
 * @throw InitializationFailedException if any problem when loading fonts
 */
void FontManager::createGameFont(Palette &menuPalette) {

    // loads intro sprites
    LOG(Log::k_FLG_GFX, "FontManager", "loadFonts", ("Creating Game Font ..."))

    pGameFontSprites_ = std::make_unique<SpriteManager>(true, SpriteManager::kMenuSpritesTextureWidth);
    // We use a custom palette to set the color used in font to white
    // so it's easier to use color modulation to change the color when displaying the font
    Palette gameFontPalette = menuPalette;
    gameFontPalette[252] = {254, 254, 254, 255};
    gameFontPalette[18] = {0, 0, 0, 0};
    pGameFontSprites_->loadSprites("mspr-0.tab", "mspr-0.dat", gameFontPalette);

    pGameFont_ = new GameFont(pGameFontSprites_.get(), 665, 'A', "0x21-0x5a,0x80-0x90,0x93-0x9a,0xa0-0xa8");
}

/*!
 * @brief 
 * @throw InitializationFailedException if any problem when loading fonts
 */
void FontManager::createIntroFont() {

    // loads intro sprites
    LOG(Log::k_FLG_GFX, "FontManager", "loadFonts", ("Creating Intro font ..."))

    pIntroFontSprites_ = std::make_unique<SpriteManager>(true, SpriteManager::kMenuSpritesTextureWidth);
    Palette emptyPalette;
    pIntroFontSprites_->loadSprites("mfnt-0.tab", "mfnt-0.dat", emptyPalette);

    pIntroFont_ = std::make_unique<Font>(pIntroFontSprites_.get(), 1, '!', "0x21-0x60,0x80-0xa8");
}

namespace {
/*!
 * Builds a full palette for an intro-style font. The mfnt-0 glyphs only use
 * the two indices 252 (outline) and 253 (ink); every other entry is unused.
 */
Palette makeIntroStylePalette(FSColor outline, FSColor ink) {
    Palette palette{};
    palette[252] = outline;
    palette[253] = ink;
    return palette;
}
}  // namespace

/*!
 * Creates an intro-style (mfnt-0) font baked with the given palette. The
 * sprite manager is stored in \p sprites so it outlives the returned font.
 * @throw InitializationFailedException if any problem when loading fonts
 */
std::unique_ptr<Font> FontManager::createIntroStyleFont(
        std::unique_ptr<SpriteManager> &sprites, const Palette &palette) {
    sprites = std::make_unique<SpriteManager>(true, SpriteManager::kMenuSpritesTextureWidth);
    sprites->loadSprites("mfnt-0.tab", "mfnt-0.dat", palette);

    return std::make_unique<Font>(sprites.get(), 1, '!', "0x21-0x60,0x80-0xa8");
}

/*!
 * Creates the font used by the in-mission clock. It reuses the intro font
 * glyphs (mfnt-0.dat) baked with a fixed palette so the text keeps the intro
 * subtitle look: index 252 is the darker blue outline, index 253 the bright
 * blue ink (the FLI intro palette at frame 0).
 * @throw InitializationFailedException if any problem when loading fonts
 */
void FontManager::createClockFont() {
    LOG(Log::k_FLG_GFX, "FontManager", "createClockFont", ("Creating Clock font ..."))

    pClockFont_ = createIntroStyleFont(pClockFontSprites_,
            makeIntroStylePalette({26, 53, 101, 255},     // darker blue outline
                                  {15, 176, 255, 255}));  // bright blue ink
}

/*!
 * Creates the font used by the strategic-menu clock. Same intro glyphs but in
 * the menu's green instead of the intro blue: light green ink (the menu
 * palette's 252) with a dark green outline (index 16).
 * @throw InitializationFailedException if any problem when loading fonts
 */
void FontManager::createMenuClockFont() {
    LOG(Log::k_FLG_GFX, "FontManager", "createMenuClockFont", ("Creating Menu clock font ..."))

    pMenuClockFont_ = createIntroStyleFont(pMenuClockFontSprites_,
            makeIntroStylePalette({24, 85, 4, 255},       // dark green outline
                                  {97, 255, 36, 255}));   // light green ink
}

/*!
 * Creates the fonts used for the agent names above the cards. Black on orange
 * would be unreadable over the map, so keep the intro-font two-tone look:
 * orange ink with a darker orange outline, and the same in yellow for the
 * flashing leader name.
 * @throw InitializationFailedException if any problem when loading fonts
 */
void FontManager::createNameFonts() {
    LOG(Log::k_FLG_GFX, "FontManager", "createNameFonts", ("Creating Agent names font ..."))

    pNameFont_ = createIntroStyleFont(pNameFontSprites_,
            makeIntroStylePalette({102, 20, 0, 255},    // darker orange outline
                                  {255, 60, 8, 255}));  // orange ink
    pNameLeaderFont_ = createIntroStyleFont(pNameLeaderFontSprites_,
            makeIntroStylePalette({93, 69, 4, 255},      // darker yellow outline
                                  {255, 203, 48, 255})); // yellow ink
}

MenuFont *FontManager::createMenuFontForSize(SpriteManager *sprites,
                                             int darkOffset, int lightOffset, char base, const std::string &valid_chars)
{
    auto pFont = new MenuFont(sprites, darkOffset, lightOffset, base, valid_chars);

    return pFont;
}

}
