/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2012, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-kernel/model/squad.h"

#include "fs-kernel/model/ped.h"

namespace fs_knl {

const size_t Squad::kMaxSlot = 4;
const size_t Squad::kSlot1 = 0;
const size_t Squad::kSlot2 = 1;
const size_t Squad::kSlot3 = 2;
const size_t Squad::kSlot4 = 3;

//! Default constructor
Squad::Squad() {
    clear();
}

void Squad::clear() {
    for (size_t s = 0; s < kMaxSlot; s++) {
        members_[s] = nullptr;
    }
    size_ = 0;
}

/*!
* Sets an agent in the squad at the given index.
* \param slotId The agent's index in the team (from 0 to 3)
* \param pPedAgent The new agent
*/
void Squad::setMember(size_t slotId, PedInstance *pPedAgent) {
    assert(slotId < kMaxSlot);
    members_[slotId] = pPedAgent;

    // recount the number of agent
    size_ = 0;
    for (const auto& agent : members_) {
        if (agent) {
            size_++;
        }
    }
}

//! Returns the agent on the given slot
PedInstance * Squad::member(size_t slotId) {
    assert(slotId < kMaxSlot);
    return members_[slotId];
}

/*!
 * Returns true if one living agent has a scanner.
 */
bool Squad::hasScanner() {
    for (const auto& pAgent : members_) {
        if (pAgent && pAgent->isAlive()) {
            if (pAgent->hasWeapon(Weapon::Scanner)) {
                return true;
            }
        }
    }

    // No agent has a scanner
    return false;
}

/*!
 * Check if all agents are dead.
 * \return true if at least one agent is alive.
 */
bool Squad::isAllDead() {
    for (const auto& pAgent : members_) {
        if (pAgent && pAgent->isAlive()) {
            return false;
        }
    }

    // No agent is alive
    return true;
}

void Squad::getPositionInSquadFormation(size_t slotId, TilePoint *pPosition,
        bool wideFormation) {
    // The packet coordinates are world units (one tile = 256). The original
    // applies the offsets to the packet's world x/y and stores them straight
    // into person[0x2e]/0x30, so a formation offset can leave the clicked
    // tile; converting back to a TilePoint reproduces that.
    int wx = pPosition->tx * 256 + pPosition->ox;
    int wy = pPosition->ty * 256 + pPosition->oy;
    getFormationWorldPosition(slotId, wideFormation, &wx, &wy);
    pPosition->tx = wx / 256;
    pPosition->ox = wx % 256;
    pPosition->ty = wy / 256;
    pPosition->oy = wy % 256;
}

void Squad::getFormationWorldPosition(size_t slotId, bool wideFormation,
        int *pWx, int *pWy) {
    // Original func_25c58 (0x23) / func_25cd6 (0x3a). Both discard the packet's
    // sub-tile byte (`(x & 0xff00)`) and key the offset on the team-member
    // index: x uses (i >> 1), y uses (i & 1).
    const int i = static_cast<int>(slotId);
    const int xTile = *pWx & 0xff00;
    const int yTile = *pWy & 0xff00;
    if (wideFormation) {
        // func_25cd6: a 512-unit 2x2 spread centred on the packet tile.
        *pWx = xTile + ((((i >> 1) * 2) - 1) << 9) + ((i >> 1) << 7) + 0x40;
        *pWy = yTile + ((((i & 1) * 2) - 1) << 9) + ((i & 1) << 7) + 0x40;
    } else {
        // func_25c58: a 128-unit 2x2 grid inside the packet tile.
        *pWx = xTile + ((i >> 1) << 7) + 0x40;
        *pWy = yTile + ((i & 1) << 7) + 0x40;
    }
}

/*!
 * Advance the iterator if the current element does not match the criteria
 */
void Squad::SquadIterator::advanceIfNeeded() {
    while (current != end) {
        if (*current == nullptr || (checkHealth_ && !(*current)->isAlive())) {
            ++current;
        } else {
            break;
        }
    }
}

}