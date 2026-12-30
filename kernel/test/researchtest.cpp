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

#include <cstring>

#include "fs-kernel/mgr/researchmanager.h"
#include "fs-kernel/mgr/weaponmanager.h"
#include "fs-kernel/mgr/modmanager.h"
#include "fs-kernel/model/research.h"
#include "fs-kernel/model/time.h"
#include "fs-engine/appcontext.h"

#include "testcase.h"

using namespace fs_knl;

/*
 * Research follows the original `DoResearch` (0x35e20) model: the hourly cost
 * is `minFund * data_5b95c[coeff]`, the hourly progress is `(coeff + 1) * 10`
 * points, and the target completes at 0x960 (2400) points. `process_day`
 * (0x18810) calls it once per game hour, so `minFund` is the original hourly
 * value.
 */
TEST_CASE( "Research point and cost model", "[kernel][research]" ) {
    fs_eng::AppContext appCtx;

    Research res(Weapon::Uzi, "RESEARCH_AUTOMATIC", 4, Weapon::Minigun);
    REQUIRE( res.getMinFunding() == 4 );
    REQUIRE( res.getMaxFunding() == 400 );
    REQUIRE( res.getPoints() == 0 );

    SECTION( "at coeff 0 an hour costs minFund and gives 10 points" ) {
        res.start();
        REQUIRE( res.getCurrFunding() == 4 );

        int spent = res.updateProgression(10, 1000);
        REQUIRE( spent == 40 );
        REQUIRE( res.getPoints() == 100 );
    }

    SECTION( "funding coefficient scales cost and points" ) {
        res.start();
        for (int i = 0; i < 9; i++) {
            REQUIRE( res.incrFunding() );
        }
        REQUIRE( res.getCurrFunding() == 400 );

        int spent = res.updateProgression(1, 1000);
        REQUIRE( spent == 400 );
        REQUIRE( res.getPoints() == 100 );
    }

    SECTION( "an unaffordable hour does not progress" ) {
        res.start();
        int spent = res.updateProgression(1, 3);
        REQUIRE( spent == 0 );
        REQUIRE( res.getPoints() == 0 );
    }

    SECTION( "funding can be turned off and back on" ) {
        res.start();
        REQUIRE( res.decrFunding() );
        REQUIRE( res.getCurrFunding() == 0 );
        REQUIRE( res.updateProgression(1, 1000) == 0 );
        REQUIRE( res.incrFunding() );
        REQUIRE( res.getCurrFunding() == 4 );
    }

    SECTION( "research completes at 2400 points" ) {
        res.start();
        for (int i = 0; i < 9; i++) {
            res.incrFunding();
        }
        // 24 hours * 100 points = 2400 points; 24 hours * 400 = 9600 money.
        int spent = res.updateProgression(24, 100000);
        REQUIRE( spent == 9600 );
        REQUIRE( res.getPoints() == 2400 );
        REQUIRE( res.getStatus() == Research::FINISHED );
    }

    SECTION( "one day of research is GameTime::kNbHourInDay hourly steps" ) {
        // `process_day` (0x18810) calls `DoResearch` on every game hour, so a
        // day is 24 hourly steps, not one daily step.
        res.start();
        for (int i = 0; i < 9; i++) {
            res.incrFunding();
        }
        int spent = res.updateProgression(GameTime::kNbHourInDay, 100000);
        REQUIRE( spent == 400 * GameTime::kNbHourInDay );
        REQUIRE( res.getPoints() == 100 * GameTime::kNbHourInDay );
        REQUIRE( res.getPoints() == 2400 );
    }

    SECTION( "discovering the searched weapon adds 600 points" ) {
        res.start();
        Weapon uzi(Weapon::Uzi);
        res.improve(&uzi);
        REQUIRE( res.getPoints() == 600 );
        REQUIRE( res.getStatus() != Research::FINISHED );

        res.improve(&uzi);
        REQUIRE( res.getPoints() == 1200 );
    }
}

/*
 * The embedded target tables replace the deleted `data/ref/research.dat` and
 * carry the original hourly values.
 */
