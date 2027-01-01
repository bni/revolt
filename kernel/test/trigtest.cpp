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
 *   You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/model/trig.h"
#include "fs-kernel/model/movement.h"
#include "fs-kernel/model/ped.h"
#include "testcase.h"

#include <vector>

using fs_knl::trig::sin8;
using fs_knl::trig::cos8;
using fs_knl::trig::arctan;
using fs_knl::movement::getDist;
using fs_knl::movement::getAngle;
using fs_knl::movement::gotoAngle;
using fs_knl::movement::gotoZAngle;
using fs_knl::movement::gotoPoint;
using fs_knl::movement::canWalkInDirection;
using fs_knl::movement::quickDecideOnHugDirection;
using fs_knl::movement::getRDist;
using fs_knl::movement::doAHug;
using fs_knl::movement::thereIsARoadHere;
using fs_knl::movement::checkForOnComingCars;
using fs_knl::movement::decideRoadExitDirection;
using fs_knl::movement::checkPoint1;
using fs_knl::movement::checkPoint2;
using fs_knl::movement::getAltitudePoint1;
using fs_knl::movement::getAltitudePoint2;
using fs_knl::movement::getAltitude;
using fs_knl::movement::canWalkHere;
using fs_knl::movement::personColide;
using fs_knl::movement::wrapMapWhoPosition;
using fs_knl::movement::steerWanderOnPlatform;

TEST_CASE( "Original 8.8 sine and cosine tables", "[kernel][trig]" ) {
    SECTION( "the cardinal angles match the extracted table") {
        REQUIRE( sin8(0) == 0 );
        REQUIRE( sin8(64) == 256 );
        REQUIRE( sin8(128) == 0 );
        REQUIRE( sin8(192) == -256 );
        REQUIRE( sin8(255) == -6 );
    }

    SECTION( "cosine is the sine shifted a quarter turn") {
        REQUIRE( cos8(0) == 256 );
        REQUIRE( cos8(64) == 0 );
        REQUIRE( cos8(128) == -256 );
        REQUIRE( cos8(192) == 0 );
        for (int i = 0; i < 256; ++i) {
            REQUIRE( cos8(static_cast<uint8_t>(i))
                == sin8(static_cast<uint8_t>(i + 64)) );
        }
    }

    SECTION( "the angle wraps") {
        REQUIRE( sin8(static_cast<uint8_t>(256)) == sin8(0) );
        REQUIRE( sin8(static_cast<uint8_t>(300)) == sin8(44) );
    }
}

TEST_CASE( "Original arctan table", "[kernel][trig]" ) {
    SECTION( "axis vectors give the four cardinal directions") {
        REQUIRE( arctan(1, 0) == 64 );
        REQUIRE( arctan(0, 1) == 0 );
        REQUIRE( arctan(-1, 0) == 192 );
        REQUIRE( arctan(0, -1) == 128 );
        REQUIRE( arctan(0, 0) == 0 );
    }

    SECTION( "diagonals give the octant boundaries") {
        REQUIRE( arctan(1, 1) == 32 );
        REQUIRE( arctan(1, -1) == 96 );
        REQUIRE( arctan(-1, 1) == 224 );
        REQUIRE( arctan(-1, -1) == 160 );
    }

    SECTION( "the result is always a valid angle") {
        for (int a = -300; a <= 300; a += 7) {
            for (int b = -300; b <= 300; b += 11) {
                int dir = arctan(static_cast<int16_t>(a), static_cast<int16_t>(b));
                REQUIRE( dir >= 0 );
                REQUIRE( dir < 256 );
            }
        }
    }
}

TEST_CASE( "Original movement primitives", "[kernel][trig]" ) {
    SECTION( "getdist is the Chebyshev distance") {
        REQUIRE( getDist(3, 5) == 5 );
        REQUIRE( getDist(-7, 2) == 7 );
        REQUIRE( getDist(0, 0) == 0 );
    }

    SECTION( "get_angle is the original arctan") {
        REQUIRE( getAngle(1, 0) == 64 );
        REQUIRE( getAngle(0, 1) == 0 );
        REQUIRE( getAngle(-1, 0) == 192 );
        REQUIRE( getAngle(0, -1) == 128 );
    }

    SECTION( "goto_angle steps along the 8.8 tables") {
        fs_knl::WorldPoint cursor;
        cursor.x = 100;
        cursor.y = 200;
        // +x at full step: (256 * 256) >> 8 == 256
        gotoAngle(cursor, 256, 64);
        REQUIRE( cursor.x == 356 );
        REQUIRE( cursor.y == 200 );
        // +y at step 16: (256 * 16) >> 8 == 16
        gotoAngle(cursor, 16, 0);
        REQUIRE( cursor.x == 356 );
        REQUIRE( cursor.y == 216 );
    }

    SECTION( "goto_zangle adds the vertical component") {
        fs_knl::WorldPoint cursor;
        cursor.z = 50;
        gotoZAngle(cursor, 256, 64, 64);  // +x and +z
        REQUIRE( cursor.x == 256 );
        REQUIRE( cursor.z == 306 );
    }

    SECTION( "goto_point moves by the step when it fits") {
        fs_knl::WorldPoint cursor;
        int heading = gotoPoint(cursor, 16, 32, 0);
        REQUIRE( heading == 64 );
        REQUIRE( cursor.x == 16 );
        REQUIRE( cursor.y == 0 );
    }

    SECTION( "goto_point snaps to the target when it is closer than the step") {
        fs_knl::WorldPoint cursor;
        int heading = gotoPoint(cursor, 16, 4, 3);
        REQUIRE( heading == -1 );
        REQUIRE( cursor.x == 4 );
        REQUIRE( cursor.y == 3 );
    }
}

