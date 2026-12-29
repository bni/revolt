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

#ifndef CORE_PLAYER_MANAGER_H
#define CORE_PLAYER_MANAGER_H

#include <array>
#include <cstdint>
#include <string>
#include <utility>

#include "fs-kernel/model/time.h"

/*!
 * The strategic state of one player.
 *
 * The original game keeps eight of these in the `players` global (8 x 1047
 * bytes) and the savegame dumps all of them. Each record owns the campaign
 * data of its network slot: money, the day/year clock, the logo, the two names
 * and the roster (see `re/docs/17-save-format.md`). Only slot 0 is ever live in
 * this port — multiplayer/network transport is not implemented — but modelling
 * all eight slots is what makes reading and writing an original `.gam` faithful.
 *
 * `research`, `weapons`, `cybmods`, the country table and `selected_team` are
 * *session-global* in the original (written once, not per slot), so they stay
 * on the session rather than here.
 */
class Player {
public:
    Player();

    //! Resets the record to the "new campaign" defaults.
    void reset();

    int getLogo() const { return logo_; }
    void setLogo(int logo) { logo_ = logo; }

    int getLogoColour() const { return logoColour_; }
    void setLogoColour(int colour) { logoColour_ = colour; }

    const std::string &companyName() const { return companyName_; }
    void setCompanyName(const char *name) { companyName_ = name; }
    void setCompanyName(std::string name) { companyName_ = std::move(name); }

    const std::string &userName() const { return userName_; }
    void setUserName(const char *name) { userName_ = name; }
    void setUserName(std::string name) { userName_ = std::move(name); }

    uint32_t getMoney() const { return money_; }
    void setMoney(uint32_t money) { money_ = money; }
    void increaseMoney(uint32_t amount) { money_ += amount; }
    void decreaseMoney(uint32_t amount) {
        if (amount > money_) {
            amount = money_;
        }
        money_ -= amount;
    }
    bool canAfford(uint32_t amount) const { return money_ >= amount; }

    //! The current time (returns a copy, matching the historical API).
    fs_knl::GameTime time() const { return time_; }
    //! The current time, mutable (used to advance/cheat the clock).
    fs_knl::GameTime &timeRef() { return time_; }

    uint8_t selectedBlockId() const { return selectedBlockId_; }
    void setSelectedBlockId(uint8_t index) {
        if (index < 50) {
            selectedBlockId_ = index;
        }
    }

private:
    int logo_;
    int logoColour_;
    uint32_t money_;
    std::string companyName_;
    std::string userName_;
    fs_knl::GameTime time_;
    uint8_t selectedBlockId_;
};

/*!
 * The eight player slots of a session (`players[8]` + `Network__Slot`).
 *
 * `currentSlot_` is the original `Network__Slot` (always 0 in single player),
 * `isMultiplayer_` the original `is_multiplayer_game` and `numberOfSlots_` the
 * original `Network__NumberOfSlots`. They are exposed so the save/load code and
 * the ownership rules read the right slot instead of hard-coding `0`.
 */
class PlayerManager {
public:
    //! Number of player slots in the original `players` global.
    static constexpr int kMaxPlayer = 8;

    PlayerManager();

    //! Resets every slot and restores the single-player defaults.
    void reset();

    //! The slot the local player currently controls.
    int currentSlot() const { return currentSlot_; }
    void setCurrentSlot(int slot) {
        if (slot >= 0 && slot < kMaxPlayer) {
            currentSlot_ = slot;
        }
    }

    bool isMultiplayer() const { return isMultiplayer_; }
    void setMultiplayer(bool value) { isMultiplayer_ = value; }

    int numberOfSlots() const { return numberOfSlots_; }
    void setNumberOfSlots(int count) { numberOfSlots_ = count; }

    Player &current() { return players_[currentSlot_]; }
    const Player &current() const { return players_[currentSlot_]; }

    Player &player(int slot) { return players_[slot]; }
    const Player &player(int slot) const { return players_[slot]; }

    //! Returns the owner value (original `country_states+2`) used by the local player.
    uint8_t playerOwner() const { return static_cast<uint8_t>(currentSlot_); }

private:
    std::array<Player, kMaxPlayer> players_;
    int currentSlot_;
    bool isMultiplayer_;
    int numberOfSlots_;
};

#endif // CORE_PLAYER_MANAGER_H
