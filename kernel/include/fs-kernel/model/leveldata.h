/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2010, 2025-2026  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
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

#ifndef MODEL_LEVELDATA_H_
#define MODEL_LEVELDATA_H_

#include <cstddef>

#include "fs-utils/common.h"

/*!
 * This namespace holds structures that represent a game file (GAMEXX.DAT).
 */
namespace LevelData {
    /*!
     * This is a header. Unknown use.
     * total: 8 bytes
     */
    struct Unkn01 {
        uint8_t unkn10[6];
    };

    /*!
     * The objs field is an array that represent the tiles of the map
     * (every map are 128x128 tiles). The values plus 32774 give an offset
     * in this file that is the entity placed on this tile.
     * The resulting offset can be 98309 max and only peds, vehicle, objects
     * and weapons can be indexed.
     * Was not able to verify correctness
     * total: 32768 bytes
     */
    struct Map {//
        //! 128*128 offsets size 2 bytes(LE)
        uint8_t objs[32768];
    };

    /*!
     * This structure contains all people in the game, including agents
     * This struct size is 92.
     * most 2 byte variable have little-endianess byte order(LE)
     */
    struct People {
        // (LE data)'offset + 32774' gives the offset in this
        // file of the next object
        uint8_t offset_next[2];
        // (LE data)'offset + 32774' gives the offset in this
        // file of the previous object (sometimes weapon, or
        // the next target for example ???)
        uint8_t offset_prev[2];
        // [0] - offset, [1] - tile
        uint8_t mapposx[2];
        uint8_t mapposy[2];
        // to convert to our system use as uint16(LE)
        // tile = (uint16)/128, offz =(uint16)%128 or offz = mapposz[0] & 0x1F
        uint8_t mapposz[2];
        /*!
         * This field gives information on the ped location. Values are:
         * 0x04 - ped on map
         * 0x05 - ped not on map(driving)
         * 0x0D - they are not visible/present on original map(on water located), purpose?
         * 0x0C - located level above possible walking surface, purpose?
         * 0x0D and 0x0C are excluded from being loaded
         */
        uint8_t location;
        /*!
         * This field gives information on the ped's state. Values are:
         * 0x0 - standing
         * 0x10 - walking
         * 0x11 - dead
         */
        uint8_t state;
        uint8_t unkn3[2];         // nothing changes when this changes
        uint8_t index_base_anim[2];  //index in (HSTA-0.ANI)
        uint8_t index_current_frame[2];   //index in (HFRA-0.ANI)
        uint8_t index_current_anim[2]; // index in (HSTA-0.ANI)
        uint8_t health[2];
        uint8_t offset_last_enemy[2];
        //0x01 ped; 0x02 vehicle; 0x04 weapon;
        //0x05 object; allow to display a target, a pickup, and for minimap
        uint8_t type;
        uint8_t status; // this can be sub type(?)
        //from 0xF0 to 0x10 : south = 0
        //from 0x10 to 0x30 : south-east = 1
        //from 0x30 to 0x50 : east = 2
        //from 0x50 to 0x70 : east-north = 3
        //from 0x70 to 0x90 : north = 4
        //from 0x90 to 0xB0 : north-west = 5
        //from 0xB0 to 0xD0 : west = 6
        //from 0xD0 to 0xF0 : west-south = 7
        // surface is mapped not to 360 degrees/surface, but 256 degrees/surface
        uint8_t orientation;
        uint8_t unkn4;
        // when 01 pedestrian, 02 agent, 04 police, 08 guard, 16 criminal
        uint8_t type_ped;
        uint8_t unkn5[3];
        uint8_t offset_of_persuader[2];
        uint8_t unkn6[2];
        uint8_t offset_of_vehicle[2];
        // currently executed scenario
        uint8_t offset_scenario_curr[2];
        // starting point for current scenario
        uint8_t offset_scenario_start[2];
        uint8_t unkn7[2];
        uint8_t offset_of_vehicle_2[2]; // ??
        uint8_t goto_mapposx[2];
        uint8_t goto_mapposy[2];
        uint8_t goto_mapposz[2];
        uint8_t unkn8[6];
        uint8_t offset_equipment[2];
        //bitmask, 0b - gender, 1-2b - leg, 3-4b - arm, 5-6b - chest
        // 7-8b - heart, 9-10b - eye, 11-12b - brain, 13-15b - unknown
        uint8_t mods_info[2];
        uint8_t unkn9[6];
        uint8_t offset_cur_weapon[2];
        // IPA levels: white bar level,set level,exhaused level and forced level
        uint8_t unkn10;
        uint8_t adrena_amount;
        uint8_t adrena_dependency;
        uint8_t adrena_effect;
        uint8_t unkn11;
        uint8_t inteli_amount;
        uint8_t inteli_dependency;
        uint8_t inteli_effect;
        uint8_t unkn12;
        uint8_t percep_amount;
        uint8_t percep_dependency;
        uint8_t percep_effect;
        uint8_t unkn13;
        uint8_t unkn14[9];
    };

