/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2027  Revolt contributors
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <cstdlib>

#include <catch2/catch_test_macros.hpp>

#include "testcase.h"

#include "fs-kernel/model/damage.h"
#include "fs-kernel/model/shot.h"
#include "fs-kernel/model/trig.h"
#include "fs-kernel/model/weapon.h"
#include "fs-utils/misc/random.h"

using namespace fs_knl;

// B1 - level wind. The original `move_worlds` (0x292d0) wanders the wind
// direction by `random(9) - 2` angle units each tick and recomputes the vector
// from the 8.8 sin/cos tables at the fixed magnitude 0x10 (`data_9bc77`).
// `affect_by_wind` (0x29330) then adds `level__Worlds`/`data_9bc72` to each
// travelling effect, i.e. the port's ProjectileShot.

TEST_CASE("B1: moveWorlds matches the original wind formula", "[wind]") {
    const uint16_t seed = 0x74A3;

    MissionScenario scenario;

    // The original level setup starts the wind at direction index 0x14.
    fs_utl::Random::seed(seed);
    const int r = fs_utl::Random::next(9);
    const uint8_t expectedAngle = static_cast<uint8_t>(0x14 + r - 2);
    const int expectedDx = (trig::sin8(expectedAngle) * 0x10) >> 8;
    const int expectedDy = (trig::cos8(expectedAngle) * 0x10) >> 8;

    fs_utl::Random::seed(seed);
    scenario.mission().moveWorlds();

    REQUIRE(scenario.mission().windAngle() == expectedAngle);
    REQUIRE(scenario.mission().windDx() == expectedDx);
    REQUIRE(scenario.mission().windDy() == expectedDy);
}

TEST_CASE("B1: the wind vector stays within the 0x10 magnitude", "[wind]") {
    MissionScenario scenario;
    fs_utl::Random::seed(0x74A3);

    bool sawNonZero = false;
    for (int i = 0; i < 1000; i++) {
        scenario.mission().moveWorlds();
        REQUIRE(std::abs(scenario.mission().windDx()) <= 16);
        REQUIRE(std::abs(scenario.mission().windDy()) <= 16);
        if (scenario.mission().windDx() != 0 || scenario.mission().windDy() != 0) {
            sawNonZero = true;
        }
    }
    REQUIRE(sawNonZero);
}

TEST_CASE("B1: a projectile drifts with the level wind", "[wind]") {
    MissionScenario scenario;
    PedInstance *agent = scenario.addPlayerAgent(10, 20);
    WeaponInstance *gauss = scenario.giveWeapon(agent, Weapon::GaussGun);

    // A Gauss shot flying east, well below the gun's 5120 range.
    WorldPoint origin(TilePoint(10, 20, MissionScenario::kWalkLevel));
    DamageToInflict dmg;
    dmg.dtype = kDmgTypeBullet;
    dmg.range = gauss->getClass()->range();
    dmg.dvalue = gauss->getClass()->damagePerShot();
    dmg.ddir = 0;
    dmg.pWeapon = gauss;
    dmg.d_owner = agent;
    dmg.originLocW = origin;
    dmg.aimedLocW = origin;
    dmg.aimedLocW.x += 2000;

    GaussGunShot shot(dmg);

    fs_utl::Random::seed(0x74A3);
    scenario.mission().moveWorlds();
    const int wdx = scenario.mission().windDx();
    const int wdy = scenario.mission().windDy();

    // The first animate only armed the move; the second advances the
    // projectile by one tick's speed plus one wind step.
    shot.animate(MissionScenario::kTickDuration, &scenario.mission());
    REQUIRE(shot.position().x == origin.x);
    REQUIRE(shot.position().y == origin.y);

    shot.animate(MissionScenario::kTickDuration, &scenario.mission());

    const double ballistic = gauss->getClass()->shotSpeed() *
        static_cast<double>(MissionScenario::kTickDuration) / 1000.0;
    REQUIRE(shot.position().x == origin.x + static_cast<int>(ballistic) + wdx);
    REQUIRE(shot.position().y == origin.y + wdy);
    REQUIRE(shot.position().z == origin.z);
}
