/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2011  Joey Parrish  <joey.parrish@gmail.com>
 *   Copyright (C) 2011, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the 
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include <cstring>

#include "fs-kernel/model/research.h"

namespace fs_knl {

int Research::researchCnt = 1;

/*! This is a list of multiplicator to compute current funding
 * based on the minimun funding.
 */
const short g_CoeffsFund[] = {1, 2, 4, 6, 10, 15, 30, 50, 75 , 100};

namespace {
//! Original `debrief` discovery bonus (0x258 points, i.e. 25% of 2400).
constexpr int kDiscoveryBonus = 0x258;
}

Research::Research(Weapon::WeaponType wType, std::string name, int min, Weapon::WeaponType nextWeapon) {
    init(name, min);
    weapon_ = wType;
    type_ = EQUIPS;
    nextWeapon_ = nextWeapon;
}

Research::Research(Mod::EModType mType, Mod::EModVersion ver, std::string name, int min) {
    init(name, min);
    type_ = MODS;
    modType_ = mType;
    modVersion_ = ver;
}

void Research::init(std::string name, int min) {
    id_ = researchCnt++;
    weapon_ = Weapon::Unknown;
    modType_ = Mod::Unknown;
    modVersion_ = Mod::MOD_V1;
    name_ = name;
    minFunding_ = min;
    status_ = NOT_STARTED;
    currFunding_ = minFunding_;
    coeffInd_ = 0;
    points_ = 0;
    std::memset(grid_, 0, sizeof(grid_));
}

int Research::getCurrFunding() {
    if (coeffInd_ == -1) {
        return 0;
    } else {
        return g_CoeffsFund[coeffInd_] * minFunding_;
    }
}

/*!
 * Points gained per full game hour at the current funding coefficient.
 * Mirrors `DoResearch`: delta = (data_55597 + 1) * 10.
 */
int Research::pointsPerHour() {
    if (coeffInd_ < 0) {
        return 0;
    }
    return (coeffInd_ + 1) * 10;
}

/*!
 * Index of the first empty `data_5559d` cell (row-major scan, like
 * `DoResearch`); `kGridCells` when the grid is full.
 */
int Research::filledCells() {
    for (int i = 0; i < kGridCells; i++) {
        if (grid_[i] == 0) {
            return i;
        }
    }
    return kGridCells;
}

/*!
 * \return True if funding has changed.
 */
bool Research::incrFunding() {
    if (coeffInd_ < 9) {
        coeffInd_++;
        currFunding_ = minFunding_ * g_CoeffsFund[coeffInd_];
        return true;
    }

    return false;
}

/*!
 * \return True if funding has changed.
 */
bool Research::decrFunding() {
    if (coeffInd_ >= 0) {
        coeffInd_--;
        // Below 0 the original `func_358f1` pins the coefficient to -1 (no
        // funding), so there is no table entry to multiply.
        currFunding_ = (coeffInd_ < 0) ? 0 : minFunding_ * g_CoeffsFund[coeffInd_];
        return true;
    }

    return false;
}

int Research::updateProgression(int hours, int budget) {
    int cost = 0;
    if (coeffInd_ == -1 || status_ != STARTED) {
        return cost;
    }

    int perHour = pointsPerHour();
    for (int h = 0; h < hours; h++) {
        // `DoResearch` spends minFunding * data_5b95c[coeff] per game hour.
        int hourlyCost = getCurrFunding();
        if (hourlyCost > budget - cost) {
            // Not enough money for another hour: the original returns 3 and
            // retries the following hour.
            break;
        }
        cost += hourlyCost;

        // `DoResearch` fills the first empty `data_5559d` cell with the
        // previous cell (0 for the very first) + (coeff+1)*10.
        int idx = filledCells();
        if (idx < kGridCells) {
            uint16_t previous = (idx == 0) ? 0 : grid_[idx - 1];
            grid_[idx] = static_cast<uint16_t>(previous + perHour);
            points_ = grid_[idx];
        }

        if (points_ >= kCompletionPoints) {
            status_ = FINISHED;
            break;
        }
    }

    return cost;
}

/*!
 * Improving a research consists in adding 25% of progression
 * to the research. Plus, the name of the searched weapon is
 * now displayed instead of the field search.
 */
void Research::improve(Weapon *pWeapon) {
    if (type_ == EQUIPS) {
        name_.assign(pWeapon->getName());

        // The original `debrief` appends a new `data_5559d` cell holding the
        // previous value + 0x258 (600) when the searched weapon is discovered.
        int idx = filledCells();
        if (idx < kGridCells) {
            uint16_t previous = (idx == 0) ? 0 : grid_[idx - 1];
            grid_[idx] = static_cast<uint16_t>(previous + kDiscoveryBonus);
            points_ = grid_[idx];
        }

        if (points_ >= kCompletionPoints) {
            status_ = FINISHED;
        }
    }
}

/*!
 * Restores the progress from an original savegame blob (`data_55597` and the
 * `data_5559d` grid) and marks the research started.
 */
void Research::restoreFromSave(int coeff, const uint16_t *cells) {
    coeffInd_ = static_cast<short>(coeff);
    currFunding_ = getCurrFunding();
    std::memcpy(grid_, cells, sizeof(grid_));

    // `points` is the last non-zero cell.
    points_ = 0;
    for (int i = 0; i < kGridCells; i++) {
        if (grid_[i] == 0) {
            break;
        }
        points_ = grid_[i];
    }
    status_ = STARTED;
}

}
