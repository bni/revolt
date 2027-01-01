/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "core/gamecontroller.h"

#include <cstring>
#include <list>

#include "fs-utils/log/log.h"
#include "fs-utils/io/file.h"
#include "fs-utils/misc/random.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/model/ped.h"

#include "core/gamesession.h"

namespace {

using fs_knl::Mod;
using fs_knl::Weapon;

/*!
 * One era of the dynamic mission-loadout cheat.
 *
 * `unlocked` lists the weapons the player would already have researched by
 * that point in the campaign; `mods` is the version of each mod type (indexed
 * by `Mod::EModType`: legs, arms, chest, heart, eyes, brain); `equipped` is
 * the default weapon loadout.
 *
 * DRAFT for playtesting: see `re/docs/16-mission-loadout-cheat.md`. Tune the
 * tables there and mirror the result here.
 */
struct EraLoadout {
    const char *name;
    int funds;
    Weapon::WeaponType unlocked[16];
    Mod::EModVersion mods[6];
    Weapon::WeaponType equipped[8];
};

// Weapon lists are terminated by Weapon::Unknown.
const EraLoadout kEraLoadouts[] = {
    // Era 0 - West Europe: starting kit only.
    {
        "Recruit", 30000,
        {Weapon::Pistol, Weapon::Shotgun, Weapon::Scanner, Weapon::MediKit,
         Weapon::Persuadatron, Weapon::Unknown},
        {Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1},
        {Weapon::Pistol, Weapon::Unknown}
    },
    // Era 1 - Scandinavia, Central/Eastern Europe: first Uzi.
    {
        "Operative", 75000,
        {Weapon::Pistol, Weapon::Shotgun, Weapon::Uzi, Weapon::Scanner,
         Weapon::MediKit, Weapon::Persuadatron, Weapon::Unknown},
        {Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1, Mod::MOD_V1},
        {Weapon::Uzi, Weapon::MediKit, Weapon::Unknown}
    },
    // Era 2 - Ural/Siberia: Flamer and the first V2 mods.
    {
        "Field agent", 150000,
        {Weapon::Pistol, Weapon::Shotgun, Weapon::Uzi, Weapon::Flamer,
         Weapon::Scanner, Weapon::MediKit, Weapon::Persuadatron, Weapon::Unknown},
        {Mod::MOD_V2, Mod::MOD_V2, Mod::MOD_V1, Mod::MOD_V2, Mod::MOD_V2, Mod::MOD_V1},
        {Weapon::Uzi, Weapon::Shotgun, Weapon::MediKit, Weapon::Unknown}
    },
    // Era 3 - Asia: Minigun, LongRange, all V2 mods.
    {
        "Veteran", 300000,
        {Weapon::Pistol, Weapon::Shotgun, Weapon::Uzi, Weapon::Minigun,
         Weapon::Flamer, Weapon::LongRange, Weapon::Scanner, Weapon::MediKit,
         Weapon::Persuadatron, Weapon::Unknown},
        {Mod::MOD_V2, Mod::MOD_V2, Mod::MOD_V2, Mod::MOD_V2, Mod::MOD_V2, Mod::MOD_V2},
        {Weapon::Minigun, Weapon::Flamer, Weapon::MediKit, Weapon::Unknown}
    },
    // Era 4 - Americas/Africa: Laser, EnergyShield, TimeBomb and first V3 mods.
    {
        "Commander", 600000,
        {Weapon::Pistol, Weapon::Shotgun, Weapon::Uzi, Weapon::Minigun,
         Weapon::Flamer, Weapon::LongRange, Weapon::Laser, Weapon::TimeBomb,
         Weapon::EnergyShield, Weapon::AccessCard, Weapon::Scanner,
         Weapon::MediKit, Weapon::Persuadatron, Weapon::Unknown},
        {Mod::MOD_V3, Mod::MOD_V2, Mod::MOD_V2, Mod::MOD_V3, Mod::MOD_V2, Mod::MOD_V2},
        {Weapon::Minigun, Weapon::Laser, Weapon::EnergyShield, Weapon::MediKit,
         Weapon::Unknown}
    },
    // Era 5 - Endgame: Gauss gun and all V3 mods.
    {
        "Syndicate", 1000000,
        {Weapon::Pistol, Weapon::Shotgun, Weapon::Uzi, Weapon::Minigun,
         Weapon::Flamer, Weapon::LongRange, Weapon::Laser, Weapon::GaussGun,
         Weapon::TimeBomb, Weapon::EnergyShield, Weapon::AccessCard,
         Weapon::Scanner, Weapon::MediKit, Weapon::Persuadatron, Weapon::Unknown},
        {Mod::MOD_V3, Mod::MOD_V3, Mod::MOD_V3, Mod::MOD_V3, Mod::MOD_V3, Mod::MOD_V3},
        {Weapon::Minigun, Weapon::Laser, Weapon::GaussGun, Weapon::EnergyShield,
         Weapon::MediKit, Weapon::Unknown}
    }
};

constexpr int kEraCount = sizeof(kEraLoadouts) / sizeof(kEraLoadouts[0]);

/*!
 * The researchable weapons in chain order (a weapon is placed after its
 * prerequisite so `cheatCompleteWeapon` can walk the chain). Default weapons
 * (Pistol, Shotgun, Scanner, MediKit, Persuadatron) are not researchable.
 */
const Weapon::WeaponType kWeaponResearchOrder[] = {
    Weapon::Uzi, Weapon::Minigun,
    Weapon::Flamer, Weapon::LongRange, Weapon::TimeBomb,
    Weapon::Laser, Weapon::GaussGun,
    Weapon::AccessCard, Weapon::EnergyShield
};

//! True when the era's unlocked list contains the given weapon.
bool eraHasWeapon(const EraLoadout &era, Weapon::WeaponType wt) {
    for (int i = 0; i < 16 && era.unlocked[i] != Weapon::Unknown; i++) {
        if (era.unlocked[i] == wt) {
            return true;
        }
    }
    return false;
}

/*!
 * Blocks whose mission has a `kObjectiveTypePersuade` (0x01) objective in the
 * original `gameNN.dat`. Those missions cannot be completed without a
 * Persuadatron, so the cheat adds one to the default loadout.
 *
 * Extracted from `level__Objectives` (offset 113974, 6 x 14 bytes):
 *   mis 3/5/12/16/20/21/23/27/29/38/39/41/45/49
 *   = blocks 13/16/7/3/4/8/17/36/19/30/1/28/35/46
 */
const int kPersuadeBlocks[] = {1, 3, 4, 7, 8, 13, 16, 17, 19, 28, 30, 35, 36, 46};

//! True when the block's mission has a persuade objective.
bool missionRequiresPersuadatron(int blockIndex) {
    for (int block : kPersuadeBlocks) {
        if (block == blockIndex) {
            return true;
        }
    }
    return false;
}

/*!
 * Maps a `CountryEconomy::campaignDistance` to one of the era tables. Kept as
 * a small function so the playtest grouping is easy to change.
 */
int eraForDistance(int distance) {
    if (distance <= 0) {
        return 0;
    }
    if (distance <= 3) {
        return 1;
    }
    if (distance <= 5) {
        return 2;
    }
    if (distance <= 7) {
        return 3;
    }
    if (distance <= 10) {
        return 4;
    }
    return 5;
}

/*!
 * Original `weapons` table index of each research target. `DoResearch` indexes
 * the 501-byte records with `data_55596`; the index is recovered from the
 * per-record `minFund` (`weapons[i]+0xd`) and the `next` chain
 * (`weapons[i]+0x1f3`): Uzi 4 -> Minigun 5, Laser 6 -> GaussGun 2, Flamer 7 ->
 * LongRange 8 -> TimeBomb 11, AccessCard 12 -> EnergyShield 16.
 */
struct WeaponResearchIndex {
    Weapon::WeaponType weapon;
    int index;
};
const WeaponResearchIndex kWeaponResearchIndex[] = {
    {Weapon::Uzi,           4},
    {Weapon::Minigun,       5},
    {Weapon::Laser,         6},
    {Weapon::GaussGun,      2},
    {Weapon::Flamer,        7},
    {Weapon::LongRange,     8},
    {Weapon::TimeBomb,     11},
    {Weapon::AccessCard,   12},
    {Weapon::EnergyShield, 16},
};

}  // namespace

