/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-engine/gfx/tile.h"

#include <stdio.h>
#include <string.h>
#include <assert.h>

namespace fs_eng {

const int Tile::kTileWidth = 64;
const int Tile::kTileHeight = 48;
const int Tile::kSubTileWidth = 32;
const int Tile::kSubTileHeight = 16;


/*!
 * @brief 
 * @param id 
 * @param notAlpha 
 * @param type 
 * @param textLoc 
 */
Tile::Tile(int id, bool notAlpha, EType type, Point2D textLoc)
{
    id_ = id;
    type_ = type;
    notAlpha_ = notAlpha;
    textureLocation_ = textLoc;
}

}

