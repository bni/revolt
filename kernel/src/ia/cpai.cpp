/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2027  Björn Nilsson <bnilsson@me.com>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as
 *  published by the Free Software Foundation, either version 3 of
 *  the License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "fs-kernel/ia/cpai.h"

#include "fs-kernel/model/damage.h"
#include "fs-kernel/model/ipastim.h"
#include "fs-kernel/model/mission.h"
#include "fs-kernel/model/ped.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/model/weapon.h"

namespace fs_knl {

/*!
 * Original `vtable_34568`: the combat-strength weight added for each loaded
 * weapon type (indexed by weapon type - 2). Types outside 2..9 contribute 0.
 */
//! Maps an original weapon type code to the Revolt WeaponType (shared with the
//! player packet bridge in `mission.cpp`).
static Weapon::WeaponType cpWeaponFromOriginal(uint8_t originalType) {
    return Weapon::fromOriginalType(originalType);
}

//! Original `choose_best_weapon`: re-pick the best loaded shooting weapon.
static void cpSelectBestWeapon(PedInstance *pPed) {
    pPed->deselectWeapon();
    pPed->selectShootingWeaponWithAmmo();
}

/*!
 * Original `func_26c98` (the process_action 0x11 `choose_best_weapon` handler)
 * resets the three IPA effect bytes (person+0x49/0x4d/0x51) to 0xff.
 */
static void cpBoostIpa(PedInstance *pPed) {
    pPed->adrenaline().setEffect256(0xff);
    pPed->intelligence().setEffect256(0xff);
    pPed->perception().setEffect256(0xff);
}

static void cpSelectWeaponOfType(PedInstance *pPed, uint8_t originalType) {
    Weapon::WeaponType type = cpWeaponFromOriginal(originalType);
    if (type == Weapon::Unknown) {
        return;
    }
    for (size_t i = 0; i < pPed->numWeapons(); ++i) {
        WeaponInstance *pWeapon = pPed->weapon(i);
        if (pWeapon != nullptr && pWeapon->isInstanceOf(type)) {
            pPed->selectWeapon(pWeapon);
            return;
        }
    }
}

//! True for the process_action types that iterate the agent's team.
static bool cpIsGroupAction(uint8_t action) {
    return action == kCPActGroupGotoPoint || action == kCPActGroupGotoThing ||
           action == kCPActGroupSelectWeapon || action == kCPActGroupSetPlayerOffset ||
           action == kCPActGroupBestWeapon || action == kCPActGroupUseWeapon ||
           action == kCPActGroupFollowPerson ||
           action == kCPActGroupClearTarget || action == kCPActGroupSetAimX ||
           action == kCPActGroupSetAimY || action == kCPActGroupSetAimZ ||
           action == kCPActGroupState1C || action == kCPActGroupExplode ||
           action == kCPActGroupBestWeapon2 ||
           action == kCPActGroupSetAim ||
           action == kCPActGroupReloadWeapon || action == kCPActGroupNetworkInit ||
           action == kCPActGroupAim || action == kCPActGroupLeaveVehicle ||
           action == kCPActGroupFormation;
}

static int cpWeaponStrengthWeight(Weapon::WeaponType type) {
    switch (type) {
        case Weapon::Pistol: return 1;
        case Weapon::GaussGun: return 1000;
        case Weapon::Shotgun: return 7;
        case Weapon::Uzi: return 3;
        case Weapon::Minigun: return 14;
        case Weapon::Laser: return 112;
        case Weapon::Flamer: return 2;
        case Weapon::LongRange: return 5;
        default: return 0;
    }
}

CPObjectiveList::CPObjectiveList() {
    objectives_.resize(kMaxObjectives);
}

CPObjectiveList::CPObjectiveList(std::vector<CPObjective> objectives)
        : objectives_(std::move(objectives)) {}

int CPObjectiveList::firstObjectiveInList(int index) const {
    if (index < 0 || index >= count()) {
        return -1;
    }
    int current = index;
    // Bounded to avoid an infinite loop on a corrupt (cyclic) list.
    for (int guard = 0; guard < kMaxObjectives; ++guard) {
        int16_t next = objectives_[current].next;
        if (next == 0) {
            return current;
        }
        if (next < 0 || next >= count()) {
            return -1;
        }
        current = next;
    }
    return -1;
}

bool CPObjectiveList::canAgentDoMission(const CPAgent &agent,
        const CPObjective &objective) const {
    // The objective belongs to a specific team, unless marked "any".
    if (objective.owner != kCPObjectiveAnyOwner && agent.team != objective.owner) {
        return false;
    }
    // Type 3 objectives are bound to a team stored in the x field.
    if (objective.type == kCPObjType3 && objective.x != agent.team) {
        return false;
    }
    // Some objectives require the agent to own a weapon (the original
    // `CPCanAgentDoMission` asks `person_has_weapon(ped, 0xc)`). The original
    // level-file weapon type codes are one above the port's WeaponType enum, so
    // 0xc is the TimeBomb (the AccessCard is 0xd).
    if ((objective.flags & kCPObjNeedsWeapon) != 0) {
        if (agent.pPed == nullptr || !agent.pPed->hasWeapon(Weapon::TimeBomb)) {
            return false;
        }
    }
    return true;
}

int CPObjectiveList::getObjective(const CPAgent &agent) const {
    // First pass: a free objective that is explicitly marked (flag4).
    for (int i = 1; i < count(); ++i) {
        const CPObjective &o = objectives_[i];
        if ((o.flags & (kCPObjFlag10 | kCPObjFlag40)) != 0) {
            continue;
        }
        if (o.next != 0) {
            continue;
        }
        if (!canAgentDoMission(agent, o)) {
            continue;
        }
        if (o.flag4 != 0) {
            return i;
        }
    }

    // Second pass: any free objective the agent can do.
    for (int i = 1; i < count(); ++i) {
        const CPObjective &o = objectives_[i];
        if ((o.flags & (kCPObjFlag10 | kCPObjFlag40)) != 0) {
            continue;
        }
        if (o.next != 0) {
            continue;
        }
        if (!canAgentDoMission(agent, o)) {
            continue;
        }
        return i;
    }

    return -1;
}

void CPManager::setConfig(uint8_t teamsCount, uint8_t teamSize, uint8_t processInterval, uint8_t levelInit) {
    teamsCount_ = teamsCount;
    teamSize_ = teamSize;
    processInterval_ = processInterval;
    levelInit_ = levelInit;
}

void CPManager::setAgents(std::vector<CPAgent> agents) {
    agents_ = std::move(agents);
    processTimer_ = 0;
    lastProcessTime_ = 0;
    turnCount_ = 0;
}

void CPManager::process() {
    ++processTimer_;
    // Original process_computer_players: a turn runs once the timer has
    // advanced by process_interval since the last turn.
    if (processTimer_ - lastProcessTime_ < processInterval_) {
        return;
    }
    lastProcessTime_ = processTimer_;

    for (CPAgent &agent : agents_) {
        // 0x0d = freshly initialised, 0x05 = idle: skip (original CPDoTurn gate).
        if (agent.status == 0x0D || agent.status == 0x05) {
            continue;
        }
        doTurn(agent);
    }
    ++turnCount_;
}

void CPManager::doTurn(CPAgent &agent) {
    if (agent.pPed == nullptr) {
        return;
    }

    // Original CPDoTurn: a dying/dead ped is parked in status 5 and skipped
    // (`testb $0x1,0xb(%ebp); movb $0x5,0x3(%ebx); jmp ...`). Without this the
    // dead agent kept receiving a fresh follow order every turn and its corpse
    // slid toward the target.
    if (agent.pPed->isDead()) {
        agent.status = 0x05;
        return;
    }

    // Original InitAComputerPlayer (0x15660) leaves the CP agent with a
    // wielded weapon (`person[0x44]`); the port only adds it to the inventory.
    // Without a selection `selectedWeapon()` is null, `CPDoTurn` refills
    // nothing and `CPFollowAndAttackTarget` can never fire -- the agent just
    // walks. Pick the best loaded weapon when the agent is empty-handed.
    if (agent.pPed->selectedWeapon() == nullptr) {
        cpSelectBestWeapon(agent.pPed);
    }

    // Original CPDoTurn: the wielded weapon is refilled to a quarter of its
    // magazine (weapon_max_ammo / 4) at the start of every turn.
    if (WeaponInstance *pWeapon = agent.pPed->selectedWeapon()) {
        if (pWeapon->usesAmmo()) {
            pWeapon->setAmmoRemaining(pWeapon->ammoCapacity() / 4);
        }
    }

    // Pick the objective the agent's team may perform (CPGetObjective) and run
    // its setup (CPSetupNewObjective).
    int objIndex = objectives_.getObjective(agent);
    // A slot with no objective type is not an objective: `CPGetObjective`
    // accepts the first free slot it meets (its `CPCanAgentDoMission` never
    // looks at the type), so on a level whose list holds unused zeroed slots
    // (e.g. mission 1) it returns one of those. `CPSetupNewObjective` no-ops on
    // an unknown type, so treat it as "no objective".
    if (objIndex >= 0
            && objectives_.objectiveAt(objIndex).type == kCPObjTypeUndefined) {
        objIndex = -1;
    }
    if (objIndex < 0) {
        // CPGetObjective fallback: when no listed objective is free it resets
        // the agent's `cmdidx` to 0 and returns, and the next `CPDoTurn`
        // executes `level__CPObjectives[0]` (the mission's default objective).
        // Several levels (e.g. mission 1) only define that slot -- a type-3
        // "attack the weakest player" entry -- so without this fallback their
        // enemy agents get no objective at all and stand idle instead of
        // reacting to a player who comes close.
        if (objectives_.count() > 0
                && objectives_.objectiveAt(0).type != kCPObjTypeUndefined) {
            objIndex = 0;
        }
    }
    agent.scratch = static_cast<uint32_t>(objIndex);
    if (objIndex >= 0) {
        configureObjective(agent, objectives_.objectiveAt(objIndex));
        executeObjective(agent, objectives_.objectiveAt(objIndex));
    }
}

void CPManager::executeObjective(CPAgent &agent, const CPObjective &objective) {
    // Original CPDoObjectiveStep (0x16550). Type 1 feeds its step to the
    // process_action command engine; the other types run the behaviours.
    switch (objective.type) {
        case kCPObjTypeGoto:
            // func_166xx type 1: the step type + coordinates are a command.
            processAction(agent, objective.stepType, objective.x, objective.y, objective.z);
            break;
        case kCPObjType3: {
            // func_1667a: if a target was set, follow and attack it; otherwise
            // the original picks the weakest player (`weakest_player`) and the
            // following turn walks/attacks it. `weakest_player` has no range
            // gate, so `CPFollowAndAttackTarget` (0x17300) walks up to the
            // target when it is out of weapon range. (The shipped missions'
            // neutral Perception makes `get_person_perception` return 0, so a
            // detection-range gate here would stop the mission-1 enemy agents
            // from ever reacting.)
            PedInstance *pTarget = resolvePed(agent.targetThingIdx);
            if (pTarget == nullptr) {
                pTarget = weakestPlayerAgent();
            }
            if (pTarget != nullptr) {
                followAndAttack(agent, pTarget, false);
            }
            break;
        }
        case kCPObjType5:
            // func_168aa: data_5c358[team] = objective.x (the team's list start).
            if (agent.team < teamObjectives_.size()) {
                teamObjectives_[agent.team] = static_cast<uint8_t>(objective.x);
            }
            break;
        case kCPObjType2: {
            // func_16612: search the agent's weapon chain for runtime type 0xc
            // and issue process_action 0x0a. The original level-file type codes
            // are one above the port's WeaponType enum, so 0xc is the
            // **TimeBomb** (the AccessCard is 0xd); process_action 0x0a sets
            // state 0x0a (DROP_WEAPON), and dropping a TimeBomb arms it.
            if (agent.pPed != nullptr) {
                for (size_t i = 0; i < agent.pPed->numWeapons(); ++i) {
                    WeaponInstance *pWeapon = agent.pPed->weapon(i);
                    if (pWeapon != nullptr && pWeapon->isInstanceOf(Weapon::TimeBomb)) {
                        agent.pPed->addActionPutdown(static_cast<uint8_t>(i), false);
                        break;
                    }
                }
            }
            break;
        }
        case kCPObjType4:
            // func_166bf / CPSetupDoMissionObjective + CPDoObjectiveStep type 4.
            executeMissionObjective(agent);
            break;
        case kCPObjType6:
            // func_168be: mark the agent's status.
            agent.status = 4;
            break;
        case kCPObjType7: {
            // func_168c7: steer toward the nearest player, but only once the
            // player is within 0xf00 (3840); otherwise the agent stands guard.
            // The original compares the raw `getrdist` to the fixed 0xf00, so
            // the Perception-scaled detection range must not be used here: the
            // shipped missions' neutral Perception makes it 0 and the agent
            // would never react at all.
            constexpr int kNearestPlayerRange = 0xf00;
            PedInstance *pTarget = closestPlayerAgent(agent.pPed);
            if (pTarget != nullptr
                    && agent.pPed->isCloseTo(pTarget, kNearestPlayerRange)) {
                followAndAttack(agent, pTarget, false);
            }
            break;
        }
        case kCPObjType8:
            // func_166f0: CPFollowAndAttackTarget(..., 0).
            if (PedInstance *pTarget = resolvePed(agent.targetThingIdx)) {
                followAndAttack(agent, pTarget, false);
            }
            break;
        case kCPObjType9:
            // func_16709: CPFollowAndAttackTarget(..., 1) - persuade the target.
            if (PedInstance *pTarget = resolvePed(agent.targetThingIdx)) {
                followAndAttack(agent, pTarget, true);
            }
            break;
        case kCPObjType10:
            // func_1681a: CPDestroyVehicle.
            if (Vehicle *pVehicle = resolveVehicle(agent.targetThingIdx)) {
                destroyVehicle(agent, pVehicle);
            }
            break;
        default:
            break;
    }
}

PedInstance *CPManager::resolvePed(int16_t thingIdx) const {
    auto it = pedTargets_.find(thingIdx);
    return it == pedTargets_.end() ? nullptr : it->second;
}

Vehicle *CPManager::resolveVehicle(int16_t thingIdx) const {
    auto it = vehicleTargets_.find(thingIdx);
    return it == vehicleTargets_.end() ? nullptr : it->second;
}

WeaponInstance *CPManager::resolveWeapon(int16_t thingIdx) const {
    auto it = weaponTargets_.find(thingIdx);
    return it == weaponTargets_.end() ? nullptr : it->second;
}

PedInstance *CPManager::teamMemberPed(const CPAgent &agent, int offset) const {
    // Original func_26592/26616/2669a index `level__People` at
    // `players[slot].b5 + packet.x`; the port walks the team's agent list.
    if (offset < 0) {
        return nullptr;
    }
    int index = offset;
    for (const CPAgent &member : agents_) {
        if (member.team != agent.team || member.pPed == nullptr) {
            continue;
        }
        if (index == 0) {
            return member.pPed;
        }
        --index;
    }
    return nullptr;
}

bool CPManager::agentOwnsWeapon(const CPAgent &agent, int16_t thingIdx) const {
    // Original CPDoIOwnWeapon walks the ped's weapon chain for the target
    // weapon; the port resolves the weapon instance and compares its owner.
    WeaponInstance *pWeapon = resolveWeapon(thingIdx);
    return pWeapon != nullptr && pWeapon->owner() == agent.pPed;
}

void CPManager::executeMissionObjective(CPAgent &agent) {
    // Original CPSetupDoMissionObjective (0x170e0): scan `level__Objectives`
    // for a slot the agent may work on, then CPDoObjectiveStep type 4
    // dispatches on the objective state (func_166bf / jpt_166E8).
    if (agent.pPed == nullptr) {
        return;
    }

    const CPMissionObjective *pChosen = nullptr;
    int chosenIndex = -1;
    for (size_t i = 0; i < missionObjectives_.size(); ++i) {
        const CPMissionObjective &o = missionObjectives_[i];
        if (!o.active) {
            continue;
        }
        // Only these states have a behaviour in jpt_166E8.
        if (o.state != 0x01 && o.state != 0x02 && o.state != 0x05 && o.state != 0x0E) {
            continue;
        }
        // Equipment objectives are skipped once the agent owns the weapon.
        if (o.state == 0x05 && agentOwnsWeapon(agent, o.target)) {
            continue;
        }
        pChosen = &o;
        chosenIndex = static_cast<int>(i);
        break;
    }

    if (pChosen == nullptr) {
        agent.field6 = 0;
        agent.field5 = 0;
        agent.targetThingIdx = 0;
        return;
    }

    agent.field6 = static_cast<uint8_t>(chosenIndex);
    agent.targetThingIdx = pChosen->target;

    switch (pChosen->state) {
        case 0x01:
            // func_16709: CPFollowAndAttackTarget(..., persuade = 1).
            followAndAttack(agent, resolvePed(pChosen->target), true);
            break;
        case 0x02:
            // func_166f0: CPFollowAndAttackTarget(..., persuade = 0).
            followAndAttack(agent, resolvePed(pChosen->target), false);
            break;
        case 0x05: {
            // func_16722: go to and pick up the equipment.
            if (!agentOwnsWeapon(agent, pChosen->target)) {
                if (WeaponInstance *pWeapon = resolveWeapon(pChosen->target)) {
                    MovementAction *pAction = agent.pPed->createActionPickup(pWeapon);
                    if (pAction != nullptr) {
                        agent.field5 = 1;
                        agent.pPed->addMovementAction(pAction, false);
                    }
                }
            }
            break;
        }
        case 0x0E:
            // func_1681a: CPDestroyVehicle.
            destroyVehicle(agent, resolveVehicle(pChosen->target));
            break;
        default:
            break;
    }
}

PedInstance *CPManager::closestPlayerAgent(const PedInstance *pFrom) const {
    if (pMission_ == nullptr || pFrom == nullptr) {
        return nullptr;
    }
    WorldPoint fromPos(pFrom->position());
    PedInstance *pClosest = nullptr;
    double bestDistance = 0.0;
    for (size_t i = 0; i < pMission_->numPeds(); ++i) {
        PedInstance *p = pMission_->ped(i);
        if (p == nullptr || !p->isOurAgent() || p->isDead()) {
            continue;
        }
        double distance = p->distanceToPosition(fromPos);
        if (pClosest == nullptr || distance < bestDistance) {
            pClosest = p;
            bestDistance = distance;
        }
    }
    return pClosest;
}

void CPManager::followAndAttack(CPAgent &agent, PedInstance *pTarget, bool persuade) {
    // Original CPFollowAndAttackTarget (0x17300) / CPShootPerson (0x163f0).
    if (agent.pPed == nullptr || pTarget == nullptr) {
        return;
    }
    if (pTarget->isDead()) {
        // CPTargetAlive: a dead target makes the agent relax and go back to
        // its old state (CPGotoOldStateAndRelax).
        gotoOldStateAndRelax(agent, 0x7f);
        return;
    }
    PedInstance *pPed = agent.pPed;
    if (pPed->isInVehicle()) {
        return;
    }

    if (persuade) {
        persuadePerson(agent, pTarget);
        return;
    }

    // CPShootPerson: with a weapon that reaches the visible target, shoot at
    // its body centre; otherwise CPFollowAndAttackTarget walks up to the thing.
    // cp_i_can_see_and_shoot_person requires a clear shooting line first.
    WeaponInstance *pWeapon = pPed->selectedWeapon();
    bool canShoot = pWeapon != nullptr && shouldShootTarget(agent, pTarget)
        && pPed->isCloseTo(pTarget, pWeapon->range())
        && pMission_ != nullptr
        && pMission_->isLineOfSightClear(pPed, pTarget, pWeapon->range());
    if (canShoot) {
        if (pPed->isUsingWeapon()) {
            // Keep tracking the moving target while a burst is in progress.
            pPed->retargetShooting(pTarget);
        } else {
            WorldPoint aim(pTarget->position());
            aim.z += pTarget->sizeZ() / 2;
            // Original CPShootPerson issues one `person_use_weapon` per CP turn;
            // the aim gate (`weapons_time_in_use[type]`) opens for that many game
            // loops, minus one because `move_people` decrements `person[0x46]`
            // before `move_weapons` runs (syndre.sx 0x344a2). Bound the automatic
            // burst to it instead of emptying the whole magazine (the magazine
            // is refilled every CP turn anyway).
            pPed->addActionShootAt(aim, kShotAutonomous,
                pWeapon->getClass()->timeInUse() - 1);
        }
    } else if (!pPed->isCurrentActionOfType(Action::kActTypeFollow)
            && !pPed->isCurrentActionOfType(Action::kActTypeFollowToShoot)
            && !pPed->isCurrentActionFromSource(Action::kActionAlt)) {
        // Do not replace an engage chain already installed by the hostile
        // behaviour (aim, follow-to-shoot, fire) with a plain follow: the two
        // would fight every turn and the ped would restart its walk in place.
        pPed->addActionFollowPed(pTarget);
    }

    // Original CPFollowAndAttackTarget ends with process_action 0x14
    // (func_264c8): packet x/y/z are written to person[0x49] (Adrenaline),
    // [0x4d] (Intelligence) and [0x51] (Perception). The 0xff Adrenaline
    // effect is what lifts an engaged CP agent off the `get_person_speed`
    // 0x10 floor, so it runs at its Legs speed stat instead of always
    // trudging; Intelligence/Perception relax to 0x7f. Engaging therefore
    // does boost the IPA (an earlier port comment claimed the opposite).
    processAction(agent, kCPActSetAim, 0xff, 0x7f, 0x7f);
}

void CPManager::destroyVehicle(CPAgent &agent, Vehicle *pVehicle) {
    // Original CPDestroyVehicle (0x16930).
    if (agent.pPed == nullptr || pVehicle == nullptr) {
        return;
    }
    PedInstance *pPed = agent.pPed;
    if (pPed->isInVehicle()) {
        return;
    }
    // Original CPDestroyVehicle (0x16930): the shot test uses 90% of the
    // weapon's `data_5a6c2` range (`range * 9 / 10`) and the exact
    // i_can_see_and_shoot_vehicle path, whose object sample must land on the
    // vehicle (inventory B13).
    WeaponInstance *pWeapon = pPed->selectedWeapon();
    const int range = pWeapon != nullptr ? pWeapon->range() * 9 / 10 : 0;
    bool canShoot = pWeapon != nullptr
        && pMission_ != nullptr
        && pMission_->iCanSeeAndShootVehicle(pPed, pVehicle, range);
    if (canShoot) {
        WorldPoint aim(pVehicle->position());
        aim.z += pVehicle->sizeZ() / 2;
        pPed->addActionShootAt(aim, kShotAutonomous);
    } else if (!pPed->isCurrentActionOfType(Action::kActTypeWalk)) {
        pPed->addActionWalk(pVehicle->position(), false);
    }
}

PedInstance *CPManager::weakestPlayerAgent() const {
    if (pMission_ == nullptr) {
        return nullptr;
    }
    PedInstance *pWeakest = nullptr;
    long bestStrength = 0;
    for (size_t i = 0; i < pMission_->numPeds(); ++i) {
        PedInstance *p = pMission_->ped(i);
        if (p == nullptr || !p->isOurAgent() || p->isDead()) {
            continue;
        }
        long strength = 0;
        for (size_t w = 0; w < p->numWeapons(); ++w) {
            WeaponInstance *pWeapon = p->weapon(w);
            if (pWeapon == nullptr || pWeapon->ammoRemaining() <= 0) {
                continue;
            }
            strength += cpWeaponStrengthWeight(pWeapon->getClass()->getType());
        }
        // Original weakest_player (0x34590): multiply by the Chest mod
        // version + 1 (`(person[0x3c] & 0x60) >> 5) + 1`) and double the score
        // of a healthy agent (`person[0x14] > 4`).
        strength *= p->getChestArmourLevel() + 1;
        if (p->health() > 4) {
            strength *= 2;
        }
        if (pWeakest == nullptr || strength < bestStrength) {
            pWeakest = p;
            bestStrength = strength;
        }
    }
    return pWeakest;
}

bool CPManager::livingPlayerAgents() const {
    if (pMission_ == nullptr) {
        return false;
    }
    for (size_t i = 0; i < pMission_->numPeds(); ++i) {
        PedInstance *p = pMission_->ped(i);
        if (p != nullptr && p->isOurAgent() && !p->isDead()) {
            return true;
        }
    }
    return false;
}

uint8_t CPManager::teamObjective(uint8_t team) const {
    return team < teamObjectives_.size() ? teamObjectives_[team] : 0;
}

bool CPManager::shouldShootTarget(const CPAgent &agent, const PedInstance *pTarget) const {
    if (agent.pPed == nullptr || pTarget == nullptr) {
        return false;
    }
    // Original CPShouldIShootMyTarget (0x16260): the target's kind bits select
    // which bit of the agent's "can shoot" mask (`agent+1`, copied from
    // `level__CPFlags`) must be set.
    if (pTarget->type() != PedInstance::kPedTypeAgent) {
        // Other target kinds use the vehicle/other branches; the port only
        // calls this for peds, so keep the group test.
        return pTarget->objGroupID() != agent.pPed->objGroupID();
    }
    // An agent target: find its team among the computer-controlled agents.
    // A ped that is not one of them belongs to the human player's team.
    for (const CPAgent &targetAgent : agents_) {
        if (targetAgent.pPed == pTarget) {
            if (targetAgent.team == agent.team) {
                return false;  // own team: never shoot
            }
            return (agent.flags & 0x04) != 0;  // rival CPU team
        }
    }
    if (pTarget->objGroupID() == agent.pPed->objGroupID()) {
        return false;  // teammate of a synthetic/unregistered agent
    }
    return (agent.flags & 0x02) != 0;  // human player's agent
}

void CPManager::persuadePerson(CPAgent &agent, PedInstance *pTarget) {
    // Original CPPersuadePerson (0x16480): find the Persuadatron in the
    // inventory, make it the target thing and issue the use command. The port
    // selects it and applies the persuasion directly when in range; otherwise
    // the agent walks in.
    if (agent.pPed == nullptr || pTarget == nullptr || pTarget->isDead()) {
        return;
    }
    PedInstance *pPed = agent.pPed;
    WeaponInstance *pWeapon = pPed->selectedWeapon();
    if (pWeapon == nullptr || !pWeapon->isInstanceOf(Weapon::Persuadatron)) {
        cpSelectWeaponOfType(pPed, 0x01);  // original type code for the Persuadatron
        pWeapon = pPed->selectedWeapon();
    }
    if (pWeapon != nullptr && pWeapon->isInstanceOf(Weapon::Persuadatron)
            && pPed->canPersuade(pTarget, pWeapon->range())) {
        DamageToInflict dmg;
        dmg.dtype = kDmgTypePersuasion;
        dmg.d_owner = pPed;
        pTarget->insertHitAction(dmg);
    } else if (!pPed->isCurrentActionOfType(Action::kActTypeFollow)) {
        pPed->addActionFollowPed(pTarget);
    }
}

void CPManager::gotoOldStateAndRelax(CPAgent &agent, uint8_t action) {
    // Original CPGotoOldStateAndRelax (0x16380): clear the objective state and
    // issue an aim-reset followed by a target clear.
    agent.field5 = 0;
    agent.status = 0;
    processAction(agent, kCPActSetAim, 0x7f, 0x7f, 0x7f);
    processAction(agent, kCPActClearTarget, static_cast<int16_t>(action), 0, 0);
}

void CPManager::processAction(CPAgent &agent, uint8_t action,
        int16_t x, int16_t y, int16_t z) {
    // Original process_action (0x25a10): apply the command packet to the
    // agent's ped. The "group" variants iterate the four people of the
    // player's group; the port applies them to every agent of the same CP
    // team. The bridge reuses the same Revolt actions as
    // MissionManager::createScriptedActionsForPed.
    if (agent.pPed == nullptr) {
        return;
    }
    if (cpIsGroupAction(action)) {
        int memberIndex = 0;
        for (CPAgent &member : agents_) {
            if (member.team == agent.team && member.pPed != nullptr) {
                applyAction(member, action, x, y, z, memberIndex);
                ++memberIndex;
            }
        }
    } else {
        applyAction(agent, action, x, y, z, 0);
    }
}

namespace {
//! Converts an original 16-bit world coordinate to a `TilePoint`
//! (`WorldPoint(tile)` reconstructs it exactly, including negatives).
TilePoint cpWorldToTile(int wx, int wy, int wz) {
    return TilePoint(wx / 256, wy / 256, wz / 128, wx % 256, wy % 256, wz % 128);
}

//! Original func_26592/26616/2669a (0x0C..0x0E) and their group variants
//! (func_265c7/2664b/266cf): write packet.y into one of the ped's IPA effect
//! bytes. The old FreeSynd "aim offset" naming is a misnomer: the original
//! stores the Adrenaline/Intelligence/Perception effect at person+0x49/0x4d/
//! 0x51 and `adjust_bar_levels` (A7) then evolves the bar from it.
void cpSetAimEffectByte(PedInstance *pPed, uint8_t action, int16_t value) {
    if (pPed == nullptr || pPed->isDead()) {
        return;
    }
    const uint8_t byte = static_cast<uint8_t>(value & 0xff);
    switch (action) {
        case kCPActSetAimX:
        case kCPActGroupSetAimX:
            pPed->adrenaline().setEffect256(byte);
            break;
        case kCPActSetAimY:
        case kCPActGroupSetAimY:
            pPed->intelligence().setEffect256(byte);
            break;
        case kCPActSetAimZ:
        case kCPActGroupSetAimZ:
            pPed->perception().setEffect256(byte);
            break;
        default:
            break;
    }
}

//! Original func_264c8 (0x14) / func_26524 (0x34): the packet x/y/z are the
//! Adrenaline/Intelligence/Perception effect bytes, with 0xFFFF leaving one
//! axis unchanged. The `person[0xb] & 0x1` (dying) guard is `isDead()` here.
void cpSetAimEffects(PedInstance *pPed, int16_t x, int16_t y, int16_t z) {
    if (pPed == nullptr || pPed->isDead()) {
        return;
    }
    if (x != -1) {
        pPed->adrenaline().setEffect256(static_cast<uint8_t>(x & 0xff));
    }
    if (y != -1) {
        pPed->intelligence().setEffect256(static_cast<uint8_t>(y & 0xff));
    }
    if (z != -1) {
        pPed->perception().setEffect256(static_cast<uint8_t>(z & 0xff));
    }
}

//! Original func_2671e (0x0F) / func_26761 (0x2F): enter GUARD_AREA and reset
//! the person[0x42] timer (0xffff). The `person[0xa] & 0x8` (dying) guard is
//! `isDead()` here.
void cpEnterGuardArea(PedInstance *pPed) {
    if (pPed == nullptr || pPed->isDead()) {
        return;
    }
    pPed->setNextStatePerson(PedInstance::kPersonStateGuardArea);
    pPed->setHugTimer(-1);
}
}

void CPManager::applyAction(CPAgent &agent, uint8_t action,
        int16_t x, int16_t y, int16_t z, int memberIndex) {
    PedInstance *pPed = agent.pPed;
    if (pPed == nullptr) {
        return;
    }
    switch (action) {
        // ---- Movement -------------------------------------------------
        case kCPActGotoPoint:
        case kCPActGroupGotoPoint:
        case kCPActGroupFormation: {
            // The command packet coordinates are world units. The group variants
            // place the agents on a 2x2 grid around the packet tile; the offset
            // is shared with the player order path (func_25c58 / func_25cd6).
            int wx = x;
            int wy = y;
            if (action != kCPActGotoPoint) {
                Squad::getFormationWorldPosition(memberIndex,
                        action == kCPActGroupFormation, &wx, &wy);
            }
            pPed->addActionWalk(cpWorldToTile(wx, wy, z), false);
            break;
        }
        case kCPActGotoThing:
        case kCPActGroupGotoThing:
            if (PedInstance *pTarget = resolvePed(x)) {
                pPed->addActionFollowPed(pTarget);
            } else if (Vehicle *pVehicle = resolveVehicle(x)) {
                pPed->addActionWalk(pVehicle->position(), false);
            }
            break;
        case kCPActFollowPerson:
        case kCPActGroupFollowPerson:
            if (PedInstance *pTarget = resolvePed(x)) {
                pPed->addActionFollowPed(pTarget);
            }
            break;

        // ---- Weapon ---------------------------------------------------
        case kCPActSelectWeapon:
        case kCPActGroupSelectWeapon:
            pPed->selectShootingWeaponWithAmmoIfEmptyHanded();
            break;
        case kCPActBestWeapon:
        case kCPActGroupBestWeapon:
        case kCPActGroupBestWeapon2:
            cpSelectBestWeapon(pPed);
            cpBoostIpa(pPed);
            break;
        case kCPActGroupReloadWeapon:
            pPed->selectShootingWeaponWithAmmoIfEmptyHanded();
            break;
        case kCPActWeaponOfType:
            cpSelectWeaponOfType(pPed, static_cast<uint8_t>(x));
            break;

        // ---- Targeting ------------------------------------------------
        case kCPActSetTargetThing:
            // func_25f0d: store the target thing (person+0x44).
            agent.targetThingIdx = x;
            break;
        case kCPActUseThing:
        case kCPActGroupUseThing:
            // func_2627c: store the target thing and enter state 0x0a
            // (DROP_WEAPON). The original `drop_weapon` detaches the thing from
            // the inventory; dropping a TimeBomb arms it.
            agent.targetThingIdx = x;
            if (WeaponInstance *pWeapon = resolveWeapon(x)) {
                for (size_t i = 0; i < pPed->numWeapons(); ++i) {
                    if (pPed->weapon(i) == pWeapon) {
                        pPed->addActionPutdown(static_cast<uint8_t>(i), false);
                        break;
                    }
                }
            }
            break;
        case kCPActClearTarget:
        case kCPActGroupClearTarget:
            agent.targetThingIdx = 0;
            pPed->stopShooting();
            // Original func_262e0/func_26315 also clear the wielded weapon.
            pPed->deselectWeapon();
            break;
        case kCPActUseWeapon:
        case kCPActGroupUseWeapon: {
            WorldPoint aim;
            aim.x = x;
            aim.y = y;
            aim.z = z;
            pPed->addActionShootAt(aim, kShotAutonomous);
            break;
        }

        // ---- State ----------------------------------------------------
        case kCPActAim:
        case kCPActGroupAim:
            // func_25bbb: stand and clear the command.
            pPed->stopShooting();
            break;
        case kCPActExplode:
        case kCPActGroupExplode:
            // func_267be/func_26a18 set health to a negative value directly.
            pPed->setHealth(-1);
            break;

        // ---- Aim / IPA effect bytes (the original person+0x49/0x4d/0x51) ---
        case kCPActSetAimX:
        case kCPActSetAimY:
        case kCPActSetAimZ:
            // func_26592/26616/2669a: packet.x selects the group member
            // (`players[slot].b5 + packet.x`), packet.y is the effect value.
            cpSetAimEffectByte(teamMemberPed(agent, x), action, y);
            break;
        case kCPActGroupSetAimX:
        case kCPActGroupSetAimY:
        case kCPActGroupSetAimZ:
            // func_265c7/2664b/266cf: every agent of the team gets packet.y.
            cpSetAimEffectByte(pPed, action, y);
            break;
        case kCPActSetAim:
        case kCPActGroupSetAim:
            // func_264c8 (0x14) / func_26524 (0x34).
            cpSetAimEffects(pPed, x, y, z);
            break;

        // ---- State entries -------------------------------------------
        case kCPActState1C:
            cpEnterGuardArea(pPed);
            break;
        case kCPActGroupState1C:
            // func_26761 switches a member out of STAND only (person[0x19]==0).
            if (pPed->currentStatePerson() == PedInstance::kPersonStateStand) {
                cpEnterGuardArea(pPed);
            }
            break;
        case kCPActState1F:
        case kCPActGroupState1F:
            // func_26dfc: RUN_AWAY (0x1f) with the linked person and timer.
            if (!pPed->isDead()) {
                pPed->setNextStatePerson(PedInstance::kPersonStateRunAway);
                pPed->setTargetPerson(resolvePed(x));
                pPed->setStateTimer(y);
            }
            break;
        case kCPActState20:
        case kCPActGroupState20:
            // func_26e4a: FOLLOW_AND_ATTACK (0x20) with the linked person.
            if (!pPed->isDead()) {
                pPed->setNextStatePerson(PedInstance::kPersonStateFollowAndAttack);
                pPed->setTargetPerson(resolvePed(x));
                pPed->setStateTimer(y);
            }
            break;

        // ---- Deliberate single-player deviations ---------------------
        case kCPActNetworkReload:
        case kCPActNetworkStop:
        case kCPActNetworkInit:
        case kCPActGroupNetworkInit:
        case kCPActSetPlayerOffset:
        case kCPActGroupSetPlayerOffset:
            // func_25a6f/25b45/26e94 are network map/player setup; func_25ef5
            // selects one of the four group people through players[slot].b6,
            // which the port replaces by addressing the ped directly.
            break;

        case kCPActLeaveVehicle:
        case kCPActGroupLeaveVehicle:
            // func_26362 / func_2640e: order the ped (or group) out of its
            // vehicle. The original sets person[0x19]/[0x58] = 7
            // (fn_S_PERSON_MOVE_OUT_OF_VEHICLE). The port drops the passenger.
            if (pPed->inVehicle() != nullptr) {
                Vehicle *pVehicle = pPed->inVehicle();
                pVehicle->dropPassenger(pPed);
                pPed->dropPersuadedFromCar(pVehicle);
            }
            break;
        default:
            break;
    }
}

void CPManager::configureObjective(CPAgent &agent, const CPObjective &objective) {
    // Original CPSetupNewObjective. Only the recoverable cases are handled;
    // type 4 (CPSetupDoMissionObjective) is deferred.
    switch (objective.type) {
        case kCPObjType3:
            agent.field5 = 0;
            agent.field6 = 0xFF;
            agent.targetThingIdx = 0;
            break;
        case kCPObjType4:
            // CPSetupDoMissionObjective(agent): sets up the mission objective.
            break;
        case kCPObjType7:
            agent.field6 = static_cast<uint8_t>(objective.x);
            break;
        case kCPObjType8:
        case kCPObjType9:
        case kCPObjType10:
            agent.targetThingIdx = objective.x;
            break;
        default:
            break;
    }
}

}  // namespace fs_knl