    /*!
     * This structure contains all cars in the game, including destroyed
     * This struct size is 42.
     */
    struct Cars {
        uint8_t offset_next[2];
        uint8_t offset_prev[2];
        uint8_t mapposx[2];
        uint8_t mapposy[2];
        uint8_t mapposz[2];
        // 0x04 on map(visible)
        // 0x05 not on map(hidden)
        uint8_t desc;
        uint8_t unkn1;
        uint8_t unkn2;
        uint8_t unkn3;
        uint8_t index_base_anim[2];
        uint8_t index_current_frame[2];
        uint8_t index_current_anim[2];
        uint8_t health[2];
        uint8_t offset_last_enemy[2];
        uint8_t type; // 0x02
        uint8_t sub_type;
        uint8_t orientation;
        uint8_t unkn4;
        // "Thing" value (file offset - kThingsBase) of the driving ped (2 bytes;
        // verified against the shipped data).
        uint8_t offset_of_driver[2];
        uint8_t unkn5[10];
        uint8_t speed;
        uint8_t unkn6;
    };

    /*!
     *
     * total: 30 bytes
     */
    struct Statics {
        uint8_t offset_next[2];
        uint8_t offset_prev[2];
        uint8_t mapposx[2];
        uint8_t mapposy[2];
        uint8_t mapposz[2];
        // 0x04 - on map;
        // 0x06 - on map, but why not 0x04?
        // 0x07 - on map, objects visibility is dependent on
        // orientation 0x40, 0x80 are drawn
        uint8_t desc;
        uint8_t unkn11;
        uint8_t unkn12;
        uint8_t unkn13;
        uint8_t index_base_anim[2];
        uint8_t index_current_frame[2];
        uint8_t index_current_anim[2];
        uint8_t unkn20[4];
        uint8_t type;
        // more info mapobject.cpp
        uint8_t sub_type;
        uint8_t orientation;
        uint8_t unkn27[3];
    };

    /*!
     *
     * total: 36 bytes
     */
    struct Weapons {
        uint8_t offset_next[2];
        uint8_t offset_prev[2];
        uint8_t mapposx[2];
        uint8_t mapposy[2];
        uint8_t mapposz[2];
        // 0x04 on map
        // 0x05 not on map(in inventory)
        uint8_t desc;
        uint8_t unkn2;
        uint8_t unkn3;
        uint8_t unkn4;
        uint8_t index_base_anim[2];
        uint8_t index_current_frame[2];
        uint8_t index_current_anim[2];
        uint8_t unkn5[4];
        // look peds for more info
        uint8_t type; // 0x04
        /* 0x01 persuadertron; 0x02 pistol; 0x03 gauss gun; 0x04 shotgun;
         * 0x05 uzi; 0x06 minigun; 0x07 laser; 0x08 flamer; 0x09 long range;
         * 0x0A scanner; 0x0B medikit; 0x0C time bomb; 0x0D access card;
         * 0x0E invalid; 0x0F invalid; 0x10 invalid; 0x11 energy shield;
        */
        uint8_t sub_type;
        uint8_t unkn6[2];
        uint8_t offset_next_inventory[2];
        uint8_t offset_prev_inventory[2];
        uint8_t offset_owner[2];
        uint8_t unkn7[2];
    };

