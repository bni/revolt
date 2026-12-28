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

    SECTION( "Bullets and lasers do not damage a vehicle, fire does") {
        cut.setStartHealth(100, true);

        fs_knl::DamageToInflict dmg;
        dmg.d_owner = nullptr;
        dmg.pWeapon = nullptr;

        dmg.dtype = fs_knl::kDmgTypeBullet;
        cut.handleHit(dmg);
        REQUIRE( cut.health() == 100 );

        dmg.dtype = fs_knl::kDmgTypeLaser;
        cut.handleHit(dmg);
        REQUIRE( cut.health() == 100 );

        dmg.dtype = fs_knl::kDmgTypeBurn;
        cut.handleHit(dmg);
        REQUIRE( cut.health() == 90 );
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
