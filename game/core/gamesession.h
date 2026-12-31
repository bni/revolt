/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#ifndef CORE_GAME_SESSION_H
#define CORE_GAME_SESSION_H

#include <string>
#include <set>

#include "fs-utils/common.h"
#include "fs-utils/misc/singleton.h"
#include "fs-kernel/mgr/researchmanager.h"
#include "fs-kernel/model/countryeconomy.h"
#include "fs-kernel/model/mission.h"
#include "fs-kernel/model/time.h"
#include "playermanager.h"



enum Status_Pop {
    STAT_VERY_HAPPY = 5,
    STAT_HAPPY = 4,
    STAT_CONTENT = 3,
    STAT_UNHAPPY = 2,
    STAT_DISCONTENT = 1,
    STAT_REBEL = 0
};

enum Status_Blk {
    BLK_UNAVAIL = 0,
    BLK_AVAIL = 1,
    BLK_FINISHED = 2,
    BLK_REBEL = 3
};

/*!
 * One country on the strategic map. `name`, `mis_id` and `paletteId` are the
 * static data of the original country record (`data_5b069`/`data_5b071`); the
 * remaining fields are runtime state initialised by `GameSession::reset` (or by
 * an original save) and updated by the daily loop.
 */
struct Block {
    /*! Resource name of the country. */
    const char *name;
    /*! Mission id (also selects the briefing text). */
    int mis_id;
    /*! The id to find the palette file hpal0X.dat */
    uint8_t paletteId;

    /*! Current population number. */
    int population;
    int tax;
    /*!
     * A temporary buffer to holds tax update.
     * Real tax rate is updated with this buffer every day.
     */
    int addToTax;
    /*!
     * Status of the population satisfaction.
     * Derived from `happiness` (kept for the map menu display).
     */
    Status_Pop popStatus;
    /*!
     * Number of days before changing statuts.
     */
    int daysToNextStatus;
    /*!
     * Number of days elapsed for the current status
     */
    int daysStatusElapsed;
    /**
     * Tells whether the mission can be played or is finished.
     */
    Status_Blk status;
    /*! This is the index in the enemy syndicate array to get the color.
     This field is used if status field is BLK_UNAVAIL or BLK_AVAIL.*/
    uint8_t syndicate_owner;
    /*! Informations level for briefing. */
    unsigned char infoLevel;
    /*! Details level for briefing. */
    unsigned char enhanceLevel;
    /*!
     * Original `country_states` happiness (0..255). Lower is happier. This is
     * the authoritative population mood; `popStatus` is only its display range.
     */
    int happiness;
};

/*!
 * A holder for player data.
 * This class stores all user data.
 */
class GameSession : public Singleton<GameSession> {
public:
    /*! Total number of missions. */
    static const int NB_MISSION;
    //! Maximum length for user's and company's name
    static const int kNameMaxSize;

    GameSession(fs_knl::WeaponManager *pWeaponManager, fs_knl::ModManager *pModManager);
    ~GameSession();

    /*!
     * Resets all data.
     * \returns True if reset has succeeded
     */
    bool reset();

    /*!
     * Returns the eight player slots (`players[8]` + `Network__Slot`).
     * Slot 0 is the live single-player campaign; the other slots only carry
     * data for original `.gam` round-tripping (see `playermanager.h`).
     */
    PlayerManager &players() { return players_; }
    const PlayerManager &players() const { return players_; }

    /*!
     * Returns the id of the user logo.
     */
    int getLogo() const {
        return players_.current().getLogo();
    }

    /*!
     * Sets the id of the user's logo.
     */
    void setLogo(int new_logo) {
        players_.current().setLogo(new_logo);
    }

    /*!
     * Returns the logo colour.
     */
    int getLogoColour() const {
        return players_.current().getLogoColour();
    }

    /*!
     * Sets the colour of the user's logo.
     */
    void setLogoColour(int colour);

    /*!
     * Returns the user's company name.
     */
    const char *getCompanyName() const {
        return players_.current().companyName().c_str();
    }

    /*!
     * Sets the user's company name.
     */
    void setCompanyName(const char *name) {
        players_.current().setCompanyName(name);
    }

    /*!
     * Returns the user's name.
     */
    const char *getUserName() const {
        return players_.current().userName().c_str();
    }