TEST_CASE( "Research definitions are embedded", "[kernel][research]" ) {
    fs_eng::AppContext appCtx;
    WeaponManager weaponMgr;
    weaponMgr.reset();
    ModManager modMgr;

    ResearchManager researchMgr(&weaponMgr, &modMgr);
    REQUIRE( researchMgr.reset() );

    auto findWeaponResearch = [&](Weapon::WeaponType wt) -> Research * {
        SequenceModel *pWeapons = researchMgr.getAvailableWeaponsSearch();
        for (unsigned int i = 0; i < pWeapons->size(); i++) {
            Research *pRes = static_cast<Research *>(pWeapons->getElement(i));
            if (pRes->getSearchWeapon() == wt) {
                return pRes;
            }
        }
        return nullptr;
    };

    auto findModResearch = [&](Mod::EModType mt, Mod::EModVersion ver) -> Research * {
        SequenceModel *pMods = researchMgr.getAvailableModsSearch();
        for (unsigned int i = 0; i < pMods->size(); i++) {
            Research *pRes = static_cast<Research *>(pMods->getElement(i));
            if (pRes->getSearchModType() == mt && pRes->getSearchModVersion() == ver) {
                return pRes;
            }
        }
        return nullptr;
    };

    SECTION( "weapon field searches" ) {
        SequenceModel *pWeapons = researchMgr.getAvailableWeaponsSearch();
        REQUIRE( pWeapons->size() == 4 );

        Research *pUzi = static_cast<Research *>(pWeapons->getElement(0));
        REQUIRE( pUzi->getSearchWeapon() == Weapon::Uzi );
        REQUIRE( pUzi->getMinFunding() == 4 );
        REQUIRE( pUzi->getNextWeaponRes() == Weapon::Minigun );

        Research *pLaser = static_cast<Research *>(pWeapons->getElement(1));
        REQUIRE( pLaser->getSearchWeapon() == Weapon::Laser );
        REQUIRE( pLaser->getMinFunding() == 333 );
        REQUIRE( pLaser->getNextWeaponRes() == Weapon::GaussGun );

        Research *pFlamer = static_cast<Research *>(pWeapons->getElement(2));
        REQUIRE( pFlamer->getSearchWeapon() == Weapon::Flamer );
        REQUIRE( pFlamer->getMinFunding() == 10 );
        REQUIRE( pFlamer->getNextWeaponRes() == Weapon::LongRange );

        Research *pCard = static_cast<Research *>(pWeapons->getElement(3));
        REQUIRE( pCard->getSearchWeapon() == Weapon::AccessCard );
        REQUIRE( pCard->getMinFunding() == 83 );
        REQUIRE( pCard->getNextWeaponRes() == Weapon::EnergyShield );
    }

    SECTION( "mod field searches" ) {
        SequenceModel *pMods = researchMgr.getAvailableModsSearch();
        REQUIRE( pMods->size() == 6 );

        const Mod::EModType expectedTypes[] = {Mod::MOD_LEGS, Mod::MOD_ARMS, Mod::MOD_CHEST,
            Mod::MOD_HEART, Mod::MOD_EYES, Mod::MOD_BRAIN};
        const int expectedFunds[] = {185, 185, 250, 145, 145, 145};

        for (unsigned int i = 0; i < 6; i++) {
            Research *pRes = static_cast<Research *>(pMods->getElement(i));
            REQUIRE( pRes->getSearchModType() == expectedTypes[i] );
            REQUIRE( pRes->getSearchModVersion() == Mod::MOD_V2 );
            REQUIRE( pRes->getMinFunding() == expectedFunds[i] );
        }
    }

    SECTION( "completing a research loads the next embedded weapon definition" ) {
        struct Step { Weapon::WeaponType root; Weapon::WeaponType next; int nextFund; };
        const Step steps[] = {
            {Weapon::Uzi, Weapon::Minigun, 83},
            {Weapon::Laser, Weapon::GaussGun, 625},
            {Weapon::Flamer, Weapon::LongRange, 6},
            {Weapon::AccessCard, Weapon::EnergyShield, 125},
        };

        for (const Step &step : steps) {
            REQUIRE( researchMgr.reset() );
            Research *pRoot = findWeaponResearch(step.root);
            REQUIRE( pRoot != nullptr );

            researchMgr.start(pRoot);
            researchMgr.process(1000, 1000000);

            // The completed field is replaced by its successor
            REQUIRE( findWeaponResearch(step.root) == nullptr );
            Research *pNext = findWeaponResearch(step.next);
            REQUIRE( pNext != nullptr );
            REQUIRE( pNext->getMinFunding() == step.nextFund );
        }
    }

    SECTION( "weapon chains can be followed to the end" ) {
        // Flamer -> LongRange -> TimeBomb (LongRange is only unlocked by the
        // previous step, so it cannot be a reset() root).
        REQUIRE( researchMgr.reset() );

        Research *pFlamer = findWeaponResearch(Weapon::Flamer);
        REQUIRE( pFlamer != nullptr );
        researchMgr.start(pFlamer);
        researchMgr.process(1000, 1000000);

        Research *pLongRange = findWeaponResearch(Weapon::LongRange);
        REQUIRE( pLongRange != nullptr );
        REQUIRE( pLongRange->getNextWeaponRes() == Weapon::TimeBomb );

        researchMgr.start(pLongRange);
        researchMgr.process(1000, 1000000);

        Research *pTimeBomb = findWeaponResearch(Weapon::TimeBomb);
        REQUIRE( pTimeBomb != nullptr );
        REQUIRE( pTimeBomb->getMinFunding() == 375 );
        REQUIRE( pTimeBomb->getNextWeaponRes() == Weapon::Unknown );
    }

    SECTION( "discovering a weapon enables it and boosts the active research" ) {
        // Gauss is not a starting weapon
        REQUIRE( weaponMgr.getAvailable(Weapon::GaussGun) == nullptr );

        Research *pUzi = findWeaponResearch(Weapon::Uzi);
        REQUIRE( pUzi != nullptr );
        researchMgr.start(pUzi);

        Weapon gauss(Weapon::GaussGun);
        REQUIRE( researchMgr.handleWeaponDiscovered(&gauss) );
        REQUIRE( weaponMgr.getAvailable(Weapon::GaussGun) != nullptr );
        // The active research is Uzi, so the Gauss discovery gets no bonus
        REQUIRE( pUzi->getPoints() == 0 );

        Weapon uzi(Weapon::Uzi);
        REQUIRE( researchMgr.handleWeaponDiscovered(&uzi) );
        REQUIRE( pUzi->getPoints() == 600 );
    }

    SECTION( "completing a mod research loads the V3 definition" ) {
        Research *pV2 = findModResearch(Mod::MOD_LEGS, Mod::MOD_V2);
        REQUIRE( pV2 != nullptr );
        REQUIRE( pV2->getMinFunding() == 185 );

        researchMgr.start(pV2);
        researchMgr.process(1000, 1000000);

        REQUIRE( findModResearch(Mod::MOD_LEGS, Mod::MOD_V2) == nullptr );
        Research *pV3 = findModResearch(Mod::MOD_LEGS, Mod::MOD_V3);
        REQUIRE( pV3 != nullptr );
        REQUIRE( pV3->getMinFunding() == 370 );
    }
}

