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
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 */
#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/model/leveldata.h"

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