    /*!
     * Sets the user's name.
     */
    void setUserName(const char *name) {
        players_.current().setUserName(name);
    }

    /*!
     * Returns the user's money.
     */
    uint32_t getMoney() const {
        return players_.current().getMoney();
    }

    /*!
     * Sets the user's money.
     */
    void setMoney(uint32_t m) {
        players_.current().setMoney(m);
    }

    void increaseMoney(uint32_t amount) {
        players_.current().increaseMoney(amount);
    }

    void decreaseMoney(uint32_t amount) {
        players_.current().decreaseMoney(amount);
    }

    bool canAfford(uint32_t amount) {
        return players_.current().canAfford(amount);
    }

    fs_knl::ResearchManager &researchManager() {
        return researchMan_;
    }

    //! Return the current time
    fs_knl::GameTime currentTime() { return players_.current().time(); }

    //! Returns the Block at the given index.
    Block & getBlock(int index);

    /*!
     * Returns the index of the current selected region on map menu.
     */
    uint8_t getSelectedBlockId() { return players_.current().selectedBlockId(); }

    //! Convenience method to get the selected block
    Block & getSelectedBlock();

    /*!
     * Sets the index of the current selected region on map menu.
     * \param index The region index (between 0 and 49 inclusive)
     */
    void setSelectedBlockId(uint8_t index) { players_.current().setSelectedBlockId(index); }

    //! Returns the block's color depending on who owns it
    uint8_t get_owner_color(Block & blk);

    //! Update state when finishing a mission
    void mark_selected_block_completed();

    /*!
     * Original `debrief` (0x18ff0): each person killed during a completed
     * mission costs the country 100 people.
     */
    void decreasePopulation(uint8_t blockId, uint32_t amount);

    /*!
     * Re-derives every country's playability (BLK_AVAIL / BLK_UNAVAIL) from
     * the original `can_i_play_this_city` predicate. Player-owned countries
     * (BLK_FINISHED / BLK_REBEL) keep their state; every other country becomes
     * available when it is West Europe, rebellious, or a neighbour of a
     * player-owned non-rebellious country. Called after every event that
     * changes ownership or happiness.
     */
    void refreshAvailability();

    //! Cheat method to enable all missions
    void cheatEnableAllMission();

    //! Cheat method to replay finished mission
    void cheatReplayMission() { replay_mission_ = true; }

    //! Tells if cheat mode Replay missions is on
    bool canReplayMission() { return replay_mission_; }

    //! Adds the given amount to the selected block tax rate.
    bool addToTaxRate(int amount);

    //! Returns a revenue for a given population and rate.
    int getTaxRevenue(int population, int rate);

    //! Do all time related updates
    bool addElapsedTime(uint32_t elapsed) { return players_.current().timeRef().updateTime(elapsed); }

    //! Selects the original `process_day` budget of the running loop
    //! (mission 0x3f0 vs strategic menus 0xfc0). See `GameTime::setMenuClock`.
    void setMenuClock(bool menu) { players_.current().timeRef().setMenuClock(menu); }

    //! Original `cheats_speedup` (`WATCH THE CLOCK`). Must mutate the stored
    //! clock, not the copy returned by `currentTime()`.
    void cheatAccelerateTime() { players_.current().timeRef().cheatAccelerateTime(); }
    //! Update population, status and returns money
    uint32_t updateCountries();

private:
    //! Destroy GameSession resources
    void destroy();

    //! Original process_day's ComputerPlaysMap: enemy syndicates expand into
    //! neighbouring countries (owners is the 0 = player / 1..7 = enemy array).
    void computerPlaysMap(int8_t *owners);

    //! Fills `owners` with the original ownership array (0 = player).
    void buildOwners(int8_t *owners);


    /*! The eight player slots (`players[8]` + `Network__Slot`). */
    PlayerManager players_;

    /*! Cheat flag to tell that all missions are playable.*/
    bool enable_all_mis_;
    /*! Cheat flag to enable replay of finished missions. */
    bool replay_mission_;
    /*! Manager for researches. */
    fs_knl::ResearchManager researchMan_;
};

#define g_Session   GameSession::singleton()

#endif //CORE_GAME_SESSION_H
