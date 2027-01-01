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
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */
#include <catch2/catch_test_macros.hpp>

#include "testcase.h"

#include "fs-engine/events/event.h"
#include "fs-kernel/model/mission.h"
#include "fs-kernel/model/ped.h"
#include "fs-kernel/model/vehicle.h"

namespace {
//! Counts MissionEndedEvent so a test can assert the end is latched.
struct MissionEndCounter {
    int count = 0;
    void onEnded(fs_knl::MissionEndedEvent *) { ++count; }
};
}  // namespace

const int kTestMapMaxTx = 60;
const int kTestMapMaxTy = 50;
const int kTestMapMaxTz = 5;

void configureMission(const LevelData::MapInfos &mapInfos, fs_knl::Map *map, fs_knl::Mission &mission) {
    REQUIRE( mission.init(map) );
    // Define a squad of 2 agents
    fs_knl::PedInstance *agent = new fs_knl::PedInstance(1, nullptr, fs_knl::PedInstance::kPedTypeAgent, true, 128);
    mission.addPed(agent);
    mission.getSquad()->setMember(fs_knl::Squad::kSlot1, agent);
    agent->setStartHealth(10, true);
    agent->setPosition(10, 20, 3, 5, 56, 0);
    agent = new fs_knl::PedInstance(2, nullptr, fs_knl::PedInstance::kPedTypeAgent, true, 128);
    mission.addPed(agent);
    agent->setStartHealth(10, true);
    agent->setPosition(20, 45, 1, 10, 45, 0);
    mission.getSquad()->setMember(fs_knl::Squad::kSlot2, agent);

    // Enemies : 4 total : 3 killed, 1 persuaded
    fs_knl::PedInstance *ped = new fs_knl::PedInstance(3, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(4, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10, true);
    ped->setPosition(10, 20, 3, 56, 12, 0); //same tile as agent 1
    ped->handlePersuadedBy(agent);
    ped = new fs_knl::PedInstance(5, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(6, nullptr, fs_knl::PedInstance::kPedTypeAgent, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped->setPosition(10, 20, 3, 45, 20, 0); //same tile as ped 4 but dead

    // Civilian : 5 total : 2 killed, 2 persuaded
    ped = new fs_knl::PedInstance(7, nullptr, fs_knl::PedInstance::kPedTypeCivilian, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10, true);
    ped->handlePersuadedBy(agent);
    ped->setPosition(55, 20, 3, 45, 20, 0);
    ped = new fs_knl::PedInstance(8, nullptr, fs_knl::PedInstance::kPedTypeCivilian, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(9, nullptr, fs_knl::PedInstance::kPedTypeCivilian, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10, true);
    ped->handlePersuadedBy(agent);
    ped = new fs_knl::PedInstance(10, nullptr, fs_knl::PedInstance::kPedTypeCivilian, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(11, nullptr, fs_knl::PedInstance::kPedTypeCivilian, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10, true);

    // Criminal : 2 total : 1 killed
    ped = new fs_knl::PedInstance(12, nullptr, fs_knl::PedInstance::kPedTypeCriminal, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(13, nullptr, fs_knl::PedInstance::kPedTypeCriminal, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10, true);

    // Guard : 3 total : 3 killed
    ped = new fs_knl::PedInstance(14, nullptr, fs_knl::PedInstance::kPedTypeGuard, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(15, nullptr, fs_knl::PedInstance::kPedTypeGuard, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(16, nullptr, fs_knl::PedInstance::kPedTypeGuard, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);

    // Police : 2 total : 1 killed
    ped = new fs_knl::PedInstance(17, nullptr, fs_knl::PedInstance::kPedTypePolice, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10);
    ped = new fs_knl::PedInstance(18, nullptr, fs_knl::PedInstance::kPedTypeGuard, false, 128);
    mission.addPed(ped);
    ped->setStartHealth(10, true);

    // Vehicle : 1 alive, 1 destroyed
    fs_knl::Vehicle *pVehicle = 
        new fs_knl::GenericCar(11, fs_knl::Vehicle::kVehicleTypePolice, nullptr, 100);
    mission.addVehicle(pVehicle);
    pVehicle->setPosition(12, 45, 2, 0, 5, 0);
    pVehicle->setStartHealth(10, true);

    pVehicle = 
        new fs_knl::GenericCar(12, fs_knl::Vehicle::kVehicleTypeRegularCar, nullptr, 100);
    pVehicle->setPosition(12, 45, 2, 0, 5, 0);
    pVehicle->setStartHealth(10);
    mission.addVehicle(pVehicle);

    mission.buildNavigationGraph();
}

// Helper function to set a tile as walkable
void configureMapInfo(LevelData::MapInfos *mapInfos) {
    fs_utl::WRITE_LE_UINT16(mapInfos->min_x, 10);
    fs_utl::WRITE_LE_UINT16(mapInfos->min_y, 6);
    fs_utl::WRITE_LE_UINT16(mapInfos->max_x, 30);
    fs_utl::WRITE_LE_UINT16(mapInfos->max_y, 20);
}

// Helper function to set a tile as walkable
void configureMap(fs_eng::TileManager &tileMgr, fs_knl::Map &map) {
    int nbTiles = kTestMapMaxTx * kTestMapMaxTy * kTestMapMaxTz;
    fs_eng::Tile **tiles = new fs_eng::Tile*[nbTiles];
    // initialise with transparent tiles
    for (int i=0; i<nbTiles; i++) {
        tiles[i] = tileMgr.getTile(fs_eng::TileManager::kIndexTransparentTile);
    }
    map.setTiles(kTestMapMaxTx, kTestMapMaxTy, kTestMapMaxTz, tiles);

    // TODO : use a file to initialize the map
    /*
    REQUIRE( loadMapFromCsv(TEST_DATA_DIR "/map-10-10-2.csv", tileMgr, map) );
    REQUIRE( map.maxTx() == 10 );
    REQUIRE( map.maxTy() == 10 );
    REQUIRE( map.maxTz() == 2 );
    */

    delete[] tiles;
}

TEST_CASE( "Mission", "[kernel][mission]" ) {
    LevelData::MapInfos mapInfos;
    configureMapInfo(&mapInfos);
    MemoryTileManager tileMgr;
    fs_knl::Map map(&tileMgr, 1);
    configureMap(tileMgr, map);

    fs_knl::Mission cut;
    
    configureMission(mapInfos, &map, cut);

    SECTION( "Add/Remove Armed peds") {
        REQUIRE( cut.numArmedPeds() == 0 );

        cut.addArmedPed(cut.ped(0));
        cut.addArmedPed(cut.ped(1));
        REQUIRE( cut.numArmedPeds() == 2 );

        cut.removeArmedPed(cut.ped(1));
        REQUIRE( cut.numArmedPeds() == 1 );
        REQUIRE( cut.armedPedAtIndex(0) == cut.ped(0) );
    }

    SECTION( "Player command packet is applied and cleared") {
        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActGotoPoint;
        cmd.tile = fs_knl::TilePoint(15, 25, 3);
        std::vector<fs_knl::PedInstance *> agents = { cut.ped(0) };
        cut.queuePlayerCommand(cmd, agents);

        cut.processPlayerCommands();

        REQUIRE( cut.ped(0)->currentAction() != nullptr );
        REQUIRE( cut.ped(0)->currentAction()->type() == fs_knl::Action::kActTypeWalk );

        // The packet is cleared: a second run must not queue anything new.
        cut.processPlayerCommands();
        REQUIRE( cut.ped(0)->currentAction()->type() == fs_knl::Action::kActTypeWalk );
    }

    SECTION( "Group player command disperses every selected agent") {
        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActGroupFormation;
        cmd.tile = fs_knl::TilePoint(15, 25, 3);
        std::vector<fs_knl::PedInstance *> agents = { cut.ped(0), cut.ped(1) };
        cut.queuePlayerCommand(cmd, agents);

        cut.processPlayerCommands();

        REQUIRE( cut.ped(0)->currentAction() != nullptr );
        REQUIRE( cut.ped(1)->currentAction() != nullptr );

        // func_25cd6 (0x3A): the wide 2x2 diamond is keyed on the squad slot,
        // x from (slot >> 1) and y from (slot & 1), and leaves the clicked
        // tile so the group visibly disperses.
        auto *pWalk0 = static_cast<fs_knl::WalkAction *>(cut.ped(0)->currentAction());
        auto *pWalk1 = static_cast<fs_knl::WalkAction *>(cut.ped(1)->currentAction());
        REQUIRE( pWalk0->destination().tx == 13 );
        REQUIRE( pWalk0->destination().ty == 23 );
        REQUIRE( pWalk0->destination().ox == 0x40 );
        REQUIRE( pWalk0->destination().oy == 0x40 );
        REQUIRE( pWalk1->destination().tx == 13 );
        REQUIRE( pWalk1->destination().ty == 27 );
        REQUIRE( pWalk1->destination().ox == 0x40 );
        REQUIRE( pWalk1->destination().oy == 0xc0 );
    }

    SECTION( "Group formation keys the offset on the squad slot") {
        cut.getSquad()->clear();
        cut.getSquad()->setMember(fs_knl::Squad::kSlot4, cut.ped(1));

        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActGroupFormation;
        cmd.tile = fs_knl::TilePoint(15, 25, 3);
        std::vector<fs_knl::PedInstance *> agents = { cut.ped(1) };
        cut.queuePlayerCommand(cmd, agents);

        cut.processPlayerCommands();

        // Only slot 3 is selected, so the agent takes the slot-3 corner even
        // though it is the first (and only) entry of the order.
        auto *pWalk = static_cast<fs_knl::WalkAction *>(cut.ped(1)->currentAction());
        REQUIRE( pWalk->destination().tx == 17 );
        REQUIRE( pWalk->destination().ty == 27 );
        REQUIRE( pWalk->destination().ox == 0xc0 );
        REQUIRE( pWalk->destination().oy == 0xc0 );
    }

    SECTION( "Group move disperses the four agents to different corners") {
        // Occupy the two remaining squad slots so a full squad is selected.
        fs_knl::PedInstance *agent3 = new fs_knl::PedInstance(51, nullptr,
                fs_knl::PedInstance::kPedTypeAgent, true, 128);
        cut.addPed(agent3);
        agent3->setStartHealth(10, true);
        cut.getSquad()->setMember(fs_knl::Squad::kSlot3, agent3);

        fs_knl::PedInstance *agent4 = new fs_knl::PedInstance(52, nullptr,
                fs_knl::PedInstance::kPedTypeAgent, true, 128);
        cut.addPed(agent4);
        agent4->setStartHealth(10, true);
        cut.getSquad()->setMember(fs_knl::Squad::kSlot4, agent4);

        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActGroupFormation;
        cmd.tile = fs_knl::TilePoint(15, 25, 3);
        std::vector<fs_knl::PedInstance *> agents = {
            cut.ped(0), cut.ped(1), agent3, agent4 };
        cut.queuePlayerCommand(cmd, agents);
        cut.processPlayerCommands();

        // func_25cd6 (0x3A): a left click with a group selected sends each
        // agent to its own corner of the wide diamond around the click, so
        // they disperse across several tiles.
        auto *w0 = static_cast<fs_knl::WalkAction *>(cut.ped(0)->currentAction());
        auto *w1 = static_cast<fs_knl::WalkAction *>(cut.ped(1)->currentAction());
        auto *w3 = static_cast<fs_knl::WalkAction *>(agent3->currentAction());
        auto *w4 = static_cast<fs_knl::WalkAction *>(agent4->currentAction());
        REQUIRE( w0 != nullptr );
        REQUIRE( w1 != nullptr );
        REQUIRE( w3 != nullptr );
        REQUIRE( w4 != nullptr );
        REQUIRE( w0->destination().tx == 13 );
        REQUIRE( w0->destination().ty == 23 );
        REQUIRE( w0->destination().ox == 0x40 );
        REQUIRE( w0->destination().oy == 0x40 );
        REQUIRE( w1->destination().tx == 13 );
        REQUIRE( w1->destination().ty == 27 );
        REQUIRE( w1->destination().ox == 0x40 );
        REQUIRE( w1->destination().oy == 0xc0 );
        REQUIRE( w3->destination().tx == 17 );
        REQUIRE( w3->destination().ty == 23 );
        REQUIRE( w3->destination().ox == 0xc0 );
        REQUIRE( w3->destination().oy == 0x40 );
        REQUIRE( w4->destination().tx == 17 );
        REQUIRE( w4->destination().ty == 27 );
        REQUIRE( w4->destination().ox == 0xc0 );
        REQUIRE( w4->destination().oy == 0xc0 );
    }

    SECTION( "a second move order replaces the first one") {
        fs_knl::PedInstance *agent = cut.ped(0);
        fs_knl::PlayerCommand cmd;
        cmd.type = fs_knl::kCPActGotoPoint;
        cmd.tile = fs_knl::TilePoint(15, 25, 3);
        std::vector<fs_knl::PedInstance *> agents = { agent };
        cut.queuePlayerCommand(cmd, agents);
        cut.processPlayerCommands();
        REQUIRE( agent->currentAction() != nullptr );

        // move_people derives the GOTO_POINT state (0x02) while the order walk
        // runs, so give_person_new_command accepts the next click.
        agent->newStatePerson();
        REQUIRE( agent->currentStatePerson() == fs_knl::PedInstance::kPersonStateGotoPoint );

        cmd.tile = fs_knl::TilePoint(20, 30, 3);
        cut.queuePlayerCommand(cmd, agents);
        cut.processPlayerCommands();
        REQUIRE( agent->currentAction() != nullptr );
        REQUIRE( agent->currentAction()->next() == nullptr );
    }

    SECTION( "Update stats") {
        cut.stats()->init(2);
        cut.endWithStatus(fs_knl::Mission::kMissionStatusCompleted);

        REQUIRE( cut.stats()->enemyKilled() == 3 );
        REQUIRE( cut.stats()->civilKilled() == 2 );
        REQUIRE( cut.stats()->criminalKilled() == 1 );
        REQUIRE( cut.stats()->guardKilled() == 3 );
        REQUIRE( cut.stats()->policeKilled() == 1 );

        REQUIRE( cut.stats()->nbAgentCaptured() == 1 );
        REQUIRE( cut.stats()->convinced() == 2 );
        // The two persuaded civilians pay 50 each at mission end
        // (original `transfer_people_into_player`, 0x246d0).
        REQUIRE( cut.stats()->convincedReward() == 100 );
    }

    SECTION( "findObjectWithNatureAtPos") {
        SECTION( "should find nothing") {
            fs_knl::MapObject::ObjectNature nature = fs_knl::MapObject::kNaturePed;
            size_t searchIndex = 0;

            fs_knl::MapObject *pObject = 
                cut.findObjectWithNatureAtPos(20, 45, 3, nature, &searchIndex);

            REQUIRE( pObject == nullptr );
            REQUIRE( nature == fs_knl::MapObject::kNaturePed );
            REQUIRE( searchIndex == 0 );
        }

        SECTION( "should find agent #2") {
            fs_knl::MapObject::ObjectNature nature = fs_knl::MapObject::kNaturePed;
            size_t searchIndex = 0;

            fs_knl::MapObject *pObject = 
                cut.findObjectWithNatureAtPos(20, 45, 1, nature, &searchIndex);

            REQUIRE( pObject->id() == 2 );
            REQUIRE( nature == fs_knl::MapObject::kNaturePed );
            REQUIRE( searchIndex == 2 );
        }

        SECTION( "should find vehicle #2") {
            fs_knl::MapObject::ObjectNature nature = fs_knl::MapObject::kNatureVehicle;
            size_t searchIndex = 1;

            fs_knl::MapObject *pObject = 
                cut.findObjectWithNatureAtPos(12, 45, 2, nature, &searchIndex);

            REQUIRE( pObject->id() == 12 );
            REQUIRE( nature == fs_knl::MapObject::kNatureVehicle );
            REQUIRE( searchIndex == 2 );
        }
    }

    SECTION( "GetWalkable") {
        // Test 1: Basic flat walkable tile at z=0
        SECTION( "FlatWalkableTileAtGroundLevel") {
            //setWalkable(cut, 5, 5, 0, 0); // Flat surface (default case)
            
            fs_knl::TilePoint mtp;
            mtp.tx = 5;
            mtp.ty = 5;
            mtp.tz = 4; // Start from top
            mtp.ox = 128;
            mtp.oy = 128;
            
            //bool result = cut.getWalkable(mtp);
            
            //REQUIRE(result);
            REQUIRE(mtp.tx == 5);
            REQUIRE(mtp.ty == 5);
            //REQUIRE(mtp.tz == 0);
            REQUIRE(mtp.ox == 128);
            REQUIRE(mtp.oy == 128);
        }
    }
}

/*!
 * The isometric slope click adjustment maps a sub-tile point of a slope onto a
 * walkable position of the same slope. The four helpers are exposed for tests.
 * The points are checked for the whole sub-tile range, including the half that
 * used to return an invalid point (the southern half of a NS slope and the
 * eastern half of an EW slope).
 */
TEST_CASE( "Isometric slope click adjustment", "[kernel][mission]" ) {
    MissionScenario scenario;
    const int z = MissionScenario::kWalkLevel;
    const uint8_t ns = MemoryTileManager::kTileIdSlopeNS;
    const uint8_t ew = MemoryTileManager::kTileIdSlopeEW;

    // Lay slopes and seed the walkability graph with an agent standing on one.
    scenario.patchTile(0, 1, z, ns);
    scenario.patchTile(1, 1, z, ns);
    scenario.patchTile(1, 0, z, ew);
    scenario.addPlayerAgent(1, 1);
    scenario.mission().buildNavigationGraph();

    fs_knl::Mission &m = scenario.mission();

    SECTION( "SN slope keeps the full sub-tile range (projection that fits)" ) {
        fs_knl::TilePoint r = m.adjustForSlopeSN(fs_knl::TilePoint(1, 1, z, 10, 30));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 1 );
        REQUIRE( r.ty == 1 );
        REQUIRE( r.ox == 86 );
        REQUIRE( r.oy == 105 );
    }

    SECTION( "WE slope keeps the full sub-tile range (projection that fits)" ) {
        fs_knl::TilePoint r = m.adjustForSlopeWE(fs_knl::TilePoint(1, 1, z, 30, 10));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 1 );
        REQUIRE( r.ty == 1 );
        REQUIRE( r.ox == 105 );
        REQUIRE( r.oy == 86 );
    }

    SECTION( "NS slope first half (oy < 128) is sheared along +X" ) {
        fs_knl::TilePoint r = m.adjustForSlopeNS(fs_knl::TilePoint(1, 1, z, 10, 30));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 1 );
        REQUIRE( r.ty == 1 );
        REQUIRE( r.ox == 40 );
        REQUIRE( r.oy == 60 );
    }

    SECTION( "NS slope second half (oy >= 128) uses the faithful projection" ) {
        fs_knl::TilePoint r = m.adjustForSlopeNS(fs_knl::TilePoint(1, 1, z, 200, 200));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 1 );
        REQUIRE( r.ty == 1 );
        REQUIRE( r.ox == 144 );
        REQUIRE( r.oy == 144 );
    }

    SECTION( "NS slope second half overflows onto the -X slope tile" ) {
        fs_knl::TilePoint r = m.adjustForSlopeNS(fs_knl::TilePoint(1, 1, z, 10, 200));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 0 );
        REQUIRE( r.ty == 1 );
        REQUIRE( r.ox == 210 );
        REQUIRE( r.oy == 144 );
    }

    SECTION( "EW slope first half (ox < 128) is sheared along +Y" ) {
        fs_knl::TilePoint r = m.adjustForSlopeEW(fs_knl::TilePoint(1, 1, z, 30, 10));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 1 );
        REQUIRE( r.ty == 1 );
        REQUIRE( r.ox == 60 );
        REQUIRE( r.oy == 40 );
    }

    SECTION( "EW slope second half (ox >= 128) uses the faithful projection" ) {
        fs_knl::TilePoint r = m.adjustForSlopeEW(fs_knl::TilePoint(1, 1, z, 200, 200));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 1 );
        REQUIRE( r.ty == 1 );
        REQUIRE( r.ox == 144 );
        REQUIRE( r.oy == 144 );
    }

    SECTION( "EW slope second half overflows onto the -Y slope tile" ) {
        fs_knl::TilePoint r = m.adjustForSlopeEW(fs_knl::TilePoint(1, 1, z, 200, 10));
        REQUIRE( r.isValid() );
        REQUIRE( r.tx == 1 );
        REQUIRE( r.ty == 0 );
        REQUIRE( r.ox == 144 );
        REQUIRE( r.oy == 210 );
    }
}

/*!
 * The original walkdata type 0x0D is a roof: a walkable surface that must not
 * hide the room below it. A floor whose tile above is a roof is traversable,
 * and the roof tile itself is a flat walkable surface.
 */
TEST_CASE( "A roof does not hide the floor below", "[kernel][mission]" ) {
    MissionScenario scenario;
    scenario.addPlayerAgent(5, 5);
    // Ground below the walk level, roof at the walk level over (6,5).
    scenario.patchTile(6, 5, MissionScenario::kWalkLevel, MemoryTileManager::kTileIdRoof);
    scenario.mission().buildNavigationGraph();

    fs_knl::Mission &mission = scenario.mission();
    // The plain ground node is walkable...
    REQUIRE( mission.isTileWalkableAt(5, 5, MissionScenario::kWalkLevel) );
    // ...and so is the node whose surface is a roof.
    REQUIRE( mission.isTileWalkableAt(6, 5, MissionScenario::kWalkLevel) );
}

/*!
 * The move click resolves through the original `click_map` (0x11ea0) /
 * `func_4a336` ray-cast: the port marches the isometric view ray and keeps the
 * first solid surface, so a wall in front of the clicked ground occludes it.
 * The same cursor tile is used by the shoot order.
 */
TEST_CASE( "A map click stops at the first solid surface", "[kernel][mission]" ) {
    MissionScenario scenario;
    scenario.addPlayerAgent(5, 5);
    fs_knl::Mission &mission = scenario.mission();

    SECTION( "open ground resolves to the ground tile" ) {
        fs_knl::TilePoint click(5, 5, 0, 128, 128);
        REQUIRE( mission.clickTileFromBase(click) );
        REQUIRE( click.tx == 5 );
        REQUIRE( click.ty == 5 );
        REQUIRE( click.tz == MissionScenario::kWalkLevel );
    }

    SECTION( "a wall in front occludes the ground behind it" ) {
        // The view ray from (5,5) at z=0 goes up-right (half a tile per Z
        // level): at z=2 it is over (6,6). The wall stands on the ground at
        // (6,6,1), so the ray hits it before the ground at (5,5,1).
        scenario.addWall(6, 6, 1);
        fs_knl::TilePoint click(5, 5, 0, 128, 128);
        REQUIRE( mission.clickTileFromBase(click) );
        REQUIRE( click.tx == 6 );
        REQUIRE( click.ty == 6 );
    }
}

TEST_CASE( "A roof is a flat walkable surface that keeps the room below open", "[kernel][mission]" ) {
    using fs_knl::SurfaceType;
    using fs_knl::SurfaceUtils;
    REQUIRE( SurfaceUtils::isFlatSurface(SurfaceType::kRoof) );
    REQUIRE( SurfaceUtils::isSolid(SurfaceType::kRoof) );
    REQUIRE( SurfaceUtils::isTraversable(SurfaceType::kRoof, SurfaceType::kEmpty) );
    REQUIRE( SurfaceUtils::isTraversable(SurfaceType::kFloor, SurfaceType::kRoof) );
    REQUIRE_FALSE( SurfaceUtils::isTraversable(SurfaceType::kFloor, SurfaceType::kFloor) );
}

/*!
 * @brief B5: `data_55302` is a mission-wide police alarm-sample cooldown of
 * 0xc8 ticks, decremented once per tick at the head of `person_intel` (0x31830,
 * called from `move_people` 0x34110) and rearmed only while it is zero.
 */
TEST_CASE( "Police alarm cooldown follows data_55302", "[kernel][mission][alarm]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();

    REQUIRE( fs_knl::Mission::kPoliceAlarmCooldown == 0xc8 );
    REQUIRE( mission.policeAlarmCooldown() == 0 );

    // A police GIVE_WARNING with the cooldown at zero plays the alarm and
    // rearms the cooldown; it cannot play again while it runs.
    REQUIRE( mission.requestPoliceAlarm() );
    REQUIRE( mission.policeAlarmCooldown() == 0xc8 );
    REQUIRE_FALSE( mission.requestPoliceAlarm() );
    REQUIRE( mission.policeAlarmCooldown() == 0xc8 );

    // It is decremented exactly once per simulation tick.
    scenario.advance(MissionScenario::kTickDuration * 10);
    REQUIRE( mission.policeAlarmCooldown() == 0xc8 - 10 );

    scenario.advance(MissionScenario::kTickDuration * (0xc8 - 10));
    REQUIRE( mission.policeAlarmCooldown() == 0 );
    REQUIRE( mission.requestPoliceAlarm() );
}

/*!
 * @brief The mission end is latched. The original `level_failed` (0x104c0)
 * and `level_complete` (0x10510) return early once `byte_60AFC` carries the
 * complete/failed bit, so the end event (and its mission sample) fires once
 * even when several sources report the same end (several train cars run the
 * last agent over, checkObjectives also sees the squad dead).
 */
TEST_CASE( "Mission end event is latched", "[kernel][mission][end]" ) {
    MissionScenario scenario;
    MissionEndCounter counter;
    auto handle = EventManager::listen<fs_knl::MissionEndedEvent>(
        &counter, &MissionEndCounter::onEnded);

    scenario.mission().endWithStatus(fs_knl::Mission::kMissionStatusFailed);
    REQUIRE( counter.count == 1 );

    // A second report (another car body, checkObjectives, ...) must not fire
    // the event again.
    scenario.mission().endWithStatus(fs_knl::Mission::kMissionStatusFailed);
    REQUIRE( counter.count == 1 );
    REQUIRE( scenario.mission().failed() );

    EventManager::remove_listener(handle);
}

/*!
 * @brief A click on a car walks to it and boards (func_25d74 -> state 4
 * GOTO_STRUCTURE -> state 6 MOVE_INTO_VEHICLE). While the agent is still on
 * its way, `give_person_new_command` must accept the next order so the player
 * can retarget it; a vehicle that cannot be boarded must not leave the agent
 * stuck chasing it.
 */
TEST_CASE( "an agent ordered into a car stays controllable", "[kernel][mission]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *agent = scenario.addPlayerAgent(10, 10);
    // A ped that has wandered carries `person[0xb]` bit 4, which used to force
    // WANDER (0x1d, rejected) while it chased the car.
    agent->setWalks(true);
    fs_knl::GenericCar *pCar = scenario.addCar(11, 10);
    // One z-level above the agent: the walk arrives but the boarding distance
    // (|dz| <= 0x80) fails, so EnterVehicleAction keeps retrying.
    pCar->setPosition(fs_knl::TilePoint(11, 10, MissionScenario::kWalkLevel + 2));

    fs_knl::PlayerCommand cmd;
    cmd.type = fs_knl::kCPActGotoThing;
    cmd.pTarget = pCar;
    mission.queuePlayerCommand(cmd, { agent });
    scenario.advance(10 * MissionScenario::kTickDuration);

    // While the agent walks to / chases the car it must still accept orders.
    REQUIRE( agent->givePersonNewCommand() );

    // A new move order must replace the chase, not append to it.
    fs_knl::PlayerCommand move;
    move.type = fs_knl::kCPActGotoPoint;
    move.tile = fs_knl::TilePoint(20, 20, MissionScenario::kWalkLevel);
    mission.queuePlayerCommand(move, { agent });
    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE( agent->currentAction() != nullptr );
    REQUIRE( agent->currentAction()->next() == nullptr );
}

/*!
 * @brief A left-click on a pedestrian asks the agents to follow it. The port
 * installs a FollowAction; while it runs the ped must stay in a state that
 * accepts a new order (the original follow handler func_261c0 sets state 5
 * GOTO_STRUCTURE, accepted by jpt_25910), otherwise every later click is
 * appended and the agent keeps chasing the target.
 */
TEST_CASE( "an agent following a pedestrian stays controllable", "[kernel][mission]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *agent = scenario.addPlayerAgent(10, 10);
    fs_knl::PedInstance *pTarget = scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 20, 10);

    fs_knl::PlayerCommand cmd;
    cmd.type = fs_knl::kCPActFollowPerson;
    cmd.pTarget = pTarget;
    mission.queuePlayerCommand(cmd, { agent });
    scenario.advance(3 * MissionScenario::kTickDuration);

    REQUIRE( agent->isCurrentActionOfType(fs_knl::Action::kActTypeFollow) );
    REQUIRE( agent->givePersonNewCommand() );

    // A new move order must replace the follow, not append to it.
    fs_knl::PlayerCommand move;
    move.type = fs_knl::kCPActGotoPoint;
    move.tile = fs_knl::TilePoint(30, 30, MissionScenario::kWalkLevel);
    mission.queuePlayerCommand(move, { agent });
    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE( agent->currentAction() != nullptr );
    REQUIRE( agent->currentAction()->next() == nullptr );
}

