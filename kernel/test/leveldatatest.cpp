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
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 */
#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <filesystem>
#include <string>

#include "fs-kernel/model/leveldata.h"
#include "fs-kernel/model/ped.h"
#include "fs-kernel/mgr/pedmanager.h"
#include "fs-utils/io/file.h"
#include "testcase.h"

/*!
 * @brief D4: the original seeds its 16-bit RNG (`level__Seed`, 0x80108) from
 * the first little-endian word of the decompressed `gameNN.dat`
 * (`LbFileReadRNC(file, level__Seed)`, with `level__Seed == LevelDataAll+0`).
 */
TEST_CASE( "Level data RNG seed is the first little-endian word", "[kernel][leveldata]" ) {
    LevelData::LevelDataAll data;

    data.u01.unkn10[0] = 0xa3;
    data.u01.unkn10[1] = 0x74;
    REQUIRE( LevelData::rngSeed(data) == 0x74a3 );

    data.u01.unkn10[0] = 0x00;
    data.u01.unkn10[1] = 0x80;
    REQUIRE( LevelData::rngSeed(data) == 0x8000 );

    data.u01.unkn10[0] = 0xff;
    data.u01.unkn10[1] = 0xff;
    REQUIRE( LevelData::rngSeed(data) == 0xffff );
}

/*!
 * @brief The CP agents' cybermods come from `level__CPLvlInit` (CP config
 * byte 3) through the original `data_5e5bc` profiles, not from the level's
 * `People::mods_info` (which is zero in every shipped file). The four profiles
 * carry a 2-bit version per mod, so 0x1ffe means all six mods are V3.
 */
TEST_CASE( "CP level init selects the enemy agents' mod profile",
           "[kernel][leveldata]" ) {
    REQUIRE( LevelData::cpModsProfile(0) == 0x0000 );
    REQUIRE( LevelData::cpModsProfile(1) == 0x0aaa );
    REQUIRE( LevelData::cpModsProfile(2) == 0x1554 );
    REQUIRE( LevelData::cpModsProfile(3) == 0x1ffe );
    // Out-of-range bytes fall back to no mods.
    REQUIRE( LevelData::cpModsProfile(4) == 0x0000 );

    // Decoded exactly like PedManager::initEnemyAgent: every type reads V3 for
    // level 3, V2 for level 2 and V1 for level 1.
    for (uint8_t level = 1; level <= 3; ++level) {
        uint16_t profile = LevelData::cpModsProfile(level);
        const int types[6] = {
            (profile >> 1) & 0x3,  (profile >> 3) & 0x3,
            (profile >> 5) & 0x3,  (profile >> 7) & 0x3,
            (profile >> 9) & 0x3,  (profile >> 11) & 0x3,
        };
        for (int version : types) {
            REQUIRE( version == level );
        }
    }
}

/*!
 * @brief D5: the objective table and CP region offsets must match the
 * original runtime globals (`level__Objectives` 0x9be3a, `level__CPObjectives`
 * 0x9beb2) so that all 8 slots - including the two American Revolt uses
 * (e.g. game32 stores destroy-vehicle objectives in slots 6 and 7) - are read.
 * The thing sections are derived from this same layout.
 */
TEST_CASE( "Level data objective and CP layout matches the original",
           "[kernel][leveldata]" ) {
    using LevelData::LevelDataAll;

    REQUIRE( offsetof(LevelDataAll, mapinfos) == 113960 );
    REQUIRE( offsetof(LevelDataAll, objectives) == 113970 );
    REQUIRE( sizeof(LevelData::ObjectiveSlot) == 14 );
    REQUIRE( LevelData::kObjectiveCount == 8 );
    REQUIRE( offsetof(LevelDataAll, u11) == 114082 );
    REQUIRE( sizeof(LevelDataAll) == 116010 );

    REQUIRE( LevelData::kPeopleThings.base == 2 );
    REQUIRE( LevelData::kPeopleThings.stride == 92 );
    REQUIRE( LevelData::kPeopleThings.count == 256 );
    REQUIRE( LevelData::kVehicleThings.base == 0x5C02 );
    REQUIRE( LevelData::kVehicleThings.stride == 42 );
    REQUIRE( LevelData::kVehicleThings.count == 64 );
    REQUIRE( LevelData::kWeaponThings.base == 0x9562 );
    REQUIRE( LevelData::kWeaponThings.stride == 36 );
    REQUIRE( LevelData::kWeaponThings.count == 512 );

    // The driver slot is a 2-byte thing value; `speed` must not move.
    REQUIRE( offsetof(LevelData::Cars, offset_of_driver) == 28 );
    REQUIRE( offsetof(LevelData::Cars, speed) == 40 );
    REQUIRE( sizeof(LevelData::Cars) == 42 );
    REQUIRE( offsetof(LevelData::People, offset_of_vehicle) == 36 );
}

