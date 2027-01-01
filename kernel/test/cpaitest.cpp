/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2027  Björn Nilsson <bnilsson@me.com>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as
 *  published by the Free Software Foundation, either version 3 of
 *  the License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/ia/cpai.h"
#include "fs-kernel/model/ped.h"
#include "fs-kernel/model/ipastim.h"
#include "testcase.h"

using fs_knl::CPAgent;
using fs_knl::CPManager;
using fs_knl::CPObjective;
using fs_knl::CPObjectiveList;
using fs_knl::kCPObjNeedsWeapon;
using fs_knl::kCPObjTypeGoto;
using fs_knl::kCPObjectiveAnyOwner;
using fs_knl::PedInstance;

TEST_CASE( "CP objective list", "[kernel][cpai]" ) {
    SECTION( "firstObjectiveInList follows the prev links to the list root") {
        CPObjectiveList list;
        // Objective 1's predecessor is 2, 2's is 3; 3 is the root.
        list.objectiveAt(1).prev = 2;
        list.objectiveAt(2).prev = 3;
        list.objectiveAt(3).prev = 0;

        REQUIRE( list.firstObjectiveInList(1) == 3 );
        // A step with no predecessor is its own root.
        REQUIRE( list.firstObjectiveInList(3) == 3 );
        // Out of range.
        REQUIRE( list.firstObjectiveInList(-1) == -1 );
        REQUIRE( list.firstObjectiveInList(200) == -1 );
    }

    SECTION( "firstObjectiveInList is robust against a cyclic list") {
        CPObjectiveList list;
        list.objectiveAt(1).prev = 2;
        list.objectiveAt(2).prev = 1;
        REQUIRE( list.firstObjectiveInList(1) == -1 );
    }

    SECTION( "canAgentDoMission checks team ownership") {
        CPObjectiveList list;
        CPAgent agent;
        agent.team = 2;

        CPObjective free = CPObjective();
        free.owner = kCPObjectiveAnyOwner;
        REQUIRE( list.canAgentDoMission(agent, free) );

        CPObjective mine = CPObjective();
        mine.owner = 2;
        REQUIRE( list.canAgentDoMission(agent, mine) );

        CPObjective other = CPObjective();
        other.owner = 3;
        REQUIRE_FALSE( list.canAgentDoMission(agent, other) );
    }

    SECTION( "canAgentDoMission checks the type-3 team binding") {
        CPObjectiveList list;
        CPAgent agent;
        agent.team = 4;

        CPObjective obj = CPObjective();
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType3;
        obj.x = 4;
        REQUIRE( list.canAgentDoMission(agent, obj) );

        obj.x = 5;
        REQUIRE_FALSE( list.canAgentDoMission(agent, obj) );
    }

    SECTION( "getObjective returns a free objective of the agent's team") {
        CPObjectiveList list;

        // Objective 1 is bound to another team.
        list.objectiveAt(1).owner = 9;
        list.objectiveAt(1).type = kCPObjTypeGoto;

        // Objective 2 is skipped (flag 0x10).
        list.objectiveAt(2).flags = fs_knl::kCPObjFlag10;
        list.objectiveAt(2).type = kCPObjTypeGoto;

        // Objective 3 is a valid free objective for team 1.
        list.objectiveAt(3).owner = 1;
        list.objectiveAt(3).type = kCPObjTypeGoto;

        CPAgent agent;
        agent.team = 1;
        REQUIRE( list.getObjective(agent) == 3 );
    }

    SECTION( "getObjective skips non-root steps and prefers the free one") {
        CPObjectiveList list;
        // Objective 1 has a predecessor, so it is not a list root (not free).
        list.objectiveAt(1).owner = kCPObjectiveAnyOwner;
        list.objectiveAt(1).prev = 2;
        list.objectiveAt(2).owner = kCPObjectiveAnyOwner;

        CPAgent agent;
        agent.team = 1;
        REQUIRE( list.getObjective(agent) == 2 );
    }

    SECTION( "getObjective returns -1 when nothing is available") {
        CPObjectiveList list;
        list.objectiveAt(1).owner = 9;   // other team only
        CPAgent agent;
        agent.team = 1;
        REQUIRE( list.getObjective(agent) == -1 );
    }
}

/*!
 * The `kCPObjNeedsWeapon` (0x08) flag makes `CPCanAgentDoMission` call
 * `person_has_weapon(ped, 0xc)`. The original level-file weapon type codes are
 * one above the port's `WeaponType` enum, so 0xc is the TimeBomb, not the
 * AccessCard (0xd).
 */
TEST_CASE( "CP equipment requirement", "[kernel][cpai]" ) {
    MissionScenario scenario;
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    CPObjectiveList list;
    CPAgent agent;
    agent.team = 0;
    agent.pPed = pEnemy;
    CPObjective obj;
    obj.owner = kCPObjectiveAnyOwner;
    obj.flags = kCPObjNeedsWeapon;

    REQUIRE_FALSE( list.canAgentDoMission(agent, obj) );
    // The AccessCard is type 0xd in the original numbering: it does not satisfy
    // the type-0xc requirement.
    scenario.giveWeapon(pEnemy, fs_knl::Weapon::AccessCard);
    REQUIRE_FALSE( list.canAgentDoMission(agent, obj) );
    scenario.giveWeapon(pEnemy, fs_knl::Weapon::TimeBomb);
    REQUIRE( list.canAgentDoMission(agent, obj) );
}