TEST_CASE( "Movement collision adapter", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    // The scenario builds its navigation graph before any ped exists; rebuild
    // it now so the walkability adapter has seeded nodes.
    scenario.mission().buildNavigationGraph();
    fs_knl::WorldPoint pos(pPed->position());
    fs_knl::Mission *pMission = &scenario.mission();

    SECTION( "an open tile is walkable in every direction") {
        REQUIRE( canWalkInDirection(pMission, pos, 256, 0) );
        REQUIRE( canWalkInDirection(pMission, pos, 256, 64) );
        REQUIRE( canWalkInDirection(pMission, pos, 256, 128) );
        REQUIRE( canWalkInDirection(pMission, pos, 256, 192) );
    }

    SECTION( "a wall blocks the step in its direction") {
        scenario.addWall(6, 5, MissionScenario::kWalkLevel);
        // +x (64) runs into the wall, +y (0) is still clear.
        REQUIRE_FALSE( canWalkInDirection(pMission, pos, 256, 64) );
        REQUIRE( canWalkInDirection(pMission, pos, 256, 0) );
    }

    SECTION( "the hug direction turns away from the wall") {
        scenario.addWall(6, 5, MissionScenario::kWalkLevel);
        uint8_t newHeading = 64;
        quickDecideOnHugDirection(pMission, pos, 256, 64, newHeading);
        // Facing +x into the wall, the ped hugs by turning to +y (0).
        REQUIRE( newHeading == 0 );
    }
}

TEST_CASE( "Wander action walks the ped", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.mission().buildNavigationGraph();

    pPed->setDirection(64);  // +x
    pPed->addMovementAction(new fs_knl::WanderAction(), false);
    int startX = pPed->tileX();
    scenario.advance(1000);

    REQUIRE( pPed->tileX() > startX );
}

TEST_CASE( "check_point1/2 column handlers", "[kernel][movement]" ) {
    // The original h_col column types are the engine's Tile::EType values.
    // kSlopeSN (1): base + (~y & 0xff)/2
    REQUIRE( checkPoint1(0x1234, 0x40, 0x180, 1)
        == (0x180 & 0xff80) + ((~0x40 & 0xff) >> 1) );
    // kSlopeEW (3): base + (x & 0xff)/2
    REQUIRE( checkPoint1(0x40, 0, 0x180, 3)
        == (0x180 & 0xff80) + (0x40 >> 1) );
    // kNone (0) has no ground.
    REQUIRE( checkPoint1(0, 0, 0x180, 0) == 0 );
    // kHandrailLight (12) keeps the high word (a full column above z).
    REQUIRE( checkPoint1(0, 0, 0x180, 12)
        == (0x180 & ~0xff) + (0x180 & 0x80) + 0x1000 );

    // check_point2 shares the slope handlers...
    REQUIRE( checkPoint2(0x1234, 0x40, 0x180, 1)
        == (0x180 & 0xff80) + ((~0x40 & 0xff) >> 1) );
    // ...but the road-side/curve/mark types are 0x100 high, not 0x80.
    REQUIRE( checkPoint1(0, 0, 0x180, 6)
        == (0x180 & ~0xff) + (0x180 & 0x80) + 0x80 );
    REQUIRE( checkPoint2(0, 0, 0x180, 6)
        == (0x180 & ~0xff) + (0x180 & 0x80) + 0x100 );
    REQUIRE( checkPoint2(0, 0, 0x180, 15)
        == (0x180 & ~0xff) + (0x180 & 0x80) + 0x100 );
    // A point above the map height (0x600) has no ground.
    REQUIRE( checkPoint1(0, 0, 0x601, 5) == 0 );
    REQUIRE( checkPoint2(0, 0, 0x601, 5) == 0 );
    // kTrainStop (16) has no ground without a mission/train.
    REQUIRE( checkPoint1(0, 0, 0x180, 16) == 0 );
    REQUIRE( checkPoint2(0, 0, 0x180, 16) == 0 );
}