/*!
 * @brief The original `level_complete` (0x10510) / `level_failed` (0x104c0)
 * only latch `byte_60AFC`; the main loop (0x101e0) keeps calling `single_play`
 * and `move_it` until SPACE is pressed in `check_end_level` (which then clears
 * bit 0x1). The squad must therefore stay under player control after the
 * mission is marked over. The port used to freeze the whole simulation in
 * `Mission::handleTick`, which pinned the agents in place.
 */
TEST_CASE( "the squad stays controllable after the mission ends", "[kernel][mission][end]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *agent = scenario.addPlayerAgent(4, 2);

    fs_knl::PlayerCommand cmd;
    cmd.type = fs_knl::kCPActGotoPoint;
    cmd.tile = fs_knl::TilePoint(15, 2, MissionScenario::kWalkLevel);
    mission.queuePlayerCommand(cmd, { agent });
    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE( agent->currentAction() != nullptr );

    mission.endWithStatus(fs_knl::Mission::kMissionStatusCompleted);

    // The order keeps executing: the agent is still walking to its destination.
    const int beforeX = fs_knl::WorldPoint(agent->position()).x;
    const int beforeY = fs_knl::WorldPoint(agent->position()).y;
    scenario.advance(5 * MissionScenario::kTickDuration);
    const fs_knl::WorldPoint after(agent->position());
    const bool moved = (after.x != beforeX) || (after.y != beforeY);
    REQUIRE( moved );
}

