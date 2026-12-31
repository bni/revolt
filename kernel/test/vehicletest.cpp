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
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 */
#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/ia/actions.h"
#include "fs-kernel/model/movement.h"
#include "fs-kernel/model/train.h"
#include "fs-kernel/model/vehicle.h"
#include "testcase.h"

TEST_CASE( "Vehicle", "[kernel][vehicle]" ) {
    fs_knl::GenericCar cut(1, fs_knl::Vehicle::kVehicleTypeRegularCar, nullptr, 100);

    SECTION( "Should set animations with right offset") {
        // Test is not complete
        cut.setAnimations(2);
        REQUIRE( cut.regularAnimation() == 0 );
        REQUIRE( cut.burntAnimation() == 2 );
    }

    SECTION( "Burning and burnt offsets follow the vehicle sub-type (move_vehicles 0x39890)") {
        // 8-direction cars: the fire animation is 8 frames after the regular
        // base (its own 4 direction variants), the burnt one 12 after.
        cut.setAnimations(2);
        REQUIRE( cut.burningAnimationOffset() == 8 );
        REQUIRE( cut.burntAnimationOffset() == 12 );

        // 4-direction train head: +4 / +8
        fs_knl::TrainHead pTrainHead(3, fs_knl::Vehicle::kVehicleTypeTrainHead,
                                     nullptr, 100, false, 4);
        REQUIRE( pTrainHead.burningAnimationOffset() == 4 );
        REQUIRE( pTrainHead.burntAnimationOffset() == 8 );

        // 2-direction train body: +2 / +4
        fs_knl::TrainBody pTrainBody(4, fs_knl::Vehicle::kVehicleTypeTrainBody,
                                     nullptr, 100, false);
        REQUIRE( pTrainBody.burningAnimationOffset() == 2 );
        REQUIRE( pTrainBody.burntAnimationOffset() == 4 );
    }

    SECTION( "Direction counts follow the sub-type and the state (move_vehicles 0x39890)") {
        // Moving states use the vehicle's full direction count, fire states 4.
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x01) == 8 );
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x0d) == 8 );
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x11) == 8 );
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x1c) == 8 );
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x24) == 8 );
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x28) == 8 );
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x05) == 4 );
        REQUIRE( fs_knl::Vehicle::directionCountForType(0x09) == 2 );

        // The 8-direction formula yields the even 0..7 indices; the fire
        // formula yields the 0..3 indices.
        REQUIRE( fs_knl::Vehicle::directionIndexForOrientation(0x00, 8) == 0 );
        REQUIRE( fs_knl::Vehicle::directionIndexForOrientation(0x40, 8) == 2 );
        REQUIRE( fs_knl::Vehicle::directionIndexForOrientation(0x00, 4) == 0 );
        REQUIRE( fs_knl::Vehicle::directionIndexForOrientation(0x40, 4) == 1 );

        // 8-direction cars burn with 4 directions, not 8.
        cut.setAnimations(2, 8);
        REQUIRE( cut.burningDirectionCount() == 4 );

        // 4-direction train head burns with 4; 2-direction body with 2.
        fs_knl::TrainHead pTrainHead(3, fs_knl::Vehicle::kVehicleTypeTrainHead,
                                     nullptr, 100, false, 4);
        pTrainHead.setAnimations(2, 4);
        REQUIRE( pTrainHead.burningDirectionCount() == 4 );

        fs_knl::TrainBody pTrainBody(4, fs_knl::Vehicle::kVehicleTypeTrainBody,
                                     nullptr, 100, false);
        pTrainBody.setAnimations(2, 2);
        REQUIRE( pTrainBody.burningDirectionCount() == 2 );
    }

    SECTION( "Bullets do 1 HP per projectile, lasers none, fire 10") {
        cut.setStartHealth(100, true);

        fs_knl::DamageToInflict dmg;
        dmg.d_owner = nullptr;
        dmg.pWeapon = nullptr;

        // Original bullet_colide vehicle handler (func_13d1e): `dec 0x14` per
        // projectile. A minigun shot's five projectiles cost five points.
        dmg.dtype = fs_knl::kDmgTypeBullet;
        dmg.hitCount = 1;
        cut.handleHit(dmg);
        REQUIRE( cut.health() == 99 );

        dmg.hitCount = 5;
        cut.handleHit(dmg);
        REQUIRE( cut.health() == 94 );

        // affect_vehicle (0x395d0): a laser does no health damage.
        dmg.dtype = fs_knl::kDmgTypeLaser;
        dmg.hitCount = 1;
        cut.handleHit(dmg);
        REQUIRE( cut.health() == 94 );

        dmg.dtype = fs_knl::kDmgTypeBurn;
        cut.handleHit(dmg);
        REQUIRE( cut.health() == 84 );
    }
}

