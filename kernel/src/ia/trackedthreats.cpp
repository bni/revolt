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

#include "fs-kernel/ia/trackedthreats.h"

#include <algorithm>

#include "fs-kernel/model/mission.h"
#include "fs-kernel/model/ped.h"

namespace fs_knl {

TrackedThreats::TrackedThreats() {}

void TrackedThreats::update([[maybe_unused]] uint32_t elapsed, Mission *pMission,
        PedInstance *pObserver) {
    threats_.clear();
    if (pObserver->isDead() || pObserver->isInVehicle()) {
        // A ped in a vehicle does not scan.
        return;
    }
    scan(pMission, pObserver);
}

bool TrackedThreats::contains(PedInstance *pPed) const {
    return std::find(threats_.begin(), threats_.end(), pPed) != threats_.end();
}

PedInstance *TrackedThreats::firstWithin(PedInstance *pObserver, int range) const {
    auto it = std::ranges::find_if(threats_, [pObserver, range](PedInstance *pPed) {
        return pObserver->isCloseTo(pPed, range);
    });
    return it == threats_.end() ? nullptr : *it;
}

PedInstance *TrackedThreats::nearest(PedInstance *pObserver) const {
    PedInstance *pNearest = nullptr;
    double nearestDistance = 0.0;
    for (PedInstance *pThreat : threats_) {
        double distance = pObserver->distanceToPosition(WorldPoint(pThreat->position()));
        if (pNearest == nullptr || distance < nearestDistance) {
            pNearest = pThreat;
            nearestDistance = distance;
        }
    }
    return pNearest;
}

void TrackedThreats::scan(Mission *pMission, PedInstance *pObserver) {
    // func_318fe (0x318fe) builds its candidate list from the people within
    // 0xe00 (3584) units: `if rdist >= 0xe00: skip`, *before* the
    // Perception-scaled range test. Only the agent sensor caps its candidates;
    // the guard arc (agent_check_arc_for_enemy 0x316d0) scans to its full range.
    constexpr int kIntelCandidateRange = 0xe00;
    int detectionRange = pObserver->getDetectionRange();
    if (pObserver->type() == PedInstance::kPedTypeAgent) {
        detectionRange = std::min(detectionRange, kIntelCandidateRange);
    }

    // person_intel walks the global `data_60674` list built by `person_danger`
    // at the end of the previous tick (the original's one-tick lag). Each entry
    // is re-filtered live: `isThreat` ports the class/group rule plus
    // `func_318fe`'s per-observer rule, and drops a ped persuaded after the
    // list was built (`person[0x20] != 0`).
    for (size_t i = 0; i < pMission->numDangerousPeds(); ++i) {
        PedInstance *pPed = pMission->dangerEntry(i).pPed;
        if (pPed != pObserver && pObserver->isThreat(pPed)
                && pObserver->isCloseTo(pPed, detectionRange)
                && pMission->isLineOfSightClear(pObserver, pPed, detectionRange)) {
            threats_.push_back(pPed);
        }
    }

    std::ranges::stable_sort(threats_, {}, [pObserver](PedInstance *pPed) {
        return pObserver->distanceToPosition(WorldPoint(pPed->position()));
    });
}

}