/*
 * The dynamic mission-loadout cheat replays a research state by calling
 * `cheatCompleteWeapon`/`cheatCompleteMod`. These helpers must enable the
 * item and advance its chain, exactly like a real completion.
 */
TEST_CASE( "Research cheat helpers replay a chain", "[kernel][research]" ) {
    fs_eng::AppContext appCtx;
    WeaponManager weaponMgr;
    weaponMgr.reset();
    ModManager modMgr;
    modMgr.reset();

    ResearchManager researchMgr(&weaponMgr, &modMgr);
    REQUIRE( researchMgr.reset() );

    auto hasWeaponResearch = [&](Weapon::WeaponType wt) -> bool {
        SequenceModel *pWeapons = researchMgr.getAvailableWeaponsSearch();
        for (unsigned int i = 0; i < pWeapons->size(); i++) {
            Research *pRes = static_cast<Research *>(pWeapons->getElement(i));
            if (pRes->getSearchWeapon() == wt) {
                return true;
            }
        }
        return false;
    };

    auto hasModResearch = [&](Mod::EModType mt, Mod::EModVersion ver) -> bool {
        SequenceModel *pMods = researchMgr.getAvailableModsSearch();
        for (unsigned int i = 0; i < pMods->size(); i++) {
            Research *pRes = static_cast<Research *>(pMods->getElement(i));
            if (pRes->getSearchModType() == mt && pRes->getSearchModVersion() == ver) {
                return true;
            }
        }
        return false;
    };

    SECTION( "Uzi completion enables it and offers Minigun" ) {
        REQUIRE( weaponMgr.getAvailable(Weapon::Uzi) == nullptr );
        researchMgr.cheatCompleteWeapon(Weapon::Uzi);
        REQUIRE( weaponMgr.getAvailable(Weapon::Uzi) != nullptr );
        REQUIRE_FALSE( hasWeaponResearch(Weapon::Uzi) );
        REQUIRE( hasWeaponResearch(Weapon::Minigun) );
    }

    SECTION( "a whole weapon chain can be replayed in order" ) {
        researchMgr.cheatCompleteWeapon(Weapon::Flamer);
        researchMgr.cheatCompleteWeapon(Weapon::LongRange);
        REQUIRE( weaponMgr.getAvailable(Weapon::Flamer) != nullptr );
        REQUIRE( weaponMgr.getAvailable(Weapon::LongRange) != nullptr );
        REQUIRE_FALSE( hasWeaponResearch(Weapon::LongRange) );
        REQUIRE( hasWeaponResearch(Weapon::TimeBomb) );
    }

    SECTION( "a previously-completed weapon just stays enabled" ) {
        researchMgr.cheatCompleteWeapon(Weapon::Uzi);
        // Minigun is now the next research, but asking for Uzi again must not
        // create a duplicate or disable it.
        researchMgr.cheatCompleteWeapon(Weapon::Uzi);
        REQUIRE( weaponMgr.getAvailable(Weapon::Uzi) != nullptr );
    }

    SECTION( "mod V2 then V3" ) {
        REQUIRE_FALSE( hasModResearch(Mod::MOD_LEGS, Mod::MOD_V3) );
        researchMgr.cheatCompleteMod(Mod::MOD_LEGS, Mod::MOD_V2);
        REQUIRE( hasModResearch(Mod::MOD_LEGS, Mod::MOD_V3) );
        researchMgr.cheatCompleteMod(Mod::MOD_LEGS, Mod::MOD_V3);
        REQUIRE_FALSE( hasModResearch(Mod::MOD_LEGS, Mod::MOD_V3) );
    }
}

