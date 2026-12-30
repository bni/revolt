/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 */
#include <initializer_list>

#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/model/countryeconomy.h"
#include "fs-utils/misc/random.h"

using fs_knl::CountryEconomy;

namespace {

//! Deterministic `random(bound)` for the `computerPlaysMap` tests.
uint32_t gFakeValues[8] = {0};
int gFakeCount = 0;
int gFakeIndex = 0;

void setFakeRolls(std::initializer_list<uint32_t> values) {
    gFakeCount = 0;
    gFakeIndex = 0;
    for (uint32_t value : values) {
        if (gFakeCount < 8) {
            gFakeValues[gFakeCount++] = value;
        }
    }
}

uint32_t fakeRandom(uint32_t bound) {
    uint32_t value = (gFakeIndex < gFakeCount) ? gFakeValues[gFakeIndex] : 0;
    gFakeIndex++;
    return (bound == 0) ? 0 : value % bound;
}

}  // namespace

TEST_CASE("CountryEconomy", "[kernel][economy]") {
    SECTION("GetRevenueFromCity formula") {
        // (population / 1'000'000) * 14 * tax / 10
        REQUIRE( CountryEconomy::taxRevenue(50'000'000, 30) == 2100 );
        REQUIRE( CountryEconomy::taxRevenue(40'000'000, 100) == 5600 );
        // Less than a million contributes nothing.
        REQUIRE( CountryEconomy::taxRevenue(999'999, 100) == 0 );
        REQUIRE( CountryEconomy::taxRevenue(1'500'000, 50) == 70 );
    }

    SECTION("Status thresholds from the original country panel") {
        REQUIRE( CountryEconomy::statusFromHappiness(0) == 5 );    // very happy
        REQUIRE( CountryEconomy::statusFromHappiness(0x2e) == 5 );
        REQUIRE( CountryEconomy::statusFromHappiness(0x2f) == 4 ); // happy
        REQUIRE( CountryEconomy::statusFromHappiness(0x5e) == 4 );
        REQUIRE( CountryEconomy::statusFromHappiness(0x5f) == 3 ); // content
        REQUIRE( CountryEconomy::statusFromHappiness(0x9f) == 3 );
        REQUIRE( CountryEconomy::statusFromHappiness(0xa0) == 2 ); // unhappy
        REQUIRE( CountryEconomy::statusFromHappiness(0xd0) == 2 );
        REQUIRE( CountryEconomy::statusFromHappiness(0xd1) == 1 ); // discontent
        REQUIRE( CountryEconomy::statusFromHappiness(0xfd) == 1 );
        REQUIRE( CountryEconomy::statusFromHappiness(0xfe) == 0 ); // rebel
        REQUIRE( CountryEconomy::statusFromHappiness(255) == 0 );
    }

    SECTION("Daily population step is +500 - random(1000)") {
        REQUIRE( CountryEconomy::nextPopulation(1'000'000, 0) == 1'000'500 );
        REQUIRE( CountryEconomy::nextPopulation(1'000'000, 500) == 1'000'000 );
        REQUIRE( CountryEconomy::nextPopulation(1'000'000, 999) == 999'501 );
    }

    // Original `set_default_player` (0x23880) new-game country init.
    SECTION("New-game country owner is random(7)+1, population (random(20)+40)M") {
        REQUIRE( CountryEconomy::initialOwner(0) == 1 );
        REQUIRE( CountryEconomy::initialOwner(6) == 7 );

        REQUIRE( CountryEconomy::initialPopulation(0) == 40'000'000 );
        REQUIRE( CountryEconomy::initialPopulation(5) == 45'000'000 );
        REQUIRE( CountryEconomy::initialPopulation(19) == 59'000'000 );
    }

    SECTION("AdjustStateHappiness") {
        int8_t owners[CountryEconomy::kCountryCount];
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            owners[i] = 0;  // everyone owned by the player
        }

        SECTION("Neutral tax drifts toward 30 by 2") {
            REQUIRE( CountryEconomy::adjustHappiness(9, 20, 30, owners, 0) == 22 );
            REQUIRE( CountryEconomy::adjustHappiness(9, 40, 30, owners, 0) == 38 );
            REQUIRE( CountryEconomy::adjustHappiness(9, 30, 30, owners, 0) == 30 );
        }

        SECTION("Higher tax makes the country unhappier") {
            // 30 + (100-30)/2 = 65, then pulled down by 2.
            REQUIRE( CountryEconomy::adjustHappiness(9, 30, 100, owners, 0) == 63 );
        }

        SECTION("Happiness is clamped to [0, 255]") {
            REQUIRE( CountryEconomy::adjustHappiness(9, 0, 0, owners, 0) == 0 );
            REQUIRE( CountryEconomy::adjustHappiness(9, 255, 255, owners, 0) == 255 );
        }

        SECTION("A player country fears hostile neighbours") {
            // Alaska (0) neighbours Northwest Territories (1) and Yukon (8).
            owners[1] = 2;  // an enemy syndicate
            owners[8] = 3;
            // 20 + 2 + 2 (two hostile neighbours) + 2 (drift) = 26.
            REQUIRE( CountryEconomy::adjustHappiness(0, 20, 30, owners, 0) == 26 );

            // An enemy-owned country does not get the neighbour bonus.
            owners[0] = 5;
            REQUIRE( CountryEconomy::adjustHappiness(0, 20, 30, owners, 0) == 22 );
        }
    }

    SECTION("Owner query helpers") {
        int8_t owners[CountryEconomy::kCountryCount];
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            owners[i] = 0;
        }
        owners[3] = 1;
        owners[7] = 1;
        owners[9] = 2;

        REQUIRE( CountryEconomy::countOwned(owners, 0) == 47 );
        REQUIRE( CountryEconomy::countOwned(owners, 1) == 2 );
        REQUIRE( CountryEconomy::countOwned(owners, 7) == 0 );
        REQUIRE( CountryEconomy::nthOwned(owners, 1, 1) == 3 );
        REQUIRE( CountryEconomy::nthOwned(owners, 1, 2) == 7 );
        REQUIRE( CountryEconomy::nthOwned(owners, 2, 1) == 9 );
    }

    // Original `ComputerPlaysMap` (0x18d80): one capture attempt per enemy
    // syndicate per day.
    SECTION("ComputerPlaysMap makes at most one capture per syndicate per day") {
        int8_t owners[CountryEconomy::kCountryCount];
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            owners[i] = 0;
        }
        owners[0] = 7;  // Alaska, attacked last; neighbours 1 (NWT) and 8
        owners[1] = 6;  // NWT and Yukon belong to the earlier syndicate 6
        owners[8] = 6;

        // Every roll is lucky, so only the "one attempt per day" rule can
        // limit syndicate 7 to a single capture.
        setFakeRolls({0, 0, 0, 0, 0, 0, 0, 0});
        int captures = CountryEconomy::computerPlaysMap(owners, 0, fakeRandom);

        REQUIRE( captures == 1 );
        REQUIRE( owners[0] == 7 );
        // The first neighbour was taken and the scan stopped there: Yukon was
        // never attempted despite the lucky roll available for it.
        REQUIRE( owners[1] == 7 );
        REQUIRE( owners[8] == 6 );
    }

    SECTION("ComputerPlaysMap: a player country ends the syndicate's scan") {
        int8_t owners[CountryEconomy::kCountryCount];
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            owners[i] = 0;
        }
        owners[0] = 1;  // Alaska, neighbours 1 and 8 are the player's

        setFakeRolls({0, 0, 0, 0, 0, 0, 0, 0});
        int captures = CountryEconomy::computerPlaysMap(owners, 0, fakeRandom);

        REQUIRE( captures == 0 );
        REQUIRE( owners[1] == 0 );
        REQUIRE( owners[8] == 0 );
        // The original never rolls against a player-owned neighbour.
        REQUIRE( gFakeIndex == 0 );
    }

    SECTION("ComputerPlaysMap: a failed roll ends the scan") {
        int8_t owners[CountryEconomy::kCountryCount];
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            owners[i] = 0;
        }
        owners[0] = 7;  // Alaska, attacked last
        owners[1] = 6;  // NWT and Yukon belong to syndicate 6
        owners[8] = 6;

        // Syndicate 6 picks its first country (random(1) = 0), then syndicate
        // 7 rolls 50 against NWT (failure) and must not try Yukon, for which
        // the next roll would have been 0.
        setFakeRolls({0, 50, 0, 0, 0, 0, 0, 0});
        int captures = CountryEconomy::computerPlaysMap(owners, 0, fakeRandom);

        REQUIRE( captures == 0 );
        REQUIRE( owners[1] == 6 );
        REQUIRE( owners[8] == 6 );
    }

    SECTION("ComputerPlaysMap uses the original generator by default") {
        int8_t owners[CountryEconomy::kCountryCount];
        int8_t replay[CountryEconomy::kCountryCount];
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            owners[i] = (i % 9 == 0) ? 1 : 0;
            replay[i] = owners[i];
        }

        fs_utl::Random::seed(0x1234);
        CountryEconomy::computerPlaysMap(owners, 0);
        fs_utl::Random::seed(0x1234);
        CountryEconomy::computerPlaysMap(replay, 0);

        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            REQUIRE( owners[i] == replay[i] );
        }
    }

    SECTION("level_finished takeover") {
        REQUIRE( CountryEconomy::takeoverHappiness(20, false) == 0 );
        REQUIRE( CountryEconomy::takeoverHappiness(255, false) == 0 );
        REQUIRE( CountryEconomy::takeoverHappiness(255, true) == 0xaa );
        REQUIRE( CountryEconomy::takeoverHappiness(20, true) == 0 );
    }

    // Original `can_i_play_this_city` (0x28d60): the only world-map
    // availability gate.
    SECTION("can_i_play_this_city") {
        int8_t owners[CountryEconomy::kCountryCount];
        int happiness[CountryEconomy::kCountryCount];
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            owners[i] = 2;       // some enemy syndicate
            happiness[i] = 30;   // content
        }

        SECTION("West Europe is the only country playable at the start") {
            REQUIRE( CountryEconomy::canPlayCity(CountryEconomy::kStartCountry, owners, happiness, 0, false) );
            REQUIRE_FALSE( CountryEconomy::canPlayCity(0, owners, happiness, 0, false) );
            REQUIRE_FALSE( CountryEconomy::canPlayCity(49, owners, happiness, 0, false) );
        }

        SECTION("A player-owned, peaceful country cannot be replayed") {
            owners[CountryEconomy::kStartCountry] = 0;
            happiness[CountryEconomy::kStartCountry] = 20;
            REQUIRE_FALSE( CountryEconomy::canPlayCity(CountryEconomy::kStartCountry, owners, happiness, 0, false) );

            // ...but it can while it is rebellious.
            happiness[CountryEconomy::kStartCountry] = 0xff;
            REQUIRE( CountryEconomy::canPlayCity(CountryEconomy::kStartCountry, owners, happiness, 0, false) );
        }

        SECTION("Neighbours of a player-owned peaceful country are playable") {
            // Alaska (0) neighbours Northwest Territories (1) and Yukon (8).
            owners[0] = 0;
            happiness[0] = 20;
            REQUIRE( CountryEconomy::canPlayCity(1, owners, happiness, 0, false) );
            REQUIRE( CountryEconomy::canPlayCity(8, owners, happiness, 0, false) );
            // Greenland (3) is not adjacent to Alaska.
            REQUIRE_FALSE( CountryEconomy::canPlayCity(3, owners, happiness, 0, false) );

            // A player-owned peaceful neighbour does not make itself playable.
            owners[1] = 0;
            happiness[1] = 20;
            REQUIRE_FALSE( CountryEconomy::canPlayCity(1, owners, happiness, 0, false) );
            // ...but it spreads availability to its own neighbours (Northeast 2).
            REQUIRE( CountryEconomy::canPlayCity(2, owners, happiness, 0, false) );
        }

        SECTION("A rebellious country is playable whatever its owner") {
            owners[3] = 5;
            happiness[3] = 0xff;
            REQUIRE( CountryEconomy::canPlayCity(3, owners, happiness, 0, false) );
            // Just below the rebel threshold it is not.
            happiness[3] = 0xfd;
            REQUIRE_FALSE( CountryEconomy::canPlayCity(3, owners, happiness, 0, false) );
        }

        SECTION("The world-map cheat makes everything playable") {
            owners[CountryEconomy::kStartCountry] = 0;
            happiness[CountryEconomy::kStartCountry] = 20;
            REQUIRE( CountryEconomy::canPlayCity(CountryEconomy::kStartCountry, owners, happiness, 0, true) );
            REQUIRE( CountryEconomy::canPlayCity(3, owners, happiness, 0, true) );
        }

        SECTION("Out-of-range or null inputs are not playable") {
            REQUIRE_FALSE( CountryEconomy::canPlayCity(-1, owners, happiness, 0, false) );
            REQUIRE_FALSE( CountryEconomy::canPlayCity(50, owners, happiness, 0, false) );
            REQUIRE_FALSE( CountryEconomy::canPlayCity(0, nullptr, happiness, 0, false) );
        }
    }

    SECTION("campaignDistance follows the availability graph") {
        REQUIRE( CountryEconomy::campaignDistance(CountryEconomy::kStartCountry) == 0 );
        // West Europe only lists Scandinavia (4).
        REQUIRE( CountryEconomy::campaignDistance(4) == 1 );
        REQUIRE( CountryEconomy::campaignDistance(10) == 2 );
        // Every country is reachable, so none returns -1.
        for (int i = 0; i < CountryEconomy::kCountryCount; i++) {
            REQUIRE( CountryEconomy::campaignDistance(i) >= 0 );
        }
        REQUIRE( CountryEconomy::campaignDistance(-1) == -1 );
        REQUIRE( CountryEconomy::campaignDistance(50) == -1 );
    }

    // Original `transfer_people_into_player` (0x246d0): persuaded non-agents pay
    // money at mission end, by the `person[0x1c]` type bits.
    SECTION("persuasion reward") {
        REQUIRE( CountryEconomy::persuasionReward(0x01) == 50 );   // civilian
        REQUIRE( CountryEconomy::persuasionReward(0x08) == 150 );  // guard
        REQUIRE( CountryEconomy::persuasionReward(0x04) == 150 );  // police
        REQUIRE( CountryEconomy::persuasionReward(0x10) == 300 );  // criminal
        REQUIRE( CountryEconomy::persuasionReward(0x02) == 0 );    // agent: recruited
    }
}
