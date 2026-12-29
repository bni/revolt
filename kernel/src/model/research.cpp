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
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "fs-kernel/model/research.h"

namespace fs_knl {

int Research::researchCnt = 1;

/*! This is a list of multiplicator to compute current funding
 * based on the minimun funding.
 */
const short g_CoeffsFund[] = {1, 2, 4, 6, 10, 15, 30, 50, 75 , 100};

namespace {
//! Original `DoResearch` completion threshold (compared against 0x960).
constexpr int kCompletionPoints = 0x960;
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
    // The original gains (coeff+1)*10 points an hour and completes at 2400, so
    // at coeff 0 the research lasts at most 240 hours.
    points_ = 0;
    elapsedHours_ = 0;
    projectedHour_ = 240;

    // insert a first point in the progression list.
    ProgressPoint p;
    p.hours = 0;
    p.percentage = 0.0f;
    p.coeffId = 0;
    progressList_.push_back(p);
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
 * Appends a progression point (x = elapsed hours, y = completion percentage)
 * for the HUD graph.
 */
void Research::addProgressPoint() {
    ProgressPoint p;
    p.hours = (short) elapsedHours_;
    p.percentage = points_ * 100.0f / kCompletionPoints;
    p.coeffId = coeffInd_;

    // If the funding did not change, replace the last point so the segment
    // stays straight (same behaviour as the old FreeSynd graph).
    if (!progressList_.empty() && progressList_.back().coeffId == coeffInd_) {
        progressList_.pop_back();
    }
    progressList_.push_back(p);
}

/*!
 * Computes the projected completion hour from the accumulated points.
 */
void Research::updateProjection() {
    if (coeffInd_ != -1) {
        int remaining = kCompletionPoints - points_;
        if (remaining < 0) {
            remaining = 0;
        }
        int perHour = pointsPerHour();
        int hours = (perHour > 0) ? (remaining + perHour - 1) / perHour : 0;
        projectedHour_ = elapsedHours_ + hours;
    }
}

/*!
 * \return True if funding has changed.
 */
bool Research::incrFunding() {
    if (coeffInd_ < 9) {
        coeffInd_++;
        updateProjection();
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
        updateProjection();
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

        // `DoResearch` adds (coeff+1)*10 points and completes at 2400.
        points_ += perHour;
        elapsedHours_++;
        addProgressPoint();

        if (points_ >= kCompletionPoints) {
            status_ = FINISHED;
            break;
        }
    }

    updateProjection();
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

        // The original `debrief` adds 0x258 (600) points to the current
        // research when the searched weapon is discovered.
        points_ += kDiscoveryBonus;
        addProgressPoint();

        if (points_ >= kCompletionPoints) {
            status_ = FINISHED;
        } else {
            // research is not finished so update projected end
            updateProjection();
        }
    }
}

/*!
 * Saves Research structure to the given file.
 */
}