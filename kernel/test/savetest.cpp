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
#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <string>

#include "fs-utils/io/originalsave.h"

using fs_utl::OriginalSaveGame;

TEST_CASE( "OriginalSaveGame layout", "[kernel][save]" ) {
    SECTION( "The fixed layout matches ASM_save_player" ) {
        REQUIRE( OriginalSaveGame::kNameSize == 20 );
        REQUIRE( OriginalSaveGame::kPlayerCount == 8 );
        REQUIRE( OriginalSaveGame::kPlayerSize == 1047 );
        REQUIRE( OriginalSaveGame::kPlayersSize == 8376 );
        REQUIRE( OriginalSaveGame::kCountriesSize == 500 );
        REQUIRE( OriginalSaveGame::kWeaponsSize == 10020 );
        REQUIRE( OriginalSaveGame::kModsSize == 8838 );
        REQUIRE( OriginalSaveGame::kResearchSize == 489 );
        REQUIRE( OriginalSaveGame::kTeamSize == 4 );

        REQUIRE( OriginalSaveGame::kPlayersOffset == 20 );
        REQUIRE( OriginalSaveGame::kCountriesOffset == 8396 );
        REQUIRE( OriginalSaveGame::kWeaponsOffset == 8896 );
        REQUIRE( OriginalSaveGame::kModsOffset == 18916 );
        REQUIRE( OriginalSaveGame::kResearchOffset == 27754 );
        REQUIRE( OriginalSaveGame::kTeamOffset == 28243 );
        REQUIRE( OriginalSaveGame::kTotalSize == 28247 );

        OriginalSaveGame save;
        REQUIRE( save.bytes().size() == OriginalSaveGame::kTotalSize );
    }

    SECTION( "Only exactly-sized buffers are recognized" ) {
        OriginalSaveGame save;
        REQUIRE( OriginalSaveGame::isOriginalSave(save.bytes().data(),
                                                  OriginalSaveGame::kTotalSize) );
        REQUIRE_FALSE( OriginalSaveGame::isOriginalSave(save.bytes().data(),
                                                       OriginalSaveGame::kTotalSize - 1) );
        REQUIRE_FALSE( OriginalSaveGame::isOriginalSave(nullptr, 0) );
    }
}