TEST_CASE( "CP turn manager", "[kernel][cpai]" ) {
    SECTION( "a turn runs every process_interval ticks") {
        fs_knl::CPManager mgr;
        mgr.setConfig(1, 1, 3, 0);
        CPAgent agent;
        agent.status = 2;
        agent.team = 1;
        mgr.setAgents({agent});

        // interval 3 -> turns at ticks 3 and 6.
        for (int i = 0; i < 8; ++i) {
            mgr.process();
        }
        REQUIRE( mgr.turnCount() == 2 );
        REQUIRE( mgr.processTimer() == 8 );
        REQUIRE( mgr.lastProcessTime() == 6 );
    }

    SECTION( "interval 0 runs a turn every tick") {
        fs_knl::CPManager mgr;
        mgr.setConfig(1, 1, 0, 0);
        CPAgent agent;
        agent.status = 2;
        mgr.setAgents({agent});
        for (int i = 0; i < 5; ++i) {
            mgr.process();
        }
        REQUIRE( mgr.turnCount() == 5 );
    }

    SECTION( "idle agents are skipped but the turn still counts") {
        fs_knl::CPManager mgr;
        mgr.setConfig(1, 1, 0, 0);
        CPAgent idle;
        idle.status = 0x0D;
        mgr.setAgents({idle});
        mgr.process();
        REQUIRE( mgr.turnCount() == 1 );
        // doTurn did not run, so the objective scratch is unchanged.
        REQUIRE( mgr.agents()[0].scratch == 0 );
    }

    SECTION( "setAgents resets the counters") {
        fs_knl::CPManager mgr;
        mgr.setConfig(1, 1, 0, 0);
        CPAgent agent;
        agent.status = 2;
        mgr.setAgents({agent});
        mgr.process();
        mgr.process();
        REQUIRE( mgr.turnCount() == 2 );
        mgr.setAgents({agent});
        REQUIRE( mgr.turnCount() == 0 );
        REQUIRE( mgr.processTimer() == 0 );
    }

    SECTION( "a turn leaves the agent's IPA levels unchanged") {
        // The original has no per-turn IPA boost: func_26c98 is
        // choose_best_weapon, and the CP agents' capabilities come from their
        // mods (level__CPLvlInit).
        fs_knl::CPManager mgr;
        mgr.setConfig(1, 1, 0, 0);

        fs_knl::PedInstance ped(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
        ped.adrenaline().setAmount(50);
        ped.perception().setAmount(50);
        ped.intelligence().setAmount(50);
        const uint8_t adrenalineAmount = ped.adrenaline().amount256();
        const uint8_t perceptionAmount = ped.perception().amount256();
        const uint8_t intelligenceAmount = ped.intelligence().amount256();

        CPAgent agent;
        agent.status = 2;
        agent.pPed = &ped;
        mgr.setAgents({agent});
        mgr.process();

        REQUIRE( ped.adrenaline().amount256() == adrenalineAmount );
        REQUIRE( ped.perception().amount256() == perceptionAmount );
        REQUIRE( ped.intelligence().amount256() == intelligenceAmount );
    }

    SECTION( "a turn sets up the objective") {
        fs_knl::CPManager mgr;
        mgr.setConfig(1, 1, 0, 0);

        CPObjectiveList objs;
        objs.objectiveAt(1).owner = kCPObjectiveAnyOwner;
        objs.objectiveAt(1).type = fs_knl::kCPObjType8;
        objs.objectiveAt(1).x = 42;
        mgr.setObjectives(std::move(objs));

        fs_knl::PedInstance ped(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
        ped.setStartHealth(16, true);
        CPAgent agent;
        agent.status = 2;
        agent.pPed = &ped;
        mgr.setAgents({agent});
        mgr.process();

        // CPSetupNewObjective: type 8 stores objective.x as the target thing.
        REQUIRE( mgr.agents()[0].targetThingIdx == 42 );
        REQUIRE( mgr.agents()[0].scratch == 1 );
    }

    SECTION( "a type-6 objective sets the agent status") {
        fs_knl::CPManager mgr;
        mgr.setConfig(1, 1, 0, 0);

        CPObjectiveList objs;
        objs.objectiveAt(1).owner = kCPObjectiveAnyOwner;
        objs.objectiveAt(1).type = fs_knl::kCPObjType6;
        mgr.setObjectives(std::move(objs));

        fs_knl::PedInstance ped(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
        ped.setStartHealth(16, true);
        CPAgent agent;
        agent.status = 2;
        agent.pPed = &ped;
        mgr.setAgents({agent});
        mgr.process();

        // func_168be: agent[+3] = 4.
        REQUIRE( mgr.agents()[0].status == 4 );
    }
}

/*!
 * Builds a CP agent slot that drives the given ped and runs a single turn.
 */
static void runCPTurn(MissionScenario &scenario, PedInstance *pPed, CPObjective objective,
        std::unordered_map<int16_t, PedInstance *> pedTargets = {},
        std::unordered_map<int16_t, fs_knl::Vehicle *> vehicleTargets = {}) {
    CPManager &mgr = scenario.mission().cpManager();
    mgr.setMission(&scenario.mission());
    mgr.setConfig(1, 1, 0, 0);

    CPObjectiveList objs;
    objs.objectiveAt(1) = objective;
    mgr.setObjectives(std::move(objs));
    mgr.setTargets(std::move(pedTargets), std::move(vehicleTargets));

    CPAgent agent;
    agent.status = 2;
    agent.team = 0;
    // Can-shoot mask (original `level__CPFlags`): shoot the human player's
    // agents (0x02) and rival CPU teams (0x04).
    agent.flags = 0x06;
    agent.pPed = pPed;
    mgr.setAgents({agent});
    mgr.process();
}

TEST_CASE( "CP objective behaviours", "[kernel][cpai]" ) {
    SECTION( "closestPlayerAgent returns the nearest player agent") {
        MissionScenario scenario;
        PedInstance *pFar = scenario.addPlayerAgent(20, 10);
        PedInstance *pNear = scenario.addPlayerAgent(8, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPManager mgr;
        mgr.setMission(&scenario.mission());
        REQUIRE( mgr.closestPlayerAgent(pEnemy) == pNear );
        REQUIRE( mgr.closestPlayerAgent(pEnemy) != pFar );
    }

    SECTION( "a type-8 objective without a weapon follows the target ped") {
        MissionScenario scenario;
        PedInstance *pTarget = scenario.addPlayerAgent(20, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType8;
        obj.x = 42;
        runCPTurn(scenario, pEnemy, obj, {{42, pTarget}}, {});

        // configureObjective stored the thing index; executeObjective resolved it.
        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeFollow) );
    }

    SECTION( "a type-10 objective walks toward the target vehicle when out of range") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::GenericCar *pCar = scenario.addCar(20, 20);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType10;
        obj.x = 7;
        runCPTurn(scenario, pEnemy, obj, {}, {{7, pCar}});

        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeWalk) );
    }

    SECTION( "a type-1 objective runs its step through process_action") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActSetTargetThing;
        obj.x = 99;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( scenario.mission().cpManager().agents()[0].targetThingIdx == 99 );
    }

    SECTION( "process_action clears the target ped") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActClearTarget;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( scenario.mission().cpManager().agents()[0].targetThingIdx == 0 );
    }

    SECTION( "a leave-vehicle step ejects the agent from its car") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::GenericCar *pCar = scenario.addCar(10, 10);
        pCar->setDriver(pEnemy);
        REQUIRE( pEnemy->inVehicle() == pCar );

        // Original process_action 0x19 (func_26362) sets state 7
        // MOVE_OUT_OF_VEHICLE; the port drops the passenger.
        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActLeaveVehicle;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->inVehicle() == nullptr );
    }
}

