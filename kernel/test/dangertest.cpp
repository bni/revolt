/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2027  Björn Nilsson <bnilsson@me.com>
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

#include <catch2/catch_test_macros.hpp>

#include "testcase.h"

#include "fs-engine/appcontext.h"
#include "fs-kernel/model/ped.h"
#include "fs-kernel/model/weapon.h"

using namespace fs_knl;

// B2 - danger system. `person_danger` (0x31df0, called from `move_people`
// 0x34110) rebuilds the danger list each tick from `fatal_weapon` (0x3a0d0,
// table `data_5a686`). The port keeps that list in `Mission::armedPedsVec_`,
// which `PanicComponent` and the police reaction consume.

TEST_CASE("B2: fatal_weapon ratings match data_5a686", "[danger]") {
    fs_eng::AppContext appCtx;
    REQUIRE(Weapon(Weapon::Pistol).dangerRating() == 1);
    REQUIRE(Weapon(Weapon::GaussGun).dangerRating() == 9);
    REQUIRE(Weapon(Weapon::Shotgun).dangerRating() == 2);
    REQUIRE(Weapon(Weapon::Uzi).dangerRating() == 3);
    REQUIRE(Weapon(Weapon::Minigun).dangerRating() == 8);
    REQUIRE(Weapon(Weapon::Laser).dangerRating() == 1);
    REQUIRE(Weapon(Weapon::Flamer).dangerRating() == 7);
    REQUIRE(Weapon(Weapon::LongRange).dangerRating() == 5);

    // Non-lethal items have a zero rating and never make a ped dangerous.
    REQUIRE(Weapon(Weapon::Unknown).dangerRating() == 0);
    REQUIRE(Weapon(Weapon::Persuadatron).dangerRating() == 0);
    REQUIRE(Weapon(Weapon::Scanner).dangerRating() == 0);
    REQUIRE(Weapon(Weapon::MediKit).dangerRating() == 0);
    REQUIRE(Weapon(Weapon::TimeBomb).dangerRating() == 0);
    REQUIRE(Weapon(Weapon::AccessCard).dangerRating() == 0);
    REQUIRE(Weapon(Weapon::EnergyShield).dangerRating() == 0);
}

TEST_CASE("B2: person_danger keeps alive, non-persuaded lethal agents", "[danger]") {
    MissionScenario scenario;
    PedInstance *agent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 20);
    PedInstance *civilian = scenario.addPed(PedInstance::kPedTypeCivilian, 12, 20);
    PedInstance *guard = scenario.addPed(PedInstance::kPedTypeGuard, 14, 20);

    // No weapon in hand: fatal_weapon is 0, nobody is dangerous.
    scenario.mission().buildDangerList();
    REQUIRE(scenario.mission().numArmedPeds() == 0);

    // A lethal weapon arms the agent and the guard. The civilian holds one too
    // but is excluded (person[0x1c] & 0xe == 0).
    scenario.giveWeapon(agent, Weapon::Pistol);
    scenario.giveWeapon(guard, Weapon::Shotgun);
    scenario.giveWeapon(civilian, Weapon::Pistol);
    scenario.mission().buildDangerList();
    REQUIRE(scenario.mission().numArmedPeds() == 2);
    REQUIRE(scenario.mission().armedPedAtIndex(0) == agent);
    REQUIRE(scenario.mission().armedPedAtIndex(1) == guard);

    // Dropping the pistol for a Persuadatron clears the agent's rating.
    agent->deselectWeapon();
    scenario.giveWeapon(agent, Weapon::Persuadatron);
    REQUIRE(agent->fatalWeaponRating() == 0);
    scenario.mission().buildDangerList();
    REQUIRE(scenario.mission().numArmedPeds() == 1);
    REQUIRE(scenario.mission().armedPedAtIndex(0) == guard);

    // A persuaded ped is excluded (person[0x20] != 0).
    guard->handlePersuadedBy(agent);
    scenario.mission().buildDangerList();
    REQUIRE(scenario.mission().numArmedPeds() == 0);
}