TEST_CASE( "GenericCar::doMove", "[kernel][vehicle]" ) {

    SECTION( "returns false when there is no destination" ) {
        fs_knl::GenericCar cut(1, fs_knl::Vehicle::kVehicleTypeRegularCar, nullptr, 100);
        REQUIRE( !cut.doMove(100) );
        REQUIRE( !cut.hasDestination() );
    }

    SECTION( "accelerates on a clear road and follows the heading" ) {
        // No mission: no drivable road side, so vehicle_which_way keeps the
        // heading and drive_down_road accelerates the per-tick step by 4.
        // Heading 0 (+y): the car eases x toward the lane centre 0xc0 and
        // moves 4 units on y.
        MissionScenario scenario;
        fs_knl::GenericCar *car = scenario.addCar(5, 5);
        car->setStartHealth(100, true);
        car->setDirection(0);
        REQUIRE( car->initMovementToDestination(&scenario.mission(),
                    fs_knl::TilePoint(5, 10, MissionScenario::kWalkLevel)) );

        REQUIRE( car->doMove(MissionScenario::kTickDuration) );
        REQUIRE( car->speed() == 4 );
        REQUIRE( car->tileX() == 5 );
        REQUIRE( car->offX() == 160 );   // 128 eased one 0x20 step toward 0xc0
        REQUIRE( car->offY() == 132 );   // 128 + 4
    }

    SECTION( "reaches the destination tile and stops" ) {
        MissionScenario scenario;
        fs_knl::GenericCar *car = scenario.addCar(5, 5);
        car->setStartHealth(100, true);
        car->setDirection(0);
        REQUIRE( car->initMovementToDestination(&scenario.mission(),
                    fs_knl::TilePoint(5, 10, MissionScenario::kWalkLevel)) );

        for (int i = 0; i < 200 && car->hasDestination(); ++i) {
            car->doMove(MissionScenario::kTickDuration);
        }

        REQUIRE( !car->hasDestination() );
        REQUIRE( !car->isMoving() );
        REQUIRE( car->tileX() == 5 );
        REQUIRE( car->tileY() == 10 );
    }

    SECTION( "a person on the road stops the car" ) {
        MissionScenario scenario;
        fs_knl::GenericCar *car = scenario.addCar(5, 5);
        car->setStartHealth(100, true);
        car->setDirection(0);
        // A civilian one tile ahead blocks the first look-ahead step.
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 6);
        REQUIRE( car->initMovementToDestination(&scenario.mission(),
                    fs_knl::TilePoint(5, 10, MissionScenario::kWalkLevel)) );

        REQUIRE( car->doMove(MissionScenario::kTickDuration) );
        REQUIRE( car->speed() == 0 );
        REQUIRE( !car->isMoving() );
        REQUIRE( car->tileY() == 5 );
    }
}

namespace {

/*! Exposes the protected DriveVehicleAction steps so a test can drive the car
 *  and observe when the action completes. */
class TestDriveVehicleAction : public fs_knl::DriveVehicleAction {
public:
    TestDriveVehicleAction(fs_knl::GenericCar *pCar, const fs_knl::TilePoint &dest)
        : DriveVehicleAction(pCar, dest) {}

    void start(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doStart(pMission, pPed);
    }