TEST_CASE( "CP player helpers", "[kernel][cpai]" ) {
    SECTION( "weakestPlayerAgent picks the lowest combat strength") {
        MissionScenario scenario;
        PedInstance *pHeavy = scenario.addPlayerAgent(10, 10);
        PedInstance *pLight = scenario.addPlayerAgent(12, 10);
        scenario.giveWeapon(pHeavy, fs_knl::Weapon::Laser);
        scenario.giveWeapon(pLight, fs_knl::Weapon::Pistol);

        CPManager mgr;
        mgr.setMission(&scenario.mission());
        // Laser weighs 112, Pistol 1: the pistol carrier is the weakest.
        REQUIRE( mgr.weakestPlayerAgent() == pLight );
    }

    SECTION( "the chest mod and health weight the combat strength") {
        // Both carry a pistol, so the weapon sum treats them as equal. The
        // original multiplies by (Chest version + 1) and doubles a healthy
        // agent: the unarmoured, low-health one must win.
        MissionScenario scenario;
        PedInstance *pStrong = scenario.addPlayerAgent(10, 10);
        PedInstance *pWeak = scenario.addPlayerAgent(12, 10);
        scenario.giveWeapon(pStrong, fs_knl::Weapon::Pistol);
        scenario.giveWeapon(pWeak, fs_knl::Weapon::Pistol);
        pStrong->addMod(scenario.mod(fs_knl::Mod::MOD_CHEST, fs_knl::Mod::MOD_V3));
        pStrong->setStartHealth(20, true);  // healthy -> x2
        pWeak->setStartHealth(4, true);     // not > 4 -> x1

        CPManager mgr;
        mgr.setMission(&scenario.mission());
        REQUIRE( mgr.weakestPlayerAgent() == pWeak );
    }

    SECTION( "a type-3 objective with no target engages the weakest player in range") {
        MissionScenario scenario;
        // The strongest player is far, the weakest is within detection range:
        // the fallback only reacts when the player is close.
        PedInstance *pHeavy = scenario.addPlayerAgent(25, 25);
        PedInstance *pLight = scenario.addPlayerAgent(4, 2);
        scenario.giveWeapon(pHeavy, fs_knl::Weapon::Laser);
        scenario.giveWeapon(pLight, fs_knl::Weapon::Pistol);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
        // The faithful detection range comes from the best held weapon; without
        // one it is 0 and the objective never picks a target.
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType3;
        runCPTurn(scenario, pEnemy, obj);

        // The close, weak player is in weapon range, so the agent fires.
        REQUIRE( pEnemy->isUsingWeapon() );
    }

    SECTION( "a type-5 objective stores the team's list start") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType5;
        obj.x = 7;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( scenario.mission().cpManager().teamObjective(0) == 7 );
    }

    SECTION( "a turn refills the wielded weapon to a quarter magazine") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::WeaponInstance *pWeapon =
            scenario.giveWeapon(pEnemy, fs_knl::Weapon::Uzi);
        pWeapon->setAmmoRemaining(1);
        int expected = pWeapon->ammoCapacity() / 4;

        CPManager mgr;
        mgr.setConfig(1, 1, 0, 0);
        CPAgent agent;
        agent.status = 2;
        agent.team = 0;
        agent.pPed = pEnemy;
        mgr.setAgents({agent});
        mgr.process();

        REQUIRE( pWeapon->ammoRemaining() == expected );
    }

    SECTION( "livingPlayerAgents is true while a player agent lives") {
        MissionScenario scenario;
        scenario.addPlayerAgent(10, 10);
        scenario.addPed(PedInstance::kPedTypeAgent, 5, 5);

        CPManager mgr;
        mgr.setMission(&scenario.mission());
        REQUIRE( mgr.livingPlayerAgents() );
    }

    SECTION( "an agent shoots a visible target in range") {
        MissionScenario scenario;
        PedInstance *pTarget = scenario.addPlayerAgent(25, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::LongRange);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType8;
        obj.x = 5;
        runCPTurn(scenario, pEnemy, obj, {{5, pTarget}}, {});

        REQUIRE( pEnemy->isUsingWeapon() );
    }

    SECTION( "an agent with a wall in the way walks instead of shooting") {
        MissionScenario scenario;
        PedInstance *pTarget = scenario.addPlayerAgent(25, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::LongRange);
        // The faithful sight ray samples person[8] + 0x80, so the wall must
        // span the eye cell one level above the walk level (re/docs/13-oracle.md).
        scenario.addWall(17, 10, MissionScenario::kWalkLevel + 1);
        scenario.addWall(18, 10, MissionScenario::kWalkLevel + 1);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType8;
        obj.x = 5;
        runCPTurn(scenario, pEnemy, obj, {{5, pTarget}}, {});

        REQUIRE_FALSE( pEnemy->isUsingWeapon() );
        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeFollow) );
    }

    SECTION( "an agent follows rather than shoots a member of its own group") {
        MissionScenario scenario;
        PedInstance *pBuddy = scenario.addPed(PedInstance::kPedTypeAgent, 12, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        // In pistol range of the buddy, but both are enemy agents.
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType8;
        obj.x = 5;
        runCPTurn(scenario, pEnemy, obj, {{5, pBuddy}}, {});

        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeFollow) );
    }
}

TEST_CASE( "CP nearest-player objective stays idle until close", "[kernel][cpai]" ) {
    auto runType7 = [](MissionScenario &scenario, PedInstance *pEnemy) {
        CPManager &mgr = scenario.mission().cpManager();
        mgr.setMission(&scenario.mission());
        mgr.setConfig(1, 1, 0, 0);
        CPObjectiveList objs;
        objs.objectiveAt(1).owner = kCPObjectiveAnyOwner;
        objs.objectiveAt(1).type = fs_knl::kCPObjType7;
        mgr.setObjectives(std::move(objs));
        CPAgent agent;
        agent.status = 2;
        agent.team = 0;
        agent.flags = 0x06;  // shoot the human player's agents
        agent.pPed = pEnemy;
        mgr.setAgents({agent});
        mgr.process();
    };

    SECTION( "a distant player is ignored") {
        MissionScenario scenario;
        scenario.addPlayerAgent(35, 35);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Minigun);

        runType7(scenario, pEnemy);

        // No order and no shot: the agent stands guard.
        REQUIRE( pEnemy->currentAction() == nullptr );
        REQUIRE_FALSE( pEnemy->isUsingWeapon() );
    }

    SECTION( "a close player is engaged") {
        MissionScenario scenario;
        scenario.addPlayerAgent(5, 2);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);

        runType7(scenario, pEnemy);

        REQUIRE( pEnemy->isUsingWeapon() );
    }

    SECTION( "a close player is engaged even at neutral Perception") {
        MissionScenario scenario;
        scenario.addPlayerAgent(5, 2);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        // The shipped missions' peds are neutral, so the detection range is 0;
        // the original func_168c7 uses the fixed 0xf00 instead.
        pEnemy->initAllLevelsForIPAType(IPAStim::Perception, 128, 128, 128);
        REQUIRE( pEnemy->getDetectionRange() == 0 );

        runType7(scenario, pEnemy);

        REQUIRE( pEnemy->isUsingWeapon() );
    }
}

/*!
 * Mission 1 declares no free objective other than index 0 (its default
 * type-3 "attack the weakest player" entry). CPGetObjective skips that slot
 * in its two passes, so `CPDoTurn` must fall back to it: otherwise the mission's
 * enemy agents never receive an objective and stand idle when the player walks
 * up to them. The reaction does not depend on the player's weapon, so it fires
 * at an unarmed player as well.
 */