    /*!
     * total: 30 bytes
     */
    struct Sfx {
        uint8_t offset_next[2];
        uint8_t offset_prev[2];
        uint8_t mapposx[2];
        uint8_t mapposy[2];
        uint8_t mapposz[2];
        uint8_t unkn1[4];
        uint8_t index_base_anim[2];
        uint8_t index_current_frame[2];
        uint8_t index_current_anim[2];
        uint8_t unkn2[8];
        uint8_t offset_owner[2];
    };

    /*!
     * total: 8 bytes
     */
    struct Scenarios {
        // first scenario should be skipped, type 0x00
        uint8_t next[2];
        uint8_t offset_object[2];
        // tile_x_ = tilex >> 1
        // off_x_ = (tilex & 0x01) << 7
        uint8_t tilex;
        // tile_y_ = tiley >> 1
        // off_y_ = (tiley & 0x01) << 7
        uint8_t tiley;
        // tile_z_ = tilez
        uint8_t tilez;
        /*!
         * Gives the type of scenario. Values are:
         * 0x00 - unset scenario type, is found at start of array and end;
         * 0x01 - GOTO_POINT: walking/driving to pos, x,y defined;
         * 0x02 - USE_VEHICLE: vehicle to use and goto
         * 0x03 - MOVE_OUT_OF_VEHICLE
         * 0x04 - WAIT_FOR_MODEL: wait until on the target's tile
         * 0x05 - WAIT_FOR_TIME: offset_object is a tick countdown
         * 0x06 - GOTO_STRUCTURE: offset_object is a thing offset (a person
         *        index in the shipped levels)
         * 0x07 - target escaped, mission failed
         * 0x08 - WAIT_FOR_TRIGGER: wait for an agent in a 5x6 band, x,y defined
         * 0x09 - clear command and WANDER
         * 0x0A - ALLOW_PASSENGERS then WAIT_FOR_TIME
         * 0x0B - protected target reached destination, mission complete
         */
        uint8_t type;
    };

    /*!
     * total: 448 bytes
     */
    struct Unkn09{
        uint8_t unkn10[448];
    };

    /*!
     * total: 10 bytes
     */
    struct MapInfos {
        uint8_t map[2];
        uint8_t min_x[2];
        uint8_t min_y[2];
        uint8_t max_x[2];
        uint8_t max_y[2];
    };

    //! Number of slots in the original runtime `level__Objectives` table.
    constexpr int kObjectiveCount = 8;

    /*!
     * One entry of the original runtime `level__Objectives` table (0x9be3a,
     * 8 slots, stride 0xe). The level file is loaded as-is into the runtime
     * globals, so this mirrors the runtime layout exactly: the 2-byte status
     * word precedes the type word, and the last 4 bytes of one slot are the
     * head (status + unknown) of the next. The first slot's status word
     * overlaps the tail of MapInfos, which is why the array starts at 113970
     * while the first type word is at 113974.
     * total: 14 bytes
     */
    struct ObjectiveSlot {
        //! Status word: 0 = active, 1 = completed (level__Objectives).
        uint8_t status[2];
        uint8_t unkn[2];
        //! 0x00 non-agent/disabled ;0x01 persuade; 0x02 assassinate;
        //! 0x03 protect; 0x05 equipment acquisition; 0x0a combat sweep (police);
        //! 0x0b combat sweep; 0x0e destroy vehicle; 0x0f use vehicle;
        //! 0x10 evacuate. 0x04/0x06..0x09/0x0c/0x0d are skipped by the original.
        uint8_t type[2];
        //! Thing value (file offset - 32774) of the target, if any.
        uint8_t offset[2];
        uint8_t mapposx[2];
        uint8_t mapposy[2];
        uint8_t mapposz[2];
    };

