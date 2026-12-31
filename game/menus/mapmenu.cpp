/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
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

#include "menus/mapmenu.h"

#include "fs-utils/io/file.h"
#include "fs-utils/log/log.h"
#include "menus/gamemenuid.h"
#include "core/gamecontroller.h"
#include "fs-engine/system/system.h"
#include "fs-engine/menus/menumanager.h"

using fs_eng::FontManager;

/*!
 * This structure holds the position of the various
 * blocks on the map.
 * The order in the array is the same as the one in
 * the block file.
 */
struct BlockDisplay {
    //! Position of the block on the map
    Point2D pos;
    //! Position of the logo when the block is selected
    Point2D logo_pos;
    //! Start position of the line that links the logo to the selected block
    Point2D line_start;
    //! End position of the line that links the logo to the selected block
    Point2D line_end;
} g_BlocksDisplay[50] = {
    { {23, 9}, {7, 6}, {24, 16}, {38, 18}},
    { {45, 8}, {7, 6}, {24, 16}, {53, 20}},
    { {61, 3}, {113, 39}, {113, 39}, {90, 16}},
    { {109, 8}, {113, 39}, {122, 39}, {125, 20}},
    { {160, 11}, {144, 12}, {161, 26}, {172, 30}},
    { {185, 10}, {176, 6}, {193, 22}, {202, 31}},
    { {217, 5}, {176, 6}, {194, 17}, {229, 24}},
    { {241, 15}, {292, 34}, {291, 39}, {263, 26}},
    { {35, 18}, {6, 29}, {24, 36}, {50, 31}},
    { {145, 35}, {121, 46}, {139, 53}, {158, 48}},
    { {167, 27}, {144, 11}, {162, 28}, {180, 44}},
    { {186, 29}, {176, 6}, {190, 23}, {203, 45}},
    { {218, 37}, {176, 6}, {194, 22}, {226, 51}},
    { {217, 31}, {292, 34}, {292, 42}, {243, 40}},
    { {266, 38}, {292, 34}, {292, 44}, {270, 46}},
    { {80, 26}, {112, 38}, {112, 43}, {88, 34}},
    { {28, 38}, {6, 29}, {24, 41}, {37, 45}},
    { {38, 38}, {6, 29}, {24, 41}, {48, 46}},
    { {55, 38}, {74, 61}, {74, 61}, {58, 45}},
    { {70, 38}, {74, 61}, {81, 61}, {78, 45}},
    { {139, 62}, {121, 46}, {139, 61}, {150, 67}},
    { {144, 62}, {121, 46}, {139, 61}, {163, 76}},
    { {172, 58}, {210, 92}, {211, 91}, {192, 68}},
    { {199, 53}, {210, 92}, {217, 92}, {213, 64}},
    { {237, 49}, {282, 66}, {282, 71}, {255, 59}},
    { {28, 49}, {6, 63}, {24, 67}, {43, 56}},
    { {50, 53}, {74, 61}, {74, 66}, {53, 58}},
    { {99, 65}, {103, 82}, {108, 82}, {103, 68}},
    { {133, 70}, {103, 82}, {121, 88}, {142, 81}},
    { {168, 78}, {121, 104}, {139, 107}, {179, 83}},
    { {189, 73}, {210, 92}, {210, 92}, {200, 79}},
    { {220, 59}, {210, 92}, {224, 92}, {234, 71}},
    { {246, 68}, {282, 66}, {282, 74}, {254, 73}},
    { {33, 61}, {6, 63}, {24, 70}, {40, 67}},
    { {60, 86}, {30, 89}, {48, 97}, {69, 94}},
    { {140, 85}, {121, 104}, {139, 105}, {156, 90}},
    { {163, 83}, {142, 125}, {158, 125}, {176, 102}},
    { {185, 86}, {210, 92}, {210, 101}, {192, 101}},
    { {59, 103}, {44, 128}, {57, 128}, {65, 108}},
    { {71, 92}, {103, 82}, {103, 95}, {79, 105}},
    { {90, 98}, {121, 104}, {121, 112}, {97, 111}},
    { {164, 113}, {142, 125}, {160, 129}, {171, 124}},
    { {177, 106}, {206, 124}, {206, 129}, {181, 121}},
    { {251, 125}, {229, 126}, {247, 139}, {261, 142}},
    { {271, 123}, {298, 129}, {298, 137}, {284, 135}},
    { {271, 141}, {298, 129}, {298, 141}, {283, 146}},
    { {76, 115}, {107, 132}, {107, 134}, {86, 121}},
    { {74, 121}, {107, 132}, {107, 141}, {79, 140}},
    { {85, 126}, {107, 132}, {107, 138}, {89, 134}},
    { {252, 80}, {235, 98}, {253, 105}, {268, 103}}
};