TEST_CASE( "CP default objective fallback", "[kernel][cpai]" ) {
    auto runDefault = [](MissionScenario &scenario, PedInstance *pEnemy,
                         uint8_t flags = 0x06) {
        // CP-controlled so the per-ped hostile tick does not add its own fire.
        pEnemy->setCPControlled(true);
        CPManager &mgr = scenario.mission().cpManager();
        mgr.setMission(&scenario.mission());
        mgr.setConfig(1, 1, 0, 0);
        CPObjectiveList objs;
        // Only the mission's default objective (index 0) is defined.
        objs.objectiveAt(0).owner = kCPObjectiveAnyOwner;
        objs.objectiveAt(0).type = fs_knl::kCPObjType3;
        mgr.setObjectives(std::move(objs));
        CPAgent agent;
        agent.status = 2;
        agent.team = 0;
        agent.flags = flags;  // 0x02/0x04: shoot the human player's agents
        agent.pPed = pEnemy;
        mgr.setAgents({agent});
        mgr.process();
    };

    SECTION( "an unarmed player in range is engaged through the default objective" ) {
        MissionScenario scenario;
        PedInstance *pPlayer = scenario.addPlayerAgent(4, 2);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        // The shipped missions' peds have neutral Perception (dependency ==
        // effect), for which `get_person_perception` returns 0. The default
        // objective must still pick a target: the original `weakest_player`
        // has no detection-range gate.
        pEnemy->initAllLevelsForIPAType(IPAStim::Perception, 128, 128, 128);
        REQUIRE( pEnemy->getDetectionRange() == 0 );

        runDefault(scenario, pEnemy);

        // The type-3 fallback picks the weakest player (armed or not).
        REQUIRE_FALSE( pPlayer->isArmed() );
        REQUIRE( pEnemy->isUsingWeapon() );
    }

    SECTION( "mission 1 flags (0) and neutral Perception still make the agent walk at the player" ) {
        MissionScenario scenario;
        scenario.addPlayerAgent(4, 2);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 30, 30);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        // Mission 1: level__CPFlags 0 and neutral IPA, so the agent can neither
        // shoot the player's agents (`CPShouldIShootMyTarget`) nor see them
        // (`get_person_perception` returns 0), but the default objective must
        // still make it react by walking up to the weakest player.
        pEnemy->initAllLevelsForIPAType(IPAStim::Perception, 128, 128, 128);

        runDefault(scenario, pEnemy, 0x00);

        REQUIRE_FALSE( pEnemy->isUsingWeapon() );
        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeFollow) );
    }

    SECTION( "the default objective is ignored when there is none" ) {
        MissionScenario scenario;
        scenario.addPlayerAgent(4, 2);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);

        CPManager &mgr = scenario.mission().cpManager();
        mgr.setMission(&scenario.mission());
        mgr.setConfig(1, 1, 0, 0);
        mgr.setObjectives(CPObjectiveList());
        CPAgent agent;
        agent.status = 2;
        agent.team = 0;
        agent.flags = 0x06;
        agent.pPed = pEnemy;
        mgr.setAgents({agent});
        mgr.process();

        REQUIRE_FALSE( pEnemy->isUsingWeapon() );
    }
}

/*!
 * Original `CPDoTurn` parks a dead agent in status 0x05 and returns. Without
 * that the CP AI kept issuing a follow order every turn and the corpse slid
 * toward the target.
 */
TEST_CASE( "CP dead agent is parked", "[kernel][cpai]" ) {
    MissionScenario scenario;
    scenario.addPlayerAgent(4, 2);
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 30, 30);
    scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
    pEnemy->setHealth(-1);
    REQUIRE( pEnemy->isDead() );

    CPManager &mgr = scenario.mission().cpManager();
    mgr.setMission(&scenario.mission());
    mgr.setConfig(1, 1, 0, 0);
    CPObjectiveList objs;
    objs.objectiveAt(0).owner = kCPObjectiveAnyOwner;
    objs.objectiveAt(0).type = fs_knl::kCPObjType3;
    mgr.setObjectives(std::move(objs));
    CPAgent agent;
    agent.status = 2;
    agent.team = 0;
    agent.flags = 0x06;
    agent.pPed = pEnemy;
    mgr.setAgents({agent});
    mgr.process();

    REQUIRE( mgr.agents()[0].status == 0x05 );
    REQUIRE_FALSE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeFollow) );
}

/*!
 * `func_26c98` (the process_action 0x11 `choose_best_weapon` handler) resets
 * the three IPA effect bytes to 0xff. This is the player's both-button command /
 * the CP BestWeapon bridge -- there is no automatic per-turn IPA boost.
 */
TEST_CASE( "a BestWeapon step resets the three IPA effects", "[kernel][cpai]" ) {
    MissionScenario scenario;
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
    pEnemy->adrenaline().setEffect256(0x10);
    pEnemy->intelligence().setEffect256(0x20);
    pEnemy->perception().setEffect256(0x30);

    CPObjective obj;
    obj.owner = kCPObjectiveAnyOwner;
    obj.type = fs_knl::kCPObjTypeGoto;
    obj.stepType = fs_knl::kCPActBestWeapon;
    runCPTurn(scenario, pEnemy, obj);

    REQUIRE( pEnemy->adrenaline().effect256() == 0xff );
    REQUIRE( pEnemy->intelligence().effect256() == 0xff );
    REQUIRE( pEnemy->perception().effect256() == 0xff );
}

/*!
 * `Mission::start` only adds the enemy agent's weapon to its inventory; the
 * original `InitAComputerPlayer` also wields it. `CPFollowAndAttackTarget`
 * reads `selectedWeapon()`, so an unselected weapon made the agent walk up to
 * the player but never fire.
 */
TEST_CASE( "CP agent wields a weapon to fire", "[kernel][cpai]" ) {
    MissionScenario scenario;
    scenario.addPlayerAgent(4, 2);
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
    // CP-controlled so the per-ped hostile tick does not add its own fire.
    pEnemy->setCPControlled(true);
    scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
    // The inventory holds the pistol but nothing is in hand.
    pEnemy->deselectWeapon();
    REQUIRE( pEnemy->selectedWeapon() == nullptr );

    CPManager &mgr = scenario.mission().cpManager();
    mgr.setMission(&scenario.mission());
    mgr.setConfig(1, 1, 0, 0);
    CPObjectiveList objs;
    objs.objectiveAt(0).owner = kCPObjectiveAnyOwner;
    objs.objectiveAt(0).type = fs_knl::kCPObjType3;
    mgr.setObjectives(std::move(objs));
    CPAgent agent;
    agent.status = 2;
    agent.team = 0;
    agent.flags = 0x06;
    agent.pPed = pEnemy;
    mgr.setAgents({agent});
    mgr.process();

    REQUIRE( pEnemy->selectedWeapon() != nullptr );
    REQUIRE( pEnemy->isUsingWeapon() );
}

/*!
 * Original `CPFollowAndAttackTarget` ends with process_action 0x14
 * (func_264c8), writing Adrenaline=0xff and Intelligence=Perception=0x7f into
 * person[0x49]/[0x4d]/[0x51]. The 0xff Adrenaline effect is what takes an
 * engaged CP agent off the `get_person_speed` 0x10 floor, so a Legs V3 enemy
 * (-m 37) runs at its speed stat instead of always trudging.
 */
