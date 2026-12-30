/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2013, 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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
#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <string>

#include "testcase.h"

#include "fs-kernel/mgr/mapmanager.h"
#include "fs-kernel/model/map.h"
#include "fs-utils/io/file.h"
#include "fs-engine/gfx/tilemanager.h"

namespace {

/*!
 * @brief A TileManager that keeps the raw tile id for every tile, so the
 * loaded map's `getTileAt(...)->id()` is the shipped map byte. The synthetic
 * `MemoryTileManager` only knows the test-only ids.
 */
class IdTileManager : public fs_eng::TileManager {
public:
    IdTileManager() {
        for (int i = 0; i < kNumOfTiles; ++i) {
            tiles_[i] = new fs_eng::Tile(i, false, fs_eng::Tile::kGround, {0, 0});
        }
    }
};

//! Builds the minimal MapInfos `MapManager::getMap` needs (map number only).
LevelData::MapInfos makeMapInfo(uint16_t mapNum) {
    LevelData::MapInfos info;
    memset(&info, 0, sizeof(info));
    fs_utl::WRITE_LE_UINT16(info.map, mapNum);
    return info;
}

//! True when the shipped map files are available for the R9 check.
bool originalMapsAvailable() {
    return std::filesystem::exists(std::string(TEST_ORIGINAL_DATA_DIR) + "/map39.dat") &&
           std::filesystem::exists(std::string(TEST_ORIGINAL_DATA_DIR) + "/map91.dat");
}

}  // namespace


TEST_CASE( "Map", "[kernel][map]" ) {
    fs_eng::TileManager tileMgr;
    fs_knl::Map map(&tileMgr, 0);

    map.setTiles(4, 5, 4, nullptr);

    SECTION( "mapDimensions") {
        SECTION( "should return map dimensions") {
            int maxTx, maxTy, maxTz;

            map.mapDimensions(&maxTx, &maxTy, &maxTz);

            REQUIRE( maxTx == 4);
            REQUIRE( maxTy == 5);
            REQUIRE( maxTz == 4);
        }
    }
}

/*!
 * @brief R9: the original plays the level data as stored and never patches map
 * bytes. The removed FreeSynd workarounds rewrote a 3x5 Yukon ground area to
 * tile 0x27 and blanked three Indonesia ground tiles to tile 0; this loads the
 * shipped maps and pins the raw ids.
 */
TEST_CASE( "Shipped Yukon and Indonesia maps are loaded unpatched",
           "[kernel][map][r9]" ) {
    if (!originalMapsAvailable()) {
        WARN( "original map data not available at " TEST_ORIGINAL_DATA_DIR );
        return;
    }
    fs_utl::File::setOriginalDataFolder(TEST_ORIGINAL_DATA_DIR);

    IdTileManager tileMgr;
    fs_knl::MapManager mapMgr(&tileMgr);

    SECTION( "Yukon (map 0x27) keeps its shipped ground tiles" ) {
        fs_knl::Map *pMap = mapMgr.getMap(makeMapInfo(0x27));
        REQUIRE( pMap != nullptr );
        // Both 0x02 and 0x27 are kGround, so the old patch was purely cosmetic.
        for (int y = 63; y <= 67; ++y) {
            for (int x = 60; x <= 62; ++x) {
                INFO( "tile " << x << "," << y );
                REQUIRE( pMap->getTileAt(x, y, 1)->id() == 0x02 );
            }
        }
    }

    SECTION( "Indonesia (map 0x5B) keeps its shipped ground tiles" ) {
        fs_knl::Map *pMap = mapMgr.getMap(makeMapInfo(0x5B));
        REQUIRE( pMap != nullptr );
        // The old patch blanked these walkable tiles to 0 (kEmpty).
        for (int y = 27; y <= 29; ++y) {
            INFO( "tile 49," << y );
            REQUIRE( pMap->getTileAt(49, y, 2)->id() == 0x02 );
        }
    }
}
