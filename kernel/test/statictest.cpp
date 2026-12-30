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
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 */

#include <catch2/catch_test_macros.hpp>
#include <memory>

#include "testcase.h"
#include "fs-utils/common.h"
#include "fs-kernel/ia/behaviour.h"
#include "fs-kernel/model/leveldata.h"
#include "fs-kernel/model/static.h"

namespace {

/*!
 * @brief Builds an active level-file static record for `loadInstance`.
 * The level-file `sub_type` byte is the object state (original `move_objects`
 * dispatch at +0x19), the orientation byte selects the axis (defaults to N-S).
 */
LevelData::Statics makeStatic(uint8_t subType, uint8_t orientation = 0x00,
        uint16_t baseAnim = 0x0435, uint16_t currentAnim = 0x0435) {
    LevelData::Statics s;
    memset(&s, 0, sizeof(s));
    // desc 0x04 marks an active static in the shipped levels.
    s.desc = 0x04;
    s.mapposx[1] = 5;
    s.mapposy[1] = 6;
    s.mapposz[1] = 1;
    fs_utl::WRITE_LE_UINT16(s.index_base_anim, baseAnim);
    fs_utl::WRITE_LE_UINT16(s.index_current_anim, currentAnim);
    fs_utl::WRITE_LE_UINT16(s.index_current_frame, 0);
    s.sub_type = subType;
    s.orientation = orientation;
    return s;
}

std::unique_ptr<fs_knl::Static> loadStatic(MissionScenario &scenario,
        const LevelData::Statics &s, uint16_t id = 0) {
    return std::unique_ptr<fs_knl::Static>(
        fs_knl::Static::loadInstance(
            const_cast<uint8_t *>(reinterpret_cast<const uint8_t *>(&s)),
            id, scenario.mission().map()));
}

/*!
 * @brief Places a closed door and a ped on its tile, marks the door on/off
 * screen and advances one tick so the door opens. Returns true if the DOOR
 * sample was requested.
 */
bool doorSoundRequested(MissionScenario &scenario, bool visible) {
    scenario.addPlayerAgent(5, 6);
    LevelData::Statics s = makeStatic(0x0C);
    auto pStatic = loadStatic(scenario, s);
    auto *pDoor = dynamic_cast<fs_knl::Door *>(pStatic.get());
    REQUIRE( pDoor != nullptr );
    pDoor->setPosition(fs_knl::TilePoint(5, 6, MissionScenario::kWalkLevel));
    pDoor->setVisibleOnScreen(visible);
    scenario.mission().addStatic(std::move(pStatic));
    scenario.soundManager().clearPlayed();

    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE( pDoor->state() == fs_knl::Door::kStateDoorOpening );

    for (size_t sample : scenario.soundManager().played()) {
        if (sample == fs_eng::DOOR) {
            return true;
        }
    }
    return false;
}

} // namespace

/*!
 * @brief C5: the level-file static subtype is the original `move_objects` state
 * (`vtable_2b85c`) and the orientation byte selects the axis. A door encodes
 * open/closed state in the subtype: 0x0C closed, 0x0D opening, 0x0E open,
 * 0x0F closing.
 */
TEST_CASE( "Static loader maps door subtypes to door states", "[kernel][static][door]" ) {
    MissionScenario scenario;

    struct DoorCase {
        uint8_t subType;
        fs_knl::Door::StateDoors expectedState;
    };
    const DoorCase cases[] = {
        {0x0C, fs_knl::Door::kStateDoorClosed},
        {0x0D, fs_knl::Door::kStateDoorOpening},
        {0x0E, fs_knl::Door::kStateDoorOpen},
        {0x0F, fs_knl::Door::kStateDoorClosing},
    };

    for (const DoorCase &c : cases) {
        LevelData::Statics s = makeStatic(c.subType);
        auto pStatic = loadStatic(scenario, s);
        REQUIRE( pStatic != nullptr );
        REQUIRE( pStatic->type() == fs_knl::Static::smt_Door );
        auto *pDoor = dynamic_cast<fs_knl::Door *>(pStatic.get());
        REQUIRE( pDoor != nullptr );
        REQUIRE( pDoor->state() == c.expectedState );
    }
}

/*!
 * @brief C5: a door's orientation selects the N-S/E-W axis. The original
 * `move_objects` picks the animation variant with `(orientation + 0x20) / 0x40
 * & 1`, which treats 0x7E/0xFE as N-S.
 */
