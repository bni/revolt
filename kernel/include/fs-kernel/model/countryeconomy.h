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

#ifndef MODEL_COUNTRYECONOMY_H
#define MODEL_COUNTRYECONOMY_H

#include <cstdint>

namespace fs_knl {

/*!
 * Strategic (world-map) country economy formulas, ported from the original:
 *
 *  * `country_states` (0x5539c) — per-country happiness/owner/tax/population;
 *  * `AdjustStateHappiness` (0x18bd0) — daily happiness update;
 *  * `GetRevenueFromCity` (0x18cf0) — daily tax revenue;
 *  * the daily loop of `process_day` (0x18810);
 *  * the mission-result takeover of `level_finished` (0x37f80).
 *
 * The original stores happiness as a 0..255 "discontent" value: **lower is
 * happier**. The displayed status is a range of that value (see
 * `statusFromHappiness`). Owners are `0` for the player and `1..7` for the
 * enemy syndicates.
 */
class CountryEconomy {
public:
    //! Number of countries on the world map.
    static constexpr int kCountryCount = 50;
    //! Neutral happiness the daily update drifts towards.
    static constexpr int kNeutralHappiness = 30;
    //! Happiness upper bound used by the original takeover.
    static constexpr int kMaxHappiness = 255;

    /*!
     * Original `data_5b069` neighbour/conquest table (50 records of 8 bytes,
     * stored as neighbour index + 1, 0 = none). Here it is decoded to 0-based
     * indices with -1 for "no neighbour".
     *
     * Note: the original `AdjustStateHappiness` reads the raw 1-based value as
     * if it were a 0-based owner index (an off-by-one). The port uses the
     * intended neighbour; the quirk is recorded in
     * `re/docs/12-fidelity-inventory.md`.
     */
    static const int8_t kNeighbours[kCountryCount][8];

    /*!
     * Index of the country whose `data_5b071` byte is `1` (West Europe). The
     * original `can_i_play_this_city` returns true for it unconditionally (as
     * long as the player does not already own it in a peaceful state).
     */
    static constexpr int kStartCountry = 9;

    //! Happiness at which a country counts as rebellious (port display
    //! threshold, see `statusFromHappiness`).
    static constexpr int kRebelHappiness = 0xfe;

    /*!
     * Original `can_i_play_this_city` (0x28d60): the only world-map
     * playability gate. A country is playable when:
     *  - the `cheat_worldmap` cheat is active; otherwise
     *  - a player-owned, non-rebellious country is never playable (you cannot
     *    replay a mission you already won); otherwise
     *  - it is West Europe (`kStartCountry`); or
     *  - it is itself rebellious; or
     *  - it neighbours any player-owned, non-rebellious country.
     *
     * Nothing is stored: the result is re-derived from ownership and happiness
     * every time it is needed.
     * \param country The country index (0..49)
     * \param owners Owner of every country (0 = player, 1..7 = enemy)
     * \param happiness Mood of every country (lower is happier, 0xfe+ rebel)
     * \param playerOwner The owner value that identifies the player (0)
     * \param cheatWorldmap True when the world-map cheat is active
     */
    static bool canPlayCity(int country, const int8_t *owners,
                            const int *happiness, int8_t playerOwner,
                            bool cheatWorldmap);

    /*!
     * Shortest number of conquests needed to open `country`, following the
     * neighbour lists the way `canPlayCity` does (a country becomes reachable
     * when a player-owned country lists it, then expands through its own
     * list). West Europe is 0. Returns -1 when the country is invalid or
     * unreachable. This is the campaign-progression proxy used by the
     * mission-loadout cheat: it needs no state and follows the real R14 graph.
     */
    static int campaignDistance(int country);

    /*!
     * Original `GetRevenueFromCity` daily revenue:
     * `(population / 1'000'000) * 14 * taxRate / 10`.
     * \param population The country population
     * \param taxRate The tax rate applied for the day (0..100)
     */
    static int taxRevenue(int population, int taxRate);

    /*!
     * Original `AdjustStateHappiness`:
     *  - a player-owned country gains +2 happiness (i.e. becomes unhappier) for
     *    every neighbour owned by another syndicate;
     *  - then `(taxRate - 30) / 2` is added and the value is pulled back toward
     *    30 by 2;
     *  - finally clamped to [0, 255].
     * \param country The country index
     * \param happiness The current happiness (lower is happier)
     * \param taxRate The currently applied tax
     * \param owners Owner of every country (0 = player)
     * \param playerOwner The owner value that identifies the player
     */
    static int adjustHappiness(int country, int happiness, int taxRate,
                               const int8_t *owners, int8_t playerOwner);