/*
 * Progression is stored in the original `data_5559d` grid: a 10x24 cumulative
 * sequence filled row-major, one cell per game hour (`DoResearch` is called
 * once per hour and fills exactly one cell), each cell holding the previous
 * cell + (coeff+1)*10, completing when a cell reaches 0x960.
 */
TEST_CASE( "Research stores the original data_5559d grid", "[kernel][research]" ) {
    fs_eng::AppContext appCtx;

    Research res(Weapon::Uzi, "RESEARCH_AUTOMATIC", 4, Weapon::Minigun);
    res.start();

    SECTION( "one cell per game hour, previous cell + delta" ) {
        res.updateProgression(3, 1000);
        REQUIRE( res.filledCells() == 3 );
        REQUIRE( res.gridCell(0) == 10 );
        REQUIRE( res.gridCell(1) == 20 );
        REQUIRE( res.gridCell(2) == 30 );
        REQUIRE( res.getPoints() == 30 );

        // The cell delta follows the funding coefficient.
        REQUIRE( res.incrFunding() );
        res.updateProgression(2, 1000);
        REQUIRE( res.filledCells() == 5 );
        REQUIRE( res.gridCell(3) == 50 );
        REQUIRE( res.gridCell(4) == 70 );
    }

    SECTION( "completion is checked on the newly filled cell" ) {
        for (int i = 0; i < 9; i++) {
            REQUIRE( res.incrFunding() );
        }
        res.updateProgression(24, 100000);
        REQUIRE( res.filledCells() == 24 );
        REQUIRE( res.gridCell(23) == Research::kCompletionPoints );
        REQUIRE( res.getStatus() == Research::FINISHED );
    }

    SECTION( "the discovery bonus appends the previous cell + 0x258" ) {
        res.updateProgression(2, 1000);
        Weapon uzi(Weapon::Uzi);
        res.improve(&uzi);
        REQUIRE( res.filledCells() == 3 );
        REQUIRE( res.gridCell(2) == 620 );
        REQUIRE( res.getPoints() == 620 );
    }

    SECTION( "restoreFromSave copies data_55597 and data_5559d" ) {
        uint16_t cells[Research::kGridCells];
        std::memset(cells, 0, sizeof(cells));
        cells[0] = 10;
        cells[1] = 20;
        cells[2] = 620;
        res.restoreFromSave(2, cells);
        REQUIRE( res.getPoints() == 620 );
        REQUIRE( res.filledCells() == 3 );
        REQUIRE( res.getCoeffIndex() == 2 );
        // data_5b95c[2] == 4 * minFund 4
        REQUIRE( res.getCurrFunding() == 16 );
        REQUIRE( res.getStatus() == Research::STARTED );
    }
}