TEST_CASE( "Static loader maps door orientation to an axis", "[kernel][static][door]" ) {
    MissionScenario scenario;

    struct OriCase {
        uint8_t orientation;
        int expectedOrientation;
    };
    const OriCase cases[] = {
        {0x00, fs_knl::Static::kStaticOrientationNS},
        {0x80, fs_knl::Static::kStaticOrientationNS},
        {0x7E, fs_knl::Static::kStaticOrientationNS},
        {0xFE, fs_knl::Static::kStaticOrientationNS},
        {0x40, fs_knl::Static::kStaticOrientationEW},
        {0xC0, fs_knl::Static::kStaticOrientationEW},
        // Non-canonical direction bytes observed in the shipped levels.
        {0x3A, fs_knl::Static::kStaticOrientationEW},
        {0xBE, fs_knl::Static::kStaticOrientationEW},
    };

    for (const OriCase &c : cases) {
        LevelData::Statics s = makeStatic(0x0C, c.orientation);
        auto pStatic = loadStatic(scenario, s);
        REQUIRE( pStatic != nullptr );
        REQUIRE( pStatic->orientation() == c.expectedOrientation );
    }
}

/*!
 * @brief C5: the 0x24 window's disappear animation is the window block's
 * ``ped disappears`` slot (base + 8), not a block re-based at +8. The original
 * state 0x24 plays 0x7af + orientBit (func_2c03f).
 */
TEST_CASE( "Static loader uses the 0x7af window disappear animation", "[kernel][static][window]" ) {
    MissionScenario scenario;

    // The level file stores current animation 1966 (0x7ae) for subtype 0x24,
    // but the original handler plays 0x7af + orientBit independently.
    LevelData::Statics s = makeStatic(0x24, 0x00, 0, 1966);
    auto pStatic = loadStatic(scenario, s);
    REQUIRE( pStatic != nullptr );
    auto *pWindow = dynamic_cast<fs_knl::AnimWindow *>(pStatic.get());
    REQUIRE( pWindow != nullptr );
    REQUIRE( pWindow->currentAnimationBase() == 0x7af );
}

/*!
 * @brief C6: the shot hit-box volumes come from the original
 * `bullet_try_colide` dispatcher `jpt_14A5A` (statics) and `jpt_146F4`
 * (thing types), not from the port's axis-aligned drawing size.
 */
TEST_CASE( "Static shot volumes follow the original bullet_try_colide table", "[kernel][static][hitbox]" ) {
    MissionScenario scenario;

    struct VolumeCase {
        uint8_t subType;
        bool blocks;
        int half;
        int zHeight;
    };
    // jpt_14A5A: only 0x01, 0x0B, 0x0C, 0x16, 0x19, 0x1A, 0x1C, 0x28/0x29/0x2B
    // have a handler; every other subtype is skipped. Only the subtypes that
    // `Static::loadInstance` actually creates appear here (0x0B/0x1C/0x28...
    // are runtime-only states and never loaded).
    const VolumeCase cases[] = {
        {0x01, true, 0x40, 0x100},
        {0x0C, true, 0x80, 0x180},
        {0x16, true, 0x40, 0x170},
        {0x19, true, 0x40, 0x100},
        {0x1A, true, 0x40, 0x100},
        // Subtypes with no handler: semaphores, windows, animated windows,
        // advertisements, phone booth's siblings, the large door's closed
        // state 0x26, ...
        {0x05, false, 0, 0},
        {0x12, false, 0, 0},
        {0x13, false, 0, 0},
        {0x1F, false, 0, 0},
        {0x20, false, 0, 0},
        {0x26, false, 0, 0},
    };

    for (const VolumeCase &c : cases) {
        LevelData::Statics s = makeStatic(c.subType);
        auto pStatic = loadStatic(scenario, s);
        REQUIRE( pStatic != nullptr );
        int halfX = 0, halfY = 0, zHeight = 0;
        bool blocks = pStatic->shotVolume(halfX, halfY, zHeight);
        REQUIRE( blocks == c.blocks );
        if (c.blocks) {
            REQUIRE( halfX == c.half );
            REQUIRE( halfY == c.half );
            REQUIRE( zHeight == c.zHeight );
        }
    }
}

/*!
 * @brief C6: only a fully closed door blocks a shot; the opening/open/closing
 * states fall through the original `jpt_14A5A` dispatcher.
 */
