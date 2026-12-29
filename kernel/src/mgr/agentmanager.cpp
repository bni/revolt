/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2011  Joey Parrish  <joey.parrish@gmail.com>
 *   Copyright (C) 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-kernel/mgr/agentmanager.h"

#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "fs-utils/misc/random.h"

#include "fs-kernel/mgr/weaponmanager.h"
#include "fs-kernel/mgr/modmanager.h"

namespace fs_knl {

const char * const g_AgentNames[] = {
    "AFSHAR",
    "ARNOLD",
    "BAIRD",
    "BALDWIN",
    "BLACK",
    "BOYD",
    "BOYESEN",
    "BRAZIER",
    "BROWN",
    "BUSH",
    "CARR",
    "CHRISMAS",
    "CLINTON",
    "COOPER",
    "CORPES",
    "COX",
    "DAWSON",
    "DONKIN",
    "DISKETT",
    "DUNNE",
    "EDGAR",
    "EVANS",
    "FAIRLEY",
    "FAWCETT",
    "FLINT",
    "FLOYD",
    "GRIFFITHS",
    "HARRIS",
    "HASTINGS",
    "HERBERT",
    "HICKMAN",
    "HICKS",
    "HILL",
    "JAMES",
    "JEFFERY",
    "JOESEPH",
    "JOHNSON",
    "JOHNSTON",
    "JONES",
    "LEWIS",
    "LINDSELL",
    "LOCKLEY",
    "MARTIN",
    "MCENTEE",
    "MCLAUGHIN",
    "MOLYNEUX",
    "MUNRO",
    "MORRIS",
    "MUMFORD",
    "NIXON",
    "PARKER",
    "PRATT",
    "REID",
    "RENNIE",
    "RICE",
    "RIPLEY",
    "ROBERTSON",
    "ROMANO",
    "SEAT",
    "SEN",
    "SHAW",
    "SIMMONS",
    "SNELLING",
    "TAYLOR",
    "TROWERS",
    "WEBLEY",
    "WELLESLEY",
    "WILD",
    "WILLIS",
    nullptr
};
const int g_NumAgentNames = sizeof(g_AgentNames) / sizeof(char *) - 1; // minus one accounts for the NULL at the end of the names list

int const AgentManager::MAX_AGENT = 18;

AgentManager::AgentManager() {
    nextName_ = 0;
    for (int i = 0; i != MAX_AGENT; ++i)
        agents_.add(nullptr);
}

void AgentManager::loadAgents() {
    // TODO : load names from file
}

void AgentManager::destroy() {
    for (uint8_t i = 0; i != MAX_AGENT; ++i) {
        if (agents_.get(i)) {
            delete agents_.get(i);
            agents_.setAt(i, nullptr);
        }
    }

    clearSquad();
}

const char *AgentManager::getNewAgentName() {
    // Faithful port of the original GetTeamMemberName (0x23540): start from a
    // random name index, then skip any name already used by one of the team's
    // agent slots (the original wraps back to the start when ch reaches 0x45).
    uint8_t nameIndex = static_cast<uint8_t>(fs_utl::Random::nextU(g_NumAgentNames));

    for (;;) {
        bool alreadyUsed = false;
        for (uint8_t i = 0; i < MAX_AGENT; i++) {
            Agent *pAgent = agents_.get(i);
            if (pAgent != nullptr && strcmp(pAgent->getName(), g_AgentNames[nameIndex]) == 0) {
                alreadyUsed = true;
                break;
            }
        }

        if (!alreadyUsed) {
            break;
        }

        nameIndex = static_cast<uint8_t>(nameIndex + 1);
        if (nameIndex >= g_NumAgentNames) {
            nameIndex = 0;
        }
    }

    return g_AgentNames[nameIndex];
}

void AgentManager::reset(bool onlyWomen) {
    // First delete existing agents
    destroy();

    // Then recreate the first 8 available agents.
    // The original set_default_player (0x23880) draws the gender first (the low
    // bit of a random(3)), then asks GetTeamMemberName (0x23540) for an unused
    // name.
    for (uint8_t i = 0; i < 8; i++) {
        // The original divides a zero-extended (unsigned) state, so this is
        // `random(3) & 1` over [0, 3). data_5e5bc bit 0 selects the body-sprite
        // block: 0 = male, 1 = female (see data_5b55c).
        bool male = (fs_utl::Random::nextU(3) & 1) == 0;
        if (onlyWomen) {
            male = false;
        }

        auto pAgent = new Agent(getNewAgentName(), male);
        pAgent->addWeapon(WeaponInstance::createInstance(pWeaponManager_->getWeapon(Weapon::Pistol)));

        agents_.setAt(i, pAgent);
        // Adds the first 4 agents to the squad
        if (i < Squad::kMaxSlot) {
            setSquadMember(i, pAgent);
        }
    }
}

void AgentManager::destroyAgentSlot(size_t squadSlot) {
    Agent *p_agent = squadMember(squadSlot);
    setSquadMember(squadSlot, nullptr);
    for (uint8_t inc = 0; inc < MAX_AGENT; inc++) {
        if (agent(inc) == p_agent) {
            delete agents_.get(inc);
            agents_.setAt(inc, nullptr);
            return;
        }
    }
}
Agent* AgentManager::createAgent(bool onlyWomen)
{
    for (uint8_t i = 0; i < MAX_AGENT; i++) {
        if (agents_.get(i) == nullptr) {
            bool male = (fs_utl::Random::nextU(3) & 1) == 0;
            if (onlyWomen) {
                male = false;
            }

            auto pAgent = new Agent(getNewAgentName(), male);
            agents_.setAt(i, pAgent);
            return pAgent;
        }
    }
    return nullptr;
}

void AgentManager::clearSquad() {
    for (size_t s=0; s<Squad::kMaxSlot; s++) {
        a_squad_[s] = nullptr;
    }
}

//! Returns true if the slot holds an agent and if he's active
bool AgentManager::isSquadSlotActive(size_t slotId) {
    assert(slotId < Squad::kMaxSlot);
    return a_squad_[slotId] && a_squad_[slotId]->isActive();
}


/*!
 * Return the slot id for the given agent.
 * @param pAgent can be null
 * @return 
 */
size_t AgentManager::getSquadSlotForAgent(Agent *pAgent) {
    if (pAgent) {
        for (size_t i=0; i<Squad::kMaxSlot; i++) {
            if (pAgent == a_squad_[i]) {
                return i;
            }
        }
    }
    return Squad::kMaxSlot;
}

}