GameController::GameController() :
        missionMgr_(&tileMgr_),
        session_(std::make_unique<GameSession>(&weaponMgr_, &mods_)) {
    agents_.setModManager(&mods_);
    agents_.setWeaponManager(&weaponMgr_);
}

GameController::~GameController() = default;

bool GameController::initialize() {

    LOG(Log::k_FLG_INFO, "GameController", "initialize", ("loading game tileset..."))
    if (!tileMgr_.loadTiles()) {
        return false;
    }

    LOG(Log::k_FLG_INFO, "GameController", "initialize", ("Loading game data..."))
    return reset();
}

void GameController::destroy() {
    LOG(Log::k_FLG_MEM, "GameController", "destroy", ("Destruction..."))
    agents_.destroy();
}

bool GameController::reset() {
    g_missionCtrl.destroyMission();
    // Force the dynamic loadout to be re-applied on the next map selection.
    lastLoadoutBlock_ = -1;
    // A reset starts a new campaign: drop any loaded/created original image.
    originalSave_.reset();
    // Reset default mods and weapons
    mods_.reset();
    weaponMgr_.reset();
    // TODO add reading cheatcode for onlywomen parameter
    agents_.reset();

    // Reset user session
    if (!g_Session.reset()) {
        return false;
    }

    return true;
}

/*!
 * Activate a cheat code with the given name. Possible
 * cheat codes are :
 * - DO IT AGAIN : Possibility to replay a completed mission
 * - NUK THEM : Enable all missions
 * - ROB A BANK : Puts $100 000 000 in funds
 * - TO THE TOP : Puts $100 000 000 in funds, activates all missions and
 *   unlocks all weapons and mods
 * - COOPER TEAM : $100 000 000 in funds, select any mission, all weapons and
 *   mods, and equips all mods plus the original weapon loadout
 * - STACKED : $100 000 000 in funds, activates all missions, all weapons and
 *   mods, and gives the first four agents a specialist loadout (Scanner,
 *   Persuadatron, then Gauss Guns)
 * - WATCH THE CLOCK : Accelerates time
 * - TESTER : unlocks all missions, starts on the world map and, for every
 *   country selected, rebuilds funds, research and the agents' default loadout
 *   to what they could reasonably be at that point in the campaign (dynamic;
 *   see applyMissionLoadout). Not advertised in the README.
 *
 * \param name The name of a cheat code.
 */
