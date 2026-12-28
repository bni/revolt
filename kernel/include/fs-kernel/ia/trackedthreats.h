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

#ifndef IA_TRACKEDTHREATS_H_
#define IA_TRACKEDTHREATS_H_

#include <cstdint>
#include <vector>

namespace fs_knl {
class Mission;
class PedInstance;

/*!
 * @brief The threats a ped can see, nearest first.
 *
 * This is the port's per-observer view of the original `person_intel` sensor
 * (0x31830) -> `func_318fe`. The candidate source is the **global**
 * `data_60674` list built by `person_danger` (0x31df0) at the end of the
 * previous tick (`Mission::dangerList_`), so a ped that only just became
 * dangerous is seen one tick later, exactly as in the original. The list also
 * re-checks the candidate's live state (a ped persuaded after the list was
 * built is dropped at once), matching `func_318fe`'s `person[0x20] != 0` test.
 *
 * The list is sorted from nearest to farthest and holds every visible threat
 * (the original has no per-agent scan interval nor threat limit). The target is
 * the first entry (`person[0x2a]`), set by the state handlers.
 */
class TrackedThreats {
public:
    TrackedThreats();

    /*!
     * @brief Rebuilds the visible-threat list from the global dangerous-ped
     * list. A dead ped or a ped in a vehicle tracks no threat.
     * @param elapsed Unused (the original `person_intel` runs every tick)
     * @param pMission Mission where the dangerous peds are looked for
     * @param pObserver The ped that tracks the threats
     */
    void update(uint32_t elapsed, Mission *pMission, PedInstance *pObserver);

    /*!
     * @brief Tells whether the given ped is tracked.
     * @param pPed The ped to look for
     * @return true if pPed is one of the tracked threats
     */
    bool contains(PedInstance *pPed) const;

    /*!
     * @brief Tells whether no threat is tracked.
     * @return true if the list is empty
     */
    bool isEmpty() const { return threats_.empty(); }

    /*!
     * @brief Returns the number of tracked threats.
     * @return The size of the list
     */
    size_t size() const { return threats_.size(); }

    /*!
     * @brief Returns the first of the tracked threats, the nearest.
     * @return The first threat, or nullptr if no threat is tracked
     */
    PedInstance *first() const { return threats_.empty() ? nullptr : threats_.front(); }

    /*!
     * @brief Returns the first of the tracked threats within the given range of the observer.
     * @param pObserver The ped that tracks the threats
     * @param range The range around the observer
     * @return The first threat within range, or nullptr if there is none
     */
    PedInstance *firstWithin(PedInstance *pObserver, int range) const;

    /*!
     * @brief Returns the tracked threat nearest to the observer.
     * @param pObserver The ped that tracks the threats
     * @return The nearest threat, or nullptr if no threat is tracked
     */
    PedInstance *nearest(PedInstance *pObserver) const;

private:
    //! Rebuilds the list from the previous tick's dangerous-ped list
    void scan(Mission *pMission, PedInstance *pObserver);

    //! The tracked threats, nearest first
    std::vector<PedInstance *> threats_;
};

}

#endif // IA_TRACKEDTHREATS_H_