/*!
 * A group move that targets the tile the agents already stand on must still
 * disperse them to their own formation corners. This is the "left click in the
 * middle of the group" case: without the move it looks like nothing happens.
 */
TEST_CASE( "Group move disperses agents sharing the clicked tile", "[kernel][mission]" ) {
    MissionScenario scenario;
    fs_knl::PedInstance *a = scenario.addPlayerAgent(20, 20);
    fs_knl::PedInstance *b = scenario.addPlayerAgent(20, 20);

    fs_knl::PlayerCommand cmd;
    cmd.type = fs_knl::kCPActGroupFormation;
    cmd.tile = fs_knl::TilePoint(20, 20, MissionScenario::kWalkLevel);
    scenario.mission().queuePlayerCommand(cmd, { a, b });
    scenario.advance(10 * MissionScenario::kTickDuration);

    INFO( "a=" << a->position().tx << "," << a->position().ty << " " << a->position().ox << "," << a->position().oy
        << " b=" << b->position().tx << "," << b->position().ty << " " << b->position().ox << "," << b->position().oy );
    // The wide formation sends them to different corners several tiles apart,
    // so even the "click on the tile they stand on" case disperses them.
    const bool separated = (a->position().tx != b->position().tx) ||
        (a->position().ty != b->position().ty) ||
        (a->position().ox != b->position().ox) ||
        (a->position().oy != b->position().oy);
    REQUIRE( separated );
}