    /*!
     * Original daily population step: the population changes by
     * `500 - random(1000)` (i.e. a value in [-499, +500]).
     * \param population The current population
     * \param random0To999 A `random(1000)` draw in [0, 1000)
     */
    static int nextPopulation(int population, int random0To999);

    /*!
     * Original `set_default_player` (0x23880) new-game country owner:
     * `random(7) + 1`, i.e. uniform 1..7 with **no** balancing quota.
     * \param random0To6 A `random(7)` draw in [0, 7)
     * \return The original `country_states` owner (1..7, 0 is the player)
     */
    static int initialOwner(uint32_t random0To6);

    /*!
     * Original `set_default_player` new-game country population:
     * `(random(20) + 40) * 1'000'000`, i.e. 40..59 M.
     * \param random0To19 A `random(20)` draw in [0, 20)
     */
    static int initialPopulation(uint32_t random0To19);

    /*!
     * Maps the original happiness value to the port's `Status_Pop` ordering
     * (5 = very happy .. 0 = rebel), using the thresholds from the original
     * country panel (0x292f0 area): 0x2f/0x5f/0xa0/0xd1/0xfe.
     */
    static int statusFromHappiness(int happiness);

    //! Number of countries owned by `owner`.
    static int countOwned(const int8_t *owners, int8_t owner);
    //! The `n`-th country owned by `owner` (1-based, wrapping at kCountryCount).
    static int nthOwned(const int8_t *owners, int8_t owner, int n);

    //! Source of `random(bound)` draws (returns a value in [0, bound)).
    using RandomDraw = uint32_t (*)(uint32_t bound);

    /*!
     * Original `ComputerPlaysMap` (0x18d80): the daily enemy expansion.
     *
     * For every slot (0..7) except the player's:
     *  - if it owns no country the slot is skipped, and if it owns every
     *    country the whole pass stops;
     *  - one of its countries is picked at random (`random(owned-1)+1`);
     *  - that record's 8 `data_5b069` neighbours are walked in order. A
     *    neighbour owned by the same slot is skipped. The **first** neighbour
     *    owned by anybody else ends the scan: it is skipped too (no roll) when
     *    it belongs to the player, it ends the scan without capture when
     *    `random(100) >= 50`, and is captured otherwise. Either way the slot is
     *    done for the day.
     *
     * A syndicate therefore makes **at most one capture attempt per day**, and
     * a player-owned neighbour or a failed roll stops its expansion instead of
     * letting it try the next neighbour.
     *
     * The original also records the source country in
     * `next_mission_countries[slot]` (and 0xff otherwise); that array is only
     * consumed by `map_selection` to redraw map areas, which the port derives
     * from the owner array every frame, so it is not modelled here.
     *
     * \param owners Owner of every country (0 = player, 1..7 = enemies),
     *               mutated in place.
     * \param playerOwner The owner value that identifies the player (0).
     * \return The number of countries captured by all enemy syndicates.
     */
    static int computerPlaysMap(int8_t *owners, int8_t playerOwner);
    //! Same as above with an explicit RNG (for deterministic tests).
    static int computerPlaysMap(int8_t *owners, int8_t playerOwner,
                                RandomDraw random);

    /*!
     * Original `level_finished` mission-result takeover of one country:
     *  - if the country is already the player's and was rebellious (0xFF), its
     *    happiness becomes 0xAA, otherwise happiness = 0 and owner = player;
     *  - the tax rate and the planned tax are reset to 30.
     * \return The new happiness.
     */
    static int takeoverHappiness(int happiness, bool playerOwned);

    /*!
     * Original `transfer_people_into_player` (0x246d0) mission-end payout for a
     * persuaded ped, keyed by the original person type bits (`person[0x1c]`,
     * the same values as `PedInstance::PedType`):
     *  - civilian (0x1) pays 50;
     *  - guard (0x8) and police (0x4) pay 150;
     *  - criminal (0x10) pays 300;
     *  - agent (0x2) pays nothing (it is recruited into the team instead).
     * The bit tests are evaluated in the original order (1, 8, 4, 0x10, 2).
     * \param personTypeBits The `person[0x1c]` type bits
     * \return The money added to the player, 0 for an agent
     */
    static int persuasionReward(int personTypeBits);
};

}  // namespace fs_knl

#endif  // MODEL_COUNTRYECONOMY_H