TEST_CASE( "Faithful walkability probes the road field", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    // The scenario map has flat ground at level 0 and transparent tiles above;
    // peds walk one level higher, so their z is the ground altitude (0x80).
    const int wx = 5 * 256 + 64;
    const int wy = 5 * 256 + 64;
    const int wz = MissionScenario::kWalkLevel * 128;
    fs_knl::WorldPoint pos;
    pos.x = wx;
    pos.y = wy;
    pos.z = wz;

    SECTION( "flat ground is walkable" ) {
        REQUIRE( mission.isWalkableAt(pos) );
        // get_altitude_point2 returns the ground column altitude (= z).
        REQUIRE( getAltitudePoint2(&mission, wx, wy, wz) == wz );
        REQUIRE( canWalkHere(&mission, wx, wy, wz) );
    }

    SECTION( "a wall on the walk level blocks the point" ) {
        scenario.addWall(6, 5, MissionScenario::kWalkLevel);
        pos.x = 6 * 256 + 64;
        REQUIRE_FALSE( mission.isWalkableAt(pos) );
        REQUIRE_FALSE( canWalkHere(&mission, pos.x, wy, wz) );
    }

    SECTION( "a point far above the ground is not walkable" ) {
        // 0x40 above the ground: the |altitude - z| <= 0x20 test fails.
        REQUIRE_FALSE( canWalkHere(&mission, wx, wy, wz + 0x40) );
    }

    SECTION( "a gap with no ground below is not walkable" ) {
        // Remove the ground tile: every probe lands on kNone.
        mission.map()->patchMap(8, 5, 0, 0);
        pos.x = 8 * 256 + 64;
        REQUIRE_FALSE( mission.isWalkableAt(pos) );
        REQUIRE_FALSE( canWalkHere(&mission, pos.x, wy, wz) );
    }

    SECTION( "a train stop is walkable only when a train is there" ) {
        // Replace the ground surface with a train-stop tile (type 16).
        mission.map()->patchMap(9, 5, 0, MemoryTileManager::kTileIdTrainStop);
        const int twx = 9 * 256 + 64;
        // No train: every probe returns 0, so the point has no ground.
        REQUIRE_FALSE( mission.isWalkableAt(
            fs_knl::WorldPoint(fs_knl::TilePoint(9, 5, MissionScenario::kWalkLevel))) );
        REQUIRE_FALSE( canWalkHere(&mission, twx, wy, wz) );

        // A regular car does not count as a train.
        scenario.addCar(9, 5);
        REQUIRE_FALSE( mission.isWalkableAt(
            fs_knl::WorldPoint(fs_knl::TilePoint(9, 5, MissionScenario::kWalkLevel))) );

        // A train on the tile makes it a flat surface at the ground altitude.
        fs_knl::GenericCar *pTrain = new fs_knl::GenericCar(
            999, fs_knl::Vehicle::kVehicleTypeTrainHead, mission.map(), 100);
        pTrain->setPosition(fs_knl::TilePoint(9, 5, MissionScenario::kWalkLevel));
        mission.addVehicle(pTrain);
        REQUIRE( mission.isWalkableAt(
            fs_knl::WorldPoint(fs_knl::TilePoint(9, 5, MissionScenario::kWalkLevel))) );
        REQUIRE( canWalkHere(&mission, twx, wy, wz) );
    }

    SECTION( "point1 and point2 raise road sides differently" ) {
        // Road-side tile (id 106, kRoadSideEW) on the walk level, so the first
        // probe (z + 0x7f) lands on it. point1 is +0x80, point2 is +0x100.
        mission.map()->patchMap(7, 5, MissionScenario::kWalkLevel, 106);
        const int rwx = 7 * 256 + 64;
        // The first probe is z + 0x7f = 0xff, whose base is 0x80.
        REQUIRE( getAltitudePoint1(&mission, rwx, wy, wz)
            == (0xff & ~0xff) + (0xff & 0x80) + 0x80 );
        REQUIRE( getAltitudePoint2(&mission, rwx, wy, wz)
            == (0xff & ~0xff) + (0xff & 0x80) + 0x100 );
        REQUIRE( getAltitudePoint1(&mission, rwx, wy, wz) == 0x100 );
        REQUIRE( getAltitudePoint2(&mission, rwx, wy, wz) == 0x180 );
    }

    SECTION( "the object-flag short-circuit forces point1" ) {
        // The object stands on ground at (5,5); the probe tile (7,5) is a
        // road side. The dispatch type comes from the object tile (ground),
        // so the default uses point2; the flag switches to point1.
        mission.map()->patchMap(7, 5, 0, 106);
        fs_knl::WorldPoint objectPos;
        objectPos.x = wx;
        objectPos.y = wy;
        objectPos.z = wz;
        const int rwx = 7 * 256 + 64;
        // Second probe (z - 1) lands on the road side.
        REQUIRE( getAltitude(&mission, rwx, wy, wz, 5, false) == 0x100 );
        REQUIRE( getAltitude(&mission, rwx, wy, wz, 5, true) == 0x80 );
        REQUIRE_FALSE( canWalkHere(&mission, rwx, wy, wz, objectPos, false) );
        REQUIRE( canWalkHere(&mission, rwx, wy, wz, objectPos, true) );
        // An agent forces point1 through its own flags.
        fs_knl::PedInstance *pAgent =
            scenario.addPlayerAgent(5, 5);
        fs_knl::WorldPoint agentPos(pAgent->position());
        REQUIRE( canWalkHere(&mission, rwx, wy, wz, agentPos,
            pAgent->walkProbeUsesPoint1()) );
    }

    SECTION( "person_colide snaps z and commits the cursor" ) {
        fs_knl::PedInstance *pPed =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
        const int px = 5 * 256 + 128;
        const int py = 5 * 256 + 128;
        int z = MissionScenario::kWalkLevel * 128;
        REQUIRE( personColide(&mission, pPed, px + 16, py + 16, z) == 0 );
        REQUIRE( pPed->offX() == 128 + 16 );
        REQUIRE( pPed->offY() == 128 + 16 );
        REQUIRE( z == wz );
    }

    SECTION( "person_colide blocks on a wall" ) {
        fs_knl::PedInstance *pPed =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
        scenario.addWall(6, 5, MissionScenario::kWalkLevel);
        const int px = 5 * 256 + 128;
        const int py = 5 * 256 + 128;
        int z = MissionScenario::kWalkLevel * 128;
        REQUIRE( personColide(&mission, pPed, 6 * 256 + 64, py, z) == 1 );
        REQUIRE( pPed->tileX() == 5 );
        REQUIRE( pPed->offX() == 128 );
    }
}

TEST_CASE( "move_mapwho wraps positions at the map edges", "[kernel][movement]" ) {
    int x = 0x50;
    int y = 0x50;
    wrapMapWhoPosition(x, y);
    REQUIRE( x == 0x7e00 );
    REQUIRE( y == 0x5e00 );

    x = 0x7f00;
    y = 0x5f00;
    wrapMapWhoPosition(x, y);
    REQUIRE( x == 0x200 );
    REQUIRE( y == 0x200 );

    x = 5 * 256 + 64;
    y = 5 * 256 + 64;
    wrapMapWhoPosition(x, y);
    REQUIRE( x == 5 * 256 + 64 );
    REQUIRE( y == 5 * 256 + 64 );
}

TEST_CASE( "wander steers on a train platform", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();

    SECTION( "a North-South platform turns a south heading to west" ) {
        mission.map()->patchMap(5, 5, 0, MemoryTileManager::kTileIdTrainPlatformNS);
        fs_knl::WorldPoint pos(fs_knl::TilePoint(5, 5, MissionScenario::kWalkLevel));
        uint8_t heading = 0x80;
        REQUIRE( steerWanderOnPlatform(&mission, pos, heading) );
        REQUIRE( heading == 0xc0 );
        // A heading below 0x80 is left alone.
        heading = 0x40;
        REQUIRE_FALSE( steerWanderOnPlatform(&mission, pos, heading) );
        REQUIRE( heading == 0x40 );
    }

    SECTION( "an East-West platform turns an east heading to south" ) {
        mission.map()->patchMap(6, 5, 0, MemoryTileManager::kTileIdTrainPlatformEW);
        fs_knl::WorldPoint pos(fs_knl::TilePoint(6, 5, MissionScenario::kWalkLevel));
        uint8_t heading = 0x40;
        REQUIRE( steerWanderOnPlatform(&mission, pos, heading) );
        REQUIRE( heading == 0x80 );
        // A heading above 0xc0 is left alone.
        heading = 0x00;
        REQUIRE_FALSE( steerWanderOnPlatform(&mission, pos, heading) );
        REQUIRE( heading == 0x00 );
    }

    SECTION( "flat ground is not steered" ) {
        fs_knl::WorldPoint pos(fs_knl::TilePoint(5, 5, MissionScenario::kWalkLevel));
        uint8_t heading = 0x80;
        REQUIRE_FALSE( steerWanderOnPlatform(&mission, pos, heading) );
        REQUIRE( heading == 0x80 );
    }
}