TEST_CASE( "OriginalSaveGame accessors", "[kernel][save]" ) {
    OriginalSaveGame save;

    SECTION( "Slot name is 20 bytes and nul-padded" ) {
        save.setName("MY GAME");
        REQUIRE( save.name() == "MY GAME" );
        REQUIRE( save.read8(6) == 'E' );
        REQUIRE( save.read8(7) == 0 );

        // Longer than 19 chars is truncated to the field width.
        save.setName("0123456789012345678901234567890");
        REQUIRE( save.name() == "01234567890123456789" );
    }

    SECTION( "Player fields are little-endian at the original offsets" ) {
        save.setPlayerMoney(0, 0x11223344u);
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset + 0) == 0x44 );
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset + 1) == 0x33 );
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset + 2) == 0x22 );
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset + 3) == 0x11 );
        REQUIRE( save.playerMoney(0) == 0x11223344u );

        // Slot 1 must be independent.
        save.setPlayerMoney(1, 42);
        REQUIRE( save.playerMoney(0) == 0x11223344u );
        REQUIRE( save.playerMoney(1) == 42 );

        save.setPlayerTicks(2, 0xCAFEBABEu);
        REQUIRE( save.playerTicks(2) == 0xCAFEBABEu );
        save.setPlayerDay(2, 365);
        save.setPlayerYear(2, 2085);
        REQUIRE( save.playerDay(2) == 365 );
        REQUIRE( save.playerYear(2) == 2085 );
    }

    SECTION( "Player names are fixed-width fields" ) {
        save.setPlayerCompany(0, "ACME");
        save.setPlayerUser(0, "BOB");
        REQUIRE( save.playerCompany(0) == "ACME" );
        REQUIRE( save.playerUser(0) == "BOB" );
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset + OriginalSaveGame::kCompanyOffset + 4) == 0 );

        // A 17-char name fills all 18 bytes without overflow.
        save.setPlayerCompany(0, "0123456789ABCDEFG");
        REQUIRE( save.playerCompany(0) == "0123456789ABCDEFG" );
    }

    SECTION( "Country fields match the documented record" ) {
        save.setCountryHappiness(0, 0xA0);
        save.setCountryOwner(0, 1);
        save.setCountryEffectiveTax(0, 30);
        save.setCountryPlannedTax(0, 42);
        save.setCountryPopulation(0, 46000000);

        REQUIRE( save.countryHappiness(0) == 0xA0 );
        REQUIRE( save.countryOwner(0) == 1 );
        REQUIRE( save.countryEffectiveTax(0) == 30 );
        REQUIRE( save.countryPlannedTax(0) == 42 );
        REQUIRE( save.countryPopulation(0) == 46000000 );

        // The next record starts 10 bytes later.
        save.setCountryOwner(1, 7);
        REQUIRE( save.countryOwner(0) == 1 );
        REQUIRE( save.countryOwner(1) == 7 );
    }

    SECTION( "Selected team is 4 agent indices" ) {
        save.setTeamMember(0, 3);
        save.setTeamMember(3, 17);
        REQUIRE( save.teamMember(0) == 3 );
        REQUIRE( save.teamMember(3) == 17 );
        REQUIRE( save.read8(OriginalSaveGame::kTeamOffset + 3) == 17 );
    }

    SECTION( "Agent roster: 18 records of 40 bytes at players+0x11d" ) {
        REQUIRE( OriginalSaveGame::kAgentsOffset == 0x11d );
        REQUIRE( OriginalSaveGame::kAgentCount == 18 );
        REQUIRE( OriginalSaveGame::kAgentSize == 40 );

        save.setAgentNameIndex(0, 0, 9);      // BUSH
        save.setAgentTeamSlot(0, 0, 1);
        save.setAgentNameIndex(0, 1, 31);     // HICKS
        save.setAgentTeamSlot(0, 1, 2);
        save.setAgentNameIndex(0, 17, OriginalSaveGame::kEmptyAgent);

        REQUIRE( save.agentNameIndex(0, 0) == 9 );
        REQUIRE( save.agentTeamSlot(0, 0) == 1 );
        REQUIRE( save.agentNameIndex(0, 1) == 31 );
        REQUIRE( save.agentTeamSlot(0, 1) == 2 );
        REQUIRE( save.agentNameIndex(0, 17) == OriginalSaveGame::kEmptyAgent );

        // The two fields live at the expected offsets in the first record.
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset
                            + OriginalSaveGame::kAgentsOffset
                            + OriginalSaveGame::kAgentNameOffset) == 9 );
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset
                            + OriginalSaveGame::kAgentsOffset
                            + OriginalSaveGame::kAgentTeamOffset) == 1 );
        // Agent 1 starts one 40-byte record later.
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset
                            + OriginalSaveGame::kAgentsOffset
                            + OriginalSaveGame::kAgentSize
                            + OriginalSaveGame::kAgentNameOffset) == 31 );
    }

    SECTION( "Agent equip grid is 8 x {ammo word, weapon-code word}" ) {
        REQUIRE( OriginalSaveGame::kAgentSlotsOffset == 0x08 );
        REQUIRE( OriginalSaveGame::kAgentSlotCount == 8 );
        REQUIRE( OriginalSaveGame::kAgentSlotSize == 4 );

        save.setAgentWeaponAmmo(0, 0, 0, 12);
        save.setAgentWeaponCode(0, 0, 0, 2);   // Pistol, 12 rounds
        save.setAgentWeaponAmmo(0, 0, 1, 11);
        save.setAgentWeaponCode(0, 0, 1, 4);   // Shotgun, 11 shells
        save.setAgentWeaponAmmo(0, 1, 0, 50);
        save.setAgentWeaponCode(0, 1, 0, 1);   // Persuadatron, 50

        REQUIRE( save.agentWeaponAmmo(0, 0, 0) == 12 );
        REQUIRE( save.agentWeaponCode(0, 0, 0) == 2 );
        REQUIRE( save.agentWeaponAmmo(0, 0, 1) == 11 );
        REQUIRE( save.agentWeaponCode(0, 0, 1) == 4 );
        REQUIRE( save.agentWeaponAmmo(0, 1, 0) == 50 );
        REQUIRE( save.agentWeaponCode(0, 1, 0) == 1 );

        // Record layout: entry 0 at +0x08, entry 1 four bytes later.
        const size_t first = OriginalSaveGame::kPlayersOffset
                           + OriginalSaveGame::kAgentsOffset
                           + OriginalSaveGame::kAgentSlotsOffset;
        REQUIRE( save.read16(first) == 12 );
        REQUIRE( save.read16(first + 2) == 2 );
        REQUIRE( save.read16(first + 4) == 11 );
        REQUIRE( save.read16(first + 6) == 4 );
        // Agent 1 starts a whole 40-byte record later.
        REQUIRE( save.read16(first + OriginalSaveGame::kAgentSize) == 50 );
    }

    SECTION( "Agent +0x03 is the mod/gender bitfield" ) {
        // Legs V2 + female = bit0 | (2 << shift[Legs]) = 0x01 | 0x04 = 0x05.
        REQUIRE( OriginalSaveGame::kModShifts[0] == 1 );  // Legs
        REQUIRE( OriginalSaveGame::kModShifts[1] == 3 );  // Arms
        REQUIRE( OriginalSaveGame::kModShifts[2] == 5 );  // Chest
        REQUIRE( OriginalSaveGame::kModShifts[3] == 7 );  // Heart
        REQUIRE( OriginalSaveGame::kModShifts[4] == 11 ); // Eyes
        REQUIRE( OriginalSaveGame::kModShifts[5] == 9 );  // Brain

        save.setAgentModField(0, 0, 0x0005);
        uint16_t f = save.agentModField(0, 0);
        REQUIRE( (f & 0x1) == 1 ); // female
        REQUIRE( ((f >> OriginalSaveGame::kModShifts[0]) & 0x3) == 2 ); // Legs V2
        REQUIRE( ((f >> OriginalSaveGame::kModShifts[1]) & 0x3) == 0 ); // no Arms
        REQUIRE( ((f >> OriginalSaveGame::kModShifts[4]) & 0x3) == 0 ); // no Eyes
    }

    SECTION( "Logo and colour are the two bytes before the user name" ) {
        save.setPlayerLogo(0, 5);
        save.setPlayerColour(0, 1);
        REQUIRE( save.playerLogo(0) == 5 );
        REQUIRE( save.playerColour(0) == 1 );
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset + OriginalSaveGame::kLogoOffset) == 5 );
        REQUIRE( save.read8(OriginalSaveGame::kPlayersOffset + OriginalSaveGame::kColourOffset) == 1 );
        REQUIRE( OriginalSaveGame::kUserOffset == 0x11 );
        REQUIRE( OriginalSaveGame::kCompanyOffset == 0x23 );
    }
}