TEST_CASE( "Door shot volume follows the door state", "[kernel][static][door][hitbox]" ) {
    MissionScenario scenario;

    struct DoorVolumeCase {
        uint8_t subType;
        bool blocks;
    };
    const DoorVolumeCase cases[] = {
        {0x0C, true},
        {0x0D, false},
        {0x0E, false},
        {0x0F, false},
    };

    for (const DoorVolumeCase &c : cases) {
        LevelData::Statics s = makeStatic(c.subType);
        auto pStatic = loadStatic(scenario, s);
        REQUIRE( pStatic != nullptr );
        int halfX = 0, halfY = 0, zHeight = 0;
        REQUIRE( pStatic->shotVolume(halfX, halfY, zHeight) == c.blocks );
        if (c.blocks) {
            REQUIRE( halfX == 0x80 );
            REQUIRE( halfY == 0x80 );
            REQUIRE( zHeight == 0x180 );
        }
    }
}

/*!
 * @brief The `DOOR` sample is carried by the door animation frame and the
 * original requests it while drawing the object (`draw_pelement` /
 * `func_1d5b3` walk the visible draw list). A door that opens or closes off
 * screen must therefore stay silent. The port plays the sample on the state
 * transition, so it has to check the renderer's on-screen flag.
 */
TEST_CASE( "Door sound is only requested for an on-screen door",
        "[kernel][static][door][sound]" ) {
    SECTION( "off screen" ) {
        MissionScenario scenario;
        REQUIRE_FALSE( doorSoundRequested(scenario, false) );
    }
    SECTION( "on screen" ) {
        MissionScenario scenario;
        REQUIRE( doorSoundRequested(scenario, true) );
    }
}

/*!
 * @brief C6: the per-thing-type extents of `jpt_146F4` - person 0x20,
 * vehicle 0x80 - and the weapon rule (only the TimeBomb blocks).
 */
TEST_CASE( "Thing shot volumes follow jpt_146F4", "[kernel][static][hitbox]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(10, 10);
    fs_knl::GenericCar *pCar = scenario.addCar(12, 10);

    int halfX = 0, halfY = 0, zHeight = 0;

    REQUIRE( pAgent->shotVolume(halfX, halfY, zHeight) );
    REQUIRE( halfX == 0x20 );
    REQUIRE( halfY == 0x20 );
    REQUIRE( zHeight == 0x100 );

    REQUIRE( pCar->shotVolume(halfX, halfY, zHeight) );
    REQUIRE( halfX == 0x80 );
    REQUIRE( halfY == 0x80 );
    REQUIRE( zHeight == 0x100 );

    fs_knl::WeaponInstance *pBomb = scenario.giveWeapon(pAgent, fs_knl::Weapon::TimeBomb);
    REQUIRE( pBomb->shotVolume(halfX, halfY, zHeight) );
    REQUIRE( halfX == 0x40 );
    REQUIRE( halfY == 0x40 );
    REQUIRE( zHeight == 0x100 );

    fs_knl::WeaponInstance *pPistol = scenario.addGroundWeapon(fs_knl::Weapon::Pistol, 3, 3);
    REQUIRE_FALSE( pPistol->shotVolume(halfX, halfY, zHeight) );
}

/*!
 * @brief C7: the persuaded ped fetches the first unowned loaded weapon in its
 * own mapwho cell (same tile x/y) at its own z, as `fn_S_PERSON_PERSUADED`
 * (0x33370) does - not the nearest weapon within a 500-unit path.
 */
TEST_CASE( "Persuaded ped fetches the weapon in its own mapwho cell",
           "[kernel][scenario][behaviour]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(10, 10);
    fs_knl::PedInstance *pPed = scenario.addPersuadedPed(
        fs_knl::PedInstance::kPedTypeCivilian, 10, 10, pAgent);

    // A nearby-but-different-tile weapon must not win over the same-tile one.
    fs_knl::WeaponInstance *pNearbyOtherTile =
        scenario.addGroundWeapon(fs_knl::Weapon::Uzi, 11, 10);
    fs_knl::WeaponInstance *pSameTile =
        scenario.addGroundWeapon(fs_knl::Weapon::Pistol, 10, 10);

    fs_knl::PersuadedBehaviourComponent component;
    fs_knl::WeaponInstance *pFound =
        component.findWeaponWithAmmo(&scenario.mission(), pPed);
    REQUIRE( pFound == pSameTile );
    REQUIRE( pFound != pNearbyOtherTile );
}

/*!
 * @brief C7: an owned weapon, an empty weapon or a weapon at another z is not
 * fetched.
 */