    //! Runs one action tick; returns true once the action finished.
    bool step(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doExecute(0, pMission, pPed);
        return isFinished();
    }
};

/*! Exposes the protected GotoStructureAction steps so a test can drive a car
 *  with it (R2, scenario command type 6). */
class TestGotoStructureAction : public fs_knl::GotoStructureAction {
public:
    explicit TestGotoStructureAction(uint16_t targetPedId)
        : GotoStructureAction(targetPedId) {}

    void start(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doStart(pMission, pPed);
    }

    bool step(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doExecute(0, pMission, pPed);
        return isFinished();
    }
};

/*! Exposes the protected EnterVehicleAction steps. */
class TestEnterVehicleAction : public fs_knl::EnterVehicleAction {
public:
    explicit TestEnterVehicleAction(fs_knl::Vehicle *pVehicle)
        : EnterVehicleAction(pVehicle) {}

    void start(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doStart(pMission, pPed);
    }

    bool step(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doExecute(0, pMission, pPed);
        return isFinished();
    }
};

/*! Exposes the protected WalkAction steps. */
class TestWalkAction : public fs_knl::WalkAction {
public:
    explicit TestWalkAction(fs_knl::ShootableMapObject *pTarget)
        : WalkAction(pTarget) {}

    void start(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doStart(pMission, pPed);
    }

    bool step(fs_knl::Mission *pMission, fs_knl::PedInstance *pPed) {
        doExecute(0, pMission, pPed);
        return isFinished();
    }
};

}  // namespace

TEST_CASE( "DriveVehicleAction completes on car arrival (person_goto_in_vehicle)",
        "[kernel][vehicle]" ) {
    MissionScenario scenario;
    fs_knl::GenericCar *pCar = scenario.addCar(5, 5);
    pCar->setStartHealth(100, true);
    pCar->setDirection(0);
    fs_knl::PedInstance *pDriver =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    pCar->setDriver(pDriver);

    // The scenario z is deliberately different from the car's own level: the
    // original person_goto_in_vehicle ignores the target z for arrival (it
    // only compares the x/y tiles and the column under the car's own z).
    const fs_knl::TilePoint dest(5, 10, 5);
    TestDriveVehicleAction action(pCar, dest);
    action.start(&scenario.mission(), pDriver);

    for (int i = 0; i < 200 && !action.step(&scenario.mission(), pDriver); ++i) {
        pCar->doMove(MissionScenario::kTickDuration);
    }

    REQUIRE( action.isFinished() );
    REQUIRE_FALSE( action.hasFailed() );
    REQUIRE_FALSE( pCar->hasDestination() );
    REQUIRE( pCar->tileX() == 5 );
    REQUIRE( pCar->tileY() == 10 );
}

TEST_CASE( "GotoStructureAction drives toward the target (R2)", "[kernel][vehicle]" ) {
    MissionScenario scenario;
    fs_knl::GenericCar *pCar = scenario.addCar(5, 5);
    pCar->setStartHealth(100, true);
    pCar->setDirection(0);
    fs_knl::PedInstance *pDriver =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    pCar->setDriver(pDriver);
    fs_knl::PedInstance *pTarget =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 10, 10);

    TestGotoStructureAction action(pTarget->id());
    action.start(&scenario.mission(), pDriver);
    action.step(&scenario.mission(), pDriver);
    REQUIRE( pCar->hasDestination() );

    pCar->doMove(MissionScenario::kTickDuration);
    REQUIRE( pCar->speed() == 4 );
    // The action must not re-issue the destination (which stops the car) on
    // every tick: the speed built by doMove has to survive the next step.
    action.step(&scenario.mission(), pDriver);
    REQUIRE( pCar->speed() == 4 );
}