TEST_CASE( "OriginalSaveGame static new-game template", "[kernel][save]" ) {
    OriginalSaveGame save;
    save.loadStaticTemplate();

    // weapons[0] is the Pistol: type 0, cost 5000 (0x1388), weight 50.
    REQUIRE( save.read8(OriginalSaveGame::kWeaponsOffset + 0) == 0x00 );
    REQUIRE( save.read8(OriginalSaveGame::kWeaponsOffset + 1) == 0x88 );
    REQUIRE( save.read8(OriginalSaveGame::kWeaponsOffset + 2) == 0x13 );
    // cybmods[0]: type 0, cost 6000 (0x1770).
    REQUIRE( save.read8(OriginalSaveGame::kModsOffset + 1) == 0x70 );
    REQUIRE( save.read8(OriginalSaveGame::kModsOffset + 2) == 0x17 );
    // research header byte 0 (the original fresh-game status).
    REQUIRE( save.read8(OriginalSaveGame::kResearchOffset + 0) == 0x02 );
    // players[0] and country_states stay zero for the mapper to fill.
    REQUIRE( save.playerMoney(0) == 0 );
    REQUIRE( save.countryPopulation(0) == 0 );
}

TEST_CASE( "OriginalSaveGame file round-trip", "[kernel][save]" ) {
    const std::string path = "test-originalsave.gam";

    OriginalSaveGame save;
    save.setName("ROUND TRIP");
    save.setPlayerMoney(0, 123456);
    save.setCountryPopulation(9, 48000000);
    // Unknown bytes must be preserved verbatim.
    save.write8(OriginalSaveGame::kWeaponsOffset + 5, 0xAB);

    REQUIRE( save.save(path) );

    OriginalSaveGame loaded;
    REQUIRE( loaded.load(path) );

    REQUIRE( loaded.name() == "ROUND TRIP" );
    REQUIRE( loaded.playerMoney(0) == 123456 );
    REQUIRE( loaded.countryPopulation(9) == 48000000 );
    REQUIRE( loaded.read8(OriginalSaveGame::kWeaponsOffset + 5) == 0xAB );
    REQUIRE( loaded.bytes() == save.bytes() );

    std::remove(path.c_str());
    REQUIRE_FALSE( OriginalSaveGame::isOriginalSave(path) );
}

TEST_CASE( "OriginalSaveGame research blob accessors", "[kernel][save]" ) {
    OriginalSaveGame save;
    save.loadStaticTemplate();

    // Fresh template: idle (state 2), no active research, coefficient -1.
    REQUIRE( save.researchState() == 0x02 );
    REQUIRE( save.researchKind() == 0x00 );
    REQUIRE( save.researchTarget() == 0x00 );
    REQUIRE( save.researchCoeff() == -1 );
    REQUIRE( save.researchBase() == 0 );
    for (int i = 0; i < OriginalSaveGame::kResearchGridCells; i++) {
        REQUIRE( save.researchGridCell(i) == 0 );
    }

    // A live research (Laser, index 6, coefficient 1).
    save.setResearchState(0);
    save.setResearchKind(2);
    save.setResearchTarget(6);
    save.setResearchCoeff(1);
    save.setResearchBase(333);
    save.setResearchGridCell(0, 10);
    save.setResearchGridCell(1, 30);

    REQUIRE( save.researchState() == 0 );
    REQUIRE( save.researchKind() == 2 );
    REQUIRE( save.researchTarget() == 6 );
    REQUIRE( save.researchCoeff() == 1 );
    REQUIRE( save.researchBase() == 333 );
    REQUIRE( save.researchGridCell(0) == 10 );
    REQUIRE( save.researchGridCell(1) == 30 );
    REQUIRE( save.researchGridCell(2) == 0 );
}