TEST_CASE( "CP engaging boosts the adrenaline that makes it run", "[kernel][cpai]" ) {
    MissionScenario scenario;
    scenario.addPlayerAgent(4, 2);
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
    pEnemy->setCPControlled(true);
    scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
    // Neutral IPA: the effect equals the dependency, so the speed floor applies.
    pEnemy->adrenaline().setEffect256(0x80);
    pEnemy->intelligence().setEffect256(0x80);
    pEnemy->perception().setEffect256(0x80);

    CPManager &mgr = scenario.mission().cpManager();
    mgr.setMission(&scenario.mission());
    mgr.setConfig(1, 1, 0, 0);
    CPObjectiveList objs;
    objs.objectiveAt(0).owner = kCPObjectiveAnyOwner;
    objs.objectiveAt(0).type = fs_knl::kCPObjType3;
    mgr.setObjectives(std::move(objs));
    CPAgent agent;
    agent.status = 2;
    agent.team = 0;
    agent.flags = 0x06;
    agent.pPed = pEnemy;
    mgr.setAgents({agent});
    mgr.process();

    REQUIRE( pEnemy->adrenaline().effect256() == 0xff );
    REQUIRE( pEnemy->intelligence().effect256() == 0x7f );
    REQUIRE( pEnemy->perception().effect256() == 0x7f );
}

/*!
 * `level__CPWieldedWeaponType` is an **original** weapon type code (1 =
 * Persuadatron, 2 = Pistol, 6 = Minigun, 7 = Laser, ...), while the port's
 * `Weapon::WeaponType` enum is shifted by one. Casting the raw value gave the
 * mission 37 agents (code 6 = Minigun) a Laser, which is the "enemies snipe
 * you at spawn with lasers" regression; 21 other shipped data_plus missions
 * were shifted the same way.
 */
TEST_CASE( "CP wielded weapon type is decoded as an original code", "[kernel][cpai]" ) {
    MissionScenario scenario;
    // The squad occupies indices 0..3; `Mission::start` arms the peds from
    // `squad_->size()` onwards, like the shipped levels' 8.. enemy agents.
    scenario.addPlayerAgent(2, 2);
    scenario.addPlayerAgent(4, 2);
    scenario.addPlayerAgent(6, 2);
    scenario.addPlayerAgent(8, 2);
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    REQUIRE( pEnemy->numWeapons() == 0 );

    CPManager &mgr = scenario.mission().cpManager();
    // Original type 6 = Minigun. The port enum's 6 is the Laser.
    mgr.setLevelFlags(0x06, 0x06, false, false);

    scenario.mission().start(scenario.weaponManager());

    REQUIRE( pEnemy->numWeapons() == 1 );
    REQUIRE( pEnemy->weapon(0)->isInstanceOf(fs_knl::Weapon::Minigun) );
    REQUIRE_FALSE( pEnemy->weapon(0)->isInstanceOf(fs_knl::Weapon::Laser) );

    // The original mapping the fix relies on.
    REQUIRE( fs_knl::Weapon::fromOriginalType(0x06) == fs_knl::Weapon::Minigun );
    REQUIRE( fs_knl::Weapon::fromOriginalType(0x07) == fs_knl::Weapon::Laser );
}

/*!
 * When the last player agent dies the CP agent must stop its automatic burst
 * instead of emptying the magazine (refilled each turn) at the corpse.
 */
TEST_CASE( "CP stops firing when the player dies", "[kernel][cpai]" ) {
    MissionScenario scenario;
    PedInstance *pPlayer = scenario.addPlayerAgent(3, 2);
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 2, 2);
    // CP-controlled so the per-ped hostile tick does not add its own fire.
    pEnemy->setCPControlled(true);
    fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pEnemy, fs_knl::Weapon::Uzi);

    CPManager &mgr = scenario.mission().cpManager();
    mgr.setMission(&scenario.mission());
    mgr.setConfig(1, 1, 0, 0);
    CPObjectiveList objs;
    objs.objectiveAt(0).owner = kCPObjectiveAnyOwner;
    objs.objectiveAt(0).type = fs_knl::kCPObjType3;
    mgr.setObjectives(std::move(objs));
    CPAgent agent;
    agent.status = 2;
    agent.team = 0;
    agent.flags = 0x06;
    agent.pPed = pEnemy;
    mgr.setAgents({agent});
    mgr.process();
    REQUIRE( pEnemy->isUsingWeapon() );

    // Let the aim-gate-capped burst finish (2 triggers for the Uzi).
    scenario.advance(5 * MissionScenario::kTickDuration);

    pPlayer->setHealth(-1);
    REQUIRE( pPlayer->isDead() );
    // No living player: the CP turn picks no target and does not start another
    // burst, so the corpse is no longer fired at (the per-turn ammo refill still
    // runs, so check the fire state, not the ammo).
    scenario.advance(6 * MissionScenario::kTickDuration);
    REQUIRE_FALSE( pEnemy->isUsingWeapon() );
}

/*!
 * `level_failed`/`level_complete` only latch `byte_60AFC`; the main loop keeps
 * running the world passes until SPACE is pressed. The CP turn counter must
 * therefore keep advancing after the mission is over, and it is the CP target
 * selection (a dead squad leaves no target) that stops the firing, not a
 * frozen simulation.
 */
TEST_CASE( "a finished mission keeps simulating", "[kernel][cpai]" ) {
    MissionScenario scenario;
    scenario.addPlayerAgent(4, 2);
    scenario.addPed(PedInstance::kPedTypeAgent, 30, 30);

    scenario.mission().endWithStatus(fs_knl::Mission::kMissionStatusFailed);
    uint32_t before = scenario.mission().cpManager().processTimer();
    scenario.advance(10 * MissionScenario::kTickDuration);
    REQUIRE( scenario.mission().cpManager().processTimer() == before + 10 );
}

/*!
 * `CPShootPerson` opens the aim gate (person[0x46] = weapons_time_in_use[type])
 * for one `person_use_weapon` per CP turn. The port's automatic action is
 * unbounded by default (the player's GUARD_AREA behaviour re-engages every
 * loop); the CP bridge must cap it so an automatic weapon does not dump the
 * whole magazine each turn.
 */
TEST_CASE( "an automatic burst can be capped to the aim gate", "[kernel][cpai]" ) {
    MissionScenario scenario;
    // Player agents must be the first peds of the mission.
    PedInstance *pTarget = scenario.addPlayerAgent(12, 10);
    PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    // CP-controlled so the per-ped hostile tick does not add its own fire.
    pEnemy->setCPControlled(true);
    fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pEnemy, fs_knl::Weapon::Uzi);
    int cap = pUzi->getClass()->timeInUse();
    REQUIRE( cap > 1 );
    int fullAmmo = pUzi->ammoRemaining();

    pEnemy->addActionShootAt(fs_knl::WorldPoint(pTarget->position()),
        fs_knl::kShotAutonomous, cap);
    scenario.advance(4 * MissionScenario::kTickDuration);

    // At most the aim gate worth of triggers, not the whole magazine.
    REQUIRE( pUzi->ammoRemaining() >= fullAmmo - cap );
    REQUIRE( pUzi->ammoRemaining() > 0 );
}