    /*!
     * Computer-player configuration (level__ComputerPlayersCount, 0x9beaa) and
     * objective table (level__CPObjectives, 0x9beb2). The config is 8 bytes,
     * followed by 128 objectives of 15 bytes.
     * total: 1928 bytes
     */
    struct Unkn11 {
        uint8_t unkn10[1928];
    };

    /*!
     * The packed `People::mods_info` profile a computer player's agents are
     * given (original `data_5e5bc`, filled by `vtable_15650` from
     * `level__CPLvlInit`). The word holds a 2-bit version per mod, so the four
     * profiles are 0x0000 / 0x0aaa / 0x1554 / 0x1ffe for level 0/V1/V2/V3;
     * the CP agents' mods therefore come from the CP config, **not** from the
     * level's `People::mods_info` (which is zero in every shipped file).
     *\param levelInit The `level__CPLvlInit` byte (CP config byte 3).
     */
    constexpr uint16_t cpModsProfile(uint8_t levelInit) {
        constexpr uint16_t kProfiles[4] = {0x0000, 0x0aaa, 0x1554, 0x1ffe};
        return levelInit < 4 ? kProfiles[levelInit] : 0x0000;
    }

    /*!
     * This is the main structure. Its offsets match the original runtime
     * globals loaded by `LbFileReadRNC(file, level__Seed)`.
     */
    struct LevelDataAll {
        /*      0 */ Unkn01 u01;
        /*      6 */ Map map;
        /*  32774 0x0*/ uint8_t offset_ref[2];
        /*  32776 0x02*/ People people[256];
        /*  56328 0x5C02*/ Cars cars[64];
        /*  59016 0x6682*/ Statics statics[400];
        /*  71016 0x9562*/ Weapons weapons[512];
        /*  89448 0xDD62*/ Sfx sfx[256];
        /*  97128 0xFB62*/ Scenarios scenarios[2048];
        /* 113512 */ Unkn09 u09;
        /* 113960 */ MapInfos mapinfos;
        /* 113970 */ ObjectiveSlot objectives[kObjectiveCount];
        /* 114082 */ Unkn11 u11;
    };

    /*!
     * The original stores entity references used by objectives, ped/vehicle and
     * weapon links as a uint16 "thing" value: the target's file offset minus
     * `kThingsBase`. The entity sections follow the `LevelDataAll` layout, so
     * the mapping between a thing value and a section record is derived from
     * the struct itself instead of hardcoded file offsets.
     */
    constexpr uint16_t kThingsBase = 32774;

    /*! Describes one entity section of the level file, in thing units. */
    struct ThingSection {
        uint16_t base;    //!< thing value of the first record
        uint16_t stride;  //!< record size in bytes
        uint16_t count;   //!< number of records
    };

    //! Thing sections derived from the level-file layout (no magic numbers).
    inline constexpr ThingSection kPeopleThings{
        static_cast<uint16_t>(offsetof(LevelDataAll, people) - kThingsBase),
        static_cast<uint16_t>(sizeof(People)), 256};
    inline constexpr ThingSection kVehicleThings{
        static_cast<uint16_t>(offsetof(LevelDataAll, cars) - kThingsBase),
        static_cast<uint16_t>(sizeof(Cars)), 64};
    inline constexpr ThingSection kStaticThings{
        static_cast<uint16_t>(offsetof(LevelDataAll, statics) - kThingsBase),
        static_cast<uint16_t>(sizeof(Statics)), 400};
    inline constexpr ThingSection kWeaponThings{
        static_cast<uint16_t>(offsetof(LevelDataAll, weapons) - kThingsBase),
        static_cast<uint16_t>(sizeof(Weapons)), 512};
    inline constexpr ThingSection kSfxThings{
        static_cast<uint16_t>(offsetof(LevelDataAll, sfx) - kThingsBase),
        static_cast<uint16_t>(sizeof(Sfx)), 256};

