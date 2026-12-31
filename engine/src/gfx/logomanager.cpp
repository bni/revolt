/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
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

#include "fs-engine/gfx/logomanager.h"

#include "fs-utils/log/log.h"
#include "fs-utils/io/file.h"
#include "fs-engine/system/system.h"

namespace fs_eng {

PaletteMenuColorIndex g_Colours[8] = {
    kMenuPaletteColorRed,
    kMenuPaletteColorBlueGrey,
    kMenuPaletteColorOrange,
    kMenuPaletteColorLightOrange,
    kMenuPaletteColorYellow,
    kMenuPaletteColorWhiteBlue,
    kMenuPaletteColorLightBrown,
    kMenuPaletteColorDarkBlue
 };

const int LogoManager::kMaxColour = 8;
const int LogoManager::kLogoBigWidth = 32;
const int LogoManager::kLogoMiniWidth = 16;
const int LogoManager::kLogoSmallWidth = 16;
const int LogoManager::kNumOfLogosPerRow = 32;

LogoManager::LogoManager()
: data_all_logos_(nullptr),
  data_all_mini_logos_(nullptr),
  logoPositions_(nullptr),
  miniLogoPositions_(nullptr)
{
}

LogoManager::~LogoManager()
{
    if (data_all_logos_)
        delete[] data_all_logos_;

    if (data_all_mini_logos_)
        delete[] data_all_mini_logos_;

    if (logoPositions_)
        delete[] logoPositions_;

    if (miniLogoPositions_)
        delete[] miniLogoPositions_;
}

/*!
 * Load logos from original game files
 * @param paletteColors Palette used for logos ie the menu palette
 * @throw InitializationFailedException if any problem during reading initialization
 */
void LogoManager::loadLogos(const Palette &palette) {
    size_t fileSize;

    LOG(Log::k_FLG_GFX, "LogoManager", "loadLogos", ("Loading logos..."))

    data_all_logos_ = fs_utl::File::loadOriginalFile("mlogos.dat", fileSize);
    if (data_all_logos_ == nullptr) {
        throw InitializationFailedException("Could not read mlogos.dat");
    }

    numberLogo_ = int(fileSize) / (kLogoBigWidth * kLogoBigWidth);

    // We store all logos in a temporaty buffer before copying everything in the texture
    // We only use the big logos and use SDL to strech texture
    const int textureWidth = kNumOfLogosPerRow * kLogoBigWidth;
    // there are 40 logos : so we use 64px height to get a power of 2
    const int textureHeight = 64;
    
    auto logosBuffer = new uint8_t[textureWidth * textureWidth];
    logoPositions_ = new Point2D*[numberLogo_];

    copyLogosPixelsToBuffer(data_all_logos_, kLogoBigWidth, logosBuffer);

    logosTexture_ = g_System.createTexture();
    bool res = logosTexture_->create8bitsSurfaceFromData(logosBuffer, 
                                            textureWidth, 
                                            textureHeight, 254);
    
    delete [] logosBuffer;

    if (!res) {
        throw InitializationFailedException("Could not create logo texture");
    }

    if (!logosTexture_->setPalette(palette)) {
        throw InitializationFailedException("Could not set palette");
    }
    
    if (!logosTexture_->loadTextureFromSurface()) {
        throw InitializationFailedException("Could not load texture");
    }

    // The world map selector uses a separate set of half-size (16x16) logos.
    // The original loads them from mminlogo.dat and draws them 1x into its
    // 320x200 map screen, which is then doubled, so they appear at 2x like the
    // rest of the map. Loading them is optional: if the file is missing the
    // selector falls back to the full-size logos.
    size_t miniFileSize = 0;
    data_all_mini_logos_ = fs_utl::File::loadOriginalFile("mminlogo.dat", miniFileSize);
    if (data_all_mini_logos_ != nullptr &&
        miniFileSize >= size_t(numberLogo_) * kLogoMiniWidth * kLogoMiniWidth) {
        const int miniTextureWidth = kNumOfLogosPerRow * kLogoMiniWidth;
        const int miniTextureHeight = 32;  // 2 rows of 16px
        auto miniBuffer = new uint8_t[miniTextureWidth * miniTextureHeight];
        miniLogoPositions_ = new Point2D*[numberLogo_];
        copyLogosPixelsToBuffer(data_all_mini_logos_, kLogoMiniWidth, miniBuffer);

        miniLogosTexture_ = g_System.createTexture();
        bool miniRes = miniLogosTexture_->create8bitsSurfaceFromData(miniBuffer,
                                                miniTextureWidth,
                                                miniTextureHeight, 254);
        delete [] miniBuffer;

        if (miniRes) {
            miniRes = miniLogosTexture_->setPalette(palette);
        }
        if (miniRes) {
            miniRes = miniLogosTexture_->loadTextureFromSurface();
        }
        if (!miniRes) {
            LOG(Log::k_FLG_GFX, "LogoManager", "loadLogos", ("Could not create mini logo texture, using full logos"))
            miniLogosTexture_.reset();
            delete[] miniLogoPositions_;
            miniLogoPositions_ = nullptr;
        }
    }
    
    LOG(Log::k_FLG_GFX, "LogoManager", "loadLogos", ("%i logos loaded", numberLogo_))
}

/*!
 * Copies the content of a tile to a common temporary buffer that will be used
 * to initialize the tile texture. The buffer stores tiles as a 16x16 tileset.
 * Each tile is copied to the buffer at a position given by its id.
 * @param logosData pixels of all logos (big or mini)
 * @param logoWidth width of a single logo in logosData (32 for big, 16 for mini)
 * @param logosBuffer Buffer to copy the tile to.
 */
void LogoManager::copyLogosPixelsToBuffer(const uint8_t *logosData, int logoWidth, uint8_t *logosBuffer) {
    for (int i=0; i < numberLogo_; i++) {
        // Coords in the destination surface
        int row = i / kNumOfLogosPerRow;
        int col = i - row * kNumOfLogosPerRow;

        // start of the logo pixels in the destination surface (upper left corner of logo)
        int logoOffsetDest = col * logoWidth + row * kNumOfLogosPerRow * logoWidth * logoWidth;
        int logoOffsetSrc = i * logoWidth * logoWidth;

        // Copy pixels line by line
        for (int j=0; j < logoWidth; j++) {
            int lineOffsetDest = j * logoWidth * kNumOfLogosPerRow;
            int lineOffsetSrc = j * logoWidth;
            memcpy(logosBuffer + logoOffsetDest + lineOffsetDest, logosData + logoOffsetSrc + lineOffsetSrc, logoWidth);
        }

        Point2D **positions = (logoWidth == kLogoBigWidth) ? logoPositions_ : miniLogoPositions_;
        positions[i] = new Point2D();
        positions[i]->x = col * logoWidth;
        positions[i]->y = row * logoWidth;
    }
}

/*!
 *
 * \param colourIdx int must be positive and less than kMaxColour
 * \return uint8_t The color value
 *
 */
uint8_t LogoManager::getColorAtIndex(int colourIdx) {
    if (colourIdx < 0 || colourIdx >= kMaxColour) {
        colourIdx = 0;
    }
    return g_Colours[colourIdx];
}

int LogoManager::numLogos()
{
    return numberLogo_;
}

/*!
 * Draw a logo at the given position and with the given color
 * @param pos Coordinate on screen where to draw the logo
 * @param logoId Id of the logo to draw
 * @param colourId Id of the color in the g_Colours array
 * @param big True to draw a 64x64 logo. Else it will be 32x32
 */
void LogoManager::draw(Point2D pos, int logoId, int colorId, bool big) {
    FSColor color;
    if (colorId > kMaxColour || !logosTexture_->getColorFromPalette(g_Colours[colorId], color)) {
        FSERR(Log::k_FLG_GFX, "LogoManager", "draw", ("Could not get color at index %i", colorId))
        return;
    }
    // In both case, first we draw a background of the given color
    // and then on top the logo
    if (big) {
        g_System.drawFillRect(pos, kLogoBigWidth, kLogoBigWidth, color);
        logosTexture_->renderStretch(*logoPositions_[logoId], pos, kLogoBigWidth, kLogoBigWidth, 1);
    } else if (miniLogosTexture_) {
        // World map selector: the original draws the 16x16 mini logos 1x into
        // its 320x200 map screen.
        g_System.drawFillRect(pos, kLogoMiniWidth, kLogoMiniWidth, color);
        miniLogosTexture_->renderStretch(*miniLogoPositions_[logoId], pos, kLogoMiniWidth, kLogoMiniWidth, 1);
    } else {
        // Fallback when mminlogo.dat is missing: downscale the 32x32 logo to
        // the 16x16 selector size.
        g_System.drawFillRect(pos, kLogoMiniWidth, kLogoMiniWidth, color);
        logosTexture_->renderScaled(*logoPositions_[logoId], pos, kLogoBigWidth, kLogoBigWidth,
                                    kLogoMiniWidth, kLogoMiniWidth);
    }
}

}
