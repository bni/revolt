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

#include "fs-engine/gfx/animationmanager.h"
#include "fs-engine/gfx/tilemanager.h"
#include "fs-kernel/model/map.h"
#include "fs-kernel/model/sfxobject.h"

namespace {
/*!
 * Three-frame animation manager, so `play`/`animate_model` frame behaviour can
 * be observed (the shared `OneFrameAnimationManager` every other test uses has
 * one-frame animations, which hides a frame-reset bug).
 */
class ThreeFrameAnimationManager : public fs_eng::AnimationManager {
public:
    ThreeFrameAnimationManager() {
        addFrameElement(fs_eng::GameSpriteFrameElement());
        fs_eng::GameSpriteFrame f0;
        f0.flags = 0x100;
        f0.nextFrame = 1;
        addFrame(f0);
        fs_eng::GameSpriteFrame f1;
        f1.nextFrame = 2;
        addFrame(f1);
        fs_eng::GameSpriteFrame f2;
        f2.nextFrame = 0;
        addFrame(f2);
        for (int i = 0; i < 4096; ++i) {
            addFramesAnimation(0);
        }
    }
};
}  // namespace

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

/*!
 * @brief R11 regression: a state handler that calls `playEffectAnimation` must
 * not reset the animation frame. The original `jump_1fb10` only switches the
 * animation when it changes, so `animate_model` can reach the end; restarting
 * it every tick made state 0xe spawn ten fireballs forever (the columns of fire
 * seen on screen).
 */
TEST_CASE( "SFXObject effect animation is not restarted by a state handler",
           "[kernel][effects]" ) {
    MemoryTileManager tileMgr;
    fs_knl::Map map(&tileMgr, 0);
    map.setTiles(4, 4, 4, nullptr);

    // Becomes the AnimationManager singleton for this test case.
    ThreeFrameAnimationManager animMgr;

    fs_knl::SFXObject sfx(&map, fs_knl::SFXObject::sfxt_ExplosionBall);
    sfx.playMainAnimation();
    // 200 ms at 6 fps advances exactly one frame.
    sfx.animate(200);
    REQUIRE( sfx.currentAnimationFrame() == 1 );

    // State 0x29 (41) calls playEffectAnimation; the frame must stay put.
    sfx.setEffectState(41);
    sfx.updateEffect(nullptr, 0);
    REQUIRE( sfx.effectState() == 42 );
    REQUIRE( sfx.currentAnimationFrame() == 1 );
}