const int MapMenu::kSegmentSize = 2;
const int MapMenu::kIntervalSize = 2;
const int MapMenu::kCountrySpriteWidth = 64;
const int MapMenu::kCountrySpriteHeight = 44;
const int MapMenu::kCountryTextureSize = 512;
const int MapMenu::kCountrySpritePerRow = 8;

/*!
 * Class constructor.
 * \param m The menu manager.
 */
MapMenu::MapMenu(fs_eng::MenuManager * m)
        : Menu(m, fs_game_menus::kMenuIdMap, fs_game_menus::kMenuIdMain, true),
          mapblk_data_(nullptr), timerBlinkLine_(200), timerBlinkCountry_(500, true) {
    cursorOnShow_ = kMenuCursor;
    offsetLine_ = 0;
    //
    briefButId_ = addOption(8, 173, 64, 12, "#MAP_BRIEF_BUT",
        FontManager::SIZE_2, fs_game_menus::kMenuIdBrief);
    addOption(250, 173,  64, 12, "#MENU_MAIN_BUT",
        FontManager::SIZE_2, fs_game_menus::kMenuIdMain);

    // Country name
    txtCountryId_ = addStatic(94, 156, 135, "", FontManager::SIZE_1,
        true);
    // Pop label
    addStatic(97, 166, "#MAP_POP", FontManager::SIZE_2, true);
    // Pop value
    txtPopId_ = addStatic(134, 166, "", FontManager::SIZE_1, true);
    // Tax label
    addStatic(97, 173, "#MAP_TAX", FontManager::SIZE_2, true);
    // Tax value
    txtTaxValueId_ = addStatic(134, 173, "", FontManager::SIZE_1, true);
    // Own label
    txtOwnLblId_ = addStatic(97, 180, "#MAP_OWN", FontManager::SIZE_2, true);
    // Own status
    txtOwnId_ = addStatic(134, 180, "", FontManager::SIZE_1, true);

    txtTimeId_ = addStatic(250, 4, "", FontManager::SIZE_2, true);  // Time

    // Tax cursors
    txtTaxPctId_ = addStatic(175, 173, "@   30%", FontManager::SIZE_1, true);
    decrTaxButId_ = addImageOption(187, 173, fs_eng::Sprite::MSPR_TAX_DECR,
        fs_eng::Sprite::MSPR_TAX_DECR, false);
    incrTaxButId_ = addImageOption(217, 173, fs_eng::Sprite::MSPR_TAX_INCR,
        fs_eng::Sprite::MSPR_TAX_INCR, false);
}

MapMenu::~MapMenu() {
    delete[] mapblk_data_;
    mapblk_data_ = nullptr;
}

/*!
 * Update map informations depending on
 * the currently selected mission.
 */
