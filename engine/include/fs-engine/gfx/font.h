/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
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

#ifndef FONT_H
#define FONT_H

#include <map>
#include <string>
#include <vector>
#include "utf8.h"

#include "fs-utils/common.h"
#include "spritemanager.h"

namespace fs_eng {

/*!
 * Font range description for 8-bit character sets.
 */
class FontRange {
public:
    FontRange(const std::string& valid_chars);

    inline bool in_range(fs_utl::cp437char_t c) {
        return (char_present_[c / 32] & (1 << (c % 32))) != 0;
    }

private:
    uint32_t char_present_[8]; // 256 bits
};

/*!
 * Font class.
 */
class Font {
public:
    Font(SpriteManager *sprites, int offset, char base,
            const std::string& valid_chars);
    virtual ~Font() = default;

    // Set a new palette for this font
    bool setPalette(const Palette &newPalette);

    //! Draw a utf-8 string with this font.
    void drawText(int x, int y, const std::string& text);
    //! Return the width in pixels of the rendered text
    int textWidth(const std::string& text);
    //! Return the exact width in pixels consumed by drawText() for this font.
    //! Unlike textWidth(), this matches drawText()'s horizontal advance
    //! (used to right-align the in-mission clock drawn with the intro font).
    int drawnTextWidth(const std::string& text);
    //! Return the height in pixels of the rendered text
    int textHeight();

    //! returns true if given code point is printable with the font
    bool isPrintable(utf8::utfchar32_t codePoint);

protected:
    //! Returns the sprite for the given unicode
    Sprite *getSpriteForCodepoint(utf8::utfchar32_t codePoint);


    SpriteManager *sprites_;
    int offset_;
    FontRange range_;
    //! The default width for this font
    int defaultWidth_;
    //! The default height for this font
    int defaultHeight_;
};

/*!
 * Font used in menu and widget. Text can be highlighted or dark.
 * Text can be in UTF-8 or Cp437.
 */
class MenuFont : public Font {
public:
    MenuFont(SpriteManager *sprites, int darkOffset, int lightOffset, char base,
            const std::string& valid_chars);

    //! draws a UTF-8 text at the given position
    void drawText(int x, int y, const std::string& text, bool lighted);

    //! draws a UTF-8 text, wrapping at word boundaries so that no line is
    //! wider than maxWidth pixels. Existing '\n' are preserved.
    void drawTextWrapped(int x, int y, const std::string& text, int maxWidth,
                         bool lighted);

    //! returns text with '\n' inserted at word boundaries so that no line is
    //! wider than maxWidth pixels
    std::string wrapText(const std::string& text, int maxWidth);

protected:
    //! returns the sprite which can be highlighted or not
    Sprite *getSpriteForCodepoint(utf8::utfchar32_t codePoint, bool highlighted);


    int lightOffset_;
};

/*!
 * GameFont is the font used during gameplay (for displaying hints).
 * It uses the same sprites as the menu fonts but only in size 3 and it
 * changes its color to a specified color.
 * It uses only UTF-8 text in input.
 */
class GameFont : public Font {
public:
    GameFont(SpriteManager *sprites, int offset, char base,
            const std::string& valid_chars);

    //! draw a UTF-8 text at the given position with the given color
    void drawText(int x, int y, const std::string& text, FSColor toColor);
};

/*!
 * PanelFont renders the original control-panel text font stored in `hreq.dat`.
 * The original draws the mission banner and the action hints with `rprint`
 * (0x4f69b), which blits this 8x10 1bpp font: one glyph is 64 bytes, each of
 * its 10 rows is 4 VGA plane bytes and plane 0 holds the glyph ink, which sits
 * in rows 3..9. Rendering this thin font (instead of the bold mspr size 3
 * sprites the GameFont uses) matches the original banner exactly.
 */
class PanelFont {
public:
    PanelFont() = default;

    //! Load the original font file (hreq.dat)
    bool load(const std::string &filename);
    bool loaded() const { return !fontData_.empty(); }

    //! Draw a UTF-8 string at the given position with the given colour
    void drawText(int x, int y, const std::string &text, FSColor color);
    //! Width in pixels of the rendered text
    int textWidth(const std::string &text);
    //! Height in pixels of the rendered text
    int textHeight() const { return kCharRows; }

private:
    //! Horizontal advance of one glyph
    static const int kCharWidth = 8;
    //! Byte size of one glyph in hreq.dat
    static const int kCharStride = 64;
    //! Number of rows in a glyph
    static const int kCharRows = 10;

    //! Original font data (10 rows x 4 VGA planes per glyph)
    std::vector<uint8_t> fontData_;
};

}

#endif