TEST_CASE( "Persuaded ped ignores owned, empty and other-level weapons",
           "[kernel][scenario][behaviour]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(10, 10);
    fs_knl::PedInstance *pPed = scenario.addPersuadedPed(
        fs_knl::PedInstance::kPedTypeCivilian, 10, 10, pAgent);

    // Owned by the agent -> skipped.
    scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi);
    // Empty -> skipped.
    scenario.addGroundWeapon(fs_knl::Weapon::Shotgun, 10, 10,
        MissionScenario::kWalkLevel, 0);
    // Another z level -> skipped (the original compares the whole z word).
    scenario.addGroundWeapon(fs_knl::Weapon::Pistol, 10, 10,
        MissionScenario::kWalkLevel + 2);

    fs_knl::PersuadedBehaviourComponent component;
    REQUIRE( component.findWeaponWithAmmo(&scenario.mission(), pPed) == nullptr );
}

/*!
 * @brief B3: the fixed `affect_object` (0x2b6f0) damage table. In the port
 * destructible statics are 1 HP, so the amounts do not change the outcome, but
 * the per-flag values are the original ones.
 */
TEST_CASE( "Static damage uses the affect_object table", "[kernel][static][damage]" ) {
    REQUIRE( fs_knl::objectHitDamage(fs_knl::kDmgTypeBurn) == 5 );
    REQUIRE( fs_knl::objectHitDamage(fs_knl::kDmgTypeBullet) == 20 );
    REQUIRE( fs_knl::objectHitDamage(fs_knl::kDmgTypeCollision) == 70 );
    REQUIRE( fs_knl::objectHitDamage(fs_knl::kDmgTypeExplosion) == 110 );
    REQUIRE( fs_knl::objectHitDamage(fs_knl::kDmgTypeLaser) == 0 );
    REQUIRE( fs_knl::objectHitDamage(fs_knl::kDmgTypePersuasion) == 0 );
    REQUIRE( fs_knl::objectHitDamage(fs_knl::kDmgTypeNone) == 0 );

    MissionScenario scenario;

    SECTION( "a bullet destroys a 1 HP window whatever its weapon value" ) {
        LevelData::Statics s = makeStatic(0x13);  // closed window
        auto pStatic = loadStatic(scenario, s);
        REQUIRE( pStatic != nullptr );
        fs_knl::DamageToInflict d;
        d.dtype = fs_knl::kDmgTypeBullet;
        pStatic->handleHit(d);
        REQUIRE( pStatic->isDead() );
    }

    SECTION( "laser has zero affect_object damage: a tree does not ignite" ) {
        LevelData::Statics s = makeStatic(0x16);  // alive tree
        auto pStatic = loadStatic(scenario, s);
        REQUIRE( pStatic != nullptr );
        fs_knl::DamageToInflict d;
        d.dtype = fs_knl::kDmgTypeLaser;
        pStatic->handleHit(d);
        REQUIRE( pStatic->isAlive() );
        // A fire hit applies the fixed 5 and kills the 1 HP tree.
        d.dtype = fs_knl::kDmgTypeBurn;
        pStatic->handleHit(d);
        REQUIRE( pStatic->isDead() );
    }
}

/*!
 * @brief R8: the original large doors react only to vehicles
 * (`move_objects` 0x2b940, `check_square_for_model(object, 2, …)`); no code
 * checks the access card. A pedestrian holding one must leave the door shut.
 */
TEST_CASE( "A large door does not open for a ped with an access card",
           "[kernel][static][door]" ) {
    auto addLargeDoor = [](MissionScenario &scenario) {
        LevelData::Statics s = makeStatic(0x26);
        auto pStatic = loadStatic(scenario, s);
        auto *pDoor = dynamic_cast<fs_knl::LargeDoor *>(pStatic.get());
        REQUIRE( pDoor != nullptr );
        pDoor->setPosition(fs_knl::TilePoint(5, 6, MissionScenario::kWalkLevel));
        scenario.mission().addStatic(std::move(pStatic));
        return pDoor;
    };

    SECTION( "a pedestrian with an access card leaves the door closed" ) {
        MissionScenario scenario;
        fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(4, 6);
        // The old FreeSynd `hasAccessCard()` also required a V3 Brain.
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_BRAIN, fs_knl::Mod::MOD_V3));
        scenario.giveWeapon(pAgent, fs_knl::Weapon::AccessCard);
        fs_knl::LargeDoor *pDoor = addLargeDoor(scenario);

        // The ped sits on a tile the large door scans (x-1, y-1..y+1).
        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE( pDoor->state() == fs_knl::LargeDoor::kStateDoorClosed );
    }

    SECTION( "a vehicle still opens the large door" ) {
        MissionScenario scenario;
        // NS large door at (5,6) scans the vehicle at (x-1, y-2) = (4,4).
        scenario.addCar(4, 4);
        fs_knl::LargeDoor *pDoor = addLargeDoor(scenario);

        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE( pDoor->state() == fs_knl::LargeDoor::kStateDoorOpening );
    }
}