TEST_CASE( "CP process_action bridge", "[kernel][cpai]" ) {
    SECTION( "a group command reaches every agent of the team") {
        MissionScenario scenario;
        PedInstance *pOne = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        PedInstance *pTwo = scenario.addPed(PedInstance::kPedTypeAgent, 12, 10);

        CPManager &mgr = scenario.mission().cpManager();
        mgr.setConfig(1, 2, 0, 0);

        CPObjectiveList objs;
        objs.objectiveAt(1).owner = kCPObjectiveAnyOwner;
        objs.objectiveAt(1).type = kCPObjTypeGoto;
        objs.objectiveAt(1).stepType = fs_knl::kCPActGroupGotoPoint;
        // The command packet coordinates are world units (the original
        // process_action stores packet[0] directly in person[0x2e]).
        objs.objectiveAt(1).x = 5 * 256;
        objs.objectiveAt(1).y = 10 * 256;
        objs.objectiveAt(1).z = 1 * 128;
        mgr.setObjectives(std::move(objs));

        CPAgent a1;
        a1.status = 2; a1.team = 0; a1.pPed = pOne;
        CPAgent a2;
        a2.status = 2; a2.team = 0; a2.pPed = pTwo;
        mgr.setAgents({a1, a2});
        mgr.process();

        REQUIRE( pOne->isCurrentActionOfType(fs_knl::Action::kActTypeWalk) );
        REQUIRE( pTwo->isCurrentActionOfType(fs_knl::Action::kActTypeWalk) );
        // kCPActGroupGotoPoint (func_25c58) places the team on a 2x2 grid around
        // the packet tile: member 0 -> +(0x40, 0x40), member 1 -> +(0x40, 0xc0).
        auto *pWalkOne = static_cast<fs_knl::WalkAction *>(pOne->currentAction());
        auto *pWalkTwo = static_cast<fs_knl::WalkAction *>(pTwo->currentAction());
        REQUIRE( pWalkOne->destination().tx == 5 );
        REQUIRE( pWalkOne->destination().ox == 0x40 );
        REQUIRE( pWalkOne->destination().ty == 10 );
        REQUIRE( pWalkOne->destination().oy == 0x40 );
        REQUIRE( pWalkTwo->destination().tx == 5 );
        REQUIRE( pWalkTwo->destination().ox == 0x40 );
        REQUIRE( pWalkTwo->destination().ty == 10 );
        REQUIRE( pWalkTwo->destination().oy == 0xc0 );
    }

    SECTION( "best-weapon selects the highest choose_best_weapon preference") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        fs_knl::WeaponInstance *pLaser = scenario.giveWeapon(pEnemy, fs_knl::Weapon::Laser);
        pEnemy->selectWeapon(static_cast<size_t>(0));  // start on the pistol

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActBestWeapon;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->selectedWeapon() == pLaser );
    }

    SECTION( "weapon-of-type selects that weapon") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::WeaponInstance *pLaser = scenario.giveWeapon(pEnemy, fs_knl::Weapon::Laser);
        // Giving the pistol last leaves it selected.
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActWeaponOfType;
        obj.x = 0x07;  // original type code for the Laser
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->selectedWeapon() == pLaser );
    }

    SECTION( "an explode command kills the agent") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActExplode;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->isDead() );
    }
}

/*!
 * The B7 bridges: the process_action types that used to be no-ops. Their
 * x/y/z write the IPA effect bytes (person+0x49/0x4d/0x51, which FreeSynd
 * called "aim offsets"), the state handlers enter GUARD_AREA / RUN_AWAY /
 * FOLLOW_AND_ATTACK, and the network commands stay deliberate single-player
 * no-ops.
 */
TEST_CASE( "CP process_action aim and state bridges", "[kernel][cpai]" ) {
    SECTION( "a set-aim step (0x14) writes the three IPA effect bytes") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pEnemy->adrenaline().setEffect256(0x80);
        pEnemy->intelligence().setEffect256(0x80);
        pEnemy->perception().setEffect256(0x80);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActSetAim;
        obj.x = 0x7f;
        obj.y = 0x80;
        obj.z = 0xff;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->adrenaline().effect256() == 0x7f );
        REQUIRE( pEnemy->intelligence().effect256() == 0x80 );
        REQUIRE( pEnemy->perception().effect256() == 0xff );
    }

    SECTION( "a set-aim step leaves a 0xFFFF axis unchanged") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pEnemy->adrenaline().setEffect256(0x11);
        pEnemy->intelligence().setEffect256(0x22);
        pEnemy->perception().setEffect256(0x33);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActSetAim;
        obj.x = 0x40;
        obj.y = -1;  // 0xFFFF: leave unchanged
        obj.z = -1;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->adrenaline().effect256() == 0x40 );
        REQUIRE( pEnemy->intelligence().effect256() == 0x22 );
        REQUIRE( pEnemy->perception().effect256() == 0x33 );
    }

    SECTION( "a set-aim step on a dead ped is ignored") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pEnemy->setHealth(-1);
        pEnemy->adrenaline().setEffect256(0x11);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActSetAim;
        obj.x = 0xff;
        obj.y = 0xff;
        obj.z = 0xff;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->adrenaline().effect256() == 0x11 );
    }

    SECTION( "an aim-axis step (0x0c..0x0e) writes the group member in packet.x") {
        MissionScenario scenario;
        PedInstance *pOne = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        PedInstance *pTwo = scenario.addPed(PedInstance::kPedTypeAgent, 12, 10);
        pOne->perception().setEffect256(0x11);
        pTwo->perception().setEffect256(0x11);

        CPManager &mgr = scenario.mission().cpManager();
        mgr.setConfig(1, 2, 0, 0);
        CPObjectiveList objs;
        objs.objectiveAt(1).owner = kCPObjectiveAnyOwner;
        objs.objectiveAt(1).type = kCPObjTypeGoto;
        objs.objectiveAt(1).stepType = fs_knl::kCPActSetAimZ;
        objs.objectiveAt(1).x = 1;     // teammate index
        objs.objectiveAt(1).y = 0xab;  // effect value
        mgr.setObjectives(std::move(objs));

        CPAgent a1;
        a1.status = 2; a1.team = 0; a1.pPed = pOne;
        CPAgent a2;
        a2.status = 2; a2.team = 0; a2.pPed = pTwo;
        mgr.setAgents({a1, a2});
        mgr.process();

        REQUIRE( pOne->perception().effect256() == 0x11 );
        REQUIRE( pTwo->perception().effect256() == 0xab );
    }

    SECTION( "a group aim-axis step (0x2c..0x2e) writes every teammate") {
        MissionScenario scenario;
        PedInstance *pOne = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        PedInstance *pTwo = scenario.addPed(PedInstance::kPedTypeAgent, 12, 10);
        pOne->adrenaline().setEffect256(0x11);
        pTwo->adrenaline().setEffect256(0x11);

        CPManager &mgr = scenario.mission().cpManager();
        mgr.setConfig(1, 2, 0, 0);
        CPObjectiveList objs;
        objs.objectiveAt(1).owner = kCPObjectiveAnyOwner;
        objs.objectiveAt(1).type = kCPObjTypeGoto;
        objs.objectiveAt(1).stepType = fs_knl::kCPActGroupSetAimX;
        objs.objectiveAt(1).y = 0x55;
        mgr.setObjectives(std::move(objs));

        CPAgent a1;
        a1.status = 2; a1.team = 0; a1.pPed = pOne;
        CPAgent a2;
        a2.status = 2; a2.team = 0; a2.pPed = pTwo;
        mgr.setAgents({a1, a2});
        mgr.process();

        REQUIRE( pOne->adrenaline().effect256() == 0x55 );
        REQUIRE( pTwo->adrenaline().effect256() == 0x55 );
    }

    SECTION( "a state-1c step enters GUARD_AREA and clears the hug timer") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pEnemy->setHugTimer(0x1234);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActState1C;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->newStatePerson() == PedInstance::kPersonStateGuardArea );
        REQUIRE( pEnemy->hugTimer() == -1 );
    }

    SECTION( "a state-1f step enters RUN_AWAY with the linked person") {
        MissionScenario scenario;
        PedInstance *pTarget = scenario.addPlayerAgent(20, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActState1F;
        obj.x = 5;       // thing index of the linked person
        obj.y = 0x1234;  // state timer
        runCPTurn(scenario, pEnemy, obj, {{5, pTarget}}, {});

        REQUIRE( pEnemy->targetPerson() == pTarget );
        REQUIRE( pEnemy->stateTimer() == 0x1234 );
        REQUIRE( pEnemy->newStatePerson() == PedInstance::kPersonStateRunAway );
    }

    SECTION( "a state-20 step enters FOLLOW_AND_ATTACK with the linked person") {
        MissionScenario scenario;
        PedInstance *pTarget = scenario.addPlayerAgent(20, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActState20;
        obj.x = 5;
        obj.y = 0x10;
        runCPTurn(scenario, pEnemy, obj, {{5, pTarget}}, {});

        REQUIRE( pEnemy->targetPerson() == pTarget );
        REQUIRE( pEnemy->stateTimer() == 0x10 );
        REQUIRE( pEnemy->newStatePerson() == PedInstance::kPersonStateFollowAndAttack );
    }

    SECTION( "a set-player-offset step does not eject the agent from its car") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::GenericCar *pCar = scenario.addCar(10, 10);
        pCar->setDriver(pEnemy);
        REQUIRE( pEnemy->inVehicle() == pCar );

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActSetPlayerOffset;
        obj.x = 1;  // would select a group member in the original
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->inVehicle() == pCar );
    }

    SECTION( "a network-init step is a single-player no-op") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::GenericCar *pCar = scenario.addCar(10, 10);
        pCar->setDriver(pEnemy);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = kCPObjTypeGoto;
        obj.stepType = fs_knl::kCPActNetworkInit;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->inVehicle() == pCar );
    }
}