TEST_CASE( "A vehicle runs over a ped", "[kernel][vehicle]" ) {

    SECTION( "a car overlapping an unarmoured ped kills it" ) {
        MissionScenario scenario;
        fs_knl::GenericCar *pCar = scenario.addCar(5, 5);
        pCar->setStartHealth(100, true);
        fs_knl::PedInstance *pPed =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
        pPed->setStartHealth(2, true);
        REQUIRE( pPed->health() == 2 );

        fs_knl::movement::runOverPeds(&scenario.mission(), pCar);
        // The collision inserts a recoil hit action; it applies the damage when
        // it runs.
        scenario.advance(500);

        REQUIRE( pPed->isDead() );
    }

    SECTION( "a ped away from the vehicle is not hit" ) {
        MissionScenario scenario;
        fs_knl::GenericCar *pCar = scenario.addCar(5, 5);
        pCar->setStartHealth(100, true);
        fs_knl::PedInstance *pPed =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 12, 12);
        pPed->setStartHealth(2, true);

        fs_knl::movement::runOverPeds(&scenario.mission(), pCar);

        REQUIRE( pPed->health() == 2 );
    }
}

TEST_CASE( "TrainHead::doMove", "[kernel][vehicle]" ) {

    SECTION( "accelerates on a long run and decelerates near the destination" ) {
        fs_knl::TrainHead train(1, fs_knl::Vehicle::kVehicleTypeTrainHead,
                                nullptr, 100, true, 100);
        train.setPosition(5, 5, 2, 128, 128, 0);
        REQUIRE( train.initMovementToDestination(nullptr,
                    fs_knl::TilePoint(10, 5, 2, 128, 128, 0)) );

        // dist = 5 tiles (> 3): accelerate the per-tick step from 0 to 4.
        REQUIRE( train.doMove(40) );
        REQUIRE( train.speed() == 4 );
        REQUIRE( train.tileX() == 5 );
        REQUIRE( train.offX() == 132 );   // 128 + 4, east

        // Keep going until it reaches the destination tile and stops.
        int guard = 0;
        while (train.hasDestination() && guard++ < 1000) {
            train.doMove(40);
        }
        REQUIRE( !train.hasDestination() );
        REQUIRE( !train.isMoving() );
        REQUIRE( train.tileX() == 10 );
        REQUIRE( train.tileY() == 5 );
    }

    SECTION( "moves north when the y distance is larger" ) {
        fs_knl::TrainHead train(1, fs_knl::Vehicle::kVehicleTypeTrainHead,
                                nullptr, 100, false, 100);
        train.setPosition(5, 5, 2, 128, 128, 0);
        REQUIRE( train.initMovementToDestination(nullptr,
                    fs_knl::TilePoint(5, 10, 2, 128, 128, 0)) );

        REQUIRE( train.doMove(40) );
        REQUIRE( train.speed() == 4 );
        REQUIRE( train.offY() == 132 );   // 128 + 4, south
        REQUIRE( train.offX() == 128 );   // x already at the lane centre
    }
}

/*!
 * @brief C6/boarding: the original `fn_S_PERSON_MOVE_INTO_VEHICLE` (0x32300)
 * boards when the horizontal getdist is under 0x80 and the height gap at most
 * 0x80, so a ped on a platform can enter a train one z-level above its tile.
 * The port's exact `samePosition` could never match, leaving the agent on the
 * tracks to be run over.
 */
TEST_CASE( "A ped boards a train from an adjacent level",
        "[kernel][vehicle][train]" ) {
    MissionScenario scenario;
    // Train on its rails one level above the platform.
    fs_knl::TrainHead *pTrain = scenario.addTrain(5, 5,
        MissionScenario::kWalkLevel + 1);
    fs_knl::PedInstance *pPed = scenario.addPlayerAgent(5, 5);
    // Same x/y offset as the train, but one z-level lower.
    pPed->setPosition(fs_knl::TilePoint(5, 5, MissionScenario::kWalkLevel,
        128, 128, 0));
    REQUIRE( pPed->tileZ() == MissionScenario::kWalkLevel );
    REQUIRE( pTrain->tileZ() == MissionScenario::kWalkLevel + 1 );
    REQUIRE_FALSE( pPed->samePosition(pTrain) );

    TestEnterVehicleAction action(pTrain);
    action.start(&scenario.mission(), pPed);
    action.step(&scenario.mission(), pPed);

    REQUIRE( pTrain->containsPed(pPed) );
    REQUIRE( pPed->isInVehicle() );
}

