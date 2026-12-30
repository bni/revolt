/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2026  Benoit Blancard <benblan@users.sourceforge.net>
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
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 */
#include <catch2/catch_test_macros.hpp>

#include "testcase.h"

#include "fs-engine/gfx/tilemanager.h"
#include "fs-kernel/model/map.h"
#include "fs-kernel/model/sfxobject.h"

/*!
 * Pins the port's effect model (inventory C10). R11 makes `SFXObject` run the
 * original `move_effects` (0x1eb80) state machine; the state/timer/flags
 * accessors and the legacy animation-driven fallback (used by projectile
 * traces) are pinned here, and the full ring/damage behaviour lives in
 * `engagementtest.cpp`.
 */
TEST_CASE( "SFXObject effect model", "[kernel][effects]" ) {
    MemoryTileManager tileMgr;
    fs_knl::Map map(&tileMgr, 0);
    map.setTiles(4, 4, 4, nullptr);

    SECTION( "an unknown effect is immediately over" ) {
        fs_knl::SFXObject sfx(&map, fs_knl::SFXObject::sfxt_Unknown);
        REQUIRE( sfx.sfxLifeOver() );
    }

    SECTION( "a valid effect starts alive and can be force-ended" ) {
        fs_knl::SFXObject sfx(&map, fs_knl::SFXObject::sfxt_BulletHit);
        REQUIRE_FALSE( sfx.sfxLifeOver() );
        REQUIRE( sfx.sfxType() == fs_knl::SFXObject::sfxt_BulletHit );

        sfx.forceEndofLife();
        REQUIRE( sfx.sfxLifeOver() );
    }

    SECTION( "the explosion ball rises at 250 units per second" ) {
        fs_knl::SFXObject sfx(&map, fs_knl::SFXObject::sfxt_ExplosionBall);
        sfx.setPosition(1, 1, 0, 0, 0, 0);

        // 1000 ms -> 1000 >> 2 = 250 units -> one full Z level (128) + 122.
        sfx.animate(1000);
        REQUIRE( sfx.tileZ() == 1 );
        REQUIRE( sfx.offZ() == 122 );
    }

    SECTION( "the explosion ball is clamped to the top of the map" ) {
        fs_knl::SFXObject sfx(&map, fs_knl::SFXObject::sfxt_ExplosionBall);
        sfx.setPosition(1, 1, 3, 0, 0, 0);

        sfx.animate(10000);
        // maxTz == 4 -> the top usable level is (4 - 1) * 128.
        REQUIRE( sfx.tileZ() == 3 );
        REQUIRE( sfx.offZ() == 0 );
    }

    SECTION( "an effect can be configured with a move_effects state" ) {
        fs_knl::SFXObject sfx(&map, fs_knl::SFXObject::sfxt_LargeFire);
        REQUIRE_FALSE( sfx.hasEffectState() );

        sfx.setEffectState(7, 0x2a, 3);
        REQUIRE( sfx.hasEffectState() );
        REQUIRE( sfx.effectState() == 7 );
        REQUIRE( sfx.effectTimer() == 0x2a );
        REQUIRE( sfx.effectOwner() == 3 );
        REQUIRE( sfx.effectWorldFlags() == 0 );
    }
}
