/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2011, 2025  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2011  Joey Parrish  <joey.parrish@gmail.com>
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

#include "fs-kernel/mgr/researchmanager.h"

#include "fs-utils/log/log.h"
#include "fs-engine/appcontext.h"
#include "fs-engine/events/event.h"

namespace fs_knl {

namespace {
/*!
 * One weapon research entry. These values used to live in the FreeSynd
 * `data/ref/research.dat` configuration file; they are now embedded here so
 * the file is no longer shipped (same move as D6 for `weapons.dat`).
 */
struct WeaponResearchDefinition {
    Weapon::WeaponType weapon;
    const char *nameKey;
    int minFund;
    Weapon::WeaponType nextWeapon;
};

/*!
 * Embedded original weapon research table. `minFund` is the per-hour base
 * funding (`weapons[idx]+0xd`) and `nextWeapon` the chain target
 * (`weapons[idx]+0x1f3`). `process_day` calls `DoResearch` once per game hour,
 * which charges `minFund * data_5b95c[coeff]` per hour.
 */
const WeaponResearchDefinition kWeaponResearchDefinitions[] = {
    {Weapon::Uzi,          "RESEARCH_AUTOMATIC",    4, Weapon::Minigun},
    {Weapon::Minigun,      "RESEARCH_AUTOMATIC",   83, Weapon::Unknown},
    {Weapon::Laser,        "RESEARCH_HEAVY",      333, Weapon::GaussGun},
    {Weapon::GaussGun,     "RESEARCH_HEAVY",      625, Weapon::Unknown},
    {Weapon::Flamer,       "RESEARCH_ASSAULT",     10, Weapon::LongRange},
    {Weapon::LongRange,    "RESEARCH_ASSAULT",      6, Weapon::TimeBomb},
    {Weapon::TimeBomb,     "RESEARCH_ASSAULT",    375, Weapon::Unknown},
    {Weapon::AccessCard,   "RESEARCH_MISC",        83, Weapon::EnergyShield},
    {Weapon::EnergyShield, "RESEARCH_MISC",       125, Weapon::Unknown},
};

/*!
 * One mod research entry (embedded `res.mod.*` table).
 */
struct ModResearchDefinition {
    Mod::EModType modType;
    Mod::EModVersion version;
    const char *nameKey;
    int minFund;
};

//! Embedded original mod research table (`cybmods+6` per-hour minFund).
const ModResearchDefinition kModResearchDefinitions[] = {
    {Mod::MOD_LEGS,  Mod::MOD_V2, "MOD_LEGS_V2",   185},
    {Mod::MOD_LEGS,  Mod::MOD_V3, "MOD_LEGS_V3",   370},
    {Mod::MOD_ARMS,  Mod::MOD_V2, "MOD_ARMS_V2",   185},
    {Mod::MOD_ARMS,  Mod::MOD_V3, "MOD_ARMS_V3",   370},
    {Mod::MOD_CHEST, Mod::MOD_V2, "MOD_CHEST_V2",  250},
    {Mod::MOD_CHEST, Mod::MOD_V3, "MOD_CHEST_V3",  500},
    {Mod::MOD_HEART, Mod::MOD_V2, "MOD_HEART_V2",  145},
    {Mod::MOD_HEART, Mod::MOD_V3, "MOD_HEART_V3",  290},
    {Mod::MOD_EYES,  Mod::MOD_V2, "MOD_EYES_V2",   145},
    {Mod::MOD_EYES,  Mod::MOD_V3, "MOD_EYES_V3",   290},
    {Mod::MOD_BRAIN, Mod::MOD_V2, "MOD_BRAIN_V2",  145},
    {Mod::MOD_BRAIN, Mod::MOD_V3, "MOD_BRAIN_V3",  290},
};
}  // namespace

ResearchManager::ResearchManager(WeaponManager *pWeaponManager, ModManager *pModManager) {
    pCurrResearch_ = nullptr;
    pWeaponManager_ = pWeaponManager;
    pModManager_ = pModManager;
}

ResearchManager::~ResearchManager() {
    LOG(Log::k_FLG_MEM, "ResearchManager", "~ResearchManager", ("Destruction..."))
    destroy();
}

void ResearchManager::destroy() {
    // Destroy researches on mods
    for (unsigned int i=0; i<availableModsSearch_.size(); i++) {
        Research *pRes = availableModsSearch_.get(i);
        delete pRes;
    }

    // Destroy researches on weapons
    for (unsigned int i=0; i<availableWeaponsSearch_.size(); i++) {
        Research *pRes = availableWeaponsSearch_.get(i);
        delete pRes;
    }

    availableModsSearch_.clear();
    availableWeaponsSearch_.clear();
    pCurrResearch_ = nullptr;
}

/*!
 * Builds a weapon research from the embedded definition table.
 * \param wt Weapon type to research
 * \return NULL if there is no research for that weapon
 */
Research *ResearchManager::loadResearch(Weapon::WeaponType wt) {
    const WeaponResearchDefinition *pDef = nullptr;
    for (const WeaponResearchDefinition &def : kWeaponResearchDefinitions) {
        if (def.weapon == wt) {
            pDef = &def;
            break;
        }
    }

    if (pDef == nullptr) {
        FSERR(Log::k_FLG_GAME, "ResearchManager", "loadResearch", ("No research defined for weapon %d", wt))
        return nullptr;
    }

    // Create new research
    auto pRes = new Research(wt, g_Ctx.getMessage(pDef->nameKey), pDef->minFund, pDef->nextWeapon);

    // Check if searched weapon has already been discovered
    Weapon *pW = pWeaponManager_->getWeapon(wt);
    if (pW && pW->wasSubmittedToSearch()) {
        pRes->improve(pW);
    }

    return pRes;
}

Research *ResearchManager::loadResearch(Mod::EModType mt, Mod::EModVersion version) {
    const ModResearchDefinition *pDef = nullptr;
    for (const ModResearchDefinition &def : kModResearchDefinitions) {
        if (def.modType == mt && def.version == version) {
            pDef = &def;
            break;
        }
    }

    if (pDef == nullptr) {
        FSERR(Log::k_FLG_GAME, "ResearchManager", "loadResearch", ("No research defined for mod %d, version %d", mt, version))
        return nullptr;
    }

    return new Research(mt, version, g_Ctx.getMessage(pDef->nameKey), pDef->minFund);
}

bool ResearchManager::reset() {
    destroy();

    Weapon::WeaponType defWeapons[] = {Weapon::Uzi, Weapon::Laser, Weapon::Flamer, Weapon::AccessCard};

    for (int i=0; i<4; i++) {
        Research *pRes = loadResearch(defWeapons[i]);
        if (pRes == nullptr) {
            return false;
        }
        availableWeaponsSearch_.add(pRes);
    }

    Mod::EModType defMods[] = {Mod::MOD_LEGS, Mod::MOD_ARMS, Mod::MOD_CHEST,Mod::MOD_HEART, Mod::MOD_EYES, Mod::MOD_BRAIN};
    for (int i=0; i<6; i++) {
        Research *pRes = loadResearch(defMods[i], Mod::MOD_V2);
        if (pRes == nullptr) {
            return false;
        }
        availableModsSearch_.add(pRes);
    }

    return true;
}

void ResearchManager::start(Research *pResearch) {
    // If there is already a running search => suspends it
    if (pCurrResearch_) {
        pCurrResearch_->suspend();
    }

    // Starts research
    pCurrResearch_ = pResearch;
    pCurrResearch_->start();
}

/*!
 * Terminate the given search and loads a new one if
 * the search has defined a next search.
 * Enables Weapon/Mod associated with that search.
 * \param pResearch The completed search.
 */
void ResearchManager::complete(Research *pResearch) {
    Research *pNextRes = nullptr;
    // Enable new weapon or mods
    if (pResearch->getType() == Research::EQUIPS) {
        pWeaponManager_->enableWeapon(pResearch->getSearchWeapon());
        // Loads next research
        if (pResearch->getNextWeaponRes() != Weapon::Unknown) {
            pNextRes = loadResearch(pResearch->getNextWeaponRes());
        }

    } else {
        pModManager_->enableMod(pResearch->getSearchModType(), pResearch->getSearchModVersion());
        // Loads next research
        if (pResearch->getSearchModVersion() == Mod::MOD_V2) {
            pNextRes = loadResearch(pResearch->getSearchModType(), Mod::MOD_V3);
        }
    }

    // There is a new research of the same field
    if (pNextRes) {
        // Replace with new search
        replaceSearch(pResearch, pNextRes);
    } else {
        // There's no more research for this category
        removeSearch(pResearch);
    }

    // alerts of change
    EventManager::fire<ResearchEndEvent>(pResearch);

    if (pResearch == pCurrResearch_) {
        pCurrResearch_ = nullptr;
    }

    delete pResearch;
}

/*!
 * Process all started research and returns the amount of money
 * corresponding those researches
 */
int ResearchManager::process(int hours, int moneyLeft) {
    int amount = 0;

    if (pCurrResearch_ && pCurrResearch_->getStatus() == Research::STARTED) {
            amount = pCurrResearch_->updateProgression(hours, moneyLeft);

            if (pCurrResearch_->getStatus() == Research::FINISHED) {
                complete(pCurrResearch_);
            }
        }

    return amount;
}

void ResearchManager::replaceSearch(Research *pOldSearch, Research *pNewSearch) {
    VectorModel < Research * > *pList =
        pOldSearch->getType() == Research::EQUIPS ? &availableWeaponsSearch_ : &availableModsSearch_;

    for (unsigned int i=0; i<pList->size(); i++) {
        if (pOldSearch->getId() == pList->get(i)->getId()) {
            pList->setAt(i, pNewSearch);
            return;
        }
    }
}

// There's no more research for this category
void ResearchManager::removeSearch(Research *pOldSearch) {
    VectorModel < Research * > *pList =
        pOldSearch->getType() == Research::EQUIPS ? &availableWeaponsSearch_ : &availableModsSearch_;

    for (unsigned int i=0; i<pList->size(); i++) {
        if (pOldSearch->getId() == pList->get(i)->getId()) {
            pList->remove(i);
            return;
        }
    }
}

/*!
 * Tells the ResearchManager that a unknown weapon has been collected during a mission.
 * The new weapon will accelerate given research.
 * \param pWeapon The newly discovered weapon
 * \return True if it's the first time that the weapon has been submitted
 */
bool ResearchManager::handleWeaponDiscovered(Weapon *pWeapon) {
    if (pWeapon && !pWeapon->wasSubmittedToSearch()) {
        // It's the first time the weapon is submitted
        pWeapon->submitToSearch();

        // The original `debrief` (0x18ff0) makes a discovered weapon
        // available immediately (it flips the research cost sign), whatever
        // the research state is.
        pWeaponManager_->enableWeapon(pWeapon->getType());

        // Only the *active* research gets the 0x258-point discovery bonus
        // (the original compares data_55596 with the weapon index).
        if (pCurrResearch_ && pCurrResearch_->getType() == Research::EQUIPS
                && pCurrResearch_->getSearchWeapon() == pWeapon->getType()) {
            pCurrResearch_->improve(pWeapon);

            // Find the element to refresh listeners or finalize the search.
            for (unsigned int i=0; i<availableWeaponsSearch_.size(); i++) {
                if (availableWeaponsSearch_.get(i) == pCurrResearch_) {
                    if (pCurrResearch_->getStatus() == Research::FINISHED) {
                        // Research is completed after bonus
                        complete(pCurrResearch_);
                    } else {
                        // Replace with the same element to refresh listeners
                        availableWeaponsSearch_.setAt(i, pCurrResearch_);
                    }
                    break;
                }
            }
        }

        return true;
    }

    return false;
}

void ResearchManager::cheatCompleteWeapon(Weapon::WeaponType wt) {
    for (unsigned int i = 0; i < availableWeaponsSearch_.size(); i++) {
        Research *pRes = availableWeaponsSearch_.get(i);
        if (pRes != nullptr && pRes->getType() == Research::EQUIPS &&
                pRes->getSearchWeapon() == wt) {
            complete(pRes);
            return;
        }
    }

    // The research is already past this step: just make sure the weapon is on.
    pWeaponManager_->enableWeapon(wt);
}

void ResearchManager::cheatCompleteMod(Mod::EModType mt, Mod::EModVersion ver) {
    for (unsigned int i = 0; i < availableModsSearch_.size(); i++) {
        Research *pRes = availableModsSearch_.get(i);
        if (pRes != nullptr && pRes->getType() == Research::MODS &&
                pRes->getSearchModType() == mt && pRes->getSearchModVersion() == ver) {
            complete(pRes);
            return;
        }
    }

    // The research is already past this step: just make sure the mod is on.
    pModManager_->enableMod(mt, ver);
}

bool ResearchManager::saveToFile(fs_utl::PortableFile &file) {
    // Search on mods
    file.write32(availableModsSearch_.size());

    for (unsigned int iMod=0; iMod < availableModsSearch_.size(); iMod++) {
        Research *pRes = availableModsSearch_.get(iMod);
        pRes->saveToFile(file);
    }

    // Search on weapons
    file.write32(availableWeaponsSearch_.size());

    for (unsigned int iWeap=0; iWeap < availableWeaponsSearch_.size(); iWeap++) {
        Research *pRes = availableWeaponsSearch_.get(iWeap);
        pRes->saveToFile(file);
    }

    // Write the current search
    file.write32(pCurrResearch_ ? pCurrResearch_->getId() : 0);

    return true;
}

bool ResearchManager::loadFromFile(fs_utl::PortableFile &infile, const fs_utl::FormatVersion& v) {
    // Destroy existing researchs
    destroy();

    // Research on mods
    unsigned int nbRes = infile.read32();
    for (unsigned int iRes=0; iRes<nbRes; iRes++) {
        Mod::EModType mt = Mod::Unknown;
        Mod::EModVersion mv = Mod::MOD_V1;
        int type = infile.read32();
        switch (type) {
            case 0: mt = Mod::MOD_LEGS;break;
            case 1: mt = Mod::MOD_ARMS;break;
            case 2: mt = Mod::MOD_CHEST;break;
            case 3: mt = Mod::MOD_HEART;break;
            case 4: mt = Mod::MOD_EYES;break;
            case 5: mt = Mod::MOD_BRAIN;break;
            default: mt = Mod::Unknown;
        }

        int ver = infile.read32();
        switch (ver) {
            case 0: mv = Mod::MOD_V1;break;
            case 1: mv = Mod::MOD_V2;break;
            case 2: mv = Mod::MOD_V3;break;
            default: mv = Mod::MOD_V1;
        }

        Research *pRes = loadResearch(mt, mv);
        if (pRes == nullptr) {
            return false;
        }
        pRes->loadFromFile(infile, Research::MODS, v);
        availableModsSearch_.add(pRes);
    }

    // Research on weapons
    nbRes = infile.read32();
    for (unsigned int iRes=0; iRes<nbRes; iRes++) {
        int type = infile.read32();
        Weapon::WeaponType wt = Weapon::Unknown;
        switch (type) {
            case Weapon::Persuadatron:
                wt = Weapon::Persuadatron;
                break;
            case Weapon::Pistol:
                wt = Weapon::Pistol;
                break;
            case Weapon::GaussGun:
                wt = Weapon::GaussGun;
                break;
            case Weapon::Shotgun:
                wt = Weapon::Shotgun;
                break;
            case Weapon::Uzi:
                wt = Weapon::Uzi;
                break;
            case Weapon::Minigun:
                wt = Weapon::Minigun;
                break;
            case Weapon::Laser:
                wt = Weapon::Laser;
                break;
            case Weapon::Flamer:
                wt = Weapon::Flamer;
                break;
            case Weapon::LongRange:
                wt = Weapon::LongRange;
                break;
            case Weapon::Scanner:
                wt = Weapon::Scanner;
                break;
            case Weapon::MediKit:
                wt = Weapon::MediKit;
                break;
            case Weapon::TimeBomb:
                wt = Weapon::TimeBomb;
                break;
            case Weapon::AccessCard:
                wt = Weapon::AccessCard;
                break;
            case Weapon::EnergyShield:
                wt = Weapon::EnergyShield;
                break;
            default:
                wt = Weapon::Unknown;
        }

        Research *pRes = loadResearch(wt);
        if (pRes == nullptr) {
            return false;
        }
        pRes->loadFromFile(infile, Research::EQUIPS, v);
        availableWeaponsSearch_.add(pRes);
    }

    int id = infile.read32();
    if (id != 0) {
        for (unsigned int i=0; i<availableModsSearch_.size(); i++) {
            Research *pRes = availableModsSearch_.get(i);
            if (pRes && pRes->getId() == id) {
                pCurrResearch_ = pRes;
                return true;
            }
        }

        for (unsigned int i=0; i<availableWeaponsSearch_.size(); i++) {
            Research *pRes = availableWeaponsSearch_.get(i);
            if (pRes && pRes->getId() == id) {
                pCurrResearch_ = pRes;
                return true;
            }
        }
    }

    return true;
}

}
