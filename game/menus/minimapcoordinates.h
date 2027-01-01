/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#ifndef MENUS_MINIMAPCOORDINATES_H_
#define MENUS_MINIMAPCOORDINATES_H_

/*!
 * Pure pixel<->world conversion helpers for the minimap. Kept dependency-free
 * so the inverse can be round-trip tested without the renderer (see
 * `game/test/minimapcoordinatetest.cpp`).
 */
namespace fs_game_menus {

/*!
 * World units covered by one minimap pixel at the given zoom: the minimap
 * draws one tile (256 world units) across `pixPerTile` pixels. The gameplay
 * zooms (4 with a Scanner in the squad, else 8) divide 256 exactly, which is
 * what makes the forward/inverse pair below exact.
 */
inline int minimapWorldPerPixel(int pixPerTile) {
    return 256 / pixPerTile;
}

/*!
 * World coordinate of a minimap pixel on one axis. `originWorld` is the world
 * coordinate (tile * 256 + sub-tile) drawn at pixel 0.
 */
inline int minimapPixelToWorld(int originWorld, int pixPerTile, int pixel) {
    return originWorld + pixel * (256 / pixPerTile);
}

/*!
 * Minimap pixel of a world coordinate on one axis. `originTile`/`originSub`
 * are the tile and sub-tile parts of the world coordinate drawn at pixel 0
 * (the minimap origin, `world_.tx` / `world_.ox`). Exact inverse of
 * `minimapPixelToWorld` when `pixPerTile` divides 256.
 */
inline int minimapWorldToPixel(int originTile, int originSub, int pixPerTile,
        int worldTile, int worldSub) {
    return (worldTile - originTile) * pixPerTile
        + (worldSub - originSub) / (256 / pixPerTile);
}

}  // namespace fs_game_menus

#endif  // MENUS_MINIMAPCOORDINATES_H_