TEST_CASE( "autonomous automatic burst fires until the magazine is empty", "[kernel][cpai]" ) {
    MissionScenario scenario;
    PedInstance *pShooter = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    fs_knl::WeaponInstance *pMinigun = scenario.giveWeapon(pShooter, fs_knl::Weapon::Minigun);

    fs_knl::TilePoint pos = pShooter->position();
    fs_knl::WorldPoint aim;
    aim.x = pos.tx * 256 + pos.ox + 256;
    aim.y = pos.ty * 256 + pos.oy;
    aim.z = pos.tz * 128 + pos.oz;
    pShooter->addActionShootAt(aim, fs_knl::kShotAutonomous);
    REQUIRE( pShooter->isUsingWeapon() );

    // Run the use-weapon action directly, without the behaviour re-engaging.
    // Original move_weapons (0x3a970): the weapon fires one trigger per game
    // loop while the aim gate (person[0x46] = weapons_time_in_use[type]) is
    // open, so an autonomous automatic burst is bounded only by the magazine,
    // not by an invented timer.
    int steps = 20000 / MissionScenario::kTickDuration;
    for (int i = 0; i < steps && pShooter->isUsingWeapon(); ++i) {
        pShooter->executeUseWeaponAction(MissionScenario::kTickDuration, &scenario.mission());
    }
    REQUIRE_FALSE( pShooter->isUsingWeapon() );
    REQUIRE( pMinigun->ammoRemaining() == 0 );
}

TEST_CASE( "CP type-2 objective and persuasion", "[kernel][cpai]" ) {
    SECTION( "a type-2 objective drops the time bomb") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::TimeBomb);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType2;
        runCPTurn(scenario, pEnemy, obj);

        // func_16612 searches for weapon type 0xc (the TimeBomb; the level-file
        // codes are one above the port enum, the AccessCard is 0xd) and issues
        // process_action 0x0a = state 0x0a (DROP_WEAPON). The port installs a
        // PutdownWeaponAction, which arms a TimeBomb when it is dropped.
        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeDrop) );
    }

    SECTION( "a type-9 objective selects the Persuadatron") {
        MissionScenario scenario;
        PedInstance *pTarget = scenario.addPlayerAgent(30, 30);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::WeaponInstance *pPersuadatron =
            scenario.giveWeapon(pEnemy, fs_knl::Weapon::Persuadatron);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType9;
        obj.x = 3;
        runCPTurn(scenario, pEnemy, obj, {{3, pTarget}}, {});

        REQUIRE( pEnemy->selectedWeapon() == pPersuadatron );
    }
}

/*!
 * Runs a single CP turn for a type-4 objective with the given mission objective.
 */
static void runMissionObjectiveTurn(MissionScenario &scenario, PedInstance *pEnemy,
        const fs_knl::CPMissionObjective &missionObjective,
        std::unordered_map<int16_t, PedInstance *> pedTargets = {},
        std::unordered_map<int16_t, fs_knl::Vehicle *> vehicleTargets = {},
        std::unordered_map<int16_t, fs_knl::WeaponInstance *> weaponTargets = {}) {
    CPManager &mgr = scenario.mission().cpManager();
    mgr.setConfig(1, 1, 0, 0);
    mgr.setMissionObjectives({missionObjective});
    mgr.setTargets(std::move(pedTargets), std::move(vehicleTargets));
    mgr.setWeaponTargets(std::move(weaponTargets));

    CPObjectiveList objs;
    objs.objectiveAt(1).owner = kCPObjectiveAnyOwner;
    objs.objectiveAt(1).type = fs_knl::kCPObjType4;
    mgr.setObjectives(std::move(objs));

    CPAgent agent;
    agent.status = 2;
    agent.team = 0;
    agent.flags = 0x06;  // shoot the human player's agents
    agent.pPed = pEnemy;
    mgr.setAgents({agent});
    mgr.process();
}

