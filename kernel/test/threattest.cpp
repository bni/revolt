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
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 */
#include <initializer_list>

#include <catch2/catch_test_macros.hpp>

#include "testcase.h"

using fs_knl::PedInstance;

TEST_CASE( "Who is a threat to whom", "[kernel][scenario][threat]" ) {
    MissionScenario scenario;

    SECTION( "a player agent sees enemy agents and guards as threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 20, 20);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 22, 20);

        REQUIRE( pAgent->isThreat(pEnemyAgent) );
        REQUIRE( pAgent->isThreat(pGuard) );
    }

    SECTION( "a player agent does not see enemy agents and guards persuaded by the player as threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pOtherAgent = scenario.addPlayerAgent(6, 5);
        PedInstance *pPersuadedAgent = scenario.addPersuadedPed(PedInstance::kPedTypeAgent, 7, 5, pAgent);
        PedInstance *pPersuadedGuard = scenario.addPersuadedPed(PedInstance::kPedTypeGuard, 8, 5, pAgent);

        REQUIRE_FALSE( pAgent->isThreat(pPersuadedAgent) );
        REQUIRE_FALSE( pAgent->isThreat(pPersuadedGuard) );
        // nor when another agent of the player persuaded them
        REQUIRE_FALSE( pOtherAgent->isThreat(pPersuadedAgent) );
        REQUIRE_FALSE( pOtherAgent->isThreat(pPersuadedGuard) );
    }

    SECTION( "a player agent never sees police, civilians, criminals or other player agents as threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pOtherAgent = scenario.addPlayerAgent(6, 5);
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 20, 20);
        PedInstance *pCivilian = scenario.addPed(PedInstance::kPedTypeCivilian, 22, 20);
        PedInstance *pCriminal = scenario.addPed(PedInstance::kPedTypeCriminal, 24, 20);

        REQUIRE_FALSE( pAgent->isThreat(pOtherAgent) );
        REQUIRE_FALSE( pAgent->isThreat(pPolice) );
        REQUIRE_FALSE( pAgent->isThreat(pCivilian) );
        REQUIRE_FALSE( pAgent->isThreat(pCriminal) );
    }

    SECTION( "a player agent sees an armed police officer as a threat") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pArmedPolice = scenario.addPed(PedInstance::kPedTypePolice, 20, 20);
        pArmedPolice->setObjGroupID(PedInstance::kPoliceGroupId);
        PedInstance *pUnarmedPolice = scenario.addPed(PedInstance::kPedTypePolice, 22, 20);
        pUnarmedPolice->setObjGroupID(PedInstance::kPoliceGroupId);
        scenario.giveWeapon(pArmedPolice, fs_knl::Weapon::Uzi);

        // person_danger (0x31df0) admits police to the candidate list only
        // when they carry a lethal weapon (fatal_weapon).
        REQUIRE( pAgent->isThreat(pArmedPolice) );
        REQUIRE_FALSE( pAgent->isThreat(pUnarmedPolice) );
    }

    SECTION( "guards and enemy agents see player agents and agents and guards persuaded by the player as threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pPersuadedAgent = scenario.addPersuadedPed(PedInstance::kPedTypeAgent, 6, 5, pAgent);
        PedInstance *pPersuadedGuard = scenario.addPersuadedPed(PedInstance::kPedTypeGuard, 7, 5, pAgent);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 20, 20);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 22, 20);

        for (PedInstance *pObserver : {pGuard, pEnemyAgent}) {
            REQUIRE( pObserver->isThreat(pAgent) );
            REQUIRE( pObserver->isThreat(pPersuadedAgent) );
            REQUIRE( pObserver->isThreat(pPersuadedGuard) );
        }
    }

    SECTION( "enemy agents of rival syndicates see each other as threats but guards stay out of their rivalry") {
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 20, 20);
        PedInstance *pRivalAgent = scenario.addPed(PedInstance::kPedTypeAgent, 22, 20);
        pRivalAgent->setObjGroupID(7);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 24, 20);

        REQUIRE( pEnemyAgent->isThreat(pRivalAgent) );
        REQUIRE( pRivalAgent->isThreat(pEnemyAgent) );
        for (PedInstance *pAgent : {pEnemyAgent, pRivalAgent}) {
            REQUIRE_FALSE( pGuard->isThreat(pAgent) );
            REQUIRE_FALSE( pAgent->isThreat(pGuard) );
        }
    }

    SECTION( "a rival syndicate sees the player agents and the peds they persuaded as threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pPersuadedGuard = scenario.addPersuadedPed(PedInstance::kPedTypeGuard, 6, 5, pAgent);
        PedInstance *pRivalAgent = scenario.addPed(PedInstance::kPedTypeAgent, 22, 20);
        pRivalAgent->setObjGroupID(7);

        REQUIRE( pRivalAgent->isThreat(pAgent) );
        REQUIRE( pRivalAgent->isThreat(pPersuadedGuard) );
        REQUIRE( pAgent->isThreat(pRivalAgent) );
    }

    SECTION( "persuaded peds, police, civilians and criminals see no threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pPersuadedAgent = scenario.addPersuadedPed(PedInstance::kPedTypeAgent, 6, 5, pAgent);
        PedInstance *pPersuadedGuard = scenario.addPersuadedPed(PedInstance::kPedTypeGuard, 7, 5, pAgent);
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 20, 20);
        PedInstance *pCivilian = scenario.addPed(PedInstance::kPedTypeCivilian, 22, 20);
        PedInstance *pCriminal = scenario.addPed(PedInstance::kPedTypeCriminal, 24, 20);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 26, 20);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 28, 20);

        for (PedInstance *pObserver : {pPersuadedAgent, pPersuadedGuard, pPolice, pCivilian, pCriminal}) {
            REQUIRE_FALSE( pObserver->isThreat(pAgent) );
            REQUIRE_FALSE( pObserver->isThreat(pGuard) );
            REQUIRE_FALSE( pObserver->isThreat(pEnemyAgent) );
        }
    }

    SECTION( "guards and enemy agents do not see each other, police, civilians or criminals as threats") {
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 20, 20);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 22, 20);
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 24, 20);
        PedInstance *pCivilian = scenario.addPed(PedInstance::kPedTypeCivilian, 26, 20);
        PedInstance *pCriminal = scenario.addPed(PedInstance::kPedTypeCriminal, 28, 20);

        for (PedInstance *pObserver : {pGuard, pEnemyAgent}) {
            REQUIRE_FALSE( pObserver->isThreat(pGuard) );
            REQUIRE_FALSE( pObserver->isThreat(pEnemyAgent) );
            REQUIRE_FALSE( pObserver->isThreat(pPolice) );
            REQUIRE_FALSE( pObserver->isThreat(pCivilian) );
            REQUIRE_FALSE( pObserver->isThreat(pCriminal) );
        }
    }

    SECTION( "a persuaded civilian, police officer or criminal is never a threat to anyone") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pPersuadedCivilian = scenario.addPersuadedPed(PedInstance::kPedTypeCivilian, 6, 5, pAgent);
        PedInstance *pPersuadedPolice = scenario.addPersuadedPed(PedInstance::kPedTypePolice, 7, 5, pAgent);
        PedInstance *pPersuadedCriminal = scenario.addPersuadedPed(PedInstance::kPedTypeCriminal, 8, 5, pAgent);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 20, 20);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 22, 20);
        std::initializer_list<PedInstance *> persuadedPeds {pPersuadedCivilian, pPersuadedPolice, pPersuadedCriminal};

        // func_318fe skips `person[0x20] != 0`: a persuaded ped is never a
        // candidate, not even for the observer that persuaded it.
        for (PedInstance *pPersuaded : persuadedPeds) {
            REQUIRE_FALSE( pGuard->isThreat(pPersuaded) );
            REQUIRE_FALSE( pEnemyAgent->isThreat(pPersuaded) );
            // they joined the player's group
            REQUIRE_FALSE( pAgent->isThreat(pPersuaded) );
        }

        scenario.advance(10000);
        for (PedInstance *pPersuaded : persuadedPeds) {
            REQUIRE_FALSE( pGuard->isThreat(pPersuaded) );
            REQUIRE_FALSE( pEnemyAgent->isThreat(pPersuaded) );
        }
    }

    SECTION( "dead peds are never threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pOtherAgent = scenario.addPlayerAgent(6, 5);
        scenario.giveWeapon(pOtherAgent, fs_knl::Weapon::Minigun);
        PedInstance *pPersuadedCivilian = scenario.addPersuadedPed(PedInstance::kPedTypeCivilian, 7, 5, pOtherAgent);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 20, 20);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Minigun);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 22, 20);
        // let the civilian start following its persuader, which clears its actions
        scenario.advance(scenario.kTickDuration);

        for (PedInstance *pPed : {pAgent, pPersuadedCivilian}) {
            pPed->setStartHealth(1, true);
            scenario.hit(pPed, pGuard);
        }
        pGuard->setStartHealth(1, true);
        scenario.hit(pGuard, pOtherAgent);
        scenario.advance(2000);
        REQUIRE( pAgent->isDead() );
        REQUIRE( pPersuadedCivilian->isDead() );
        REQUIRE( pGuard->isDead() );

        REQUIRE_FALSE( pOtherAgent->isThreat(pGuard) );
        REQUIRE_FALSE( pEnemyAgent->isThreat(pAgent) );
        REQUIRE_FALSE( pEnemyAgent->isThreat(pPersuadedCivilian) );
    }
}