void GameController::setCheatCode(const char *name) {

    // Repeat mission with previously obtained items, press 'C' or 'Ctrl-C'
    // to instantly complete a mission
    if (!strcmp(name, "DO IT AGAIN"))
        cheatRepeatOrCompleteMission();
    else if (!strcmp(name, "NUK THEM")) {
        // Select any mission
        cheatAnyMission();
    }
    else if (!strcmp(name, "ROB A BANK")) {
        // $100 000 000 in funds
        cheatFunds();
    }
    else if (!strcmp(name, "TO THE TOP")) {
        // $100 000 000 in funds, select any mission
        cheatFunds();
        cheatAnyMission();
        cheatWeaponsAndMods();
    }
    else if (!strcmp(name, "COOPER TEAM")) {
        // $100 000 000 in funds, select any mission, all weapons and mods
        // (unlocked and equipped, as in the original)
        cheatFemaleRecruits();
        cheatFunds();
        cheatAnyMission();
        cheatWeaponsAndMods();
        cheatEquipAllMods();
        cheatEquipFancyWeapons();
    }
    else if (!strcmp(name, "STACKED")) {
        // All missions, all weapons and mods, plus the specialist loadout
        cheatFunds();
        cheatAnyMission();
        cheatWeaponsAndMods();
        cheatEquipAllMods();
        cheatEquipStackedLoadout();
    }
    else if (!strcmp(name, "WATCH THE CLOCK")) {
        // Accelerate time for faster research completion
        cheatAccelerateTime();
    }
    else if (!strcmp(name, "TESTER")) {
        // Era-appropriate funds/research/gear, applied per selection on the
        // world map.
        cheatMissionLoadout();
    }
}

/*!
 * Changes the user informations.
 */
void GameController::change_user_infos(const char *company_name, const char *player_name,
                            int new_logo, int new_color) {
    g_Session.setCompanyName(company_name);
    g_Session.setUserName(player_name);
    g_Session.setLogo(new_logo);
    g_Session.setLogoColour(new_color);
}

/*!
 * Updates the game time based on the given elapsed millisecond since
 * the last update.
 * For every day passed, it calls the updateCountries() method and update
 * the user's amount of money.
 * \param elapsed The number of millisecond since the last update.
 * \param menuClock True in the strategic menus, where the original
 *        `process_day` budget is `0xfc0` (168 frames/hour) instead of the
 *        mission `0x3f0` (42 frames/hour).
 * \return True if time has changed.
 */
bool GameController::updateTime(uint32_t elapsed, bool menuClock) {
    // Switching loops converts the frame counter (original `debrief` x4), so
    // do it before snapshotting the previous time.
    session_->setMenuClock(menuClock);

    fs_knl::GameTime previousTime = session_->currentTime();
    uint32_t hours = session_->addElapsedTime(elapsed);
    uint32_t daysElapsed = session_->currentTime().diffInDays(previousTime);

    // `process_day` (0x18810) runs `DoResearch` (0x35e20) on every game hour
    // (the `data_5e4a0 / 42` counter changes 24x a day), while the country
    // economy runs on the day boundary. Advance them in the original order:
    // each day's hours of research, then that day's country update.
    uint32_t remainingHours = hours;
    for (uint32_t i = 0; i < daysElapsed; i++) {
        uint32_t dayHours = (remainingHours < static_cast<uint32_t>(fs_knl::GameTime::kNbHourInDay))
                                ? remainingHours
                                : static_cast<uint32_t>(fs_knl::GameTime::kNbHourInDay);
        for (uint32_t h = 0; h < dayHours; h++) {
            session_->decreaseMoney(session_->researchManager().process(1, session_->getMoney()));
        }
        remainingHours -= dayHours;

        // Country economy: revenue, happiness, population, ComputerPlaysMap.
        session_->increaseMoney(session_->updateCountries());
    }
    // Whole hours of the current, not-yet-complete day.
    for (uint32_t h = 0; h < remainingHours; h++) {
        session_->decreaseMoney(session_->researchManager().process(1, session_->getMoney()));
    }

    return hours != 0;
}

fs_knl::MissionBriefing * GameController::loadBriefing(int n) {
    return missionMgr_.loadBriefing(n);
}

/*!
 * Load a mission based on the selection by the player
 * @return 
 */
bool GameController::loadSelectedMission() {
    Block block = session_->getSelectedBlock();
    fs_knl::Mission *pMission = missionMgr_.loadMission(block.mis_id, block.paletteId);

    return pMission != nullptr;
}

