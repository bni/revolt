/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2013, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-engine/appcontext.h"
#include "fs-kernel/model/mission.h"
#include "fs-kernel/model/ped.h"
#include "testcase.h"

namespace {

/*! Test-only action that always fails and records whether it was executed.*/
class FakeFailingAction : public fs_knl::MovementAction {
public:
    explicit FakeFailingAction(bool blocking) :
        MovementAction(Action::kActTypeUndefined, false, false, blocking) {
        // Use a scripted source: PedInstance::executeAction() frees non-scripted
        // actions when they finish, which would make the executed flag below a
        // dangling read.
        setSource(Action::kActionDefault);
    }

    bool executed = false;

protected:
    bool doExecute([[maybe_unused]] uint32_t elapsed, [[maybe_unused]] fs_knl::Mission *pMission,
            [[maybe_unused]] fs_knl::PedInstance *pPed) override {
        executed = true;
        setFailed();
        return true;
    }
};

/*! Test-only action that always succeeds and records whether it was executed.*/
class FakeSpyAction : public fs_knl::MovementAction {
public:
    FakeSpyAction() : MovementAction(Action::kActTypeUndefined) {
        // Scripted source so the action is not freed on completion (see above).
        setSource(Action::kActionDefault);
    }

    bool executed = false;

protected:
    bool doExecute([[maybe_unused]] uint32_t elapsed, [[maybe_unused]] fs_knl::Mission *pMission,
            [[maybe_unused]] fs_knl::PedInstance *pPed) override {
        executed = true;
        setSucceeded();
        return true;
    }
};

}  // namespace

TEST_CASE( "PedAction", "[kernel][ped]" ) {
    fs_knl::PedInstance cut(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, true, 128);
    cut.setStartHealth(10);
    cut.goToState(fs_knl::kPedActionStateStanding);

    SECTION( "can take hit action") {
        // Reject cause health is zero
        REQUIRE_FALSE( cut.canTakeAction(fs_knl::Action::kActTypeHit) );

        // Should accept
        cut.resetHealth();
        REQUIRE( cut.canTakeAction(fs_knl::Action::kActTypeHit) );

        // Reject cause state is already hit
        cut.goToState(fs_knl::kPedActionStateHit);
        REQUIRE_FALSE( cut.canTakeAction(fs_knl::Action::kActTypeHit) );
    }

    SECTION( "a blocking action failure stops the rest of the chain") {
        cut.resetHealth();
        FakeFailingAction *pFail = new FakeFailingAction(true);
        FakeSpyAction *pSpy = new FakeSpyAction();
        pFail->link(pSpy);
        cut.addMovementAction(pFail, false);

        cut.executeAction(100, nullptr);

        REQUIRE( pFail->executed );
        REQUIRE_FALSE( pSpy->executed );
        REQUIRE( cut.currentAction() == nullptr );

        delete pFail;
        delete pSpy;
    }

    SECTION( "a non-blocking action failure lets the chain continue") {
        cut.resetHealth();
        FakeFailingAction *pFail = new FakeFailingAction(false);
        FakeSpyAction *pSpy = new FakeSpyAction();
        pFail->link(pSpy);
        cut.addMovementAction(pFail, false);

        cut.executeAction(100, nullptr);

        REQUIRE( pFail->executed );
        REQUIRE( pSpy->executed );

        delete pFail;
        delete pSpy;
    }
}