TEST_CASE( "wander waits on a train platform", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    // The surface under the ped is a North-South train platform.
    mission.map()->patchMap(5, 5, 0, MemoryTileManager::kTileIdTrainPlatformNS);
    pPed->setDirection(0x80);
    pPed->addMovementAction(new fs_knl::WanderAction(), false);

    // One tick: walk south, then steer to the platform and start waiting.
    scenario.advance(MissionScenario::kTickDuration);
    int tx = pPed->tileX();
    int ty = pPed->tileY();
    int ox = pPed->offX();
    int oy = pPed->offY();
    // While waiting the ped keeps its position for many ticks.
    scenario.advance(40 * MissionScenario::kTickDuration);
    REQUIRE( pPed->tileX() == tx );
    REQUIRE( pPed->tileY() == ty );
    REQUIRE( pPed->offX() == ox );
    REQUIRE( pPed->offY() == oy );
}

TEST_CASE( "getrdist is the integer distance", "[kernel][movement]" ) {
    REQUIRE( getRDist(3, 4) == 5 );
    REQUIRE( getRDist(5, 0) == 5 );
    REQUIRE( getRDist(0, 0) == 0 );
    REQUIRE( getRDist(-6, 8) == 10 );
}

TEST_CASE( "do_a_hug slides along the wall", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.addWall(6, 5, MissionScenario::kWalkLevel);
    pPed->setOffX(250);
    pPed->setDirection(0x00);  // south
    pPed->setHugLastDist(0);
    pPed->setHugDir(0x40);  // the blocked (wall) direction
    pPed->setHugCounter(4);
    pPed->setHugTimer(10);
    fs_knl::WorldPoint dest(pPed->position());

    SECTION( "it turns to the first walkable direction" ) {
        // HUG_RIGHT starts at heading - 0x40 = 0xc0 (west); west is open.
        REQUIRE( doAHug(&mission, pPed, 0x10, -0x40, dest) );
        REQUIRE( pPed->direction() == 0xc0 );
        REQUIRE( pPed->hugTimer() == 9 );
        REQUIRE( pPed->hugCounter() == 3 );
    }

    SECTION( "it stops when the timer runs out" ) {
        pPed->setHugTimer(1);
        REQUIRE_FALSE( doAHug(&mission, pPed, 0x10, -0x40, dest) );
        REQUIRE( pPed->hugTimer() == 0 );
    }

    SECTION( "it stops when the counter reaches zero" ) {
        pPed->setHugCounter(0);
        REQUIRE_FALSE( doAHug(&mission, pPed, 0x10, -0x40, dest) );
    }
}

TEST_CASE( "quick_decide_on_hug_direction stores the hug state",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.addWall(6, 5, MissionScenario::kWalkLevel);
    // Move the ped to the eastern edge of its tile so a step reaches the wall.
    pPed->setOffX(250);
    pPed->setDirection(0x40);  // east, into the wall
    fs_knl::WorldPoint dest(pPed->position());
    dest.x += 0x100;

    uint8_t newHeading = 0x40;
    int side = quickDecideOnHugDirection(&mission, pPed, 0x10, 0xa, dest,
        newHeading);
    // The blocked direction is east (the wall), so it hugs to +y.
    REQUIRE( pPed->hugDir() == 0x40 );
    REQUIRE( pPed->hugCounter() == 4 );
    REQUIRE( pPed->hugTimer() == 0xa );
    fs_knl::WorldPoint start(pPed->position());
    REQUIRE( pPed->hugLastDist()
        == getRDist(dest.x - start.x, dest.y - start.y) );
    REQUIRE( side == 0x0f );
    REQUIRE( newHeading == 0x00 );
}

/*!
 * `stepToward` is fn_S_PERSON_FOLLOW_AND_ATTACK's movement. When a wall blocks
 * the step it must enter the HUG state (quick_decide_on_hug_direction + do_a_hug)
 * and slide along the wall, not stand against it.
 */
TEST_CASE( "stepToward slides along a wall instead of stopping",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    // A wall directly east of the ped, and a destination beyond it.
    scenario.addWall(6, 5, MissionScenario::kWalkLevel);
    pPed->setOffX(250);
    pPed->setDirection(0x40);  // east, into the wall
    fs_knl::WorldPoint dest(pPed->position());
    dest.x += 0x400;

    fs_knl::WorldPoint start(pPed->position());
    for (int i = 0; i < 12; ++i) {
        pPed->stepToward(&mission, dest, 0xa);
    }
    fs_knl::WorldPoint end(pPed->position());

    // The ped must have hugged (its y moved along the wall), not stayed put.
    REQUIRE( end.y != start.y );
    // And it must not have walked through the wall.
    REQUIRE( end.x < 6 * 256 );
}

TEST_CASE( "there_is_a_road_here tests the column type", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    const int x = 5 * 256 + 64;
    const int y = 5 * 256 + 64;
    const int z = MissionScenario::kWalkLevel * 128;

    // Flat ground is not a road.
    REQUIRE_FALSE( thereIsARoadHere(&mission, x, y, z - 1) );
    // Road side (id 106, kRoadSideEW) at the surface level is a road.
    mission.map()->patchMap(5, 5, 0, 106);
    REQUIRE( thereIsARoadHere(&mission, x, y, z - 1) );
    // A road curve is a road too.
    mission.map()->patchMap(6, 5, 0, 110);
    REQUIRE( thereIsARoadHere(&mission, 6 * 256 + 64, y, z - 1) );
}