void MapMenu::handleBlockSelected() {
    // Dynamic mission-loadout cheat: funds, research and gear follow the
    // selected country. Idempotent for a given block.
    g_gameCtrl.applyMissionLoadout();

    Block blk = g_Session.getBlock(g_Session.getSelectedBlockId());

    if (blk.status == BLK_FINISHED) {  // A mission is finished
        // Brief is available only if replay mission cheat is set
        if (g_Session.canReplayMission()) {
            getOption(briefButId_)->setVisible(true);
        } else {
            getOption(briefButId_)->setVisible(false);
        }
    } else if (blk.status == BLK_UNAVAIL) {  // A mission is unavailable
        getOption(briefButId_)->setVisible(false);
    } else {
        // Brief is available because mission is either available
        // or on rebellion
        getOption(briefButId_)->setVisible(true);
    }

    // Update the country informations
    getStatic(txtCountryId_)->setText(blk.name);

    char tmp[100];

    // Population
    snprintf(tmp, sizeof(tmp), "%i", blk.population);
    getStatic(txtPopId_)->setText(tmp);

    // Mission is finished
    if (blk.status == BLK_FINISHED) {
        // Status
        getStatic(txtOwnLblId_)->setText("#MAP_STAT");
        switch (blk.popStatus) {
            case STAT_VERY_HAPPY:
                getStatic(txtOwnId_)->setText("#MAP_STAT_VHAPPY");
                break;
            case STAT_HAPPY:
                getStatic(txtOwnId_)->setText("#MAP_STAT_HAPPY");
                break;
            case STAT_CONTENT:
                getStatic(txtOwnId_)->setText("#MAP_STAT_CTNT");
                break;
            case STAT_UNHAPPY:
                getStatic(txtOwnId_)->setText("#MAP_STAT_UNHAPPY");
                break;
            case STAT_DISCONTENT:
                getStatic(txtOwnId_)->setText("#MAP_STAT_DISCTNT");
                break;
            default:
                // should never happend
                getStatic(txtOwnId_)->setText("");
        }

        // Tax
        int tax = blk.tax + blk.addToTax;
        snprintf(tmp, sizeof(tmp), "%i", g_Session.getTaxRevenue(blk.population, tax));
        getStatic(txtTaxValueId_)->setText(tmp);

        getOption(decrTaxButId_)->setVisible(true);
        getOption(incrTaxButId_)->setVisible(true);
        snprintf(tmp, sizeof(tmp), "@   %d%%", tax);
        getStatic(txtTaxPctId_)->setText(tmp);

    } else {
        int tax = blk.tax + blk.addToTax;
        // Status
        getStatic(txtOwnLblId_)->setText("#MAP_OWN");
        getStatic(txtOwnId_)->setText("");
        // Tax
        if (blk.status == BLK_REBEL) {
            getStatic(txtTaxValueId_)->setText("#MAP_STAT_REBEL");
            snprintf(tmp, sizeof(tmp), "@   %d%%", tax);
            getStatic(txtTaxPctId_)->setText(tmp);
        } else {
            getStatic(txtTaxValueId_)->setText("#MAP_TAX_UNKWN");
            getStatic(txtTaxPctId_)->setText("");
        }

        getOption(decrTaxButId_)->setVisible(false);
        getOption(incrTaxButId_)->setVisible(false);
    }
}

bool MapMenu::handleTick(uint32_t elapsed) {
    // This a count to refresh the blinking line of the selector
    if (timerBlinkLine_.update(elapsed)) {
        offsetLine_ = (offsetLine_ + 1) % kIntervalSize;
    }

   // This counter is used for blinking available countries
   timerBlinkCountry_.update(elapsed);

    // Strategic menu: original `process_day` budget 0xfc0 (168 frames/hour).
    if (g_gameCtrl.updateTime(elapsed, true)) {
        handleBlockSelected();
        updateClock();
    }

    return true;
}

/*!
 * Update the game time display
 */
void MapMenu::updateClock() {
    std::string newTime;

    g_Session.currentTime().getTimeAsStr(newTime);
    getStatic(txtTimeId_)->setText(newTime.c_str());
}

/*!
 * Utility method to draw the mission selector on the map
 * depending on the current selection.<br/>
 * The selector consists of the player logo inside a box and
 * a line that links the logo to the selected region.
 */
void MapMenu::drawSelector() {
    BlockDisplay block = g_BlocksDisplay[g_Session.getSelectedBlockId()];
    g_LogoMgr.draw(block.logo_pos, g_Session.getLogo(),
        g_Session.getLogoColour(), false);

    // Draw box enclosing logo (1px border).
    g_System.drawRect(block.logo_pos.add(-1, -1), 18, 18, menu_manager_->kMenuColorDarkGreen);

    // Draw line between country and logobox
    g_System.drawLine(block.line_start, block.line_end, menu_manager_->kMenuColorDarkGreen);
    drawDottedline(block.line_start, block.line_end);
}

/*!
 * Draw spaced lines using an adaptation of Bresenham algorithm.
 * @param start Start of the whole line
 * @param end  End of the whole line
 */
