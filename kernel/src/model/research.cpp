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
    // The original gains (coeff+1)*10 points a day and completes at 2400, so
    // at coeff 0 the research lasts at most 240 days.
    points_ = 0;
    elapsedDays_ = 0;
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
 * Points gained per full day at the current funding coefficient.
 * Mirrors `DoResearch`: delta = (data_55597 + 1) * 10.
 */
int Research::pointsPerDay() {
    if (coeffInd_ < 0) {
        return 0;
    }
    return (coeffInd_ + 1) * 10;
}

/*!
 * Appends a progression point (x = elapsed days, y = completion percentage)
 * for the HUD graph.
 */
void Research::addProgressPoint() {
    ProgressPoint p;
    p.hours = (short) elapsedDays_;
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
 * Computes the projected completion day from the accumulated points.
 */
void Research::updateProjection() {
    if (coeffInd_ != -1) {
        int remaining = kCompletionPoints - points_;
        if (remaining < 0) {
            remaining = 0;
        }
        int perDay = pointsPerDay();
        int days = (perDay > 0) ? (remaining + perDay - 1) / perDay : 0;
        projectedHour_ = elapsedDays_ + days;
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

int Research::updateProgression(int days, int budget) {
    int cost = 0;
    if (coeffInd_ == -1 || status_ != STARTED) {
        return cost;
    }

    int perDay = pointsPerDay();
    for (int d = 0; d < days; d++) {
        // `DoResearch` spends minFunding * data_5b95c[coeff] per day.
        int dailyCost = getCurrFunding();
        if (dailyCost > budget - cost) {
            // Not enough money for another day: the original returns 3 and
            // retries the following day.
            break;
        }
        cost += dailyCost;

        // `DoResearch` adds (coeff+1)*10 points and completes at 2400.
        points_ += perDay;
        elapsedDays_++;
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
bool Research::saveToFile(fs_utl::PortableFile &file) {
    if (type_ == EQUIPS) {
        // Weapons specific infos
        file.write32(weapon_);
    } else {
        // Mods specific infos
        file.write32(modType_);
        file.write32(modVersion_);
    }

    // id
    file.write32(id_);

    // Research name : 15 characters max, nul-padded
    file.write_string(name_, 15);

    // Current funding
    file.write32(currFunding_);
    // Current status
    file.write32(status_);
    // Coeff index
    file.write16(coeffInd_);

    // Progression points
    file.write32(progressList_.size());

    for (auto it = progressList_.begin();
            it != progressList_.end(); ++it) {
        ProgressPoint pt = *it;
        file.write_float(pt.percentage);
        file.write16(pt.hours);
        file.write16(pt.coeffId);
    }

    return true;
}

bool Research::loadFromFile(fs_utl::PortableFile &infile, EResType type, const fs_utl::FormatVersion& v) {
    // id
    id_ = infile.read32();

    // name
    name_ = infile.read_string(15, true);

    // current funding
    currFunding_ = infile.read32();
    //Status
    int status = infile.read32();
    switch (status) {
        case 0: status_ = NOT_STARTED;break;
        case 1: status_ = STARTED;break;
        case 2: status_ = SUSPENDED;break;
        case 3: status_ = FINISHED;break;
    }
    // coeff index
    coeffInd_ = infile.read16();

    // Progression list
    // clear list before
    progressList_.clear();
    unsigned int nb = infile.read32();
    for (unsigned int i=0; i<nb; i++) {
        ProgressPoint pt;
        pt.percentage = infile.read_float();
        pt.hours = infile.read16();
        pt.coeffId = infile.read16();
        progressList_.push_back(pt);
    }

    // Rebuild the original point total from the last saved progression point.
    if (!progressList_.empty()) {
        elapsedDays_ = progressList_.back().hours;
        points_ = (int) (progressList_.back().percentage * kCompletionPoints / 100.0f + 0.5f);
    } else {
        elapsedDays_ = 0;
        points_ = 0;
    }

    // Compute projection
    updateProjection();

    return true;
}

}