TEST_CASE( "check_for_on_coming_cars scans the road lane",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    const int x = 5 * 256 + 64;
    const int y = 5 * 256 + 64;
    const int z = MissionScenario::kWalkLevel * 128;
    // A road side EW at the surface level dispatches to the westbound lane.
    mission.map()->patchMap(5, 5, 0, 106);

    SECTION( "a moving car heading the lane is on-coming" ) {
        fs_knl::GenericCar *pCar = scenario.addCar(4, 5);
        pCar->setDirection(0xc0);  // westbound
        fs_knl::PedInstance *pDriver =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 4, 5);
        pCar->setDriver(pDriver);
        // The original reads the driver step `person[0x54]`; the car's speed
        // holds that faithful step (see GenericCar::doMove).
        pCar->setSpeedToMax();
        REQUIRE( checkForOnComingCars(&mission, x, y, z) );
    }

    SECTION( "a stopped car heading the lane is not on-coming" ) {
        fs_knl::GenericCar *pCar = scenario.addCar(4, 5);
        pCar->setDirection(0xc0);  // westbound
        fs_knl::PedInstance *pDriver =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 4, 5);
        pCar->setDriver(pDriver);
        // The driver is present but its step is zero (arrived/blocked).
        pCar->stop();
        REQUIRE_FALSE( checkForOnComingCars(&mission, x, y, z) );
    }

    SECTION( "a car without a driver is not on-coming" ) {
        fs_knl::GenericCar *pCar = scenario.addCar(4, 5);
        pCar->setDirection(0xc0);
        REQUIRE_FALSE( checkForOnComingCars(&mission, x, y, z) );
    }

    SECTION( "a car heading the other way is not on-coming" ) {
        fs_knl::GenericCar *pCar = scenario.addCar(4, 5);
        pCar->setDirection(0x40);  // eastbound
        fs_knl::PedInstance *pDriver =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 4, 5);
        pCar->setDriver(pDriver);
        pCar->setSpeedToMax();
        REQUIRE_FALSE( checkForOnComingCars(&mission, x, y, z) );
    }

    SECTION( "a car far away is not on-coming" ) {
        fs_knl::GenericCar *pCar = scenario.addCar(20, 5);
        pCar->setDirection(0xc0);
        fs_knl::PedInstance *pDriver =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 20, 5);
        pCar->setDriver(pDriver);
        pCar->setSpeedToMax();
        REQUIRE_FALSE( checkForOnComingCars(&mission, x, y, z) );
    }

    SECTION( "flat ground has no on-coming cars" ) {
        // (7,5) is still flat ground, so no lane is scanned.
        fs_knl::GenericCar *pCar = scenario.addCar(6, 5);
        pCar->setDirection(0xc0);
        fs_knl::PedInstance *pDriver =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 6, 5);
        pCar->setDriver(pDriver);
        pCar->setSpeedToMax();
        REQUIRE_FALSE( checkForOnComingCars(&mission, 7 * 256 + 64, y, z) );
    }
}

TEST_CASE( "A wandering civilian keeps the original casual walk speed",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 10, 10);
    scenario.mission().buildNavigationGraph();
    pPed->setWalks(true);

    int pathLen = 0;
    fs_knl::WorldPoint prev(pPed->position());
    for (int i = 0; i < 70; ++i) {
        scenario.advance(MissionScenario::kTickDuration);
        fs_knl::WorldPoint cur(pPed->position());
        pathLen += fs_knl::movement::getRDist(cur.x - prev.x, cur.y - prev.y);
        prev = cur;
    }
    INFO( "path in 70 ticks = " << pathLen );
    // Original fn_S_PERSON_WANDER steps 0x10 = 16 units per tick (turns and
    // collisions can shorten the net path a little).
    REQUIRE( pathLen <= 16 * 71 );
    REQUIRE( pathLen >= 800 );
}

TEST_CASE( "A wandering ped on a road enters WALK_OFF_ROAD when a car is coming",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    fs_knl::Mission &mission = scenario.mission();
    // Road side at the surface below the ped.
    mission.map()->patchMap(5, 5, 0, 106);
    mission.buildNavigationGraph();
    pPed->setOffX(0x40);
    pPed->setDirection(0x40);
    pPed->setWalks(true);
    pPed->setNextStatePerson(fs_knl::PedInstance::kPersonStateWander);

    SECTION( "with no on-coming car the ped keeps wandering" ) {
        scenario.advance(2 * MissionScenario::kTickDuration);
        REQUIRE( pPed->currentStatePerson()
            == fs_knl::PedInstance::kPersonStateWander );
    }

    SECTION( "an on-coming car makes the ped walk off the road" ) {
        // func_3140e is the person_on_block road handler: check_for_on_coming_cars
        // on the ped's own position, then the exit heading (person[0x5b] keeps
        // the previous heading).
        fs_knl::GenericCar *pCar = scenario.addCar(4, 5);
        pCar->setDirection(0xc0);  // westbound, on-coming for a kRoadSideEW tile
        fs_knl::PedInstance *pDriver =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 4, 5);
        pCar->setDriver(pDriver);
        pCar->setSpeedToMax();

        scenario.advance(2 * MissionScenario::kTickDuration);

        REQUIRE( pPed->currentStatePerson()
            == fs_knl::PedInstance::kPersonStateWalkOffRoad );
        // The -x side is ground, the +x side is ground too, so the x branch
        // picks 0xc0 (xl < 0x80 and no road at x - 256).
        REQUIRE( pPed->direction() == 0xc0 );
        REQUIRE( pPed->roadDirection() == 0x40 );
    }
}

/*!
 * @brief B9: `func_3140e` bails on a nonzero `person[0x24]` thing link or on
 * the `person[0xa]` 0x108 bits, and `func_313e7` bails on `person[0xa]` bit
 * 0x1 and otherwise sets 0x108.
 */