void GameController::handle_mission_end(fs_knl::Mission *p_mission) {
    // The day clock is already up to date: GameplayMenu advances it once per
    // simulation tick (`process_day` runs every main-loop frame), so it is not
    // advanced again here from the mission duration.
    transferAgentToCryoChamber(p_mission);

    if (p_mission->completed()) {
        // Original debrief (0x18ff0): every kill costs the country 100 people.
        fs_knl::MissionStats *pStats = p_mission->stats();
        uint32_t kills = pStats->enemyKilled() + pStats->criminalKilled() +
                         pStats->civilKilled() + pStats->guardKilled() + pStats->policeKilled();
        g_Session.decreasePopulation(g_Session.getSelectedBlockId(), kills * 100);

        // Original `transfer_people_into_player` (0x246d0): every persuaded
        // non-agent ped pays the player at mission end (civilian 50, guard and
        // police 150, criminal 300; a persuaded agent is recruited instead).
        g_Session.increaseMoney(pStats->convincedReward());

        // Take over the country. Its neighbours (and any rebellious country)
        // become playable through the derived availability predicate.
        g_Session.mark_selected_block_completed();
        g_Session.refreshAvailability();
    }
}

void GameController::transferAgentToCryoChamber(fs_knl::Mission *pMission) {
    // Update for squad
    for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
        fs_knl::PedInstance *pPedAgent = pMission->getSquad()->member(i);
        if (pPedAgent) {
            fs_knl::Agent *pAg = agents().squadMember(i);
            if (pPedAgent->isDead()) {
                // an agent died -> remove him from cryo
                agents().destroyAgentSlot(i);
            } else {
                // synch only weapons
                pPedAgent->transferWeapons(*pAg);
            }
        }
    }

    // Add persuaded agents only in case of mission success
    if (pMission->stats()->nbAgentCaptured() > 0 && pMission->completed()) {
        for (size_t i = pMission->getSquad()->size(); i < pMission->numPeds(); i++) {
            fs_knl::PedInstance *pPed = pMission->ped(i);
            if (pPed->type() == fs_knl::PedInstance::kPedTypeAgent) {
                fs_knl::Agent *pAg = agents().createAgent(false);
                if (pAg) {
                    pPed->transferWeapons(*pAg);
                    pPed->transferMods(*pAg);
                }
            }
        }
    }
}

bool GameController::saveGameToFile(int fileSlot, std::string name) {
    LOG(Log::k_FLG_IO, "GameController", "saveGameToFile", ("Saving %s in slot %d", name.c_str(), fileSlot))

    // The port only writes the original DOS format. A campaign that was not
    // loaded from a `.gam` (and has no retained image yet) starts from the
    // static new-game template; `patchOriginalSave` fills in the live state.
    if (!originalSave_) {
        originalSave_ = std::make_unique<fs_utl::OriginalSaveGame>();
        originalSave_->loadStaticTemplate();
    }
    return saveOriginalSaveGame(fileSlot, name);
}

bool GameController::loadGameFromFile(int fileSlot) {
    // The port only reads the original DOS format. It has no header or magic,
    // so it is recognised by its exact fixed size (see re/docs/17-save-format.md).
    // DOS writes `NN.GAM` (uppercase); also accept `NN.gam` for files written
    // by earlier port builds on case-sensitive filesystems.
    std::string path;
    fs_utl::File::getFullPathForSaveSlot(fileSlot, path, "GAM");
    if (!fs_utl::OriginalSaveGame::isOriginalSave(path)) {
        fs_utl::File::getFullPathForSaveSlot(fileSlot, path, "gam");
    }

    if (!fs_utl::OriginalSaveGame::isOriginalSave(path)) {
        FSERR(Log::k_FLG_IO, "GameController", "loadGameFromFile",
              ("No original savegame in slot %d", fileSlot))
        return false;
    }
    return loadOriginalSaveGame(path);
}

bool GameController::loadOriginalSaveGame(const std::string &path) {
    auto save = std::make_unique<fs_utl::OriginalSaveGame>();
    if (!save->load(path)) {
        FSERR(Log::k_FLG_IO, "GameController", "loadOriginalSaveGame", ("Cannot read original savegame %s", path.c_str()))
        return false;
    }

    // reset() clears any previous image, so install the loaded one after it.
    reset();
    originalSave_ = std::move(save);
    applyOriginalSave();

    // The roster, weapon loadout, equipped mods, the active research (R13)
    // and the frame clock (`players+0x04`) are mapped in applyOriginalSave.
    LOG(Log::k_FLG_IO, "GameController", "loadOriginalSaveGame", ("Loaded original savegame %s", path.c_str()))
    return true;
}

bool GameController::saveOriginalSaveGame(int fileSlot, const std::string &name) {
    if (!originalSave_) {
        return false;
    }

    patchOriginalSave();
    originalSave_->setName(name);

    std::string path;
    fs_utl::File::getFullPathForSaveSlot(fileSlot, path, "GAM");
    if (!originalSave_->save(path)) {
        FSERR(Log::k_FLG_IO, "GameController", "saveOriginalSaveGame", ("Cannot write original savegame %s", path.c_str()))
        return false;
    }

    LOG(Log::k_FLG_IO, "GameController", "saveOriginalSaveGame", ("Saved original savegame %s", path.c_str()))
    return true;
}