/*!
 * Pins the global dangerous-ped list, the port of `person_danger` (0x31df0)
 * that `person_intel` (0x31830) / `func_318fe` consume (inventory C3).
 * `flags` is the original `data_60676` word; the port does not model
 * `person[0x46]` (the fire aim gate), so bit 3 is always clear.
 */
TEST_CASE( "person_danger builds the global dangerous-ped list", "[kernel][scenario][threat]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();

    PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
    PedInstance *pUnarmedGuard = scenario.addPed(PedInstance::kPedTypeGuard, 6, 5);
    PedInstance *pArmedGuard = scenario.addPed(PedInstance::kPedTypeGuard, 7, 5);
    scenario.giveWeapon(pArmedGuard, fs_knl::Weapon::Pistol);
    PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 8, 5);
    PedInstance *pCivilian = scenario.addPed(PedInstance::kPedTypeCivilian, 9, 5);
    PedInstance *pCriminal = scenario.addPed(PedInstance::kPedTypeCriminal, 10, 5);

    mission.buildDangerList();

    auto flagsOf = [&mission](PedInstance *pPed) -> int {
        for (size_t i = 0; i < mission.numDangerousPeds(); i++) {
            if (mission.dangerEntry(i).pPed == pPed) {
                return mission.dangerEntry(i).flags;
            }
        }
        return -1;
    };

    // Agents are always candidates (person[0x1c] & 0x2 -> bit 4), armed or not.
    REQUIRE( flagsOf(pAgent) == fs_knl::Mission::kDangerFlagAgent );
    REQUIRE( flagsOf(pEnemyAgent) == fs_knl::Mission::kDangerFlagAgent );

    // Guards are candidates only while they carry a lethal weapon (bit 0).
    REQUIRE( flagsOf(pUnarmedGuard) == -1 );
    REQUIRE( flagsOf(pArmedGuard) == fs_knl::Mission::kDangerFlagLethalWeapon );

    // Civilians and criminals are not candidate classes (person[0x1c] & 0xe).
    REQUIRE( flagsOf(pCivilian) == -1 );
    REQUIRE( flagsOf(pCriminal) == -1 );

    // The armed-ped view is the bit-0 subset (guards/police with fatal_weapon).
    REQUIRE( mission.numArmedPeds() == 1 );
    REQUIRE( mission.armedPedAtIndex(0) == pArmedGuard );

    SECTION( "a CP-controlled agent is flagged with bit 5, not bit 4" ) {
        // Original InitAComputerPlayer (0x15660): person[0x1d] |= 0x10.
        pEnemyAgent->setCPControlled(true);
        mission.buildDangerList();
        REQUIRE( flagsOf(pEnemyAgent) == fs_knl::Mission::kDangerFlagCP );
    }

    SECTION( "a persuaded ped leaves the list (person[0x20] != 0)" ) {
        PedInstance *pPersuadedGuard = scenario.addPersuadedPed(PedInstance::kPedTypeGuard, 11, 5, pAgent);
        mission.buildDangerList();

        REQUIRE( flagsOf(pPersuadedGuard) == -1 );
        // A persuaded armed guard is not in the armed view either.
        scenario.giveWeapon(pPersuadedGuard, fs_knl::Weapon::Uzi);
        mission.buildDangerList();
        REQUIRE( flagsOf(pPersuadedGuard) == -1 );
    }

    SECTION( "a dead ped leaves the list (person[0xb] & 1)" ) {
        pArmedGuard->setHealth(0);
        mission.buildDangerList();
        REQUIRE( flagsOf(pArmedGuard) == -1 );
    }
}

/*!
 * R3: the observer's threat list is built from the previous tick's global
 * dangerous-ped list (`data_60674`), so a ped that only just became dangerous
 * is seen one tick later, exactly as in `person_intel` (0x31830).
 */
TEST_CASE( "person_intel consumes the previous tick's dangerous-ped list",
        "[kernel][scenario][threat]" ) {
    MissionScenario scenario;
    PedInstance *pObserver = scenario.addPlayerAgent(12, 10);
    scenario.giveWeapon(pObserver, fs_knl::Weapon::Pistol);
    PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 14, 10);

    // An unarmed guard is not a person_danger candidate.
    scenario.advance(2 * MissionScenario::kTickDuration);
    REQUIRE_FALSE( pObserver->trackedThreats().contains(pGuard) );

    // Arm the guard: the list is rebuilt at the end of this tick, after the
    // observer's scan, so it is not tracked yet.
    scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE_FALSE( pObserver->trackedThreats().contains(pGuard) );

    // The next tick's scan reads the list that now holds the armed guard.
    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE( pObserver->trackedThreats().contains(pGuard) );
}