TEST_CASE( "person_on_block guards follow person[0x24] and person[0xa]",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    fs_knl::Mission &mission = scenario.mission();
    // A road side at the surface below the ped, with an on-coming car.
    mission.map()->patchMap(5, 5, 0, 106);
    mission.buildNavigationGraph();
    pPed->setOffX(0x40);
    pPed->setDirection(0x40);
    pPed->setWalks(true);
    pPed->setNextStatePerson(fs_knl::PedInstance::kPersonStateWander);

    fs_knl::GenericCar *pCar = scenario.addCar(4, 5);
    pCar->setDirection(0xc0);
    fs_knl::PedInstance *pDriver =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 4, 5);
    pCar->setDriver(pDriver);
    pCar->setSpeedToMax();

    SECTION( "with no link the road reaction fires" ) {
        pPed->personOnBlock(&mission);
        // func_3140e stores the previous heading in person[0x5b].
        REQUIRE( pPed->roadDirection() == 0x40 );
        REQUIRE( pPed->nextStatePerson()
            == fs_knl::PedInstance::kPersonStateWalkOffRoad );
    }

    SECTION( "a person[0x24] link suppresses the road reaction" ) {
        pPed->setLinkedThingId(42);
        pPed->personOnBlock(&mission);
        REQUIRE( pPed->roadDirection() == 0 );
        REQUIRE( pPed->nextStatePerson()
            == fs_knl::PedInstance::kPersonStateWander );
    }

    SECTION( "the person[0xa] 0x108 bits suppress the road reaction" ) {
        pPed->setPersonFlagsA(0x108);
        pPed->personOnBlock(&mission);
        REQUIRE( pPed->roadDirection() == 0 );
        REQUIRE( pPed->nextStatePerson()
            == fs_knl::PedInstance::kPersonStateWander );
    }
}

/*!
 * @brief B9: the DROWN handler `func_313e7` marks `person[0xa]` with 0x108 and
 * does nothing when bit 0x1 (vehicle-linked) is already set.
 */
TEST_CASE( "DROWN sets person[0xa] unless the ped is linked",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 6, 5);
    fs_knl::Mission &mission = scenario.mission();
    // no-ground column below the ped.
    scenario.addWall(6, 5, MissionScenario::kWalkLevel - 1);

    SECTION( "an unlinked ped drowns and sets the person[0xa] 0x108 bits" ) {
        pPed->personOnBlock(&mission);
        REQUIRE( pPed->isDead() );
        REQUIRE( pPed->currentStatePerson()
            == fs_knl::PedInstance::kPersonStateDrown );
        REQUIRE( (pPed->personFlagsA() & 0x108) == 0x108 );
    }

    SECTION( "a vehicle-linked ped (person[0xa] bit 0x1) does not drown" ) {
        pPed->setPersonFlagsA(0x1);
        pPed->personOnBlock(&mission);
        REQUIRE_FALSE( pPed->isDead() );
        REQUIRE( pPed->personFlagsA() == 0x1 );
    }
}

/*!
 * @brief B9: boarding stores the `person[0x24]` link and the `person[0xa]`
 * 0x1/0x8 bits (fn_S_PERSON_MOVE_INTO_VEHICLE 0x32300); leaving clears them
 * (MOVE_OUT_OF_VEHICLE 0x32480 + PASSENGER 0x32560).
 */
TEST_CASE( "Boarding a vehicle sets the person[0xa]/person[0x24] link",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    fs_knl::GenericCar *pCar = scenario.addCar(5, 5);

    pPed->putInVehicle(pCar);
    REQUIRE( pPed->isInVehicle() );
    REQUIRE( (pPed->personFlagsA() & 0x9) == 0x9 );
    REQUIRE( pPed->linkedThingId() == pCar->id() );

    pPed->leaveVehicle();
    REQUIRE_FALSE( pPed->isInVehicle() );
    REQUIRE( (pPed->personFlagsA() & 0x9) == 0 );
    REQUIRE( pPed->linkedThingId() == 0 );
}

TEST_CASE( "The road exit heading picks the non-road side", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    const int x = 5 * 256 + 64;  // xl = 0x40
    const int y = 5 * 256 + 64;  // yl = 0x40
    const int z = MissionScenario::kWalkLevel * 128;

    SECTION( "road only on the -x side picks 0x40" ) {
        mission.map()->patchMap(4, 5, 0, 106);
        mission.map()->patchMap(5, 5, 0, 106);
        REQUIRE( decideRoadExitDirection(&mission, x, y, z) == 0x40 );
    }

    SECTION( "road only on the +x side picks 0xc0" ) {
        mission.map()->patchMap(5, 5, 0, 106);
        mission.map()->patchMap(6, 5, 0, 106);
        REQUIRE( decideRoadExitDirection(&mission, x, y, z) == 0xc0 );
    }

    SECTION( "roads on both x sides fall through to the y probes" ) {
        mission.map()->patchMap(4, 5, 0, 106);
        mission.map()->patchMap(5, 5, 0, 106);
        mission.map()->patchMap(6, 5, 0, 106);
        // yl < 0x80 and no road at y - 256 -> 0x80.
        REQUIRE( decideRoadExitDirection(&mission, x, y, z) == 0x80 );
    }
}

TEST_CASE( "RunAway action flees the linked target", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    fs_knl::PedInstance *pFleer =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 8, 5);
    scenario.mission().buildNavigationGraph();

    pPed->setTargetPerson(pFleer);
    pPed->setNextStatePerson(fs_knl::PedInstance::kPersonStateRunAway);
    const int startX = fs_knl::WorldPoint(pPed->position()).x;
    scenario.advance(200);

    // The fleer is east, so the ped runs west.
    REQUIRE( pPed->currentStatePerson()
        == fs_knl::PedInstance::kPersonStateRunAway );
    REQUIRE( fs_knl::WorldPoint(pPed->position()).x < startX );
}

TEST_CASE( "a fleeing ped slides along a wall instead of moonwalking",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    fs_knl::PedInstance *pFleer =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 8, 5);
    // A wall on the flee side: the ped cannot keep running west.
    scenario.addWall(4, 5, MissionScenario::kWalkLevel);
    scenario.mission().buildNavigationGraph();

    pPed->setTargetPerson(pFleer);
    pPed->setNextStatePerson(fs_knl::PedInstance::kPersonStateRunAway);
    const int startY = fs_knl::WorldPoint(pPed->position()).y;
    scenario.advance(2000);

    // It must route around the wall (hug north/south), not stand facing it.
    REQUIRE( fs_knl::WorldPoint(pPed->position()).y != startY );
}