/*!
 * @brief Thing values resolve to section records, derived from the file
 * layout instead of hardcoded section ranges.
 */
TEST_CASE( "Thing values resolve to section records", "[kernel][leveldata]" ) {
    uint16_t index = 0xFFFF;

    REQUIRE( LevelData::thingToIndex(2, LevelData::kPeopleThings, index) );
    REQUIRE( index == 0 );
    REQUIRE( LevelData::thingToIndex(2 + 5 * 92, LevelData::kPeopleThings, index) );
    REQUIRE( index == 5 );

    REQUIRE_FALSE( LevelData::thingToIndex(0, LevelData::kPeopleThings, index) );
    REQUIRE_FALSE( LevelData::thingToIndex(3, LevelData::kPeopleThings, index) );
    // One record past the end (and the vehicle base value).
    REQUIRE_FALSE( LevelData::thingToIndex(2 + 256 * 92, LevelData::kPeopleThings, index) );

    REQUIRE( LevelData::thingValue(LevelData::kVehicleThings, 3) == 0x5C02 + 3 * 42 );
}

/*!
 * @brief Shipped `USE_VEHICLE` (scenario type 0x02) commands name their
 * vehicle with a "thing" value. The original resolves it directly against
 * `level__things_base` (`fn_S_PERSON_MOVE_INTO_VEHICLE`, 0x32300) with no
 * section check; the port resolves it through
 * `LevelData::thingToIndex(kVehicleThings)`.
 *
 * This sweeps every shipped `gameNN.dat` to answer the old "test all maps for
 * objects other than vehicle" question: no map stores a non-vehicle offset in
 * a use-vehicle command, so the section-restricted lookup is faithful. It also
 * guards the thing-value mapping (base = 0x5C02, stride 42) against the data.
 */
TEST_CASE( "Shipped use-vehicle scenarios reference vehicle things",
           "[kernel][leveldata]" ) {
    const std::string dataDir = TEST_ORIGINAL_DATA_DIR;
    if (!std::filesystem::exists(dataDir)) {
        WARN( "original level data not available at " TEST_ORIGINAL_DATA_DIR );
        return;
    }

    fs_utl::File::setOriginalDataFolder(dataDir);

    int files = 0;
    int commands = 0;
    for (const auto &entry : std::filesystem::directory_iterator(dataDir)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("game", 0) != 0 || entry.path().extension() != ".dat") {
            continue;
        }
        size_t size = 0;
        uint8_t *raw = fs_utl::File::loadOriginalFile(name, size);
        if (raw == nullptr) {
            continue;
        }
        REQUIRE( size == sizeof(LevelData::LevelDataAll) );
        LevelData::LevelDataAll data;
        std::memcpy(&data, raw, sizeof(data));
        delete[] raw;
        ++files;

        for (const LevelData::Scenarios &sc : data.scenarios) {
            if (sc.type != LevelData::kScenarioTypeUseVehicle) {
                continue;
            }
            ++commands;
            uint16_t index = 0xFFFF;
            const uint16_t thing = fs_utl::READ_LE_UINT16(sc.offset_object);
            INFO( "file " << name << " use-vehicle thing " << thing );
            REQUIRE( LevelData::thingToIndex(thing, LevelData::kVehicleThings,
                                             index) );
        }
    }

    // The sweep must actually have exercised the shipped commands.
    INFO( "scanned " << files << " level files" );
    REQUIRE( commands > 0 );
}

/*!
 * @brief Reads a shipped level through the `LevelDataAll` struct and checks
 * that every objective slot maps to the same bytes as a direct file read. This
 * pins the exact slot layout against the real data.
 */
