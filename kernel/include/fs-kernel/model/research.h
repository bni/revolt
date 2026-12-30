/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2011, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2011  Joey Parrish  <joey.parrish@gmail.com>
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
#ifndef RESEARCH_H
#define RESEARCH_H

#include <cstdint>
#include <string>
#include <fstream>

#include "fs-kernel/model/weapon.h"
#include "fs-kernel/model/mod.h"

namespace fs_knl {
/*!
 * Represents a research on a specific field.
 *
 * The progression is stored exactly like the original `data_5559d` table
 * (`DoResearch` 0x35e20): a 10×24 grid of cumulative point values, filled
 * row-major. The first empty cell holds `previous cell + (coeff+1)*10` and the
 * research completes when the newly filled cell reaches 0x960 (2400).
 */
class Research {
public:
    enum EResType {
        EQUIPS = 0,
        MODS = 1
    };

    enum EResStatus {
        NOT_STARTED = 0,
        STARTED = 1,
        SUSPENDED = 2,
        FINISHED = 3
    };

    //! Original `data_5559d` grid dimensions.
    static constexpr int kGridRows = 10;
    static constexpr int kGridCols = 24;
    static constexpr int kGridCells = kGridRows * kGridCols;
    //! Original `DoResearch` completion threshold (compared against 0x960).
    static constexpr int kCompletionPoints = 0x960;

    Research(Weapon::WeaponType wType, std::string name, int min, Weapon::WeaponType nextWeapon);
    Research(Mod::EModType mType, Mod::EModVersion ver, std::string name, int min);
    ~Research() = default;

    int getId() { return id_; }
    EResType getType() { return type_; }
    std::string getName() { return name_; }
    int getMinFunding() { return minFunding_; }
    int getMaxFunding() { return minFunding_ * 100; }
    int getCurrFunding();
    //! Returns the current status
    EResStatus getStatus() { return status_; }

    //! Weapon researched
    Weapon::WeaponType getSearchWeapon() { return weapon_; }
    //! Nex research on weapon
    Weapon::WeaponType getNextWeaponRes() { return nextWeapon_; }
    //! Mod research type
    Mod::EModType getSearchModType() { return modType_; }
    //! Mod research version
    Mod::EModVersion getSearchModVersion() { return modVersion_; }

    bool incrFunding();
    bool decrFunding();
    //!Starts the research
    void start() { status_ = STARTED; }
    //!Suspends the research
    void suspend() { status_ = SUSPENDED; }

    //! Original `data_5559d` cell (row-major cumulative progress).
    uint16_t gridCell(int index) { return grid_[index]; }
    //! Index of the first empty grid cell (== number of filled cells).
    int filledCells();
    //! Accumulated research points (last non-zero grid cell; completion 2400)
    int getPoints() { return points_; }
    //! Funding coefficient (`data_55597`), -1 when funding is off.
    int getCoeffIndex() { return coeffInd_; }
    //! Points gained per full game hour at the current funding
    int pointsPerHour();
    /*!
     * Advances the research by the given number of whole game hours, spending
     * at most `budget`. Returns the money spent. Mirrors the original
     * `DoResearch` (0x35e20), which `process_day` calls once per game hour
     * (the `data_5e4a0 / 42` counter): hourly cost = minFunding *
     * data_5b95c[coeff], hourly progress = (coeff+1)*10 points, completion at
     * 0x960 (2400).
     */
    int updateProgression(int hours, int budget);
    //! Boost research with an existing weapon (original `debrief` +0x258)
    void improve(Weapon *pWeapon);
    /*!
     * Restores the progress from an original savegame blob: the funding
     * coefficient (`data_55597`) and the `data_5559d` grid. The research is
     * marked STARTED.
     */
    void restoreFromSave(int coeff, const uint16_t *cells);

protected:
    void init(std::string name, int min);

    /*! A counter to have unique IDs.*/
    static int researchCnt;
    /*! Id of the research.*/
    int id_;
    /*! Type of research.*/
    EResType type_;
    /*! If research is on weapon, then this field is set.*/
    Weapon::WeaponType weapon_;
    /*! If research is on weapon, then this field is set.*/
    Weapon::WeaponType nextWeapon_;
    /*! If research is on mod, then this field is set.*/
    Mod::EModType modType_;
    /*! If research is on mod, then this field is set.*/
    Mod::EModVersion modVersion_;
    /*! Name of the research.*/
    std::string name_;
    /*! Minimum amount of funding.*/
    int minFunding_;
    /*! Current funding.*/
    int currFunding_;
    /*! True is search has started.*/
    EResStatus status_;
    /*! Index of the multiplicator coeff for funding and progression.*/
    short coeffInd_;
    /*! Accumulated research points (last non-zero grid cell).*/
    int points_;
    /*! Original `data_5559d` 10x24 cumulative grid (row-major).*/
    uint16_t grid_[kGridCells];
};

/**
 * This event is sent when a research has come to an end.
 */
struct ResearchEndEvent {
    //! The research that has ended
    Research *pResearch;
};

}
#endif //RESEARCH_H