/*!
 * R5: the civilian panic is the RUN_AWAY branch of `func_318fe` (0x318fe),
 * run from `person_intel`: an armed ped (`fatal_weapon`) within
 * `get_person_perception(civilian, 0xa00)` sets state 0x1f. There is no scout
 * distance, no poll timer and no weapon-search delay.
 */
TEST_CASE( "A civilian panics near an armed ped", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pCivilian =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 10, 10);

    // No armed ped nearby: the civilian stays calm.
    scenario.advance(2 * MissionScenario::kTickDuration);
    REQUIRE( pCivilian->currentStatePerson()
        != fs_knl::PedInstance::kPersonStateRunAway );

    // An armed guard 1024 units away triggers the flee.
    fs_knl::PedInstance *pArmed = scenario.addPed(fs_knl::PedInstance::kPedTypeGuard, 14, 10);
    scenario.giveWeapon(pArmed, fs_knl::Weapon::Pistol);
    // One tick builds the armed-ped view, one runs the panic, and the state is
    // resolved at the start of the next tick.
    scenario.advance(3 * MissionScenario::kTickDuration);
    REQUIRE( pCivilian->targetPerson() == pArmed );
    REQUIRE( pCivilian->currentStatePerson()
        == fs_knl::PedInstance::kPersonStateRunAway );
}

TEST_CASE( "The state dispatch starts the state action", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.mission().buildNavigationGraph();

    // No default action: newStatePerson/executePersonState (move_people /
    // vtable_34054) must install the action for the requested state.
    pPed->setNextStatePerson(fs_knl::PedInstance::kPersonStateWander);
    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE( pPed->currentStatePerson()
        == fs_knl::PedInstance::kPersonStateWander );
    REQUIRE( pPed->currentAction() != nullptr );
    REQUIRE( pPed->isCurrentActionOfType(fs_knl::Action::kActTypeWalk) );
}

TEST_CASE( "Ped state ids match the original fn_S_PERSON_* vtable",
        "[kernel][movement]" ) {
    // vtable_34054 (0x34054) maps person[0x19] to the fn_S_PERSON_* handlers:
    // 0x1c GUARD_AREA, 0x1d WANDER, 0x1e PERSUADED, 0x1f RUNAWAY,
    // 0x20 FOLLOW_AND_ATTACK, 0x21 DROWN, 0x22 GIVE_WARNING,
    // 0x26 WAIT_TO_CROSS_ROAD, 0x27 WALK_OFF_ROAD.
    REQUIRE( fs_knl::PedInstance::kPersonStateGuardArea == 0x1c );
    REQUIRE( fs_knl::PedInstance::kPersonStateWander == 0x1d );
    REQUIRE( fs_knl::PedInstance::kPersonStatePersuaded == 0x1e );
    REQUIRE( fs_knl::PedInstance::kPersonStateRunAway == 0x1f );
    REQUIRE( fs_knl::PedInstance::kPersonStateFollowAndAttack == 0x20 );
    REQUIRE( fs_knl::PedInstance::kPersonStateDrown == 0x21 );
    REQUIRE( fs_knl::PedInstance::kPersonStateGiveWarning == 0x22 );
    REQUIRE( fs_knl::PedInstance::kPersonStateWaitToCrossRoad == 0x26 );
    REQUIRE( fs_knl::PedInstance::kPersonStateWalkOffRoad == 0x27 );
}

TEST_CASE( "A ped over a no-ground tile drowns", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 6, 5);
    scenario.mission().buildNavigationGraph();
    // person_on_block (0x31340) looks at the column below the ped (z - 1).
    scenario.addWall(6, 5, MissionScenario::kWalkLevel - 1);

    REQUIRE_FALSE( pPed->isDead() );
    scenario.advance(2 * MissionScenario::kTickDuration);

    // func_313e7 puts the ped in DROWN and sets its quantity to -1.
    REQUIRE( pPed->isDead() );
    REQUIRE( pPed->currentStatePerson()
        == fs_knl::PedInstance::kPersonStateDrown );
}

TEST_CASE( "WalkAction uses the faithful cursor step, not the A* path",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.mission().buildNavigationGraph();

    fs_knl::TilePoint dest(12, 5, MissionScenario::kWalkLevel);
    pPed->addMovementAction(new fs_knl::WalkAction(dest), false);
    scenario.advance(20000);

    // The ped walks the original person_goto step straight to the destination.
    REQUIRE( pPed->tileX() >= 11 );
    REQUIRE( pPed->tileY() == 5 );
    // The port's A* path is no longer used for movement.
    REQUIRE_FALSE( pPed->hasDestination() );
}

TEST_CASE( "WalkOffRoad action steers off a road", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.mission().buildNavigationGraph();
    // Eastern half of the tile, heading east: the 0x40 bucket checks ox >= 0x40.
    pPed->setOffX(0x40);
    pPed->setDirection(0x40);

    SECTION( "an unaligned heading turns once and waits to cross") {
        pPed->setRoadDirection(0xc0);  // |0x40 - 0xc0| = 0x80 > 0x40
        pPed->addMovementAction(new fs_knl::WalkOffRoadAction(), false);
        scenario.advance(MissionScenario::kTickDuration);
        // The ped turns around but keeps the road direction it must stay
        // aligned with (the original leaves person[0x5b] untouched). Storing
        // the pre-turn heading there made the alignment test flip every tick,
        // so the ped turned on the spot forever ("stuck in front of cars").
        REQUIRE( pPed->direction() == 0xc0 );
        REQUIRE( pPed->roadDirection() == 0xc0 );
        REQUIRE( pPed->nextStatePerson()
            == fs_knl::PedInstance::kPersonStateWaitToCrossRoad );

        // The next tick runs WAIT_TO_CROSS_ROAD; the heading must not flip back.
        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE( pPed->currentStatePerson()
            == fs_knl::PedInstance::kPersonStateWaitToCrossRoad );
        REQUIRE( pPed->direction() == 0xc0 );
    }

    SECTION( "an aligned heading leaves the state") {
        pPed->setRoadDirection(0x40);
        pPed->addMovementAction(new fs_knl::WalkOffRoadAction(), false);
        scenario.advance(MissionScenario::kTickDuration);
        // The action succeeded and re-dispatched; the heading is unchanged.
        REQUIRE( pPed->direction() == 0x40 );
    }
}