/*!
 * @brief Exiting a train must put the agent on the station platform, not on
 * the rails under the cars. Mission 22 (Siberia) runs its train at z 2 with
 * the platform (`Roof`) one level up, two tiles to the side; the old
 * `leaveVehicle` dropped the agent on the lower rail tile and the train then
 * ran it over.
 */
TEST_CASE( "Exiting a train places the agent on the platform",
        "[kernel][vehicle][train]" ) {
    MissionScenario scenario;
    // Train at the walk level. Its exit tile is two tiles to the side and one
    // level up, standing on the surface at the walk level.
    fs_knl::TrainHead *pTrain = scenario.addTrain(10, 10,
        MissionScenario::kWalkLevel);
    scenario.patchTile(12, 10, MissionScenario::kWalkLevel,
        MemoryTileManager::kTileIdGround);
    scenario.mission().buildNavigationGraph();

    fs_knl::PedInstance *pPed = scenario.addPlayerAgent(12, 10);
    pTrain->addPassenger(pPed);
    REQUIRE( pPed->isInVehicle() );
    // While riding, the passenger is moved onto the train (on the rails).
    pPed->setPosition(pTrain->position());
    REQUIRE( pPed->tileX() == 10 );
    REQUIRE( pPed->tileZ() == MissionScenario::kWalkLevel );

    pTrain->dropPassenger(pPed);

    REQUIRE_FALSE( pPed->isInVehicle() );
    REQUIRE( pPed->tileX() == 12 );
    REQUIRE( pPed->tileY() == 10 );
    // The ped stands on the platform surface one level below, so its tile is
    // clear of the train's collision box.
    REQUIRE( pPed->tileZ() == MissionScenario::kWalkLevel + 1 );
}

/*!
 * @brief Leaving a train away from a station (no walkable platform tile) must
 * keep the original rail position instead of teleporting the ped into thin
 * air.
 */
TEST_CASE( "Exiting a train without a platform stays on the rails",
        "[kernel][vehicle][train]" ) {
    MissionScenario scenario;
    fs_knl::TrainHead *pTrain = scenario.addTrain(10, 10,
        MissionScenario::kWalkLevel);
    // No platform on either side: both exit tiles are walls.
    scenario.patchTile(12, 10, MissionScenario::kWalkLevel,
        MemoryTileManager::kTileIdWall);
    scenario.patchTile(8, 10, MissionScenario::kWalkLevel,
        MemoryTileManager::kTileIdWall);
    scenario.mission().buildNavigationGraph();

    fs_knl::PedInstance *pPed = scenario.addPlayerAgent(10, 10);
    pTrain->addPassenger(pPed);

    pTrain->dropPassenger(pPed);

    REQUIRE_FALSE( pPed->isInVehicle() );
    // No walkable platform, so the original rail position is kept.
    REQUIRE( pPed->tileX() == 10 );
    REQUIRE( pPed->tileZ() == MissionScenario::kWalkLevel );
}

/*!
 * @brief A walk toward a vehicle refreshes its destination from the target's
 * live position each tick (the original resolves `person[0x2c]` every pass),
 * instead of walking to the stale position captured when the order was given.
 */
TEST_CASE( "A walk to a moving vehicle follows its live position",
        "[kernel][vehicle][train]" ) {
    MissionScenario scenario;
    fs_knl::TrainHead *pTrain = scenario.addTrain(5, 12);
    fs_knl::PedInstance *pPed = scenario.addPlayerAgent(5, 5);

    TestWalkAction walk(pTrain);
    walk.start(&scenario.mission(), pPed);

    // The train moves south while the ped walks toward it.
    pTrain->setPosition(fs_knl::TilePoint(5, 10, MissionScenario::kWalkLevel,
        128, 128, 0));
    walk.step(&scenario.mission(), pPed);
    REQUIRE( walk.destination().ty == 10 );

    pTrain->setPosition(fs_knl::TilePoint(5, 8, MissionScenario::kWalkLevel,
        128, 128, 0));
    walk.step(&scenario.mission(), pPed);
    REQUIRE( walk.destination().ty == 8 );
}

