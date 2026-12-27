/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2012, 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "menus/squadselection.h"

#include "fs-kernel/model/ped.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/model/mission.h"


/*!
 * Default constructor.
 */
SquadSelection::SquadSelection() {
    pSquad_ = nullptr;
    selected_agents_ = 0;
    leader_ = 0;
}

/*!
 * Sets the squad and selects the first selectable agent.
 * Pre existing selection has been cleared.
 * \param pSquad The current squad.
 */
void SquadSelection::setSquad(fs_knl::Squad *pSquad) {
    clear();
    pSquad_ = pSquad;

    for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
        // try to select agent. if true means agent has been selected
        if (selectAgent(i, false)) {
            break;
        }
    }
}

/*!
 * Clear current selection.
 */
void SquadSelection::clear() {
    selected_agents_ = 0;
}

/*!
 * Returns the number of selected agents
 * \return 0 if no agent is selected.
 */
size_t SquadSelection::size() {
    size_t agents = 0;

    for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
        if (isAgentSelected(i)) {
            agents++;
        }
    }

    return agents;
}

/*!
 * Selects or deselects the agent on the given slot.
 * \param agentNo
 * \param addToGroup True if agent is added to the selection.
 * \return True if agent has been selected or deselected.
 */
bool SquadSelection::selectAgent(size_t agentNo, bool addToGroup) {
    if (isAgentSelectable(agentNo)) {
        // saves the current selection to check if it changes
        size_t oldSelection = selected_agents_;
        if (addToGroup) {
            // Add/remove to the group
            selected_agents_ ^= 1 << agentNo;
            // check if leader was deselected
            checkLeader(agentNo);
        } else {
            selected_agents_ = 1 << agentNo;
            leader_ = agentNo;
        }

        return oldSelection != selected_agents_;
    }

    return false;
}

/*!
 * Deselects an agent. Called when an agent died.
 * \param p_ped The agent to deselect.
 */
void SquadSelection::deselectAgent(fs_knl::PedInstance *p_ped) {
    for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
        if (pSquad_->member(i) == p_ped) {
            selected_agents_ &= ~(1 << i);
            // check if leader was deselected
            checkLeader(i);
            return;
        }
    }
}

/*!
 * Selects all agents.
 * \param b_selectAll True to select, false deselect
 */
void SquadSelection::selectAllAgents(bool b_selectAll) {
    if (b_selectAll) {
        // Select all agents
        for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
            if (isAgentSelectable(i)) {
                selected_agents_ |= 1 << i;
            }
        }
    } else {
        // Deselect all except leader
        selected_agents_ = 1 << leader_;
    }
}

/*!
 * Returns true if agent is active and alive.
 */
bool SquadSelection::isAgentSelectable(size_t agentNo) {
    fs_knl::PedInstance *pPed = pSquad_->member(agentNo);
    return  pPed && pPed->isAlive();
}

/*!
 * checks if leader has been deselected then finds
 * a new leader.
 */
void SquadSelection::checkLeader(size_t agentNo) {
    if (agentNo == leader_) {
        // The leader has been deselected
        // find another leader among the remaining selection
        for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
            if (isAgentSelectable(i) && leader_ != i) {
                leader_ = i;
                break;
            }
        }
    }
}

/*!
 * Deselects the leader selected weapon and for the other agents, it depends
 * on the leader's weapon.
 */
void SquadSelection::deselectWeaponOfSameCategory(fs_knl::Weapon *pWeaponFromLeader) {
    bool categoryShooting = pWeaponFromLeader->canShoot();
    for (Iterator it = begin(); it != end(); ++it) {
        fs_knl::PedInstance *pAgent = *it;
        fs_knl::WeaponInstance *pWeaponToDeselect = pAgent->selectedWeapon();
        if (pWeaponToDeselect != nullptr) {
            if (pAgent == leader() ||
                (categoryShooting && pWeaponToDeselect->getClass()->canShoot()) ||
                pWeaponToDeselect->isInstanceOf(pWeaponFromLeader->getType())) {
                pAgent->stopUsingWeapon();
                pAgent->deselectWeapon();
            }
        }
    }
}

/*!
 * Selects the given weapon for the leader and updates weapon selection
 * for other selected agents.
 * \param weapon_idx The index in the leader inventory of the weapon to select.
 * \param apply_to_all In case of Medikit, all selected agents must use one.
 */
void SquadSelection::selectWeaponFromLeader(uint8_t weapon_idx, bool applySelectionToAll) {
    fs_knl::PedInstance *pLeader = leader();
    fs_knl::WeaponInstance *pLeaderWeapon = pLeader->weapon(weapon_idx);
    if (pLeaderWeapon == nullptr) {
        return;
    }

    // Queue the original 0x05/0x25 packet (make_packet); the leader-specific
    // matching is applied by Mission::applyPlayerCommand on the next tick.
    fs_knl::PlayerCommand cmd;
    cmd.type = (size() > 1) ? fs_knl::kCPActGroupSelectWeapon : fs_knl::kCPActSelectWeapon;
    cmd.weaponIndex = weapon_idx;
    cmd.pLeader = pLeader;
    cmd.applySelectionToAll = applySelectionToAll;

    std::vector<fs_knl::PedInstance *> agents;
    for (Iterator it = begin(); it != end(); ++it) {
        agents.push_back(*it);
    }
    if (pMission_ != nullptr) {
        pMission_->queuePlayerCommand(cmd, agents);
    }
}

/*!
 * Choose the first agent who has free space in his inventory and send
 * him pickup weapon (original process_action 0x0A / func_2627c).
 * \param pWeapon The weapon to pickup
 */