void GameController::applyOriginalSave() {
    if (!originalSave_) {
        return;
    }

    const int playerSlot = g_Session.players().currentSlot();

    // country_states -> Block. The original has no status field: ownership is
    // the player slot, and the port derives BLK_FINISHED/BLK_REBEL/available.
    for (int i = 0; i < GameSession::NB_MISSION; i++) {
        Block &blk = g_Session.getBlock(i);
        uint8_t owner = originalSave_->countryOwner(i);
        uint8_t effTax = originalSave_->countryEffectiveTax(i);
        uint8_t planTax = originalSave_->countryPlannedTax(i);

        blk.happiness = originalSave_->countryHappiness(i);
        blk.population = static_cast<int>(originalSave_->countryPopulation(i));
        blk.tax = effTax;
        blk.addToTax = static_cast<int>(planTax) - static_cast<int>(effTax);
        blk.popStatus = static_cast<Status_Pop>(
            fs_knl::CountryEconomy::statusFromHappiness(blk.happiness));

        if (owner == static_cast<uint8_t>(playerSlot)) {
            blk.syndicate_owner = 0;
            blk.status = (blk.happiness >= 0xfe) ? BLK_REBEL : BLK_FINISHED;
        } else {
            blk.syndicate_owner = (owner > 0) ? static_cast<uint8_t>(owner - 1) : 0;
            blk.status = BLK_UNAVAIL;
        }
    }

    // players[currentSlot] -> the live player record.
    Player &p = g_Session.players().current();
    p.setMoney(originalSave_->playerMoney(playerSlot));
    p.setCompanyName(originalSave_->playerCompany(playerSlot));
    p.setUserName(originalSave_->playerUser(playerSlot));
    p.setLogo(originalSave_->playerLogo(playerSlot));
    p.setLogoColour(originalSave_->playerColour(playerSlot));
    // The original stores the raw frame counter (`data_5e4a0`) + day + year;
    // the hour is derived. Saves are written from the strategic menus, where
    // `ShowGameTime` (0x18f30) uses the menu budget: hour = `data_5e4a0 / 0xa8`
    // (168 frames/hour). Restore the counter in menu scale so the sub-hour
    // position survives the round-trip.
    p.timeRef().setMenuClock(true);
    p.timeRef().setTime(originalSave_->playerYear(playerSlot),
                        originalSave_->playerDay(playerSlot), 0);
    p.timeRef().setFrameCounter(originalSave_->playerTicks(playerSlot));

    // Agent roster. The 18 fixed records store a name index (into the shared
    // 69-name table, `GetTeamMemberName` 0x23540) and a team slot 1..4.
    fs_knl::AgentManager &agentMgr = agents_;
    agentMgr.clearSquad();
    for (int i = 0; i < static_cast<int>(fs_utl::OriginalSaveGame::kAgentCount); i++) {
        uint8_t nameIndex = originalSave_->agentNameIndex(playerSlot, i);
        if (nameIndex == fs_utl::OriginalSaveGame::kEmptyAgent ||
            i >= fs_knl::AgentManager::MAX_AGENT) {
            continue;
        }
        fs_knl::Agent *pAgent = agentMgr.agent(static_cast<uint8_t>(i));
        if (pAgent == nullptr) {
            continue;
        }
        if (nameIndex < fs_knl::g_NumAgentNames) {
            pAgent->setName(fs_knl::g_AgentNames[nameIndex]);
        }
        // +0x03 is the mod/gender bitfield: bit 0 = female, then a 2-bit
        // version field per mod type (0 none, 1 V1, 2 V2, 3 V3).
        uint16_t modField = originalSave_->agentModField(playerSlot, i);
        pAgent->setMale((modField & 0x1) == 0);
        for (int t = 0; t < 6; t++) {
            int version = (modField >> fs_utl::OriginalSaveGame::kModShifts[t]) & 0x3;
            if (version > 0) {
                fs_knl::Mod *pMod = mods_.getMod(
                    static_cast<fs_knl::Mod::EModType>(t),
                    static_cast<fs_knl::Mod::EModVersion>(version - 1));
                if (pMod) {
                    pAgent->addMod(pMod);
                }
            }
        }
        uint8_t team = originalSave_->agentTeamSlot(playerSlot, i);
        if (team >= 1 && team <= fs_knl::Squad::kMaxSlot) {
            agentMgr.setSquadMember(team - 1, pAgent);
        }

        // Equip grid: 8 x {ammo, original weapon code}. Rebuild the loadout.
        pAgent->destroyAllWeapons();
        for (int e = 0; e < static_cast<int>(fs_utl::OriginalSaveGame::kAgentSlotCount); e++) {
            uint16_t ammo = originalSave_->agentWeaponAmmo(playerSlot, i, e);
            uint16_t code = originalSave_->agentWeaponCode(playerSlot, i, e);
            if (code == 0) {
                continue;
            }
            fs_knl::Weapon::WeaponType wt =
                fs_knl::Weapon::fromOriginalType(static_cast<uint8_t>(code));
            if (wt == fs_knl::Weapon::Unknown) {
                continue;
            }
            pAgent->addWeapon(fs_knl::WeaponInstance::createInstance(
                weaponMgr_.getWeapon(wt), ammo));
        }
    }

    // Active research (R13): the original `research` blob is the live
    // `data_5559d` grid for the one active weapon/mod research. Restore it.
    {
        int kind = originalSave_->researchKind();
        if (kind == 1 || kind == 2) {
            uint16_t cells[fs_knl::Research::kGridCells];
            for (int i = 0; i < fs_knl::Research::kGridCells; i++) {
                cells[i] = originalSave_->researchGridCell(i);
            }
            int target = originalSave_->researchTarget();
            fs_knl::Research *pRes = nullptr;
            if (kind == 1) {
                int mt = target / 3;
                int ver = target % 3;
                if (mt >= 0 && mt < Mod::Unknown) {
                    pRes = g_Session.researchManager().findModSearch(
                        static_cast<Mod::EModType>(mt),
                        static_cast<Mod::EModVersion>(ver));
                }
            } else {
                for (const WeaponResearchIndex &e : kWeaponResearchIndex) {
                    if (e.index == target) {
                        pRes = g_Session.researchManager().findWeaponSearch(e.weapon);
                        break;
                    }
                }
            }
            if (pRes != nullptr) {
                pRes->restoreFromSave(originalSave_->researchCoeff(), cells);
                g_Session.researchManager().start(pRes);
            }
        }
    }

    // NOTE: the `players+0x04` sub-hour tick counter is left as loaded (the
    // exact counter->hour relation still needs an oracle check). The research
    // blob is now mapped (R13) — see re/docs/17-save-format.md 7.1.
    g_Session.refreshAvailability();
}

