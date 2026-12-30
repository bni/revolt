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
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 */

#include "fs-kernel/model/countryeconomy.h"

#include "fs-utils/misc/random.h"

namespace fs_knl {

// Decoded from `data_5b069` (re/syndre.sx): each record's first 8 bytes are the
// neighbour/conquest list (stored as index + 1, 0 = none).
const int8_t CountryEconomy::kNeighbours[kCountryCount][8] = {
    {  1,   8,  -1,  -1,  -1,  -1,  -1,  -1},  //  0 Alaska
    {  8,   2,  -1,  -1,  -1,  -1,  -1,  -1},  //  1 Northwest Territories
    {  3,  15,  -1,  -1,  -1,  -1,  -1,  -1},  //  2 Northeast Territories
    { 27,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  //  3 Greenland
    { 10,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  //  4 Scandinavia
    {  6,  13,  12,  -1,  -1,  -1,  -1,  -1},  //  5 Urals
    {  7,  13,  -1,  -1,  -1,  -1,  -1,  -1},  //  6 Siberia
    {  0,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  //  7 Kamchatka
    {  1,  18,  17,  16,  -1,  -1,  -1,  -1},  //  8 Yukon
    {  4,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  //  9 Western Europe
    { 11,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 10 Central Europe
    {  5,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 11 Eastern Europe
    { 24,  23,  -1,  -1,  -1,  -1,  -1,  -1},  // 12 Kazakhstan
    {  7,  14,  -1,  -1,  -1,  -1,  -1,  -1},  // 13 Mongolia
    { 16,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 14 Far East
    { 19,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 15 Newfoundland
    { 17,  25,  -1,  -1,  -1,  -1,  -1,  -1},  // 16 California
    { 25,  26,  -1,  -1,  -1,  -1,  -1,  -1},  // 17 Rockies
    { 19,  26,  -1,  -1,  -1,  -1,  -1,  -1},  // 18 Midwest
    { 18,  26,  27,  -1,  -1,  -1,  -1,  -1},  // 19 New England
    { -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 20 Algeria
    { 20,  28,  29,  -1,  -1,  -1,  -1,  -1},  // 21 Lybia
    { 21,  30,  -1,  -1,  -1,  -1,  -1,  -1},  // 22 Iraq
    { 31,  22,  30,  -1,  -1,  -1,  -1,  -1},  // 23 Iran
    { 31,  32,  -1,  -1,  -1,  -1,  -1,  -1},  // 24 China
    { 26,  33,  -1,  -1,  -1,  -1,  -1,  -1},  // 25 Colorado
    { 33,  34,  25,  -1,  -1,  -1,  -1,  -1},  // 26 Southern States
    { -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 27 Atlantic Accelerator
    { -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 28 Mauritania
    { 21,  35,  36,  30,  -1,  -1,  -1,  -1},  // 29 Sudan
    { 29,  37,  -1,  -1,  -1,  -1,  -1,  -1},  // 30 Arabia
    { 24,  32,  -1,  -1,  -1,  -1,  -1,  -1},  // 31 India
    { 49,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 32 Pacific Rim
    { 26,  34,  -1,  -1,  -1,  -1,  -1,  -1},  // 33 Mexico
    { 38,  39,  -1,  -1,  -1,  -1,  -1,  -1},  // 34 Colombia
    { -1,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 35 Nigeria
    { 37,  41,  -1,  -1,  -1,  -1,  -1,  -1},  // 36 Zaire
    { 36,  42,  -1,  -1,  -1,  -1,  -1,  -1},  // 37 Kenya
    { 46,  47,  -1,  -1,  -1,  -1,  -1,  -1},  // 38 Peru
    { 40,  46,  -1,  -1,  -1,  -1,  -1,  -1},  // 39 Venezuela
    { 27,  48,  -1,  -1,  -1,  -1,  -1,  -1},  // 40 Brazil
    { 27,  42,  -1,  -1,  -1,  -1,  -1,  -1},  // 41 South Africa
    { 41,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 42 Mozambique
    { 44,  45,  -1,  -1,  -1,  -1,  -1,  -1},  // 43 Western Australia
    { 43,  45,  -1,  -1,  -1,  -1,  -1,  -1},  // 44 Northern Territories
    { 43,  44,  34,  -1,  -1,  -1,  -1,  -1},  // 45 New South Wales
    { 48,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 46 Paraguay
    { 48,  -1,  -1,  -1,  -1,  -1,  -1,  -1},  // 47 Argentina
    { 46,  47,  -1,  -1,  -1,  -1,  -1,  -1},  // 48 Uruguay
    { 43,  44,  -1,  -1,  -1,  -1,  -1,  -1},  // 49 Indonesia
};

bool CountryEconomy::canPlayCity(int country, const int8_t *owners,
                                 const int *happiness, int8_t playerOwner,
                                 bool cheatWorldmap) {
    // `cheat_worldmap` (0x28d60): every city is playable.
    if (cheatWorldmap) {
        return true;
    }
    if (country < 0 || country >= kCountryCount || owners == nullptr || happiness == nullptr) {
        return false;
    }

    // A player-owned, non-rebellious country is never playable: the original
    // returns zero as soon as owner == player and happiness != 0xff.
    if (owners[country] == playerOwner && happiness[country] < kRebelHappiness) {
        return false;
    }

    // West Europe (the `data_5b071` byte == 1) is always playable.
    if (country == kStartCountry) {
        return true;
    }

    // A rebellious country is always playable.
    if (happiness[country] >= kRebelHappiness) {
        return true;
    }

    // Otherwise the country is playable when it neighbours any player-owned,
    // non-rebellious country.
    for (int c = 0; c < kCountryCount; c++) {
        if (owners[c] != playerOwner || happiness[c] >= kRebelHappiness) {
            continue;
        }
        for (int n = 0; n < 8; n++) {
            if (kNeighbours[c][n] == country) {
                return true;
            }
        }
    }

    return false;
}

int CountryEconomy::campaignDistance(int country) {
    if (country < 0 || country >= kCountryCount) {
        return -1;
    }

    int distance[kCountryCount];
    for (int i = 0; i < kCountryCount; i++) {
        distance[i] = -1;
    }

    int queue[kCountryCount];
    int head = 0;
    int tail = 0;
    distance[kStartCountry] = 0;
    queue[tail++] = kStartCountry;

    while (head < tail) {
        int c = queue[head++];
        for (int n = 0; n < 8; n++) {
            int neighbour = kNeighbours[c][n];
            if (neighbour < 0 || neighbour >= kCountryCount || distance[neighbour] != -1) {
                continue;
            }
            distance[neighbour] = distance[c] + 1;
            queue[tail++] = neighbour;
        }
    }

    return distance[country];
}

int CountryEconomy::taxRevenue(int population, int taxRate) {
    if (population < 0) {
        population = 0;
    }
    if (taxRate < 0) {
        taxRate = 0;
    }
    // Original GetRevenueFromCity: (pop / 1'000'000) * 14 * tax / 10.
    long long amount = static_cast<long long>(population / 1000000) * 14 * taxRate / 10;
    return static_cast<int>(amount);
}

int CountryEconomy::adjustHappiness(int country, int happiness, int taxRate,
                                    const int8_t *owners, int8_t playerOwner) {
    if (country < 0 || country >= kCountryCount) {
        return happiness;
    }

    int h = happiness;

    // A player-owned country becomes unhappier for every neighbour owned by
    // another syndicate.
    if (owners != nullptr && owners[country] == playerOwner) {
        for (int i = 0; i < 8; i++) {
            int neighbour = kNeighbours[country][i];
            if (neighbour < 0 || neighbour >= kCountryCount) {
                continue;
            }
            if (owners[neighbour] != playerOwner) {
                h += 2;
            }
        }
    }

    // Tax-driven drift, then pull back toward the neutral value by 2.
    h += (taxRate - kNeutralHappiness) / 2;
    if (h > kNeutralHappiness) {
        h -= 2;
    } else if (h < kNeutralHappiness) {
        h += 2;
    }

    if (h < 0) {
        h = 0;
    } else if (h > kMaxHappiness) {
        h = kMaxHappiness;
    }

    return h;
}

int CountryEconomy::nextPopulation(int population, int random0To999) {
    return population + 500 - random0To999;
}

int CountryEconomy::initialOwner(uint32_t random0To6) {
    if (random0To6 > 6) {
        random0To6 %= 7;
    }
    return static_cast<int>(random0To6) + 1;
}

int CountryEconomy::initialPopulation(uint32_t random0To19) {
    if (random0To19 > 19) {
        random0To19 %= 20;
    }
    return (static_cast<int>(random0To19) + 40) * 1000000;
}

int CountryEconomy::statusFromHappiness(int happiness) {
    if (happiness < 0x2f) {
        return 5;  // very happy
    }
    if (happiness < 0x5f) {
        return 4;  // happy
    }
    if (happiness < 0xa0) {
        return 3;  // content
    }
    if (happiness < 0xd1) {
        return 2;  // unhappy
    }
    if (happiness < 0xfe) {
        return 1;  // discontent
    }
    return 0;  // rebel
}

int CountryEconomy::countOwned(const int8_t *owners, int8_t owner) {
    int count = 0;
    for (int i = 0; i < kCountryCount; i++) {
        if (owners[i] == owner) {
            count++;
        }
    }
    return count;
}

int CountryEconomy::nthOwned(const int8_t *owners, int8_t owner, int n) {
    int index = kCountryCount - 1;
    while (n > 0) {
        index = (index + 1) % kCountryCount;
        if (owners[index] == owner) {
            n--;
        }
    }
    return index;
}

int CountryEconomy::computerPlaysMap(int8_t *owners, int8_t playerOwner) {
    return computerPlaysMap(owners, playerOwner, &fs_utl::Random::nextU);
}

int CountryEconomy::computerPlaysMap(int8_t *owners, int8_t playerOwner,
                                     RandomDraw random) {
    if (owners == nullptr || random == nullptr) {
        return 0;
    }

    int captures = 0;
    for (int slot = 0; slot <= 7; slot++) {
        if (slot == playerOwner) {
            continue;
        }

        int owned = countOwned(owners, static_cast<int8_t>(slot));
        if (owned == 0) {
            continue;
        }
        if (owned == kCountryCount) {
            // The original jumps straight to the function exit here.
            return captures;
        }

        int pick = (owned == 1)
                       ? 1
                       : static_cast<int>(random(static_cast<uint32_t>(owned - 1))) + 1;
        int state = nthOwned(owners, static_cast<int8_t>(slot), pick);

        for (int cl = 0; cl < 8; cl++) {
            int neighbour = kNeighbours[state][cl];
            if (neighbour < 0) {
                continue;
            }

            int8_t owner = owners[neighbour];
            if (owner == slot) {
                continue;
            }

            // The first country of another syndicate ends this slot's day:
            // no capture attempt against the player, and a failed roll stops
            // the scan instead of trying the next neighbour.
            if (owner == playerOwner) {
                break;
            }
            if (random(100) >= 50) {
                break;
            }

            owners[neighbour] = static_cast<int8_t>(slot);
            captures++;
            break;
        }
    }

    return captures;
}

int CountryEconomy::takeoverHappiness(int happiness, bool playerOwned) {
    if (happiness == kMaxHappiness && playerOwned) {
        return 0xaa;
    }
    return 0;
}

int CountryEconomy::persuasionReward(int personTypeBits) {
    if (personTypeBits & 0x1) {
        return 50;   // civilian
    }
    if (personTypeBits & 0x8) {
        return 150;  // guard
    }
    if (personTypeBits & 0x4) {
        return 150;  // police
    }
    if (personTypeBits & 0x10) {
        return 300;  // criminal
    }
    return 0;        // agent: recruited, no money
}

}  // namespace fs_knl