void SquadSelection::pickupWeapon(fs_knl::WeaponInstance *pWeapon) {
    for (Iterator it = begin(); it != end(); ++it)
    {
        fs_knl::PedInstance *pAgent = *it;
        // Agent has space in inventory
        if (pAgent->numWeapons() < fs_knl::WeaponHolder::kMaxHoldedWeapons) {
            fs_knl::PlayerCommand cmd;
            cmd.type = fs_knl::kCPActUseThing;
            cmd.pTarget = pWeapon;
            std::vector<fs_knl::PedInstance *> agents = { pAgent };
            if (pMission_ != nullptr) {
                pMission_->queuePlayerCommand(cmd, agents);
            }
            break;
        }
    }
}

/*!
 * All selected agents that are not in a vehicle follows the given pedestrian.
 * The order is queued as the original 0x09/0x29 packet and executed on the next
 * simulation tick.
 * \param pPed The ped to follow
 */
void SquadSelection::followPed(fs_knl::PedInstance *pPed) {
    fs_knl::PlayerCommand cmd;
    cmd.type = (size() > 1) ? fs_knl::kCPActGroupFollowPerson : fs_knl::kCPActFollowPerson;
    cmd.pTarget = pPed;

    std::vector<fs_knl::PedInstance *> agents;
    for (Iterator it = begin(); it != end(); ++it) {
        agents.push_back(*it);
    }
    if (pMission_ != nullptr) {
        pMission_->queuePlayerCommand(cmd, agents);
    }
}

/*!
 * Selected agents enter or leave the given vehicle. The order is queued as the
 * original 0x04/0x24 packet (walk to thing / get in or out).
 * \param pVehicle The vehicle
 */
void SquadSelection::enterOrLeaveVehicle(fs_knl::Vehicle *pVehicle) {
    fs_knl::PlayerCommand cmd;
    cmd.type = (size() > 1) ? fs_knl::kCPActGroupGotoThing : fs_knl::kCPActGotoThing;
    cmd.pTarget = pVehicle;

    std::vector<fs_knl::PedInstance *> agents;
    for (Iterator it = begin(); it != end(); ++it) {
        agents.push_back(*it);
    }
    if (pMission_ != nullptr) {
        pMission_->queuePlayerCommand(cmd, agents);
    }
}

/*!
 * Tells every agent in the selection to go to the given point. The order is
 * queued as the original 0x03/0x23 packet; agents in a drivable vehicle will
 * use the vehicle and the others walk, and a multi-agent order uses the squad
 * formation.
 * \param mapPt The destination point
 */
void SquadSelection::moveTo(const fs_knl::TilePoint &mapPt) {
    fs_knl::PlayerCommand cmd;
    cmd.type = (size() > 1) ? fs_knl::kCPActGroupGotoPoint : fs_knl::kCPActGotoPoint;
    cmd.tile = mapPt;

    std::vector<fs_knl::PedInstance *> agents;
    for (Iterator it = begin(); it != end(); ++it) {
        agents.push_back(*it);
    }
    if (pMission_ != nullptr) {
        pMission_->queuePlayerCommand(cmd, agents);
    }
}

/*!
 * Each selected agent will use his weapon and shoot at the given target
 * (original 0x08/0x28 packet).
 * \param aimedLocW Where the agent must shoot
 */
void SquadSelection::shootAt(const fs_knl::WorldPoint &aimedLocW) {
    fs_knl::PlayerCommand cmd;
    cmd.type = (size() > 1) ? fs_knl::kCPActGroupUseWeapon : fs_knl::kCPActUseWeapon;
    cmd.point = aimedLocW;

    std::vector<fs_knl::PedInstance *> agents;
    for (Iterator it = begin(); it != end(); ++it) {
        agents.push_back(*it);
    }
    if (pMission_ != nullptr) {
        pMission_->queuePlayerCommand(cmd, agents);
    }
}

void SquadSelection::stopShooting() {
    fs_knl::PlayerCommand cmd;
    cmd.type = (size() > 1) ? fs_knl::kCPActGroupClearTarget : fs_knl::kCPActClearTarget;

    std::vector<fs_knl::PedInstance *> agents;
    for (Iterator it = begin(); it != end(); ++it) {
        agents.push_back(*it);
    }
    if (pMission_ != nullptr) {
        pMission_->queuePlayerCommand(cmd, agents);
    }
}

/*!
 * Applies Panic Mode to every selected agent: all their IPA amounts
 * are pushed to the maximum.
 */
void SquadSelection::triggerPanicMode() {
    for (Iterator it = begin(); it != end(); ++it) {
        (*it)->triggerPanicMode();
    }
}

/**
 * Return true if the given object is in the line of fire of at least
 * one selected agent.
 * \param pMission Mission*
 * \param pTarget ShootableMapObject*
 * \return bool
 */
bool SquadSelection::isTargetInRange(fs_knl::Mission *pMission, fs_knl::ShootableMapObject *pTarget) {
    for (Iterator it = begin(); it != end(); ++it) {
        if ((*it)->isArmed()) {
            fs_knl::WorldPoint shooterPosW((*it)->position());
            shooterPosW.z += (*it)->sizeZ() >> 1;
            fs_knl::WeaponInstance *pWeapon = (*it)->selectedWeapon();

            fs_knl::Mission::BlockerCriteria crits;
            crits.maxr = pWeapon->range();
            crits.pOrigin = *it;
            uint8_t blockRes = pMission->checkIfBlockersInShootingLine(shooterPosW, crits, &pTarget);

            if (blockRes == 1) {
                return true;
            }
        }
    }

    return false;
}