void GameController::patchOriginalSave() {
    if (!originalSave_) {
        return;
    }

    const int playerSlot = g_Session.players().currentSlot();
    const Player &p = g_Session.players().current();

    originalSave_->setPlayerMoney(playerSlot, p.getMoney());
    originalSave_->setPlayerCompany(playerSlot, p.companyName());
    originalSave_->setPlayerUser(playerSlot, p.userName());
    // `players+0x04` is the raw frame counter (menu scale, `data_5e4a0`);
    // `+0x08` day and `+0x0a` year. Saving happens in the strategic menus, so
    // the counter is already in the menu budget.
    originalSave_->setPlayerTicks(playerSlot, p.time().frameCounter());
    originalSave_->setPlayerDay(playerSlot, static_cast<uint16_t>(p.time().currentDay()));
    originalSave_->setPlayerYear(playerSlot, static_cast<uint16_t>(p.time().currentYear()));
    originalSave_->setPlayerLogo(playerSlot, static_cast<uint8_t>(p.getLogo()));
    originalSave_->setPlayerColour(playerSlot, static_cast<uint8_t>(p.getLogoColour()));

    // Agent roster: name index + team slot.
    for (int i = 0; i < static_cast<int>(fs_utl::OriginalSaveGame::kAgentCount); i++) {
        fs_knl::Agent *pAgent = agents_.agent(static_cast<uint8_t>(i));
        if (pAgent == nullptr) {
            // Original empty slot: 0xff name, flags 0xffff, team 0 and a
            // default {12, Pistol} entry 0.
            originalSave_->setAgentNameIndex(playerSlot, i, fs_utl::OriginalSaveGame::kEmptyAgent);
            originalSave_->setAgentFlags(playerSlot, i, 0xffff);
            originalSave_->setAgentModField(playerSlot, i, 0);
            originalSave_->setAgentTeamSlot(playerSlot, i, 0);
            for (int e = 0; e < static_cast<int>(fs_utl::OriginalSaveGame::kAgentSlotCount); e++) {
                originalSave_->setAgentWeaponAmmo(playerSlot, i, e, e == 0 ? 0x0c : 0);
                originalSave_->setAgentWeaponCode(playerSlot, i, e, e == 0 ? 0x02 : 0);
            }
            continue;
        }

        uint8_t nameIndex = fs_utl::OriginalSaveGame::kEmptyAgent;
        for (int n = 0; n < fs_knl::g_NumAgentNames; n++) {
            if (std::strcmp(pAgent->getName(), fs_knl::g_AgentNames[n]) == 0) {
                nameIndex = static_cast<uint8_t>(n);
                break;
            }
        }
        originalSave_->setAgentNameIndex(playerSlot, i, nameIndex);
        originalSave_->setAgentFlags(playerSlot, i, 0x0010);

        // Compose the mod/gender bitfield.
        uint16_t modField = pAgent->isMale() ? 0 : 0x1;
        for (int t = 0; t < 6; t++) {
            fs_knl::Mod *pMod = pAgent->slot(t);
            if (pMod) {
                modField |= static_cast<uint16_t>((pMod->getVersion() + 1) & 0x3)
                            << fs_utl::OriginalSaveGame::kModShifts[t];
            }
        }
        originalSave_->setAgentModField(playerSlot, i, modField);

        size_t team = agents_.getSquadSlotForAgent(pAgent);
        originalSave_->setAgentTeamSlot(playerSlot, i,
            team < fs_knl::Squad::kMaxSlot ? static_cast<uint8_t>(team + 1) : 0);

        // Equip grid: write the agent's weapons as {ammo, weapon code} entries.
        for (int e = 0; e < static_cast<int>(fs_utl::OriginalSaveGame::kAgentSlotCount); e++) {
            if (e < static_cast<int>(pAgent->numWeapons())) {
                fs_knl::WeaponInstance *pWinst = pAgent->weapon(e);
                originalSave_->setAgentWeaponAmmo(playerSlot, i, e,
                    static_cast<uint16_t>(pWinst->ammoRemaining()));
                originalSave_->setAgentWeaponCode(playerSlot, i, e,
                    fs_knl::Weapon::toOriginalType(pWinst->getClass()->getType()));
            } else {
                originalSave_->setAgentWeaponAmmo(playerSlot, i, e, 0);
                originalSave_->setAgentWeaponCode(playerSlot, i, e, 0);
            }
        }
    }

    for (int i = 0; i < GameSession::NB_MISSION; i++) {
        const Block &blk = g_Session.getBlock(i);
        bool playerOwned = (blk.status == BLK_FINISHED || blk.status == BLK_REBEL);

        originalSave_->setCountryOwner(i, playerOwned
            ? static_cast<uint8_t>(playerSlot)
            : static_cast<uint8_t>(blk.syndicate_owner + 1));
        originalSave_->setCountryHappiness(i, static_cast<int16_t>(blk.happiness));
        originalSave_->setCountryEffectiveTax(i, static_cast<uint8_t>(blk.tax));
        originalSave_->setCountryPopulation(i, static_cast<uint32_t>(blk.population));

        int planned = blk.tax + blk.addToTax;
        if (planned < 0) {
            planned = 0;
        } else if (planned > 100) {
            planned = 100;
        }
        originalSave_->setCountryPlannedTax(i, static_cast<uint8_t>(planned));
    }

    // selected_team: the four squad members' agent indices.
    for (size_t s = 0; s < fs_knl::Squad::kMaxSlot; s++) {
        fs_knl::Agent *pAgent = agents_.squadMember(s);
        uint8_t index = 0;
        if (pAgent != nullptr) {
            for (uint8_t a = 0; a < fs_knl::AgentManager::MAX_AGENT; a++) {
                if (agents_.agent(a) == pAgent) {
                    index = a;
                    break;
                }
            }
        }
        originalSave_->setTeamMember(static_cast<int>(s), index);
    }

    // Active research (R13): write the live `data_5559d` grid back.
    {
        fs_knl::Research *pRes = g_Session.researchManager().getActiveSearch();
        if (pRes != nullptr && pRes->getStatus() == fs_knl::Research::STARTED) {
            int kind = (pRes->getType() == fs_knl::Research::EQUIPS) ? 2 : 1;
            int target = 0;
            if (kind == 2) {
                for (const WeaponResearchIndex &e : kWeaponResearchIndex) {
                    if (e.weapon == pRes->getSearchWeapon()) {
                        target = e.index;
                        break;
                    }
                }
            } else {
                target = static_cast<int>(pRes->getSearchModType()) * 3
                         + static_cast<int>(pRes->getSearchModVersion());
            }
            originalSave_->setResearchState(0);
            originalSave_->setResearchKind(static_cast<uint8_t>(kind));
            originalSave_->setResearchTarget(static_cast<uint8_t>(target));
            originalSave_->setResearchCoeff(pRes->getCoeffIndex());
            originalSave_->setResearchBase(static_cast<uint16_t>(pRes->getMinFunding()));
            for (int i = 0; i < fs_knl::Research::kGridCells; i++) {
                originalSave_->setResearchGridCell(i, pRes->gridCell(i));
            }
        } else {
            originalSave_->setResearchState(2);
            originalSave_->setResearchKind(0);
            originalSave_->setResearchTarget(0);
            originalSave_->setResearchCoeff(-1);
            originalSave_->setResearchBase(0);
            for (int i = 0; i < fs_knl::Research::kGridCells; i++) {
                originalSave_->setResearchGridCell(i, 0);
            }
        }
    }

    // NOTE: the `players+0x04` sub-hour tick counter is left as loaded. The
    // research blob is now written from the port model (R13) — see the
    // coupling table in re/docs/17-save-format.md 7.1.
}

