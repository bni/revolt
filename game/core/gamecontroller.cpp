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

#include <list>

#include "fs-utils/log/log.h"
#include "fs-utils/io/file.h"
#include "fs-utils/misc/random.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/model/ped.h"

#include "core/gamesession.h"

//! The maximum number of syndicate in the game
constexpr uint8_t kMaxSyndicate { 8 };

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
 *   mods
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
        // All missions, all weapons and mods
        cheatFunds();
        cheatAnyMission();
        cheatWeaponsAndMods();
        cheatEquipAllMods();
        cheatEquipMiniguns();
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
 * \return True if time has changed.
 */
bool GameController::updateTime(uint32_t elapsed) {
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

    fs_utl::PortableFile outfile;
    std::string path;

    fs_utl::File::getFullPathForSaveSlot(fileSlot, path);
    LOG(Log::k_FLG_IO, "GameController", "saveGameToFile", ("Saving to file %s", path.c_str()))

    outfile.open_to_overwrite(path.c_str());

    if (outfile) {
        // write file format version
        outfile.write8(1); // major
        outfile.write8(3); // minor

        // Slot name is 31 characters long, nul-padded
        outfile.write_string(name, 31);

        // Session
        g_Session.saveToFile(outfile);

        // Weapons
        weaponManager().saveToFile(outfile);

        // Mods
        mods().saveToFile(outfile);

        // Agents
        // TODO move in sesion saveToFile
        agents().saveToFile(outfile);

        // save researches
        // TODO move in sesion saveToFile
        g_Session.researchManager().saveToFile(outfile);

        return true;
    }

    return false;
}

bool GameController::loadGameFromFile(int fileSlot) {

    std::string path;
    fs_utl::PortableFile infile;

    fs_utl::File::getFullPathForSaveSlot(fileSlot, path);

    infile.open_to_read(path.c_str());

    if (infile) {
        // FIXME: detect original game saves

        // Read version
        unsigned char vMaj = infile.read8();
        unsigned char vMin = infile.read8();
        fs_utl::FormatVersion v(vMaj, vMin);

        // validate that this is a supported version.
        if (v.gt(1,3)) {
            FSERR(Log::k_FLG_IO, "GameController", "loadGameFromFile", ("Cannot load file, unsupported version %d.%d", vMaj, vMin))
            return false;
        }

        if (v == 0x0100) {
            // the 1.0 format is in native byte order instead of big-endian.
            infile.set_system_endian();
        }

        reset();

        // Read slot name
        std::string slotName;
        // Original game: 20 chars on screen, 20 written, 19 read.
        // v1.0: 25 characters.
        // v1.1: 31 characters.
        slotName = infile.read_string(v == 0x0100 ? 25 : 31, true);

        g_Session.loadFromFile(infile, v);

        // Weapons
        weaponManager().loadFromFile(infile, v);

        // Mods
        mods().loadFromFile(infile, v);

        // Agents
        agents().loadFromFile(infile, v);

        // Research
        g_Session.researchManager().loadFromFile(infile, v);

        return true;
    }

    return false;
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
    g_Session.currentTime().cheatAccelerateTime();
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

void GameController::cheatEquipMiniguns() {
    for (uint8_t i = 0; i < fs_knl::AgentManager::MAX_AGENT; i++) {
        if (agents().agent(i)) {
        agents().agent(i)->destroyAllWeapons();

        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::Minigun)));
        agents().agent(i)->addWeapon(
                fs_knl::WeaponInstance::createInstance(weaponManager().getWeapon(fs_knl::Weapon::MediKit)));

        }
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