TEST_CASE( "movement::centerBlock", "[kernel][movement]" ) {
    // Low byte is the in-tile offset; it eases toward `center` by 0x20.
    REQUIRE( fs_knl::movement::centerBlock(128, 192) == 160 );
    REQUIRE( fs_knl::movement::centerBlock(160, 192) == 192 ); // within 0x20 -> snap
    REQUIRE( fs_knl::movement::centerBlock(200, 192) == 192 );
    REQUIRE( fs_knl::movement::centerBlock(240, 192) == 208 );
}

TEST_CASE( "movement::iCanDriveInThisDirection", "[kernel][movement]" ) {
    MissionScenario scenario;
    // The car sits at z = kWalkLevel; the road column is at level z - 1 = 0.
    scenario.patchTile(5, 6, 0, MemoryTileManager::kTileIdRoadSideSN);
    scenario.patchTile(6, 5, 0, MemoryTileManager::kTileIdRoadSideWE);

    // From tile (5, 5): south is a SN road side, east is a WE road side.
    REQUIRE( fs_knl::movement::iCanDriveInThisDirection(
                &scenario.mission(), 5 * 256, 5 * 256, 128, 0x00) );
    REQUIRE( fs_knl::movement::iCanDriveInThisDirection(
                &scenario.mission(), 5 * 256, 5 * 256, 128, 0x40) );
    REQUIRE_FALSE( fs_knl::movement::iCanDriveInThisDirection(
                &scenario.mission(), 5 * 256, 5 * 256, 128, 0x80) );
    REQUIRE_FALSE( fs_knl::movement::iCanDriveInThisDirection(
                &scenario.mission(), 5 * 256, 5 * 256, 128, 0xc0) );
}

TEST_CASE( "movement::vehicleWhichWay", "[kernel][movement]" ) {
    MissionScenario scenario;
    scenario.patchTile(5, 6, 0, MemoryTileManager::kTileIdRoadSideSN);
    scenario.patchTile(6, 5, 0, MemoryTileManager::kTileIdRoadSideWE);

    const int x = 5 * 256 + 128;
    const int y = 5 * 256 + 128;
    // Heading south, destination east of the current tile: turn east (drivable).
    REQUIRE( fs_knl::movement::vehicleWhichWay(
                &scenario.mission(), x, y, 128, 7 * 256, y, 0x00) == 0x40 );
    // Heading south, destination tile already aligned on x: keep south.
    REQUIRE( fs_knl::movement::vehicleWhichWay(
                &scenario.mission(), x, y, 128, x, 10 * 256, 0x00) == 0x00 );
}

/*!
 * @brief OPEN-6: the vehicle size is derived from the current animation frame
 * (the original cursor picking reads the frame width/height at
 * `frames[animId].+0x2/+0x3`), so it follows the vehicle type and orientation
 * instead of the FreeSynd hardcoded 256x256x192. The z extent is the original
 * thing height 0x100 (the aim path adds 0x80).
 */
TEST_CASE( "a vehicle sizes itself from its current frame", "[kernel][vehicle]" ) {
    MissionScenario scenario;
    fs_knl::GenericCar *pCar = scenario.addCar(5, 5);

    // Append a 64x48 frame and an animation pointing at it. The scenario's
    // OneFrameAnimationManager already added 4096 animations, so the next
    // animation id is 4096 (its frame is the one just appended).
    fs_eng::GameSpriteFrameElement element;
    g_AnimMgr.addFrameElement(element);
    fs_eng::GameSpriteFrame frame;
    frame.flags = 0x0100;
    frame.width = 64;
    frame.height = 48;
    frame.nextFrame = 1;  // points to itself (index 1)
    g_AnimMgr.addFrame(frame);
    g_AnimMgr.addFramesAnimation(1);

    pCar->setAnimations(4096);
    pCar->playAnimation(pCar->regularAnimation());
    pCar->refreshSize();

    REQUIRE( pCar->sizeX() == 64 );
    REQUIRE( pCar->sizeY() == 48 );
    REQUIRE( pCar->sizeZ() == 0x100 );
}