void GameController::cheatFunds() {
    g_Session.setMoney(100000000);
}
/*!
 * Activate cheat mode in which all completed missions can be replayed.
 */
void GameController::cheatRepeatOrCompleteMission() {
    g_Session.cheatReplayMission();
}

void GameController::cheatWeaponsAndMods() {
    weaponManager().cheatEnableAllWeapons();
    mods().cheatEnableAllMods();
}

void GameController::cheatEquipAllMods() {
    for (uint8_t agent = 0; agent < fs_knl::AgentManager::MAX_AGENT; agent++) {
        fs_knl::Agent *pAgent = agents().agent(agent);
        if (pAgent) {
            pAgent->clearSlots();

            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_LEGS, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_ARMS, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_BRAIN, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_CHEST, fs_knl::Mod::MOD_V3));
            pAgent->addMod(mods().getMod(fs_knl::Mod::MOD_HEART, fs_knl::Mod::MOD_V3));
        }
    }
}

/*!
 * Activate cheat mode in which all missions are playable.
 */
void GameController::cheatAnyMission() {
    g_Session.cheatEnableAllMission();
}

void GameController::cheatAccelerateTime() {
    g_Session.cheatAccelerateTime();
}

void GameController::cheatFemaleRecruits() {
    agents().reset(true);

    for (uint8_t i = 0; i < fs_knl::Squad::kMaxSlot; i++)
        agents().setSquadMember(i, agents().agent(i));
}

void GameController::cheatEquipFancyWeapons() {
    for (uint8_t i = 0; i < fs_knl::AgentManager::MAX_AGENT; i++) {
        if (agents().agent(i)) {
        agents().agent(i)->destroyAllWeapons();
        // Original COOPER TEAM loadout: Minigun x2, Persuadatron, TimeBomb,
        // EnergyShield x2 and Laser x2.
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Minigun)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Minigun)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Persuadatron)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::TimeBomb)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::EnergyShield)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::EnergyShield)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Laser)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Laser)));
        }
    }
}