TEST_CASE( "GotoPoint action reaches the destination", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.mission().buildNavigationGraph();

    fs_knl::TilePoint dest(12, 5, MissionScenario::kWalkLevel);
    pPed->addMovementAction(new fs_knl::GotoPointAction(dest), false);
    // Walking is one fixed step per simulation tick, so allow for the slower cadence
    scenario.advance(20000);

    REQUIRE( pPed->tileX() >= 11 );
    REQUIRE( pPed->tileY() == 5 );
}

TEST_CASE( "Stand action keeps the ped in place", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    scenario.mission().buildNavigationGraph();

    pPed->addMovementAction(new fs_knl::StandAction(), false);
    int startX = pPed->tileX();
    int startY = pPed->tileY();
    scenario.advance(1000);

    REQUIRE( pPed->tileX() == startX );
    REQUIRE( pPed->tileY() == startY );
}

TEST_CASE( "wait_to_cross_road waits for on-coming cars", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    pPed->setDirection(0x40);  // east
    // A road side on the tile one step ahead (6,5).
    mission.map()->patchMap(6, 5, 0, 106);

    fs_knl::GenericCar *pCar = scenario.addCar(5, 5);
    fs_knl::PedInstance *pDriver =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    pCar->setDriver(pDriver);
    pCar->setSpeedToMax();
    pCar->setDirection(0xc0);  // westbound, in the lane being scanned

    fs_knl::WaitToCrossRoadAction action;
    // A car is coming: the ped waits (action still running).
    action.execute(MissionScenario::kTickDuration, &mission, pPed);
    REQUIRE_FALSE( action.isFinished() );

    // The car turns the other way: the road is clear, the action finishes.
    pCar->setDirection(0x40);
    action.execute(MissionScenario::kTickDuration, &mission, pPed);
    REQUIRE( action.isFinished() );
}

TEST_CASE( "A GOTO ped hugs walls to leave a room through its door", "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed = scenario.addPlayerAgent(5, 5);
    pPed->setPosition(fs_knl::TilePoint(5, 5, MissionScenario::kWalkLevel));
    // Room around (5,5) with a single door at (5,4) (north). The direct line to
    // the destination (9,2) points north-east into a wall, so the ped must hug
    // the wall to the door.
    const int walls[7][2] = {{4,4},{6,4},{4,5},{6,5},{4,6},{5,6},{6,6}};
    for (auto &w : walls) {
        scenario.addWall(w[0], w[1], MissionScenario::kWalkLevel);
    }
    fs_knl::WorldPoint dest(fs_knl::TilePoint(9, 2, MissionScenario::kWalkLevel));
    bool arrived = false;
    for (int i = 0; i < 2000 && !arrived; ++i) {
        arrived = pPed->gotoPointStep(&scenario.mission(), dest, 0x1f4);
    }
    INFO("ped ended at tile (" << pPed->tileX() << ", " << pPed->tileY() << ")");
    REQUIRE( arrived );
    REQUIRE( pPed->tileX() == 9 );
    REQUIRE( pPed->tileY() == 2 );
}

TEST_CASE( "A GOTO ped slides along a wall instead of re-deciding every tick",
        "[kernel][movement]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *pPed = scenario.addPlayerAgent(5, 5);
    pPed->setPosition(fs_knl::TilePoint(5, 5, MissionScenario::kWalkLevel));
    // A single wall east of the ped; the destination is behind it.
    scenario.addWall(6, 5, MissionScenario::kWalkLevel);
    fs_knl::WorldPoint dest(fs_knl::TilePoint(7, 5, MissionScenario::kWalkLevel));

    bool hugSeen = false;
    bool arrived = false;
    for (int i = 0; i < 600 && !arrived; ++i) {
        arrived = pPed->gotoPointStep(&scenario.mission(), dest, 0x1f4);
        if (pPed->isHugging()) {
            hugSeen = true;
        }
    }
    INFO("ped ended at tile (" << pPed->tileX() << ", " << pPed->tileY() << ")");
    REQUIRE( hugSeen );
    REQUIRE( arrived );
    REQUIRE( pPed->tileX() == 7 );
    REQUIRE( pPed->tileY() == 5 );
}

TEST_CASE( "goto_point arrives only within the Euclidean step",
        "[kernel][movement]" ) {
    // Original goto_point (0x29480) snaps the cursor onto the destination only
    // when `step^2 > dx^2 + dy^2`; otherwise it advances `step` along the
    // heading. A diagonal destination exactly `step` away on each axis must not
    // arrive (the true distance is step*sqrt(2)).
    MissionScenario scenario;
    fs_knl::PedInstance *pPed =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);
    const int step = pPed->movementStep();
    REQUIRE( step > 0 );

    fs_knl::WorldPoint pos(pPed->position());
    fs_knl::WorldPoint dest(pos);
    dest.x += step;
    dest.y += step;

    REQUIRE_FALSE( pPed->gotoPointStep(&scenario.mission(), dest, 0x1f4) );
    fs_knl::WorldPoint now(pPed->position());
    INFO("now=(" << now.x << "," << now.y << ") dest=(" << dest.x << ","
        << dest.y << ")");
    // It stepped along the heading instead of snapping onto the destination.
    REQUIRE_FALSE( (now.x == dest.x && now.y == dest.y) );
    REQUIRE( now.x > pos.x );
    REQUIRE( now.y > pos.y );

    // Within the Euclidean step it does arrive (and snaps exactly).
    fs_knl::WorldPoint near(pos);
    near.x += step / 2;
    near.y += step / 2;
    REQUIRE( pPed->gotoPointStep(&scenario.mission(), near, 0x1f4) );
    now = pPed->position();
    REQUIRE( now.x == near.x );
    REQUIRE( now.y == near.y );
}