void MapMenu::drawDottedline(Point2D start, Point2D end) {
    std::vector<Point2D> points;
    Point2D currentPoint = start;
    int dx = abs(end.x - start.x);
    int dy = abs(end.y - start.y);
    int sx = start.x < end.x ? 1 : -1;
    int sy = start.y < end.y ? 1 : -1;
    int err = dx - dy;
    int distanceDone = -offsetLine_;
    bool inSeg = false;

    while(currentPoint.x != end.x || currentPoint.y != end.y) {
        if (distanceDone >= 0 && distanceDone < kSegmentSize) {
            if (!inSeg) {
                // we start a new segment so add start point
                points.push_back(currentPoint);
                inSeg = true;
            }
        }
        distanceDone += 1;

        if (distanceDone >= kSegmentSize + kIntervalSize) {
            distanceDone = 0;
        } else if (distanceDone >= kSegmentSize && inSeg) {
            // end of the segment
            points.push_back(currentPoint);
            inSeg = false;
        }

        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            currentPoint.x += sx;
        }
        if (e2 < dx) {
            err += dx;
            currentPoint.y += sy;
        }
    }

    for (size_t i=0; i+1 < points.size(); i += 2) {
        g_System.drawLine(points[i], points[i+1], menu_manager_->kMenuColorLightGreen);
    }
}

bool MapMenu::handleBeforeShow() {
    if (!countriesTexture_) {
        initCountriesTexture();
    }
    // State of the briefing button
    handleBlockSelected();

    // Update the time
    updateClock();

    buildMapOfCountriesPerColor();

    return true;
}

void MapMenu::buildMapOfCountriesPerColor() {
    countriesPerColor_.clear();

    for (int i = 0; i < GameSession::NB_MISSION; i++) {
        Block blk = g_Session.getBlock(i);
        fs_eng::FSColor color;
        getMenuManager()->getColorFromMenuPalette(g_Session.get_owner_color(blk), color);

        if (countriesPerColor_.contains(color)) {
            countriesPerColor_[color].push_back(i);
        } else {
            std::list<int> newList;
            newList.push_back(i);
            countriesPerColor_[color] = newList;
        }
    }
}

void MapMenu::handleRender() {
    // Draws all countries
    for (auto const& [color, countries] : countriesPerColor_) {
        // We are using color modulation to draw each country with the right color
        countriesTexture_->setColorModulation(color);
        // Countries are grouped by color
        for(int countryId : countries ) {
            Block block = g_Session.getBlock(countryId);
            // Available countries blink to show they are available
            // but the selected country does not blink
            if (countryId == g_Session.getSelectedBlockId() ||
                (block.status == BLK_AVAIL && timerBlinkCountry_.state()) ||
                block.status != BLK_AVAIL) {
                countriesTexture_->renderStretch(*countrySpritePositions_[countryId], 
                                                g_BlocksDisplay[countryId].pos,
                                                kCountrySpriteWidth,
                                                kCountrySpriteHeight,
                                                1);
            }
        }
    }

    // Draws the selector
    drawSelector();
}


bool MapMenu::handleMouseDown(Point2D point, int button) {
    // Checks among the missions which one has been clicked on
    for (int i = 0; i < 50; i++) {
        if (point.x > g_BlocksDisplay[i].pos.x && point.x < g_BlocksDisplay[i].pos.x + 32 &&
            point.y > g_BlocksDisplay[i].pos.y && point.y < g_BlocksDisplay[i].pos.y + 22) {
            if (mapblk_data_
                [i * 64 * 44 + (point.y - g_BlocksDisplay[i].pos.y) * 64 +
                 (point.x - g_BlocksDisplay[i].pos.x)] != 0) {
                     // Do something only if the selected block is new
                     // ie the user did not click on the same mission
                     if (g_Session.getSelectedBlockId() != i) {
                        g_Session.setSelectedBlockId(i);

                        handleBlockSelected();
                     }
                return true;
            }
        }
    }

    return false;
}

void MapMenu::handleAction(const ActionDesc &action) {
    bool refresh = false;
    if ( action.id == incrTaxButId_ ) {
        if (g_System.isKeyModStatePressed(fs_eng::KMD_CTRL)) {
            refresh = g_Session.addToTaxRate(10);
        } else {
            refresh = g_Session.addToTaxRate(1);
        }
    } else if ( action.id == decrTaxButId_ ) {
        if (g_System.isKeyModStatePressed(fs_eng::KMD_CTRL)) {
            refresh = g_Session.addToTaxRate(-10);
        } else {
            refresh = g_Session.addToTaxRate(-1);
        }
    }

    if (refresh) {
        handleBlockSelected();
    }
}

