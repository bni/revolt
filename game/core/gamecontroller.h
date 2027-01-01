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

#ifndef CORE_GAMECONTROLLER_H_
#define CORE_GAMECONTROLLER_H_

#include <cassert>
#include <list>
#include <memory>

#include "fs-utils/misc/singleton.h"
#include "fs-utils/io/originalsave.h"
#include "fs-kernel/mgr/agentmanager.h"
#include "fs-kernel/mgr/weaponmanager.h"
#include "fs-kernel/mgr/modmanager.h"
#include "fs-kernel/mgr/missionmanager.h"
#include "core/gamesession.h"

/*!
 * The game controller holds the game logic.
 */
class GameController : public Singleton < GameController > {
  public:
    GameController();
    virtual ~GameController();

    //! initialize the game controller
    bool initialize();
    /*!
     * Resets controller.
     * \returns True if reset has succeeded
     */
    bool reset();

    //! Delete all ressources. Called by App:destroy()
    void destroy();

    //*************************************
    // Managers
    //*************************************
    fs_knl::AgentManager &agents() {
        return agents_;
    }

    fs_knl::WeaponManager &weaponManager() {
        return weaponMgr_;
    }

    fs_knl::ModManager &mods() {
        return mods_;
    }

    //*************************************
    // Game services
    //*************************************
    void setCheatCode(const char *name);

    /*!
     * Returns true when the dynamic mission-loadout cheat is active. It is
     * used by App to start the game on the world map instead of the intro.
     */
    bool isMissionLoadoutCheat() const { return missionLoadoutCheat_; }

    /*!
     * Equips the agents with the era-appropriate weapons/mods for the country
     * currently selected on the world map. Called when a briefing is opened.
     * No-op when the mission-loadout cheat is not active.
     */
    void applyMissionLoadout();

    //! Changes the user preferences (from the config menu)
    void change_user_infos(const char *company_name, const char *player_name,
                            int logo, int color);

    //! Do all time related updates
    //! \param menuClock True in the strategic menus (original `process_day`
    //! budget 0xfc0, 168 frames/hour), false during a mission (0x3f0, 42).
    bool updateTime(uint32_t elapsed, bool menuClock);
    
    //! Loads briefing for the given mission id
    fs_knl::MissionBriefing *loadBriefing(int n);
    //! Loads mission
    bool loadSelectedMission();
    //! Checks if mission is completed and updates game state
    void handle_mission_end(fs_knl::Mission *p_mission);

    //! Save game to a file
    bool saveGameToFile(int fileSlot, std::string name);
    //! Load game from a file
    bool loadGameFromFile(int fileSlot);

private:
    //! Loads an original DOS `.gam` savegame and applies it to the session.
    bool loadOriginalSaveGame(const std::string &path);
    /*!
     * Writes the retained original `.gam` image back, patching the fields the
     * port owns. Requires a previously loaded image (`originalSave_`).
     */
    bool saveOriginalSaveGame(int fileSlot, const std::string &name);
    //! Applies the retained original image to the live session.
    void applyOriginalSave();
    //! Copies the live session fields the port owns into the retained image.
    void patchOriginalSave();
    //! Sync the returning agents with the cryo chamber roster
    void transferAgentToCryoChamber(fs_knl::Mission *pMission);
    //! Simulates syndicates fighting for countries
    // helper method

    void cheatFunds();
    void cheatRepeatOrCompleteMission();
    void cheatWeaponsAndMods();
    void cheatEquipAllMods();
    void cheatAnyMission();
    void cheatAccelerateTime();
    void cheatFemaleRecruits();
    void cheatEquipFancyWeapons();
    void cheatEquipStackedLoadout();
    void cheatMissionLoadout();


    /*!
     * Manager of agent.
     */
    fs_knl::AgentManager agents_;
    /*! Manager of weapons.*/
    fs_knl::WeaponManager weaponMgr_;
    /*! Manager of mods.*/
    fs_knl::ModManager mods_;
    //! For loading tiles
    fs_eng::TileManager tileMgr_;
    /*! Manager of missions.*/
    fs_knl::MissionManager missionMgr_;
    /*! A structure to hold player information.*/
    std::unique_ptr<GameSession> session_;
    /*!
     * Retained raw image of an original DOS `.gam`, if one has been loaded. It
     * lets the port round-trip the parts of the format it does not model yet
     * (agent roster, weapon/mod/research tables).
     */
    std::unique_ptr<fs_utl::OriginalSaveGame> originalSave_;
    /*! True when the dynamic mission-loadout cheat is active. */
    bool missionLoadoutCheat_ = false;
    /*! Last block the dynamic loadout was applied for (-1 = none). */
    int lastLoadoutBlock_ = -1;
};

#define g_gameCtrl    GameController::singleton()

#endif  // CORE_GAMECONTROLLER_H_
