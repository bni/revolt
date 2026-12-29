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

#include "playermanager.h"

Player::Player() {
    reset();
}

void Player::reset() {
    logo_ = 0;
    logoColour_ = 0;
    money_ = 30000;
    companyName_.clear();
    userName_.clear();
    time_.reset();
    selectedBlockId_ = 0;
}

PlayerManager::PlayerManager()
    : currentSlot_(0), isMultiplayer_(false), numberOfSlots_(1) {
    reset();
}

void PlayerManager::reset() {
    for (Player &p : players_) {
        p.reset();
    }
    currentSlot_ = 0;
    isMultiplayer_ = false;
    numberOfSlots_ = 1;
}