bool MapMenu::handleUnMappedKey(const fs_eng::FS_Key key) {
    bool consumed = false;
    if (key.keyCode == fs_eng::kKeyCode_Left) {
        // navigate among available missions by decreasing index
        int start = g_Session.getSelectedBlockId();
        for (int i = 1; i < GameSession::NB_MISSION; i++) {
            int index = start - i;
            if (index < 0) {
                index = GameSession::NB_MISSION + index;
            }
            Block blk = g_Session.getBlock(index);
            if (blk.status != BLK_UNAVAIL) {
                g_Session.setSelectedBlockId(index);
                consumed = true;
                break;
            }
        }
    } else if (key.keyCode == fs_eng::kKeyCode_Right) {
        // navigate among available missions by increasing index
        int start = g_Session.getSelectedBlockId();
        for (int i = 1; i < GameSession::NB_MISSION; i++) {
            int index = (start + i) % GameSession::NB_MISSION;
            Block blk = g_Session.getBlock(index);
            if (blk.status != BLK_UNAVAIL) {
                g_Session.setSelectedBlockId(index);
                consumed = true;
                break;
            }
        }
    }

    handleBlockSelected();

    return consumed;
}

/*!
 * Reads the file containing map data and build a spriteset with all countries.
 * We then modify the palette of the texture to use the color white as it is
 * not in the menu palette by default so it's easier for color modulation
 */
void MapMenu::initCountriesTexture() {
    LOG(Log::k_FLG_GFX, "MapMenu", "initCountriesTexture", ("Initiate countries texture\n"))
    
    // 64 x 44 x 50
    // Load map block informations
    size_t mapblk_size;
    mapblk_data_ = fs_utl::File::loadOriginalFile("mmapblk.dat", mapblk_size);
    if (mapblk_data_ == nullptr) {
        FSERR(Log::k_FLG_GFX, "MapMenu", "initCountriesTexture", ("Could not read file: mmapblk.dat"))
        return;
    }

    auto countriesBuffer = new uint8_t[kCountryTextureSize * kCountryTextureSize];
    countrySpritePositions_ = new Point2D*[GameSession::NB_MISSION];

    copyCountriesPixelsToBuffer(mapblk_data_, countriesBuffer);

    countriesTexture_ = g_System.createTexture();
    // In the mmapblk.dat, each visible pixel that composes a country is set to index 1 
    // All remaining pixels are set to index 0. So we set the color key to be the one at index 0
    bool res = countriesTexture_->create8bitsSurfaceFromData(countriesBuffer, 
                                            kCountryTextureSize, 
                                            kCountryTextureSize, 0);

    if (!res) {
        FSERR(Log::k_FLG_GFX, "MapMenu", "initCountriesTexture", ("Could not create texture for countries"))
    }

    if (res) {
        countriesTexture_->setPalette(getMenuManager()->getMenuPalette());
        // We also change the color at index 1 to be white for easier color modulation
        fs_eng::FSColor white {0xFF, 0xFF, 0xFF, 0xFF};
        countriesTexture_->setColorInPalette(1, white);
        countriesTexture_->loadTextureFromSurface();
    }
    delete [] countriesBuffer;
}

/*!
 * @brief 
 * @param mapblkData 
 * @param countriesBuffer 
 */
void MapMenu::copyCountriesPixelsToBuffer(const uint8_t *mapblkData, uint8_t *countriesBuffer) {
    for (int i=0; i < GameSession::NB_MISSION; i++) {
        // Coords in the destination surface
        int row = i / kCountrySpritePerRow;
        int col = i - row * kCountrySpritePerRow;

        // start of the country pixels in the destination texture (upper left corner of logo)
        int logoOffsetDest = col * kCountrySpriteWidth + row * kCountrySpritePerRow * kCountrySpriteWidth * kCountrySpriteHeight;
        int logoOffsetSrc = i * kCountrySpriteWidth * kCountrySpriteHeight;
        
        // Copy pixels line by line
        for (int j=0; j < kCountrySpriteHeight; j++) {
            int lineOffsetDest = j * kCountrySpriteWidth * kCountrySpritePerRow;
            int lineOffsetSrc = j * kCountrySpriteWidth;
            memcpy(countriesBuffer + logoOffsetDest + lineOffsetDest, mapblkData + logoOffsetSrc + lineOffsetSrc, kCountrySpriteWidth);
        }

        countrySpritePositions_[i] = new Point2D();
        countrySpritePositions_[i]->x = col * kCountrySpriteWidth;
        countrySpritePositions_[i]->y = row * kCountrySpriteHeight;
    }
}