TEST_CASE( "CP mission objective type 4", "[kernel][cpai]" ) {
    SECTION( "an assassinate objective follows the target ped") {
        MissionScenario scenario;
        PedInstance *pTarget = scenario.addPlayerAgent(30, 30);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        fs_knl::CPMissionObjective mo;
        mo.active = true;
        mo.state = 0x02;  // assassinate
        mo.target = 9;
        runMissionObjectiveTurn(scenario, pEnemy, mo, {{9, pTarget}}, {});

        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeFollow) );
    }

    SECTION( "a destroy-vehicle objective walks toward the vehicle") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::GenericCar *pCar = scenario.addCar(20, 20);

        fs_knl::CPMissionObjective mo;
        mo.active = true;
        mo.state = 0x0E;  // destroy vehicle
        mo.target = 7;
        runMissionObjectiveTurn(scenario, pEnemy, mo, {}, {{7, pCar}});

        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeWalk) );
    }

    SECTION( "an equipment objective is skipped when the weapon is already owned") {
        MissionScenario scenario;
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::WeaponInstance *pOwned =
            scenario.giveWeapon(pEnemy, fs_knl::Weapon::AccessCard);

        fs_knl::CPMissionObjective mo;
        mo.active = true;
        mo.state = 0x05;  // equipment acquisition
        mo.target = 5;
        runMissionObjectiveTurn(scenario, pEnemy, mo, {}, {}, {{5, pOwned}});

        // The only objective is skipped: no pickup action is started.
        REQUIRE( pEnemy->currentAction() == nullptr );
    }

    SECTION( "an equipment objective picks up a weapon the agent does not own") {
        MissionScenario scenario;
        PedInstance *pOwner = scenario.addPlayerAgent(12, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::WeaponInstance *pWeapon =
            scenario.giveWeapon(pOwner, fs_knl::Weapon::Pistol);

        fs_knl::CPMissionObjective mo;
        mo.active = true;
        mo.state = 0x05;  // equipment acquisition
        mo.target = 5;
        runMissionObjectiveTurn(scenario, pEnemy, mo, {}, {}, {{5, pWeapon}});

        // createActionPickup starts with a walk to the weapon.
        REQUIRE( pEnemy->isCurrentActionOfType(fs_knl::Action::kActTypeWalk) );
    }
}

/*!
 * `CPShouldIShootMyTarget` (0x16260) compares the target's kind bits with the
 * agent's "can shoot" mask (`level__CPFlags`, carried in `CPAgent::flags`).
 * For an agent target the team decides: the agent's own team is never shot, a
 * rival CPU team needs bit 0x04 and the human player's agents need bit 0x02.
 */
TEST_CASE( "CP can-shoot mask", "[kernel][cpai]" ) {
    MissionScenario scenario;
    PedInstance *pPlayer = scenario.addPlayerAgent(5, 5);
    PedInstance *pRival = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    PedInstance *pOwn = scenario.addPed(PedInstance::kPedTypeAgent, 11, 10);

    CPManager mgr;
    mgr.setMission(&scenario.mission());
    CPAgent shooter;
    shooter.status = 2;
    shooter.team = 0;
    shooter.pPed = pOwn;
    CPAgent rival;
    rival.status = 2;
    rival.team = 1;
    rival.pPed = pRival;
    mgr.setAgents({shooter, rival});

    SECTION( "a human player's agent needs bit 0x02") {
        shooter.flags = 0x02;
        REQUIRE( mgr.shouldShootTarget(shooter, pPlayer) );
        shooter.flags = 0x04;
        REQUIRE_FALSE( mgr.shouldShootTarget(shooter, pPlayer) );
    }

    SECTION( "a rival CPU team needs bit 0x04") {
        shooter.flags = 0x04;
        REQUIRE( mgr.shouldShootTarget(shooter, pRival) );
        shooter.flags = 0x02;
        REQUIRE_FALSE( mgr.shouldShootTarget(shooter, pRival) );
    }

    SECTION( "the agent's own team is never shot") {
        shooter.flags = 0x06;
        REQUIRE_FALSE( mgr.shouldShootTarget(shooter, pOwn) );
    }
}


/*!
 * @brief B13: `CPDestroyVehicle` (0x16930) uses the exact
 * `i_can_see_and_shoot_vehicle` (0x310c0) shot path at
 * `data_5a6c2[weapon] * 9 / 10`, not a generic range + line-of-sight test.
 */
TEST_CASE( "CPDestroyVehicle uses the original vehicle shot path", "[kernel][cpai]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    PedInstance *pPed = scenario.addPed(PedInstance::kPedTypeAgent, 5, 5);
    fs_knl::GenericCar *pCar = scenario.addCar(5, 15);
    scenario.giveWeapon(pPed, fs_knl::Weapon::LongRange);
    const int range = pPed->selectedWeapon()->range();
    REQUIRE( range == 6144 );

    SECTION( "a clear line on the same level is shootable" ) {
        // The dynamic grid is rebuilt at the head of a tick.
        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE( mission.iCanSeeAndShootVehicle(pPed, pCar, range * 9 / 10) );
    }

    SECTION( "a wall on the eye cell blocks the shot" ) {
        // The sight ray samples the cell one z-level above the feet.
        scenario.addWall(5, 10, MissionScenario::kWalkLevel + 1);
        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE_FALSE( mission.iCanSeeAndShootVehicle(pPed, pCar, range * 9 / 10) );
    }

    SECTION( "a live ped on the path blocks the shot" ) {
        scenario.addPed(PedInstance::kPedTypeCivilian, 5, 10);
        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE_FALSE( mission.iCanSeeAndShootVehicle(pPed, pCar, range * 9 / 10) );
    }

    SECTION( "a vehicle beyond the 90% range is only walked to" ) {
        scenario.advance(MissionScenario::kTickDuration);
        // 22 tiles * 256 = 5632 units: inside data_5a6c2 (6144) but beyond the
        // 9/10 gate (5529), so CPDestroyVehicle walks instead of firing.
        fs_knl::GenericCar *pFar = scenario.addCar(5, 27);
        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType10;
        obj.x = 7;
        runCPTurn(scenario, pPed, obj, {}, {{7, pFar}});
        REQUIRE_FALSE( pPed->isUsingWeapon() );
        REQUIRE( pPed->isCurrentActionOfType(fs_knl::Action::kActTypeWalk) );
    }

    SECTION( "a vehicle inside the 90% range is fired at" ) {
        scenario.advance(MissionScenario::kTickDuration);
        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType10;
        obj.x = 7;
        runCPTurn(scenario, pPed, obj, {}, {{7, pCar}});
        REQUIRE( pPed->isUsingWeapon() );
    }
}

TEST_CASE( "the CP gate leaves a computer player to the turn engine", "[kernel][cpai]" ) {
    SECTION( "a CP-controlled agent neither scans nor fires on its own" ) {
        MissionScenario scenario;
        PedInstance *pAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        // Original InitAComputerPlayer (0x15660): person[0x1d] |= 0x10, which
        // the sensor (func_318fe 0x318fe) skips. A CP ped is driven only by
        // process_computer_players (0x15b10) / CPDoTurn (0x15c60).
        pEnemy->setCPControlled(true);

        scenario.advance(2000);

        REQUIRE( pEnemy->trackedThreats().size() == 0 );
        REQUIRE( pEnemy->targetPerson() == nullptr );
        REQUIRE_FALSE( pEnemy->isUsingWeapon() );
        REQUIRE_FALSE( pEnemy->trackedThreats().contains(pAgent) );
    }

    SECTION( "the same ped engages when its CP turn runs" ) {
        MissionScenario scenario;
        scenario.addPlayerAgent(7, 10);
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        pEnemy->setCPControlled(true);

        CPObjective obj;
        obj.owner = kCPObjectiveAnyOwner;
        obj.type = fs_knl::kCPObjType7;
        runCPTurn(scenario, pEnemy, obj);

        REQUIRE( pEnemy->isUsingWeapon() );
    }
}