TEST_CASE( "Shipped level objectives follow the LevelDataAll layout",
           "[kernel][leveldata]" ) {
    const std::string dataDir = TEST_ORIGINAL_DATA_DIR;
    if (!std::filesystem::exists(dataDir + "/game01.dat")) {
        WARN( "original level data not available at " TEST_ORIGINAL_DATA_DIR );
        return;
    }

    fs_utl::File::setOriginalDataFolder(dataDir);
    size_t size = 0;
    uint8_t *raw = fs_utl::File::loadOriginalFile("game01.dat", size);
    REQUIRE( raw != nullptr );
    REQUIRE( size == sizeof(LevelData::LevelDataAll) );

    LevelData::LevelDataAll data;
    std::memcpy(&data, raw, sizeof(data));

    for (int i = 0; i < LevelData::kObjectiveCount; ++i) {
        const size_t slot = 113970 + i * 14;
        REQUIRE( fs_utl::READ_LE_UINT16(data.objectives[i].status) ==
                 fs_utl::READ_LE_UINT16(raw + slot) );
        REQUIRE( fs_utl::READ_LE_UINT16(data.objectives[i].type) ==
                 fs_utl::READ_LE_UINT16(raw + slot + 4) );
        REQUIRE( fs_utl::READ_LE_UINT16(data.objectives[i].offset) ==
                 fs_utl::READ_LE_UINT16(raw + slot + 6) );
        REQUIRE( fs_utl::READ_LE_UINT16(data.objectives[i].mapposx) ==
                 fs_utl::READ_LE_UINT16(raw + slot + 8) );
    }

    delete[] raw;
}

/*!
 * @brief 1.1: mission 37 sets `level__CPLvlInit` = 3 and every enemy agent in
 * the shipped file stores `People::mods_info == 0`, so the CP tier is the only
 * source of their cyberware. Feeding the tier through `cpModsProfile` and the
 * real `initEnemyAgent` path must equip all six mods at V3.
 */
TEST_CASE( "Shipped CP tier gives mission 37 enemy agents V3 cyberware",
           "[kernel][leveldata]" ) {
    const std::string dataDir = TEST_ORIGINAL_DATA_DIR;
    if (!std::filesystem::exists(dataDir + "/game37.dat")) {
        WARN( "original level data not available at " TEST_ORIGINAL_DATA_DIR );
        return;
    }

    fs_utl::File::setOriginalDataFolder(dataDir);
    size_t size = 0;
    uint8_t *raw = fs_utl::File::loadOriginalFile("game37.dat", size);
    REQUIRE( raw != nullptr );
    REQUIRE( size == sizeof(LevelData::LevelDataAll) );

    LevelData::LevelDataAll data;
    std::memcpy(&data, raw, sizeof(data));
    delete[] raw;

    // tier 3 -> the all-V3 profile from `vtable_15650`.
    REQUIRE( data.u11.unkn10[3] == 3 );
    const uint16_t modsInfo = LevelData::cpModsProfile(data.u11.unkn10[3]);
    REQUIRE( modsInfo == 0x1ffe );

    // Enemy agent slots (squads 1..7) carry no per-agent mods in the file.
    for (int i = 8; i < 64; ++i) {
        REQUIRE( fs_utl::READ_LE_UINT16(data.people[i].mods_info) == 0 );
    }

    // Run the profile through the same call `PedManager::loadInstance` makes.
    MissionScenario scenario;
    fs_knl::PedInstance pPed(8, nullptr, fs_knl::PedInstance::kPedTypeAgent,
                             false, 128);
    fs_knl::PedManager pedMgr;
    pedMgr.initPedByType(&pPed, nullptr, fs_knl::PedInstance::kPlayerGroupId,
                         modsInfo);

    REQUIRE( pPed.getModVersionBits(fs_knl::Mod::MOD_LEGS) == 3 );
    REQUIRE( pPed.getModVersionBits(fs_knl::Mod::MOD_ARMS) == 3 );
    REQUIRE( pPed.getModVersionBits(fs_knl::Mod::MOD_CHEST) == 3 );
    REQUIRE( pPed.getModVersionBits(fs_knl::Mod::MOD_HEART) == 3 );
    REQUIRE( pPed.getModVersionBits(fs_knl::Mod::MOD_EYES) == 3 );
    REQUIRE( pPed.getModVersionBits(fs_knl::Mod::MOD_BRAIN) == 3 );
}