TEST_CASE( "Scripted mission end commands", "[kernel][ped]" ) {
    fs_knl::PedInstance cut(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
    cut.setStartHealth(10);
    cut.goToState(fs_knl::kPedActionStateStanding);
    fs_knl::Mission mission;

    // Original scenario type 11 -> fn_S_PERSON_NEXT_COMMAND command 0x0B
    SECTION( "MissionCompleteAction completes the mission") {
        cut.addMovementAction(new fs_knl::MissionCompleteAction(), false);

        cut.executeAction(100, &mission);

        REQUIRE( mission.completed() );
    }

    // Original scenario type 7 -> fn_S_PERSON_NEXT_COMMAND command 0x07
    SECTION( "MissionFailedAction fails the mission") {
        cut.addMovementAction(new fs_knl::MissionFailedAction(), false);

        cut.executeAction(100, &mission);

        REQUIRE( mission.failed() );
    }
}

TEST_CASE( "give_person_new_command gate", "[kernel][ped]" ) {
    fs_knl::PedInstance ped(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, true, 128);
    ped.resetHealth();

    SECTION( "a standing ped accepts a new command") {
        REQUIRE( ped.currentStatePerson() == fs_knl::PedInstance::kPersonStateStand );
        REQUIRE( ped.givePersonNewCommand() );
    }

    SECTION( "a ped waiting for its scripted command rejects") {
        ped.setNextStatePerson(fs_knl::PedInstance::kPersonStateNextCommand);
        ped.newStatePerson();

        REQUIRE( ped.currentStatePerson() == fs_knl::PedInstance::kPersonStateNextCommand );
        REQUIRE_FALSE( ped.givePersonNewCommand() );
    }

    SECTION( "a persuaded ped rejects") {
        fs_knl::PedInstance owner(2, nullptr, fs_knl::PedInstance::kPedTypeAgent, true, 128);
        ped.handlePersuadedBy(&owner);

        REQUIRE_FALSE( ped.givePersonNewCommand() );
    }
}

TEST_CASE( "a map order keeps GOTO_POINT so a new move replaces it", "[kernel][ped]" ) {
    fs_knl::PedInstance cut(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, true, 128);
    cut.resetHealth();

    // The player/CP goto order installs a WalkAction (func_25c00/func_25c58).
    cut.addActionWalk(fs_knl::TilePoint(3, 4, 1), false);

    // move_people derives person[0x19] every tick; an order walk must stay in
    // GOTO_POINT (0x02), which give_person_new_command accepts (jpt_25910).
    REQUIRE( cut.newStatePerson() == fs_knl::PedInstance::kPersonStateGotoPoint );
    REQUIRE( cut.givePersonNewCommand() );

    // A second order replaces the first action instead of appending it.
    cut.addActionWalk(fs_knl::TilePoint(8, 9, 1), false);
    REQUIRE( cut.currentAction() != nullptr );
    REQUIRE( cut.currentAction()->next() == nullptr );

    // An autonomous wander keeps WANDER (0x1d) and rejects a new command.
    fs_knl::PedInstance wanderer(2, nullptr, fs_knl::PedInstance::kPedTypeCivilian, false, 50);
    wanderer.goToState(fs_knl::kPedActionStateWalking);
    wanderer.addMovementAction(new fs_knl::WanderAction(), false);
    REQUIRE( wanderer.newStatePerson() == fs_knl::PedInstance::kPersonStateWander );
    REQUIRE_FALSE( wanderer.givePersonNewCommand() );
}

TEST_CASE( "an enter-vehicle order keeps a replaceable state", "[kernel][ped]" ) {
    fs_knl::PedInstance cut(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, true, 128);
    cut.resetHealth();

    // The player click on a vehicle installs a walk-then-enter chain. Once the
    // walk part is over the EnterVehicleAction is the current action; the ped
    // is still carrying out a map order, so the state must accept a new command
    // (original GOTO_STRUCTURE, person[0x19] = 4, is in jpt_25910).
    cut.addMovementAction(new fs_knl::EnterVehicleAction(nullptr), false);

    REQUIRE( cut.newStatePerson() == fs_knl::PedInstance::kPersonStateGotoPoint );
    REQUIRE( cut.givePersonNewCommand() );

    // A new move order must replace the chasing action, not append to it.
    cut.addActionWalk(fs_knl::TilePoint(8, 9, 1), false);
    REQUIRE( cut.currentAction() != nullptr );
    REQUIRE( cut.currentAction()->next() == nullptr );
}

TEST_CASE( "Automatic shooting", "[kernel][ped][weapon]" ) {
    fs_eng::AppContext appCtx;
    SilentSoundManager soundMgr;
    OneFrameAnimationManager animMgr;

    MemoryTileManager tileMgr;
    fs_knl::Map map(&tileMgr, 1);
    REQUIRE( loadMapFromCsv(TEST_DATA_DIR "/map-5x5x4.csv", tileMgr, map) );
    fs_knl::Mission mission;
    REQUIRE( mission.init(&map) );
    // Shots look for blocking tiles and objects: build the surfaces and,
    // with an empty first tick, the grid of moving objects
    mission.buildNavigationGraph();
    mission.handleTick(0, 0);

    fs_knl::Weapon uziClass(fs_knl::Weapon::Uzi);
    fs_knl::WeaponInstance uzi(&uziClass, 0, &map);
    const int fullAmmo = uzi.ammoRemaining();

    fs_knl::PedInstance agent(1, &map, fs_knl::PedInstance::kPedTypeAgent, true, 50);
    agent.setStartHealth(10, true);
    agent.setPosition(1, 1, 1);
    agent.goToState(fs_knl::kPedActionStateStanding);
    agent.addWeapon(&uzi);
    uzi.setOwner(&agent);
    agent.selectWeapon(&uzi);

    // Aim inside the map, a few tiles away from the agent
    const fs_knl::WorldPoint target(fs_knl::TilePoint(3, 3, 1));

    SECTION( "a click released before the first shot fires exactly one shot") {
        REQUIRE( agent.addActionShootAt(target) == fs_knl::ShootAction::kShootActionAutomaticShoot );
        // Player releases the button before the action had a chance to start
        agent.stopShooting();

        agent.executeUseWeaponAction(16, &mission);
        REQUIRE( uzi.ammoRemaining() == fullAmmo - 1 );

        // Many fire periods later (the reaction timer is 50 - adrenaline ticks),
        // no other shot has been fired
        for (int i = 0; i < 60; ++i) {
            agent.executeUseWeaponAction(100, &mission);
        }
        REQUIRE( uzi.ammoRemaining() == fullAmmo - 1 );
        // and the agent is ready to shoot again
        REQUIRE_FALSE( agent.isUsingWeapon() );
    }

    SECTION( "the burst stops safely when the shooter's weapon was dropped on death") {
        REQUIRE( agent.addActionShootAt(target) == fs_knl::ShootAction::kShootActionAutomaticShoot );
        // Fire once so the action is running.
        agent.executeUseWeaponAction(16, &mission);

        // The shooter dies and its weapon is dropped: `removeWeapon` clears the
        // weapon owner. The action is reaped on the next tick and used to
        // dereference the null owner (`stopPersuadedPedsShooting`).
        agent.setHealth(0);
        REQUIRE( agent.isDead() );
        agent.removeWeapon(&uzi);
        REQUIRE( uzi.owner() == nullptr );

        agent.executeUseWeaponAction(16, &mission);
        REQUIRE_FALSE( agent.isUsingWeapon() );
    }

    SECTION( "a ped in a hit reaction cannot start a new weapon action") {
        // `HIT_BY_*`/`FLY_BACK`/`DYING` prevent `person_use_weapon`: otherwise
        // the new action's state entry re-plays the standing/firing animation
        // over the hit/death animation and the corpse briefly stands up.
        agent.goToState(fs_knl::kPedActionStateHit, true);
        REQUIRE_FALSE( agent.canAddUseWeaponAction() );
        REQUIRE( agent.addActionShootAt(target) ==
            fs_knl::ShootAction::kShootActionNotAdded );
    }
}

TEST_CASE( "A bounded automatic burst keeps its firing animation for the flash",
           "[kernel][ped][weapon]" ) {
    // The CP bounds a rival minigun burst to `timeInUse - 1` triggers (one per
    // `person[0x46]` aim gate). fn_S_PERSON_USE_WEAPON waits for the fire
    // animation, so the port must not drop the firing state in the same tick as
    // the last trigger or the muzzle flash frame is never drawn.
    fs_eng::AppContext appCtx;
    SilentSoundManager soundMgr;
    OneFrameAnimationManager animMgr;

    MemoryTileManager tileMgr;
    fs_knl::Map map(&tileMgr, 1);
    REQUIRE( loadMapFromCsv(TEST_DATA_DIR "/map-5x5x4.csv", tileMgr, map) );
    fs_knl::Mission mission;
    REQUIRE( mission.init(&map) );
    mission.buildNavigationGraph();
    mission.handleTick(0, 0);

    fs_knl::Weapon minigunClass(fs_knl::Weapon::Minigun);
    fs_knl::WeaponInstance minigun(&minigunClass, 0, &map);

    fs_knl::PedInstance enemy(1, &map, fs_knl::PedInstance::kPedTypeAgent, false, 50);
    enemy.setAnimations(1);
    enemy.setStartHealth(10, true);
    enemy.setPosition(1, 1, 1);
    enemy.goToState(fs_knl::kPedActionStateStanding, true);
    enemy.addWeapon(&minigun);
    minigun.setOwner(&enemy);
    enemy.selectWeapon(&minigun);

    const fs_knl::WorldPoint target(fs_knl::TilePoint(3, 3, 1));

    // One-trigger burst, as the CP does for the minigun (timeInUse() - 1 == 1).
    REQUIRE( enemy.addActionShootAt(target, fs_knl::kShotAutonomous, 1) ==
             fs_knl::ShootAction::kShootActionAutomaticShoot );
    enemy.executeUseWeaponAction(16, &mission);
    REQUIRE( enemy.isState(fs_knl::kPedActionStateStandingFiring) );
    const uint16_t firingAnim = enemy.currentAnimationId();

    // The last trigger has been fired but the firing animation must stay while
    // the flash frame is displayed.
    enemy.executeUseWeaponAction(16, &mission);
    REQUIRE( enemy.isState(fs_knl::kPedActionStateStandingFiring) );
    REQUIRE( enemy.currentAnimationId() == firingAnim );

    // Once the hold expires the ped leaves the firing state.
    for (int i = 0; i < 5 && enemy.isState(fs_knl::kPedActionStateStandingFiring); ++i) {
        enemy.executeUseWeaponAction(100, &mission);
    }
    REQUIRE_FALSE( enemy.isState(fs_knl::kPedActionStateStandingFiring) );
}

TEST_CASE( "The firing animation follows the fired weapon for a rival agent",
           "[kernel][ped][weapon]" ) {
    // Original `move_weapons` (0x3a970) plays the fire animation of the weapon
    // the owner currently wields (`person[0x44]`), with no our-agent/rival
    // distinction and for every weapon type. The port drives the muzzle flash
    // from the ped's firing animation, selected from the fired weapon: a weapon
    // (de)selection during a burst (as a CP turn does) must not drop it.
    fs_eng::AppContext appCtx;
    SilentSoundManager soundMgr;
    OneFrameAnimationManager animMgr;

    MemoryTileManager tileMgr;
    fs_knl::Map map(&tileMgr, 1);
    REQUIRE( loadMapFromCsv(TEST_DATA_DIR "/map-5x5x4.csv", tileMgr, map) );
    fs_knl::Mission mission;
    REQUIRE( mission.init(&map) );
    mission.buildNavigationGraph();
    mission.handleTick(0, 0);

    const fs_knl::WorldPoint target(fs_knl::TilePoint(3, 3, 1));

    auto verifyFiringAnimKept = [&](fs_knl::Weapon::WeaponType type) {
        fs_knl::Weapon weaponClass(type);
        fs_knl::WeaponInstance weapon(&weaponClass, 0, &map);

        // A rival agent: the flash must not depend on ownership.
        fs_knl::PedInstance enemy(1, &map, fs_knl::PedInstance::kPedTypeAgent, false, 50);
        enemy.setAnimations(1);
        enemy.setStartHealth(10, true);
        enemy.setPosition(1, 1, 1);
        enemy.goToState(fs_knl::kPedActionStateStanding, true);
        enemy.addWeapon(&weapon);
        weapon.setOwner(&enemy);
        enemy.selectWeapon(&weapon);

        REQUIRE( enemy.addActionShootAt(target, fs_knl::kShotAutonomous) !=
                 fs_knl::ShootAction::kShootActionNotAdded );
        // The first execute enters the firing state and fires one trigger.
        enemy.executeUseWeaponAction(16, &mission);
        REQUIRE( enemy.isState(fs_knl::kPedActionStateStandingFiring) );
        const uint16_t firingAnim = enemy.currentAnimationId();

        // The CP turn clears the wielded weapon while the burst is running.
        enemy.deselectWeapon();
        REQUIRE( enemy.currentAnimationId() == firingAnim );
    };

    SECTION( "minigun (automatic)" ) {
        verifyFiringAnimKept(fs_knl::Weapon::Minigun);
    }
    SECTION( "pistol (single shot)" ) {
        verifyFiringAnimKept(fs_knl::Weapon::Pistol);
    }
}

TEST_CASE( "Player weapon and aim packets", "[kernel][ped][weapon]" ) {
    fs_eng::AppContext appCtx;
    SilentSoundManager soundMgr;
    OneFrameAnimationManager animMgr;

    MemoryTileManager tileMgr;
    fs_knl::Map map(&tileMgr, 1);
    REQUIRE( loadMapFromCsv(TEST_DATA_DIR "/map-5x5x4.csv", tileMgr, map) );
    fs_knl::Mission mission;
    REQUIRE( mission.init(&map) );

    fs_knl::Weapon pistolClass(fs_knl::Weapon::Pistol);
    fs_knl::WeaponInstance pistol(&pistolClass, 0, &map);
    fs_knl::Weapon uziClass(fs_knl::Weapon::Uzi);
    fs_knl::WeaponInstance uzi(&uziClass, 0, &map);

    fs_knl::PedInstance leader(1, &map, fs_knl::PedInstance::kPedTypeAgent, true, 50);
    leader.setStartHealth(10, true);
    leader.goToState(fs_knl::kPedActionStateStanding);
    leader.addWeapon(&pistol);
    pistol.setOwner(&leader);
    leader.addWeapon(&uzi);
    uzi.setOwner(&leader);

    fs_knl::PedInstance mate(2, &map, fs_knl::PedInstance::kPedTypeAgent, true, 50);
    mate.setStartHealth(10, true);
    mate.goToState(fs_knl::kPedActionStateStanding);
    fs_knl::WeaponInstance mateUzi(&uziClass, 0, &map);
    mate.addWeapon(&mateUzi);
    mateUzi.setOwner(&mate);

    SECTION( "a weapon-select packet picks the slot and shares its type") {
        // Original func_25f53 (0x27, group wield): the leader takes the packet
        // weapon, the others wield a weapon of the same type if they have one.
        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActGroupSelectWeapon;
        cmd.weaponIndex = 1;  // the uzi in the leader inventory
        cmd.pLeader = &leader;
        std::vector<fs_knl::PedInstance *> agents = { &leader, &mate };
        mission.queuePlayerCommand(cmd, agents);
        mission.processPlayerCommands();

        REQUIRE( leader.selectedWeapon() == &uzi );
        REQUIRE( mate.selectedWeapon() == &mateUzi );
    }

    SECTION( "a group weapon select shares the type of non-shooting weapons") {
        // The original has no Ctrl apply-to-all: choose_best_weapon_or_same
        // already gives the other selected agents a weapon of the leader's
        // type, non-shooting ones included.
        fs_knl::Weapon shieldClass(fs_knl::Weapon::EnergyShield);
        fs_knl::WeaponInstance leaderShield(&shieldClass, 1, &map);
        leader.addWeapon(&leaderShield);
        leaderShield.setOwner(&leader);
        fs_knl::WeaponInstance mateShield(&shieldClass, 1, &map);
        mate.addWeapon(&mateShield);
        mateShield.setOwner(&mate);

        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActGroupSelectWeapon;
        cmd.weaponIndex = 2;  // leader inventory: pistol(0), uzi(1), shield(2)
        cmd.pLeader = &leader;
        std::vector<fs_knl::PedInstance *> agents = { &leader, &mate };
        mission.queuePlayerCommand(cmd, agents);
        mission.processPlayerCommands();

        REQUIRE( leader.selectedWeapon() == &leaderShield );
        REQUIRE( mate.selectedWeapon() == &mateShield );
    }

    SECTION( "a group clear-target puts the weapon away for every agent") {
        // Original func_26315 (0x2B): person[0x44] cleared on all selected.
        leader.selectWeapon(&pistol);
        std::vector<fs_knl::PedInstance *> agents = { &leader, &mate };

        fs_knl::PlayerCommand stop;
        stop.type = fs_knl::kCPActGroupClearTarget;
        stop.clearWieldedWeapon = true;
        mission.queuePlayerCommand(stop, agents);
        mission.processPlayerCommands();

        REQUIRE( leader.selectedWeapon() == nullptr );
        REQUIRE( mate.selectedWeapon() == nullptr );
    }

    SECTION( "a stop-firing clear-target keeps the weapon") {
        // The port's mouse-release stop reuses the packet but does not un-wield.
        leader.selectWeapon(&pistol);
        std::vector<fs_knl::PedInstance *> agents = { &leader };

        fs_knl::PlayerCommand stop;
        stop.type = fs_knl::kCPActClearTarget;  // clearWieldedWeapon defaults false
        mission.queuePlayerCommand(stop, agents);
        mission.processPlayerCommands();

        REQUIRE( leader.selectedWeapon() == &pistol );
    }

    SECTION( "a quick right-click fires before its clear-target is applied") {
        // The menu defers a map click by the Panic-Mode window, so a short
        // right-click queues the use-weapon packet on release and the
        // clear-target packet right after. Both must be applied in order: a
        // single pending slot let the clear-target overwrite the shot, so
        // most quick clicks fired nothing.
        leader.selectWeapon(&pistol);
        std::vector<fs_knl::PedInstance *> agents = { &leader };

        fs_knl::PlayerCommand shoot;
        shoot.type = fs_knl::kCPActUseWeapon;
        shoot.point = fs_knl::WorldPoint(fs_knl::TilePoint(3, 3, 1));
        mission.queuePlayerCommand(shoot, agents);

        fs_knl::PlayerCommand stop;
        stop.type = fs_knl::kCPActClearTarget;
        mission.queuePlayerCommand(stop, agents);

        mission.processPlayerCommands();

        // The use-weapon packet was applied, so the shot action is pending.
        REQUIRE( leader.isUsingWeapon() );
    }

    SECTION( "aim effect packets write the IPA effect bytes") {
        std::vector<fs_knl::PedInstance *> agents = { &leader };

        // Original func_26592 (0x0C): packet.y is the Adrenaline effect.
        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActSetAimX;
        cmd.point.y = 0x40;
        mission.queuePlayerCommand(cmd, agents);
        mission.processPlayerCommands();
        REQUIRE( leader.adrenaline().effect256() == 0x40 );

        // Original func_264c8 (0x14): packet x/y/z are the three effects.
        cmd = fs_knl::PlayerCommand();
        cmd.type = fs_knl::kCPActSetAim;
        cmd.point.x = 0x11;
        cmd.point.y = 0x22;
        cmd.point.z = 0x33;
        mission.queuePlayerCommand(cmd, agents);
        mission.processPlayerCommands();
        REQUIRE( leader.adrenaline().effect256() == 0x11 );
        REQUIRE( leader.intelligence().effect256() == 0x22 );
        REQUIRE( leader.perception().effect256() == 0x33 );
    }

    SECTION( "a best-weapon packet wields the best loaded gun and boosts IPA" ) {
        // Original func_26c98 (0x11): the dual-button Panic Mode packet runs
        // choose_best_weapon and pins person[0x49]/[0x4d]/[0x51] to 0xff.
        leader.adrenaline().setEffect256(0x10);
        leader.intelligence().setEffect256(0x20);
        leader.perception().setEffect256(0x30);
        std::vector<fs_knl::PedInstance *> agents = { &leader };

        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActBestWeapon;
        mission.queuePlayerCommand(cmd, agents);
        mission.processPlayerCommands();

        // choose_best_weapon preference: Uzi (7) beats the Pistol (4).
        REQUIRE( leader.selectedWeapon() == &uzi );
        REQUIRE( leader.adrenaline().effect256() == 0xff );
        REQUIRE( leader.intelligence().effect256() == 0xff );
        REQUIRE( leader.perception().effect256() == 0xff );
    }
}
