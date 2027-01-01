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

#include <catch2/catch_test_macros.hpp>

#include "menus/minimapcoordinates.h"

using fs_game_menus::minimapPixelToWorld;
using fs_game_menus::minimapWorldToPixel;

/*!
 * Regression for OPEN-15: the inverse of `mapToScreenPosition` must start from
 * the minimap origin's **full world position** (`world_.tx` + `world_.ox`),
 * not just its tile, so that a click near a tile boundary resolves to the
 * right tile. `minimapPixelToWorld` and `minimapWorldToPixel` are the exact
 * pair the renderer now uses.
 */
TEST_CASE( "Minimap coordinate round-trip", "[game][minimap]" ) {
    // Gameplay zooms: 4 with a Scanner in the squad, 8 without. Any zoom that
    // divides 256 makes the pair exact.
    const int zooms[] = { 2, 4, 8, 16, 32, 64 };

    SECTION( "pixel -> world -> pixel is the identity for every in-map pixel") {
        for (int pixPerTile : zooms) {
            for (int originTile : { 0, 1, 17, 90 }) {
                // Every sub-tile origin, including the ones that make the first
                // tile partly visible (the case the old code got wrong).
                for (int originSub : { 0, 1, 31, 63, 127, 128, 200, 255 }) {
                    const int originWorld = originTile * 256 + originSub;
                    for (int pixel = 0; pixel < 128; ++pixel) {
                        const int world = minimapPixelToWorld(
                            originWorld, pixPerTile, pixel);
                        const int tile = world >> 8;
                        const int sub = world & 0xff;
                        REQUIRE( minimapWorldToPixel(originTile, originSub,
                            pixPerTile, tile, sub) == pixel );
                    }
                }
            }
        }
    }

    SECTION( "the minimap centre maps to the centre agent's world position") {
        // The centre pixel (kMiniMapSizePx / 2 = 64) must return the centre
        // agent's exact position, sub-tile included. Before the fix the
        // sub-tile offset was dropped.
        const int centrePixel = 64;
        const int centreTileX = 40;
        const int centreTileY = 25;
        for (int pixPerTile : zooms) {
            const int halfWorld = (64 / pixPerTile) * 256;
            const int originWorldX = centreTileX * 256 + 137 - halfWorld;
            const int originWorldY = centreTileY * 256 + 200 - halfWorld;
            // The origin tile/sub tiles are what the renderer stores.
            const int originTileX = originWorldX >> 8;
            const int originSubX = originWorldX & 0xff;

            const int worldX = minimapPixelToWorld(originWorldX, pixPerTile,
                centrePixel);
            REQUIRE( worldX == centreTileX * 256 + 137 );
            REQUIRE( minimapWorldToPixel(originTileX, originSubX, pixPerTile,
                worldX >> 8, worldX & 0xff) == centrePixel );

            const int worldY = minimapPixelToWorld(originWorldY, pixPerTile,
                centrePixel);
            REQUIRE( worldY == centreTileY * 256 + 200 );
        }
    }

    SECTION( "one tile of pixels is one tile of world units") {
        for (int pixPerTile : zooms) {
            const int originWorld = 3 * 256 + 10;
            REQUIRE( minimapPixelToWorld(originWorld, pixPerTile, pixPerTile)
                == originWorld + 256 );
        }
    }
}