    /*!
     * Resolves a "thing" value to its record index in the given section.
     * \return false when the value does not land exactly on a record.
     */
    inline bool thingToIndex(uint16_t thing, const ThingSection &section, uint16_t &index) {
        if (thing < section.base) {
            return false;
        }
        uint32_t delta = static_cast<uint32_t>(thing) - section.base;
        if (section.stride == 0 || delta % section.stride != 0) {
            return false;
        }
        uint32_t i = delta / section.stride;
        if (i >= section.count) {
            return false;
        }
        index = static_cast<uint16_t>(i);
        return true;
    }

    /*! Builds the thing value of record `index` in `section`. */
    inline uint16_t thingValue(const ThingSection &section, uint32_t index) {
        return static_cast<uint16_t>(section.base + index * section.stride);
    }

    /*!
     * The original seeds its 16-bit RNG (`level__Seed`, 0x80108) from the first
     * little-endian word of the decompressed `gameNN.dat`: the loader does
     * `LbFileReadRNC(file, level__Seed)` and `level__Seed == LevelDataAll+0`,
     * so the seed is `u01.unkn10[0] | u01.unkn10[1] << 8`. The port calls this
     * from `MissionManager::loadMission` (`fs_utl::Random::seed`).
     */
    inline uint16_t rngSeed(const LevelDataAll &data) {
        return static_cast<uint16_t>(data.u01.unkn10[0]) |
               static_cast<uint16_t>(static_cast<uint16_t>(data.u01.unkn10[1]) << 8);
    }

    /*! Constant for field People::location : Ped is in a vehicle.*/
    constexpr int kPeopleLocInVehicle = 0x05;
    /*! Constant for field People::location : located level above possible walking surface, purpose?*/
    constexpr int kPeopleLocAboveWalkSurf = 0x0C;
    /*! Constant for field People::location : they are not visible/present on original map(on water located), purpose?*/
    constexpr int kPeopleLocNotVisible = 0x0D;

    /*! Constant for field People::state : ped is walking.*/
    constexpr int kPeopleStateWalking = 0x10;
    /*! Constant for field People::state : ped is dead.*/
    constexpr int kPeopleStateDead = 0x11;

    /*! Constant for field Scenario::type :  Use vehicle to go somewhere.*/
    constexpr int kScenarioTypeUseVehicle = 0x02;
    /*! Constant for field Scenario::type :  Target has escape the map.*/
    constexpr int kScenarioTypeEscape = 0x07;
    /*! Constant for field Scenario::type : WAIT_FOR_TRIGGER. An agent entering
     * the 5-wide x 6-row band around the command coords triggers it.*/
    constexpr int kScenarioTypeTrigger = 0x08;
    /*! Constant for field Scenario::type : clear the command and WANDER
     * (original `func_320f9`, state 0x1d).*/
    constexpr int kScenarioTypeReset = 0x09;

    /*! Constant for field Objectives::type : action for non-agent ped(?).*/
    constexpr int kObjectiveTypeNonAgentAction = 0x00;
    /*! Constant for field Objectives::type : persuade a target.*/
    constexpr int kObjectiveTypePersuade = 0x01;
    /*! Constant for field Objectives::type : assassinate a target.*/
    constexpr int kObjectiveTypeAssassinate = 0x02;
    /*! Constant for field Objectives::type : protect a target.*/
    constexpr int kObjectiveTypeProtect = 0x03;
    /*! Constant for field Objectives::type : acquire a piece of equipment.*/
    constexpr int kObjectiveTypeEquipmentAcquisition = 0x05;
    /*! Constant for field Objectives::type : combat sweep against police.*/
    constexpr int kObjectiveTypeCombatSweepPolice = 0x0A;
    /*! Constant for field Objectives::type : combat sweep.*/
    constexpr int kObjectiveTypeCombatSweep = 0x0B;
    /*! Constant for field Objectives::type : destroy a vehicle.*/
    constexpr int kObjectiveTypeDestroyVehicle = 0x0E;
    /*! Constant for field Objectives::type : use a vehicle.*/
    constexpr int kObjectiveTypeUseVehicle = 0x0F;
    /*! Constant for field Objectives::type : evacuate agents.*/
    constexpr int kObjectiveTypeEvacuate = 0x10;
}

#endif  // MODEL_LEVELDATA_H_