void GameController::cheatEquipStackedLoadout() {
    // Everyone gets the standard Minigun + MediKit, plus a specialist weapon:
    // Scout (Scanner), Persuader (Persuadatron) and Gauss Guns for the rest.
    for (uint8_t i = 0; i < fs_knl::AgentManager::MAX_AGENT; i++) {
        fs_knl::Agent *pAgent = agents().agent(i);
        if (pAgent == nullptr) {
            continue;
        }

        pAgent->destroyAllWeapons();

        pAgent->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Minigun)));
        pAgent->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::MediKit)));

        fs_knl::Weapon::WeaponType weapon = fs_knl::Weapon::GaussGun;
        if (i == 0) {
            weapon = fs_knl::Weapon::Scanner;
        } else if (i == 1) {
            weapon = fs_knl::Weapon::Persuadatron;
        }

        pAgent->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(weapon)));
    }
}

/*!
 * Activates the dynamic mission-loadout cheat: all missions are unlocked on the
 * world map and the game starts there (App::getStartMenuId). The funds,
 * research and gear themselves are applied every time the map selection
 * changes, by applyMissionLoadout().
 */
void GameController::cheatMissionLoadout() {
    missionLoadoutCheat_ = true;
    cheatAnyMission();
}

/*!
 * Rebuilds the player state to match the era of the country selected on the
 * world map: funds, researched weapons/mods and the agents' default loadout.
 * Idempotent for a given block so it is safe to call from the map's selection
 * callback.
 */
void GameController::applyMissionLoadout() {
    if (!missionLoadoutCheat_) {
        return;
    }

    int blockIndex = g_Session.getSelectedBlockId();
    if (blockIndex == lastLoadoutBlock_) {
        return;
    }
    lastLoadoutBlock_ = blockIndex;

    int era = eraForDistance(fs_knl::CountryEconomy::campaignDistance(blockIndex));
    if (era < 0 || era >= kEraCount) {
        return;
    }
    const EraLoadout &loadout = kEraLoadouts[era];

    // Drop the current gear before the managers are rebuilt: the agent items
    // point at Weapon/Mod objects that the resets delete.
    for (uint8_t a = 0; a < fs_knl::AgentManager::MAX_AGENT; a++) {
        fs_knl::Agent *pAgent = agents().agent(a);
        if (pAgent != nullptr) {
            pAgent->destroyAllWeapons();
            pAgent->clearSlots();
        }
    }

    // Back to the start of the game, then "replay" the era's research.
    weaponManager().reset();
    mods().reset();
    g_Session.researchManager().reset();

    for (Weapon::WeaponType wt : kWeaponResearchOrder) {
        if (eraHasWeapon(loadout, wt)) {
            g_Session.researchManager().cheatCompleteWeapon(wt);
        }
    }
    for (int t = 0; t < 6; t++) {
        Mod::EModType mt = static_cast<Mod::EModType>(t);
        if (loadout.mods[t] >= Mod::MOD_V2) {
            g_Session.researchManager().cheatCompleteMod(mt, Mod::MOD_V2);
        }
        if (loadout.mods[t] >= Mod::MOD_V3) {
            g_Session.researchManager().cheatCompleteMod(mt, Mod::MOD_V3);
        }
    }

    // Seed one research in progress so the project is never idle: prefer the
    // next weapon, fall back to the next mod (both are already at the era's
    // frontier after the replay above).
    SequenceModel *weaponSearches =
        g_Session.researchManager().getAvailableWeaponsSearch();
    SequenceModel *modSearches =
        g_Session.researchManager().getAvailableModsSearch();
    if (weaponSearches->size() > 0) {
        g_Session.researchManager().start(
            static_cast<fs_knl::Research *>(weaponSearches->getElement(0)));
    } else if (modSearches->size() > 0) {
        g_Session.researchManager().start(
            static_cast<fs_knl::Research *>(modSearches->getElement(0)));
    }

    g_Session.setMoney(loadout.funds);

    // Missions with a persuade objective cannot be finished without a
    // Persuadatron, so add one on top of the era loadout.
    bool needsPersuadatron = missionRequiresPersuadatron(blockIndex);

    // Give every agent the era's default loadout.
    for (uint8_t a = 0; a < fs_knl::AgentManager::MAX_AGENT; a++) {
        fs_knl::Agent *pAgent = agents().agent(a);
        if (pAgent == nullptr) {
            continue;
        }

        for (int t = 0; t < 6; t++) {
            pAgent->addMod(mods().getMod(static_cast<Mod::EModType>(t), loadout.mods[t]));
        }
        for (int i = 0; i < 8 && loadout.equipped[i] != Weapon::Unknown; i++) {
            pAgent->addWeapon(fs_knl::WeaponInstance::createInstance(
                weaponManager().getWeapon(loadout.equipped[i])));
        }
        if (needsPersuadatron && !pAgent->hasWeapon(Weapon::Persuadatron)) {
            pAgent->addWeapon(fs_knl::WeaponInstance::createInstance(
                weaponManager().getWeapon(Weapon::Persuadatron)));
        }
    }
}
