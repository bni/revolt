/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2010, 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-kernel/model/mission.h"

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <string>
#include <algorithm>

#include "fs-utils/log/log.h"
#include "fs-utils/misc/random.h"
#include "fs-engine/events/event.h"
#include "fs-engine/gfx/tile.h"
#include "fs-kernel/model/shot.h"
#include "fs-kernel/model/countryeconomy.h"
#include "fs-kernel/model/objectivedesc.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/model/movement.h"
#include "fs-kernel/model/trig.h"
#include "fs-kernel/model/squad.h"

namespace fs_knl {

const uint8_t Mission::kBMaskBlockerTargetInRange = 0x01;
const uint8_t Mission::kBMaskBlockerTargetOutOfMap = 0x20;
const uint8_t Mission::kBMaskBlockerTargetObjectUpdated = 0x02;
const uint8_t Mission::kBMaskBlockerTargetPosUpdated = 0x04;
const uint8_t Mission::kBMaskBlockerBlockedByTile = 0x10;

/*!
 * Initialize the statistics.
 * \param nbAgents Number of agents for the mission
 */
void MissionStats::init(size_t nbAgents) {
    nbAgents_ = nbAgents;
    missionDuration_ = 0;
    nbAgentCaptured_ = 0;
    enemyKilled_ = 0;
    criminalKilled_ = 0;
    civilKilled_ = 0;
    policeKilled_ = 0;
    guardKilled_ = 0;
    convinced_ = 0;
    convincedReward_ = 0;
    nbOfShots_ = 0;
    nbOfHits_ = 0;
}

/*!
 * Mission constructor
 * @param map_infos 
 * @param pMap 
 */
Mission::Mission() :
        cur_objective_(0),
        p_map_(nullptr), p_minimap_(nullptr),
        squad_(std::make_unique<Squad>()) {
    status_ = kMissionStatusRunning;
    mtsurfaces_ = nullptr;
}

Mission::~Mission()
{
    for (unsigned int i = 0; i < vehicles_.size(); i++)
        delete vehicles_[i];
    for (unsigned int i = 0; i < peds_.size(); i++)
        delete peds_[i];
    for (unsigned int i = 0; i < weaponsOnGround_.size(); i++)
        delete weaponsOnGround_[i];
    
    sfx_objects_.clear();
    projectileShots_.clear();
    statics_.clear();

    for (unsigned int i = 0; i < objectives_.size(); i++)
        delete objectives_[i];
    
    armedPedsVec_.clear();
    escapedPeds_.clear();
    
    clrNavigationGraph();

    if (p_minimap_) {
        delete p_minimap_;
    }
}

/*!
 * Sets the given map for the mission.
 * If p_map is not null, creates a minimap from it.
 * @param map_infos 
 * @param pMap The map to set.
 * @return True if everything is ok
 */
bool Mission::init(Map *pMap) {
    if (!pMap) {
        FSERR(Log::k_FLG_GAME, "Mission", "init", ("Map is null"));
        return false;
    }

    p_map_ = pMap;
    p_map_->mapDimensions(&mmax_x_, &mmax_y_, &mmax_z_);
    mmax_m_xy = mmax_x_ * mmax_y_;

    // Original level setup (near 0x252a0): the wind direction index starts at
    // 0x14 and the magnitude at 0x10. `moveWorlds` refreshes the vector before
    // the first projectile can be advanced.
    windAngle_ = 0x14;
    windMagnitude_ = 0x10;
    windDx_ = 0;
    windDy_ = 0;

    if (p_minimap_) {
        delete p_minimap_;
    }
    p_minimap_ = new MiniMap();

    return p_minimap_->init(p_map_);
}

/*!
 * Add the given Static to the list of objects to animate
 * @param aStatic 
 */
void Mission::addStatic(std::unique_ptr<Static> aStatic) { 
    statics_.push_back(std::move(aStatic));
}

/*!
 * Adds the given ProjectileShot to the list of animated shots.
 * @param shot The projectile to add
 */
void Mission::addProjectileShot(std::unique_ptr<ProjectileShot> shot) {
    projectileShots_.push_back(std::move(shot));
}

/*!
 * Add an new instance of SfxObject.
 * If object is visible, start its animation.
 * @param so The SfxObject to manage
 */
void Mission::addSfxObject(std::unique_ptr<SFXObject> so) {
    if (so->isDrawable()) {
        so->playMainAnimation();
    }
    sfx_objects_.push_back(std::move(so));
}

/*!
 * Removes given ped from the list of armed peds.
 * \param pPed The ped to remove
 */
void Mission::removeArmedPed(PedInstance *pPed) {
    std::erase_if(armedPedsVec_, [pPed](PedInstance* ped) {
        return ped == pPed;
    });
}

/*!
 * Sets the given message with the current objective label.
 */
void Mission::objectiveMsg(std::string& msg) {
    if (cur_objective_ < objectives_.size()) {
        msg = objectives_[cur_objective_]->msg;
    } else {
        msg = "";
    }
}

namespace {
/**
 * Original CP loadout rank (`data_53ec0`, the low byte of the word table at
 * 0x53ec0 indexed by the runtime weapon type - 1). `InitAComputerPlayer`
 * (0x15660) picks, among the researched bullet weapons, the one with the
 * highest value; the energy weapons (Gauss, Laser, Flamer) have value 0 and
 * are never selected for a rival agent.
 */
int cpLoadoutRank(Weapon::WeaponType type) {
    switch (type) {
        case Weapon::Pistol:    return 1;
        case Weapon::LongRange: return 2;
        case Weapon::Shotgun:   return 3;
        case Weapon::Uzi:       return 4;
        case Weapon::Minigun:   return 5;
        default:                return 0;
    }
}
}  // namespace

/**
 * Iterates over the given weapon list and identifies the two weapons
 * with the highest CP loadout rank values.
 *
 * @param weapons List of available weapons to select from.
 * @return A pair of indices {bestWeaponIndex, secondBestWeaponIndex}.
 *         If no weapons are available, indices are set to -1.
 */
std::pair<int, int> Mission::findTopTwoWeapons(const std::vector<Weapon*>& weapons) {
    int indexBest = -1, indexSecond = -1;
    int rankBest = -1, rankSecond = -1;

    for (size_t i = 0; i < weapons.size(); ++i) {
        int weaponRank = cpLoadoutRank(weapons[i]->getType());
        if (weaponRank > rankBest) {
            rankSecond = rankBest;
            indexSecond = indexBest;
            rankBest = weaponRank;
            indexBest = static_cast<int>(i);
        } else if (weaponRank > rankSecond) {
            rankSecond = weaponRank;
            indexSecond = static_cast<int>(i);
        }
    }
    return {indexBest, indexSecond};
}

/**
 * For each enemy agent without any weapon, this function assigns either the best-ranked
 * or second-best-ranked weapon (randomly with a small chance) and optionally a time bomb
 * if one is available.
 *
 * @param weapons List of available weapons.
 * @param bomb Pointer to a bomb weapon (can be nullptr if not available).
 */
void Mission::assignWeaponsToEnemyAgents(const std::vector<Weapon*>& weapons, Weapon* bomb,
        WeaponManager &weaponMgr) {
    // The level may dictate the computer-player teams' weapon (original
    // level__CPWieldedWeaponType). When set, every enemy agent carries it.
    Weapon *pConfigured = nullptr;
    if (cp_manager_.wieldedWeaponType() != 0) {
        pConfigured = weaponMgr.getWeapon(
            static_cast<Weapon::WeaponType>(cp_manager_.wieldedWeaponType()));
    }

    auto [indexBest, indexSecond] = findTopTwoWeapons(weapons);

    for (size_t i = squad_->size(); i < peds_.size(); ++i) {
        auto* ped = peds_[i];
        if (ped->type() == PedInstance::kPedTypeAgent && ped->numWeapons() == 0) {
            Weapon *pWeaponToGive = pConfigured;
            if (pWeaponToGive == nullptr) {
                int indexToGive = indexBest;

                if (indexSecond != -1 && fs_utl::Random::nextU(256) > 200) {
                    indexToGive = indexSecond;
                }

                if (indexToGive != -1 && static_cast<size_t>(indexToGive) < weapons.size()) {
                    pWeaponToGive = weapons[indexToGive];
                }
            }

            if (pWeaponToGive != nullptr) {
                auto* weaponInstance = WeaponInstance::createInstance(pWeaponToGive);
                ped->addWeapon(weaponInstance);
                weaponInstance->setOwner(ped);
            }

            // Original InitAComputerPlayer: a bombing team carries a time
            // bomb, a persuading team a Persuadatron, on top of its weapon.
            if (cp_manager_.isBombingTeam()) {
                Weapon *pBomb = bomb != nullptr ? bomb : weaponMgr.getWeapon(Weapon::TimeBomb);
                if (pBomb != nullptr) {
                    auto* bombInstance = WeaponInstance::createInstance(pBomb);
                    ped->addWeapon(bombInstance);
                    bombInstance->setOwner(ped);
                }
            }
            if (cp_manager_.isPersuadingTeam()) {
                if (Weapon *pPersuadatron = weaponMgr.getWeapon(Weapon::Persuadatron)) {
                    auto* persuadatronInstance = WeaponInstance::createInstance(pPersuadatron);
                    ped->addWeapon(persuadatronInstance);
                    persuadatronInstance->setOwner(ped);
                }
            }
        }
    }
}

/**
 * Initializes mission statistics, prepares available weapons,
 * and assigns weapons to enemy agents.
 *
 * @param weaponMgr WeaponManager instance providing access to available weapons.
 */
void Mission::start(WeaponManager& weaponMgr) {
    LOG(Log::k_FLG_GAME, "Mission", "start()", ("Start mission"));
    // Reset mission statistics
    stats_.init(squad_->size());

    cur_objective_ = 0;
    escapedPeds_.clear();

    // Get available weapons
    std::vector<Weapon*> availableWeapons;
    weaponMgr.getAvailable(kDmgTypeBullet, availableWeapons);

    // see if bomb is available
    Weapon* bomb = weaponMgr.getAvailable(Weapon::TimeBomb);

    // Assign best weapons to enemy agents
    assignWeaponsToEnemyAgents(availableWeapons, bomb, weaponMgr);

    // Build the computer-player turn state (original init_computer_players):
    // one CP slot per enemy agent, grouped into teams of the configured size
    // (original InitAComputerPlayer groups consecutive people per team).
    uint8_t teamSize = cp_manager_.teamSize();
    if (teamSize == 0) {
        teamSize = 1;
    }
    std::vector<CPAgent> cpAgents;
    size_t agentIndex = 0;
    for (PedInstance *pPed : peds_) {
        if (pPed->type() == PedInstance::kPedTypeAgent && !pPed->isOurAgent()) {
            CPAgent agent;
            agent.pPed = pPed;
            // Original InitAComputerPlayer (0x15660): person[0x1d] |= 0x10.
            pPed->setCPControlled(true);
            agent.flags = cp_manager_.flags();
            agent.team = static_cast<uint8_t>(agentIndex / teamSize);
            agent.status = 0x02;
            cpAgents.push_back(agent);
            ++agentIndex;
        }
    }
    cp_manager_.setAgents(std::move(cpAgents));
    cp_manager_.setMission(this);
}


/*!
 * Run animate method for each managed object.
 * @param elapsed 
 * @param diff 
 */
void Mission::handleTick(uint32_t elapsed, uint32_t diff) {
    // Original `level_complete` (0x10510) / `level_failed` (0x104c0) only latch
    // `byte_60AFC` (bit 0x2 complete / bit 0x4 failed); they do not stop the
    // main loop (0x101e0). It keeps calling `single_play` /
    // `process_computer_players` / `move_it` until the player presses SPACE (or
    // ESC) in `check_end_level`, which then clears bit 0x1 and exits the loop.
    // The world therefore keeps simulating after the mission is marked over:
    // the squad stays under player control and a dying target finishes its
    // animation while the "MISSION COMPLETE" hint waits for SPACE. Only the
    // objective pass is latched (see `checkObjectives`), so the end is not
    // reported again. Freezing the world here stopped the dying animation and
    // pinned the agents mid-mission.
    buildDynamicSpatialGrid();

    // Player orders are packetised and executed once per tick (original
    // `single_play` 0x25560 -> `process_action`), before the computer players
    // and the ped state/move pass.
    processPlayerCommands();

    // Advance the computer-player teams (original process_computer_players).
    cp_manager_.process();

    // Level wind wanders once per tick, at the head of the movement phase
    // (original `move_it` 0x29250 -> `move_worlds` 0x292d0). It must run
    // before the projectile/effect pass so this tick's drift is the one the
    // original `affect_by_wind` (0x29330) applied.
    moveWorlds();

    // The effect state machines run in the original `move_effects` slot; the
    // per-tick pending-hit set is shared by every `sprite_colide` box of this
    // tick (a target covered by several ring elements is damaged once).
    spriteHitsThisTick_.clear();
    // Only the effects present at the start of the pass are ticked; effects
    // spawned by a state handler (a ring element, a fireball) run on the next
    // tick, and effects that ended are erased afterwards. This mirrors the
    // original's single forward walk over the effect array and keeps the
    // container stable while handlers push new effects.
    const size_t sfxCount = sfx_objects_.size();
    for (size_t i = 0; i < sfxCount; ++i) {
        sfx_objects_[i]->updateEffect(this, diff);
    }
    std::erase_if(sfx_objects_,
        [](const std::unique_ptr<SFXObject> &sfx) { return sfx->sfxLifeOver(); });

    for (PedInstance *pPed : peds_) {
        // Original move_people (0x34110): adjust_bar_levels runs once per tick
        // for every agent (`person[0x1c] & 0x2`, i.e. type_ped == agent),
        // player and enemy alike, not only the player's squad.
        if (pPed->type() == PedInstance::kPedTypeAgent) {
            pPed->updateAllIPA(diff);
        }
        pPed->animate(diff);
    }

    for (Vehicle *pVehicle : vehicles_) {
        pVehicle->animate(diff);
    }

    for (auto it = weaponsOnGround_.begin(); it != weaponsOnGround_.end(); ) {
        WeaponInstance *pWeapon = *it;
        pWeapon->animate(diff);
        if (pWeapon->health() <= 0) {
            // Destroyed by damage (or a spent time bomb): remove and free it.
            // Tell any objective targeting it first (the original keeps the
            // thing record and only observes its state).
            for (ObjectiveDesc *pObjective : objectives_) {
                pObjective->onTargetRemoved(pWeapon);
            }
            delete pWeapon;
            it = weaponsOnGround_.erase(it);
        } else {
            ++it;
        }
    }

    for (auto & pStatics : statics_) {
        pStatics->animate(elapsed);
    }

    for (auto it = projectileShots_.begin(); it != projectileShots_.end(); ) {
        auto& projectileShot = *it;

        projectileShot->animate(diff, this);

        if (projectileShot->isLifeOver()) {
            it = projectileShots_.erase(it);
        } else {
            ++it;
        }
    }

    // Original `person_intel` (0x31830), called from `move_people` (0x34110),
    // decrements the police alarm cooldown `data_55302` at the head of its
    // pass, just before the danger list is rebuilt.
    tickPoliceAlarm();

    // Original `move_people` (0x34110): after the per-ped state pass,
    // `person_danger` (0x31df0) rebuilds the danger list that the next tick's
    // `person_intel` sensor (and the panic/police reactions) will read.
    buildDangerList();
}

/*!
 * Rebuilds the list of dangerous peds, the port of the `person_danger` pass of
 * `move_people` (0x34110, 0x31df0). For each ped, the original skips dead peds
 * (`person[0xb] & 1`), non-agent classes (`person[0x1c] & 0xe == 0`,
 * i.e. civilians and criminals) and persuaded peds (`person[0x20] != 0`), then
 * marks the ped dangerous when `fatal_weapon` (`Weapon::dangerRating`) is
 * non-zero. The port keeps the same list (`armedPedsVec_`) that
 * `PanicComponent` and the police reaction consume.
 */
void Mission::buildDangerList() {
    dangerList_.clear();
    armedPedsVec_.clear();
    for (PedInstance *pPed : peds_) {
        // person[0xb] & 1: dead peds are skipped.
        if (pPed->isDead()) {
            continue;
        }
        // person[0x1c] & 0xe: only agent / police / guard are candidate classes.
        if ((pPed->type() & 0xe) == 0) {
            continue;
        }
        // person[0x20] != 0: persuaded peds are skipped.
        if (pPed->isPersuaded()) {
            continue;
        }
        uint8_t flags = 0;
        // fatal_weapon: any ped carrying a lethal weapon.
        if (pPed->fatalWeaponRating() != 0) {
            flags |= kDangerFlagLethalWeapon;
        }
        // person[0x46] (the fire aim gate) is not modelled by the port, so
        // kDangerFlagWeaponInUse stays clear.
        // CP-controlled peds get bit 5, non-CP agents bit 4 (mutually
        // exclusive, as in the original).
        if (pPed->isCPControlled()) {
            flags |= kDangerFlagCP;
        } else if (pPed->type() == PedInstance::kPedTypeAgent) {
            flags |= kDangerFlagAgent;
        }
        // `data_60676 != 0` gates the append.
        if (flags == 0) {
            continue;
        }
        dangerList_.push_back({pPed, flags});
        if ((flags & kDangerFlagLethalWeapon) != 0) {
            armedPedsVec_.push_back(pPed);
        }
    }
}

/*!
 * Advances the level wind, a faithful port of `move_worlds` (0x292d0):
 *
 *     angle = (uint8_t)(angle + random(9) - 2);
 *     level__Worlds = (sin8(angle) * magnitude) >> 8;
 *     data_9bc72    = (cos8(angle) * magnitude) >> 8;
 *
 * `random(9)` is the original LCG remainder, a value in [0, 9), so the
 * direction index drifts by -2..+6 each tick. The magnitude is the constant
 * 0x10 set at level load, so the drift is at most +/-16 world units per tick on
 * each axis.
 */
void Mission::moveWorlds() {
    windAngle_ = static_cast<uint8_t>(windAngle_ + static_cast<int>(fs_utl::Random::nextU(9)) - 2);
    windDx_ = (trig::sin8(windAngle_) * windMagnitude_) >> 8;
    windDy_ = (trig::cos8(windAngle_) * windMagnitude_) >> 8;
}

/*!
 * Checks if objectives are completed or failed and updates
 * mission status.
 *
 * Faithful port of the objective pass of the original `check_end_level`
 * (0x105e0) / `vtable_10550`: every objective slot is evaluated each frame,
 * independently of the player's progress order. Any failing objective fails
 * the mission immediately, and the mission succeeds once every slot is
 * completed. The original latches each slot's status word (0 = active,
 * 1 = completed); the port keeps the same idea with EObjectiveStatus.
 */
void Mission::checkObjectives() {
    if (status_ != kMissionStatusRunning) {
        // The original stops running the objective pass once the mission has
        // been marked complete/failed by `level_complete`/`level_failed`.
        return;
    }

    // Original check_end_level top: once no agent slot is left active the
    // mission fails, independently of the objective list. The raw test is
    // `deadCount == activeCount` where `person[0x1d]&0x04` marks an occupied
    // agent slot, which reduces to "all squad slots are dead".
    if (squad_->isAllDead()) {
        endWithStatus(kMissionStatusFailed);
        return;
    }

    if (objectives_.empty()) {
        return;
    }

    bool anyFailed = false;
    bool allCompleted = true;

    for (size_t i = 0; i < objectives_.size(); i++) {
        ObjectiveDesc *pObj = objectives_[i];

        // Arm the objective for evaluation. Only the objective currently
        // signalled on the HUD emits its start event, and it does so the first
        // time it becomes current even if it was armed silently earlier.
        if (i == cur_objective_) {
            pObj->start();
        } else if (pObj->status == kNotStarted) {
            pObj->startSilently();
        }

        pObj->evaluate(this);

        if (pObj->status == kFailed) {
            anyFailed = true;
            break;
        }
        if (pObj->status != kCompleted) {
            allCompleted = false;
        }
    }

    if (anyFailed) {
        endWithStatus(kMissionStatusFailed);
        return;
    }

    if (allCompleted) {
        endWithStatus(kMissionStatusCompleted);
        return;
    }

    // Move the HUD signal pointer to the first objective still to do. This is
    // port-only bookkeeping: the original objective panel lists every active
    // slot, but the port's minimap can only signal one at a time.
    while (cur_objective_ < objectives_.size() &&
           objectives_[cur_objective_]->isTerminated()) {
        cur_objective_++;
    }
}

void Mission::queuePlayerCommand(const PlayerCommand &cmd, const std::vector<PedInstance *> &agents) {
    playerCommands_.push_back(PendingPlayerCommand{ cmd, agents });
}

void Mission::processPlayerCommands() {
    // Swap the queue out first so an order cannot re-queue itself while it is
    // being applied, and apply every pending order in the order it was queued.
    std::vector<PendingPlayerCommand> pending;
    pending.swap(playerCommands_);

    for (PendingPlayerCommand &order : pending) {
        if (order.cmd.type == kCPActNone) {
            continue;
        }
        for (size_t i = 0; i < order.agents.size(); i++) {
            // The original func_25c58/func_25cd6 key the formation offset on
            // the team-member (squad slot) index, not on the order in the
            // selection, so a partial selection still gets its own corners.
            int slot = static_cast<int>(i);
            for (size_t s = 0; s < Squad::kMaxSlot; s++) {
                if (squad_->member(s) == order.agents[i]) {
                    slot = static_cast<int>(s);
                    break;
                }
            }
            applyPlayerCommand(order.agents[i], order.cmd, slot);
        }
    }
}

void Mission::applyPlayerCommand(PedInstance *pPed, const PlayerCommand &cmd, int memberIndex) {
    if (pPed == nullptr || pPed->isDead()) {
        return;
    }

    switch (cmd.type) {
        case kCPActGotoPoint:
        case kCPActGroupGotoPoint:
        case kCPActGroupFormation: {
            // Original func_25c00 / func_25c58 / func_25cd6: only a successful
            // give_person_new_command() forces the walk state; when it fails the
            // destination is still recorded and the current action continues
            // (the port models that as an appended action).
            bool accepted = pPed->givePersonNewCommand();
            TilePoint dest = cmd.tile;
            if (cmd.type != kCPActGotoPoint) {
                squad_->getPositionInSquadFormation(memberIndex, &dest,
                        cmd.type == kCPActGroupFormation);
            }

            Vehicle *pVehicle = pPed->inVehicle();
            if (pVehicle != nullptr) {
                // A ped inside a vehicle only takes the order as its driver; a
                // passenger or a non-car crew is left alone (original moveTo).
                if (pVehicle->isCar()) {
                    auto pCar = dynamic_cast<GenericCar *>(pVehicle);
                    if (pCar != nullptr && pCar->isDriver(pPed)) {
                        // Original func_25c00 stores the packet destination
                        // verbatim; there is no order-time road-mark fudge.
                        pPed->addActionDriveVehicle(pCar, dest, !accepted);
                    }
                }
                return;
            }
            pPed->addActionWalk(dest, !accepted);
            break;
        }
        case kCPActGotoThing:
        case kCPActGroupGotoThing: {
            // Original func_25d74: walk to the clicked thing. A vehicle means
            // "get in" (or "get out" when the agent is already inside), a
            // pedestrian means "follow" unless the agent is driving.
            if (Vehicle *pVehicle = dynamic_cast<Vehicle *>(cmd.pTarget)) {
                bool accepted = pPed->givePersonNewCommand();
                if (pPed->inVehicle() == pVehicle && pVehicle->isCar()) {
                    if (pVehicle->speed() != 0) {
                        pVehicle->clearDestination();
                        auto pCar = dynamic_cast<GenericCar *>(pVehicle);
                        if (pCar != nullptr && pCar->getDriver() != nullptr) {
                            pCar->getDriver()->destroyAllActions();
                        }
                    }
                    pVehicle->dropPassenger(pPed);
                    pPed->dropPersuadedFromCar(pVehicle);
                } else {
                    MovementAction *pAction = pPed->createActionEnterVehicle(pVehicle);
                    pPed->addMovementAction(pAction, !accepted);
                    pPed->informPersuadedToEnterVehicle(pVehicle);
                }
            } else if (PedInstance *pTarget = dynamic_cast<PedInstance *>(cmd.pTarget)) {
                if (pPed->inVehicle() == nullptr) {
                    bool accepted = pPed->givePersonNewCommand();
                    pPed->addActionFollowPed(pTarget, !accepted);
                }
            }
            break;
        }
        case kCPActFollowPerson:
        case kCPActGroupFollowPerson: {
            auto *pTarget = dynamic_cast<PedInstance *>(cmd.pTarget);
            if (pTarget != nullptr && pPed->inVehicle() == nullptr) {
                bool accepted = pPed->givePersonNewCommand();
                pPed->addActionFollowPed(pTarget, !accepted);
            }
            break;
        }
        case kCPActLeaveVehicle:
        case kCPActGroupLeaveVehicle: {
            Vehicle *pVehicle = pPed->inVehicle();
            if (pVehicle != nullptr) {
                pVehicle->dropPassenger(pPed);
                pPed->dropPersuadedFromCar(pVehicle);
            }
            break;
        }
        case kCPActUseWeapon:
        case kCPActGroupUseWeapon:
            // Original func_2601f: fire only when the ped accepts a new command.
            if (pPed->givePersonNewCommand()) {
                pPed->addActionShootAt(cmd.point);
            }
            break;
        case kCPActClearTarget:
        case kCPActGroupClearTarget:
            // Original func_262e0 (single) / func_26315 (group): clear the
            // wielded weapon (person+0x44) and the aim gate (person+0x46) for
            // the current agent / every selected agent.
            pPed->stopShooting();
            if (cmd.clearWieldedWeapon) {
                pPed->deselectWeapon();
            }
            break;
        case kCPActUseThing:
        case kCPActGroupUseThing: {
            auto *pWeapon = dynamic_cast<WeaponInstance *>(cmd.pTarget);
            if (pWeapon != nullptr) {
                MovementAction *pAction = pPed->createActionPickup(pWeapon);
                pPed->addMovementAction(pAction, false);
            }
            break;
        }
        case kCPActSelectWeapon:
        case kCPActGroupSelectWeapon: {
            // Original func_25f53 (0x27, the group wield): the current agent
            // takes the packet's weapon thing; the other selected agents wield
            // a weapon of the same type if they have one. There is no Ctrl
            // apply-to-all for Medikit/EnergyShield — that is not in the
            // original.
            WeaponInstance *pLeaderWeapon = (cmd.pLeader != nullptr)
                ? cmd.pLeader->weapon(cmd.weaponIndex) : nullptr;
            pPed->stopUsingWeapon();
            if (pPed == cmd.pLeader) {
                pPed->selectWeapon(cmd.weaponIndex);
            } else if (pLeaderWeapon != nullptr) {
                pPed->selectWeaponOfSameType(pLeaderWeapon);
            }
            break;
        }
        case kCPActBestWeapon:
        case kCPActGroupBestWeapon:
            // Original func_26c98 / func_26cd9: choose_best_weapon and reset
            // the three IPA effect bytes (person+0x49/0x4d/0x51).
            pPed->deselectWeapon();
            pPed->selectShootingWeaponWithAmmo();
            pPed->adrenaline().setEffect256(0xff);
            pPed->intelligence().setEffect256(0xff);
            pPed->perception().setEffect256(0xff);
            break;
        case kCPActWeaponOfType: {
            // Original func_26d37: `choose_best_weapon_or_same` with the
            // packet's original weapon type code.
            Weapon::WeaponType type = Weapon::fromOriginalType(cmd.weaponIndex);
            if (type != Weapon::Unknown) {
                for (size_t i = 0; i < pPed->numWeapons(); ++i) {
                    WeaponInstance *pWeapon = pPed->weapon(i);
                    if (pWeapon != nullptr && pWeapon->isInstanceOf(type)) {
                        pPed->selectWeapon(pWeapon);
                        break;
                    }
                }
            }
            break;
        }
        case kCPActSetTargetThing:
            // Original func_25f0d: store the target thing (person+0x44). The
            // port's targeting is the direct aim/shoot path, so a pedestrian
            // target is linked through targetPerson().
            if (auto *pTarget = dynamic_cast<PedInstance *>(cmd.pTarget)) {
                pPed->setTargetPerson(pTarget);
            }
            break;
        case kCPActSetAimX:
        case kCPActGroupSetAimX:
            // Original func_26592 (0x0C): packet.y is the Adrenaline effect.
            pPed->adrenaline().setEffect256(static_cast<uint8_t>(cmd.point.y & 0xff));
            break;
        case kCPActSetAimY:
        case kCPActGroupSetAimY:
            // Original func_26616 (0x0D): packet.y is the Intelligence effect.
            pPed->intelligence().setEffect256(static_cast<uint8_t>(cmd.point.y & 0xff));
            break;
        case kCPActSetAimZ:
        case kCPActGroupSetAimZ:
            // Original func_2669a (0x0E): packet.y is the Perception effect.
            pPed->perception().setEffect256(static_cast<uint8_t>(cmd.point.y & 0xff));
            break;
        case kCPActSetAim:
        case kCPActGroupSetAim:
            // Original func_264c8 (0x14): packet x/y/z are the three effect
            // bytes; 0xFFFF leaves the axis unchanged.
            if (cmd.point.x != -1) {
                pPed->adrenaline().setEffect256(static_cast<uint8_t>(cmd.point.x & 0xff));
            }
            if (cmd.point.y != -1) {
                pPed->intelligence().setEffect256(static_cast<uint8_t>(cmd.point.y & 0xff));
            }
            if (cmd.point.z != -1) {
                pPed->perception().setEffect256(static_cast<uint8_t>(cmd.point.z & 0xff));
            }
            break;
        default:
            break;
    }
}


/*!
 * 
 * @param pPed 
 * @return 
 */
bool Mission::hasEscaped(PedInstance *pPed) {
    auto it = find(escapedPeds_.begin(), escapedPeds_.end(), pPed);
    return it != escapedPeds_.end();
}

/*!
 * @brief 
 * @param pPed 
 */
void Mission::escape(PedInstance *pPed) {
    escapedPeds_.push_back(pPed);
}

/*!
 * Ends the mission with the given status.
 * \param status The ending status
 */
void Mission::endWithStatus(Status status) {
    // Original level_failed (0x104c0) / level_complete (0x10510) bail out when
    // `byte_60AFC` already carries bit 0x2 (complete) or 0x4 (failed): the end
    // is latched and its sample/fanfare fires once. Without the latch a single
    // death reported from several sources (the train runs the last agent over
    // with several car bodies, checkObjectives also sees the squad dead)
    // replays the end event, sample and music.
    if (status_ != kMissionStatusRunning) {
        return;
    }

    status_ = status;
    EventManager::fire<MissionEndedEvent>(status);

    updateStats();
}


/** \brief
 *
 * \return void
 *
 */
void Mission::updateStats() {
    LOG(Log::k_FLG_GAME, "Mission", "updateStats()", ("calculate statistics for mission"));
    for (size_t i = squad_->size(); i < peds_.size(); i++) {
        PedInstance *p = peds_[i];
        if (p->isDead()) {
            switch (p->type()) {
                case PedInstance::kPedTypeAgent:
                    stats_.incrEnemyKilled();
                    break;
                case PedInstance::kPedTypeCriminal:
                    stats_.incrCriminalKilled();
                    break;
                case PedInstance::kPedTypeCivilian:
                    stats_.incrCivilKilled();
                    break;
                case PedInstance::kPedTypeGuard:
                    stats_.incrGuardKilled();
                    break;
                case PedInstance::kPedTypePolice:
                    stats_.incrPoliceKilled();
                    break;
            }
        } else if (p->isPersuaded()) {
            if (p->type() == PedInstance::kPedTypeAgent) {
                stats_.incrAgentCaptured();
            } else {
                stats_.incrConvinced();
                // Original `transfer_people_into_player` (0x246d0): a persuaded
                // non-agent pays the player at mission end, by type.
                stats_.incrConvincedReward(
                    CountryEconomy::persuasionReward(static_cast<int>(p->type())));
            }
        }
    }
}

/*!
 * Add the given weapon to the list of weapons on the ground.
 * Start the animation of the weapon
 * @param pWeapon Weapon to drop on ground
 */
void Mission::addWeaponToGround(WeaponInstance * pWeapon)
{
    for (unsigned int i = 0; i < weaponsOnGround_.size(); i++) {
        if (weaponsOnGround_[i] == pWeapon)
            return;
    }
    weaponsOnGround_.push_back(pWeapon);
    pWeapon->playOnGroundAnimation();
}

/*!
 * Remove the weapon from the list of weapons on the ground.
 * @param pWeapon 
 */
void Mission::removeWeaponOnGround(WeaponInstance *pWeapon) {
    for (unsigned int i = 0; i < weaponsOnGround_.size(); i++) {
        if (weaponsOnGround_[i] == pWeapon) {
            weaponsOnGround_.erase(weaponsOnGround_.begin() + i);
        }
    }
    pWeapon->resetAnimation();
}

/*!
 * This function iterates over the objects of the requested type (pedestrians or vehicles) starting
 * from the provided search index and looks for an object located at the specified tile coordinates.
 * If a matching object is found, it is returned and the search index is updated
 * so that subsequent calls can continue searching from the next object.
 *
 * @param tilex X coordinate of the tile.
 * @param tiley Y coordinate of the tile.
 * @param tilez Z level (altitude) of the tile.
 * @param nature The nature/type of the object to search for (pedestrian or vehicle).
 * @param searchIndex [in,out] Pointer to the current search index; updated if a matching object is found.
 * @return Pointer to the found object, or nullptr if no matching object is found.
 *
 * @note
 * - Dead pedestrians are included in the search to prevent logic issues (e.g., doors closing over a corpse).
 * - If an undefined nature is provided, an error is logged and the function returns nullptr.
 *
 * @see MapObject::ObjectNature
 */
MapObject * Mission::findObjectWithNatureAtPos(int tilex, int tiley, int tilez,
                            MapObject::ObjectNature nature, size_t *searchIndex) {

    const TilePoint position{tilex, tiley, tilez};

    // lambda to search for an object in a generic container that has same position
    auto findIn = [&](auto& container) -> MapObject* {
        for (size_t i = *searchIndex; i < container.size(); ++i) {
            if (container[i]->sameTile(position)) {
                *searchIndex = i + 1;
                return container[i];
            }
        }
        return nullptr;
    };

    switch (nature) {
        case MapObject::kNaturePed:
            return findIn(peds_);
        case MapObject::kNatureVehicle:
            return findIn(vehicles_);
        default:
            FSERR(Log::k_FLG_GAME, "Mission", "findObjectWithNatureAtPos", 
                    ("Undefined nature %i\n", static_cast<int>(nature)));
            return nullptr;
    }
}

/*!
 * Builds the mission's static data once, at load:
 *
 * **Surface initialisation** (`buildSurfaces`)
 * Allocates `mtsurfaces_` and copies the raw walkdata from the map into it,
 * then patches the tiles that overlap large doors so they are treated as
 * passable.
 *
 * **Static spatial grid**
 * Populates `staticSpatialGrid_` with all static map objects for
 * grid-accelerated collision and line-of-sight queries. Done only once because
 * statics never move.
 *
 * FreeSynd's flood-fill reachability graph (`mdpoints_`/`kWalkable`) has been
 * removed (inventory E2): it had no original counterpart, it was never rebuilt
 * when the map changed, and the original resolves a click by the movement
 * primitives alone. Clicks are now resolved against the static surface data.
 *
 * @return true (always; kept for historical compatibility).
 */
bool Mission::buildNavigationGraph() {
    LOG(Log::k_FLG_GAME, "Mission", "buildNavigationGraph", ("Starting build of navigation graph"));

    clrNavigationGraph();
    int gridSize = mmax_x_ * mmax_y_ * mmax_z_;

    mtsurfaces_ = new SurfaceType[gridSize];

    buildSurfaces();

    // Clamp a pedestrian whose tile is above the map (as the flood fill did).
    for (PedInstance *pPed : peds_) {
        if (pPed->tileZ() >= mmax_z_ || pPed->tileZ() < 0 || pPed->isDead()) {
            LOG(Log::k_FLG_GAME, "Mission", "buildNavigationGraph", ("!! Ped %d has tz (%d) superior to maxtz %d", pPed->id(), pPed->tileZ(), mmax_z_));
            pPed->setTileZ(mmax_z_ - 1);
        }
    }

    // Build static spatial grid (statics never move so this is done only once).
    staticSpatialGrid_.assign(gridSize, {});
    for (const auto& s : statics_) {
        insertIntoSpatialGrid(staticSpatialGrid_, s.get());
    }

    LOG(Log::k_FLG_GAME, "Mission", "buildNavigationGraph", ("End of build of navigation graph"));

    return true;
}

void Mission::clrNavigationGraph() {

    if(mtsurfaces_ != nullptr) {
        delete[] mtsurfaces_;
        mtsurfaces_ = nullptr;
    }
    staticSpatialGrid_.clear();
    dynamicSpatialGrid_.clear();
}

void Mission::buildSurfaces() {
    int mmax_m_all = mmax_x_ * mmax_y_ * mmax_z_;
    
    for (int ix = 0; ix < mmax_x_; ++ix) {
        for (int iy = 0; iy < mmax_y_; ++iy) {
            for (int iz = 0; iz < mmax_z_; ++iz) {
                mtsurfaces_[ix + iy * mmax_x_ + iz * mmax_m_xy] =
                    p_map_->getSurfaceTypeForTile(ix, iy, iz);
            }
        }
    }

    // to make surfaces where large doors are located walkable
    for (const auto & s : statics_) {
        if (s->type() == Static::smt_LargeDoor) {
            int indx = getTileIndex(s->position());
            mtsurfaces_[indx] = SurfaceType::kEmpty;
            if (s->orientation() == Static::kStaticOrientationNS) {
                if (indx - 1 >= 0)
                    mtsurfaces_[indx - 1] = SurfaceType::kEmpty;
                if (indx + 1 < mmax_m_all)
                    mtsurfaces_[indx + 1] = SurfaceType::kEmpty;
            } else if (s->orientation() == Static::kStaticOrientationEW) {
                if (indx - mmax_x_ >= 0)
                    mtsurfaces_[indx - mmax_x_] = SurfaceType::kEmpty;
                if (indx + mmax_x_ < mmax_m_all)
                    mtsurfaces_[indx + mmax_x_] = SurfaceType::kEmpty;
            }
        }
    }
}

/**
 * Adjusts position for South-to-North slope (rises northward).
 */
TilePoint Mission::adjustForSlopeSN(const TilePoint &point) {
    int adjustedY = (point.oy + 128) * 2 / 3;
    int adjustedX = point.ox + 128 - adjustedY / 2;
    
    if (adjustedX < 256) {
        // Position fits within current tile
        return TilePoint(point.tx, point.ty, point.tz, adjustedX, adjustedY);
    }
    
    // Position overflows to adjacent tile in +X direction
    return tryAdjacentTile(point, +1, 0, adjustedX - 256, adjustedY, 
                          SurfaceType::kSlopeSN);
}

/**
 * Adjusts position for North-to-South slope (rises southward).
 * The first half (oy < 128) is sheared along the +X direction; the southern
 * half (oy >= 128) uses the same projection as `clickTileFromBase`, which can
 * also overflow into the -X tile.
 */
TilePoint Mission::adjustForSlopeNS(const TilePoint &point) {
    if (point.oy < 128) {
        int adjustedY = point.oy * 2;
        int adjustedX = point.ox + point.oy;

        if (adjustedX < 256) {
            // Position fits within current tile
            return TilePoint(point.tx, point.ty, point.tz, adjustedX, adjustedY);
        }

        // Position overflows to adjacent tile in +X direction
        return tryAdjacentTile(point, +1, 0, adjustedX - 256, adjustedY,
                              SurfaceType::kSlopeNS);
    }

    // Southern half: the faithful slope projection used for shooting clicks.
    int adjustedY = (point.oy - 128) * 2;
    int adjustedX = point.ox + adjustedY / 2 - 128;

    if (adjustedX >= 0 && adjustedX < 256) {
        return TilePoint(point.tx, point.ty, point.tz, adjustedX, adjustedY);
    }
    if (adjustedX >= 256) {
        return tryAdjacentTile(point, +1, 0, adjustedX - 256, adjustedY,
                              SurfaceType::kSlopeNS);
    }
    // adjustedX < 0: the projection lands on the -X tile
    return tryAdjacentTile(point, -1, 0, adjustedX + 256, adjustedY,
                          SurfaceType::kSlopeNS);
}

/**
 * Adjusts position for East-to-West slope (rises westward).
 * The first half (ox < 128) is sheared along the +Y direction; the eastern
 * half (ox >= 128) uses the same projection as `clickTileFromBase`, which can
 * also overflow into the -Y tile.
 */
TilePoint Mission::adjustForSlopeEW(const TilePoint &point) {
    if (point.ox < 128) {
        int adjustedX = point.ox * 2;
        int adjustedY = point.ox + point.oy;

        if (adjustedY < 256) {
            // Position fits within current tile
            return TilePoint(point.tx, point.ty, point.tz, adjustedX, adjustedY);
        }

        // Position overflows to adjacent tile in +Y direction
        return tryAdjacentTile(point, 0, +1, adjustedX, adjustedY - 256,
                              SurfaceType::kSlopeEW);
    }

    // Eastern half: the faithful slope projection used for shooting clicks.
    int adjustedX = (point.ox - 128) * 2;
    int adjustedY = point.oy + adjustedX / 2 - 128;

    if (adjustedY >= 0 && adjustedY < 256) {
        return TilePoint(point.tx, point.ty, point.tz, adjustedX, adjustedY);
    }
    if (adjustedY >= 256) {
        return tryAdjacentTile(point, 0, +1, adjustedX, adjustedY - 256,
                              SurfaceType::kSlopeEW);
    }
    // adjustedY < 0: the projection lands on the -Y tile
    return tryAdjacentTile(point, 0, -1, adjustedX, adjustedY + 256,
                          SurfaceType::kSlopeEW);
}

/**
 * Adjusts position for West-to-East slope (rises eastward).
 */
TilePoint Mission::adjustForSlopeWE(const TilePoint &point) {
    int adjustedX = (point.ox + 128) * 2 / 3;
    int adjustedY = point.oy + 128 - adjustedX / 2;
    
    if (adjustedY < 256) {
        // Position fits within current tile
        return TilePoint(point.tx, point.ty, point.tz, adjustedX, adjustedY);
    }
    
    // Position overflows to adjacent tile in +Y direction
    return tryAdjacentTile(point, 0, +1, adjustedX, adjustedY - 256, 
                          SurfaceType::kSlopeWE);
}

/**
 * Tries to continue slope adjustment onto an adjacent tile.
 */
TilePoint Mission::tryAdjacentTile(const TilePoint &point, int deltaX, int deltaY,
                                   int newOffsetX, int newOffsetY, 
                                   SurfaceType expectedSurfaceType) {
    int adjacentTx = point.tx + deltaX;
    int adjacentTy = point.ty + deltaY;

    // Check if adjacent tile is within bounds (including the negative side)
    if (adjacentTx < 0 || adjacentTy < 0 ||
        (deltaX > 0 && adjacentTx >= mmax_x_) ||
        (deltaY > 0 && adjacentTy >= mmax_y_)) {
        return TilePoint::invalid();
    }
    
    int adjacentIndex = adjacentTx + adjacentTy * mmax_x_ + point.tz * mmax_m_xy;
    
    // Check if adjacent tile is reachable and has the same slope type
    if (isTileWalkable(adjacentIndex) && 
        mtsurfaces_[adjacentIndex] == expectedSurfaceType) {
        return TilePoint(adjacentTx, adjacentTy, point.tz, newOffsetX, newOffsetY);
    }
    
    return TilePoint::invalid();
}

bool Mission::getWalkableClosestByZ(TilePoint &mtp) {
    // NOTE: using z from mtp as start to find closest z
    int inc_z = mtp.tz;
    int dec_z = mtp.tz;
    bool found = false;

    do {
        if (inc_z < mmax_z_) {
            if (isTileWalkable(mtp.tx + mtp.ty * mmax_x_
                + inc_z * mmax_m_xy))
            {
                mtp.tz = inc_z;
                found = true;
                break;
            }
            inc_z++;
        }
        if (dec_z >= 0) {
            if (isTileWalkable(mtp.tx + mtp.ty * mmax_x_
                + dec_z * mmax_m_xy))
            {
                mtp.tz = dec_z;
                found = true;
                break;
            }
            dec_z--;
        }
    } while (inc_z < mmax_z_ || dec_z >= 0);

    return found;
}

/*!
 * Inserts obj into every cell of grid whose tile overlaps the object's bounding box.
 * Each object is in exactly the cells it occupies (1 cell for small objects, up to a
 * few cells for large vehicles/statics).
 */
void Mission::insertIntoSpatialGrid(std::vector<std::vector<MapObject*>>& grid, MapObject* obj) {
    int wx = obj->tileX() * 256 + obj->offX();
    int wy = obj->tileY() * 256 + obj->offY();
    int wz = obj->tileZ() * 128 + obj->offZ();

    int tx_min = std::max(0, (wx - obj->sizeX()) / 256);
    int tx_max = std::min(mmax_x_ - 1, (wx + obj->sizeX()) / 256);
    int ty_min = std::max(0, (wy - obj->sizeY()) / 256);
    int ty_max = std::min(mmax_y_ - 1, (wy + obj->sizeY()) / 256);
    int tz_min = std::max(0, wz / 128);
    int tz_max = std::min(mmax_z_ - 1, (wz + obj->sizeZ()) / 128);

    for (int tz = tz_min; tz <= tz_max; ++tz) {
        for (int ty = ty_min; ty <= ty_max; ++ty) {
            for (int tx = tx_min; tx <= tx_max; ++tx) {
                grid[tx + ty * mmax_x_ + tz * mmax_m_xy].push_back(obj);
            }
        }
    }
}

/*!
 * Rebuilds the dynamic spatial grid from the current positions of all mobile entities.
 * Called once per tick, before any entity animation, so the grid reflects positions
 * from the end of the previous tick (positional error < 1 tick, negligible).
 */
void Mission::buildDynamicSpatialGrid() {
    dynamicSpatialGrid_.assign(mmax_x_ * mmax_y_ * mmax_z_, {});

    for (PedInstance* pPed : peds_) {
        if (pPed->isAlive() && !pPed->isInVehicle()) {
            insertIntoSpatialGrid(dynamicSpatialGrid_, pPed);
        }
    }
    for (Vehicle* pVehicle : vehicles_) {
        insertIntoSpatialGrid(dynamicSpatialGrid_, pVehicle);
    }
    for (WeaponInstance* pWeapon : weaponsOnGround_) {
        if (!pWeapon->hasOwner()) {
            insertIntoSpatialGrid(dynamicSpatialGrid_, pWeapon);
        }
    }
}

/*!
 * @brief Searches for the closest object blocking the ray between two world points.
 *
 * Uses a spatial grid to test only objects present in the tiles the ray traverses,
 * rather than scanning all entities linearly. The stepping method mirrors
 * checkBlockedByTile() (8 world-unit steps).
 *
 * Excluded from the search:
 * - \p pOrigin itself (the shooter)
 * - the vehicle \p pOrigin is currently riding, if any
 * - Static objects whose isExcludedFromBlockers() returns true (e.g. open doors)
 * - Dead peds
 *
 * If a blocker is found, \p pStartPt and \p pEndPt are updated to the intersection
 * points with the blocker's bounding box, and \p dist is set to the distance from
 * the original \p pStartPt to that intersection.
 *
 * @param pStartPt  Origin of the ray (world coordinates). Updated to the blocker
 *                  entry point if a blocker is found.
 * @param pEndPt    End of the ray (world coordinates). Updated to the blocker
 *                  exit point if a blocker is found.
 * @param dist      Distance from \p pStartPt to \p pEndPt. Updated to the distance
 *                  to the closest blocker if one is found.
 * @param pOrigin   The entity that initiated the ray (shooter). May be nullptr.
 * @return Pointer to the closest blocking MapObject, or nullptr if none was found.
 */
MapObject * Mission::checkBlockedByObject(WorldPoint * pStartPt, WorldPoint * pEndPt,
        double *dist, const ShootableMapObject *pOrigin, int shotMargin) {
    double inc_xyz[3];
    inc_xyz[0] = (pEndPt->x - pStartPt->x) / *dist;
    inc_xyz[1] = (pEndPt->y - pStartPt->y) / *dist;
    inc_xyz[2] = (pEndPt->z - pStartPt->z) / *dist;
    WorldPoint copyStartPt = *pStartPt;
    WorldPoint copyEndPt = *pEndPt;
    WorldPoint blockStartPt;
    WorldPoint blockEndPt;
    double closest = *dist;
    MapObject *pBlocker = nullptr;

    // if shooter is a Ped shooting from a vehicle, skip that vehicle
    Vehicle *pShooterVehicle = nullptr;
    if (pOrigin && pOrigin->is(MapObject::kNaturePed)) {
        const auto pPed = static_cast<const PedInstance *>(pOrigin);
        pShooterVehicle = pPed->inVehicle(); // can be null
    }

    // Test one object against the ray and update the closest blocker if hit.
    auto testObject = [&](MapObject* obj) {
        if (static_cast<const MapObject*>(obj) == static_cast<const MapObject*>(pOrigin)) return;
        if (obj == pShooterVehicle) return;
        // Peds may have died since the grid was built this tick
        if (obj->is(MapObject::kNaturePed)) {
            auto pPed = static_cast<PedInstance*>(obj);
            if (pPed->isDead()) return;
            if (pPed->isOurAgent()) {
                if (pOrigin && pOrigin->is(MapObject::kNaturePed) &&
                    static_cast<const PedInstance*>(pOrigin)->isOurAgent()) {
                        // no friendly fire
                        return;
                }
            }
        }
        if (obj->isBlocker(&copyStartPt, &copyEndPt, inc_xyz, shotMargin)) {
            int cx = pStartPt->x - copyStartPt.x;
            int cy = pStartPt->y - copyStartPt.y;
            int cz = pStartPt->z - copyStartPt.z;
            double dist_blocker = sqrt((double)(cx * cx + cy * cy + cz * cz));
            if (closest == -1 || dist_blocker < closest) {
                closest = dist_blocker;
                pBlocker = obj;
                blockStartPt = copyStartPt;
                blockEndPt = copyEndPt;
            }
            copyStartPt = *pStartPt;
            copyEndPt = *pEndPt;
        }
    };

    // Test all objects present in a single grid cell.
    auto testCell = [&](int idx) {
        if (idx >= 0 && static_cast<size_t>(idx) < staticSpatialGrid_.size()) {
            for (MapObject* obj : staticSpatialGrid_[idx]) testObject(obj);
        }
        if (idx >= 0 && static_cast<size_t>(idx) < dynamicSpatialGrid_.size()) {
            for (MapObject* obj : dynamicSpatialGrid_[idx]) testObject(obj);
        }
    };

    // Step along the ray (same stepping method as checkBlockedByTile) and visit
    // each tile the ray crosses, testing only the objects present in that tile.
    double sx = pStartPt->x;
    double sy = pStartPt->y;
    double sz = pStartPt->z;
    const double incrX = inc_xyz[0] * 8.0;
    const double incrY = inc_xyz[1] * 8.0;
    const double incrZ = inc_xyz[2] * 8.0;
    const double dist_dec = 8.0;
    double dist_close = *dist;
    int oldtx = -1, oldty = -1, oldtz = -1;

    while (dist_close > dist_dec) {
        int ntx = (int)sx / 256;
        int nty = (int)sy / 256;
        int ntz = (int)sz / 128;
        if (ntx != oldtx || nty != oldty || ntz != oldtz) {
            if (ntx >= 0 && ntx < mmax_x_ && nty >= 0 && nty < mmax_y_
                    && ntz >= 0 && ntz < mmax_z_) {
                testCell(ntx + nty * mmax_x_ + ntz * mmax_m_xy);
            }
            oldtx = ntx; oldty = nty; oldtz = ntz;
        }
        sx += incrX;
        sy += incrY;
        sz += incrZ;
        dist_close -= dist_dec;
    }
    // Also test the end tile (may be missed by the stepping loop)
    {
        int ntx = pEndPt->x / 256, nty = pEndPt->y / 256, ntz = pEndPt->z / 128;
        if (ntx >= 0 && ntx < mmax_x_ && nty >= 0 && nty < mmax_y_ && ntz >= 0 && ntz < mmax_z_
                && (ntx != oldtx || nty != oldty || ntz != oldtz)) {
            testCell(ntx + nty * mmax_x_ + ntz * mmax_m_xy);
        }
    }

    if (pBlocker != nullptr) {
        *pStartPt = blockStartPt;
        *pEndPt = blockEndPt;
        *dist = closest;
    }

    return pBlocker;
}

bool Mission::sightColide(int x, int y, int z) const {
    // Original sight_colide (0x12150). The point is reduced to a map cell and
    // the cell's column type is looked up in data_5a510; a non-zero entry
    // blocks sight. z is compared as a signed 16-bit value and anything at or
    // above 0x600 is off the top of the map. Verified against the running
    // original: re/docs/13-oracle.md.
    if (static_cast<int16_t>(z) >= 0x600) {
        return false;
    }
    const int xtile = x >> 8;
    const int ytile = (y % 0x6000) >> 8;
    const int ztile = z >> 7;
    if (xtile < 0 || ytile < 0 || ztile < 0
            || xtile >= mmax_x_ || ytile >= mmax_y_ || ztile >= mmax_z_) {
        return false;
    }

    // Original data_5a510: column type -> blocks sight. Slopes (0x01..0x04)
    // and the light handrail (0x0C) are transparent; floors, roads, roofs,
    // train platforms, walls and the remaining types block.
    static const uint8_t kSightBlocked[24] = {
        0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1,
        0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0
    };
    const uint8_t type = static_cast<uint8_t>(
        mtsurfaces_[xtile + ytile * mmax_x_ + ztile * mmax_m_xy]);
    return type < 24 && kSightBlocked[type] != 0;
}

bool Mission::isLineOfSightClear(MapObject *pObserver, MapObject *pTarget, int range) {
    if (pObserver == nullptr || pTarget == nullptr) {
        return false;
    }
    auto pShootableObserver = dynamic_cast<ShootableMapObject *>(pObserver);
    if (pShootableObserver == nullptr) {
        return false;
    }

    // Port of i_can_see_and_shoot_person (0x30eb0). The original rejects at
    // the horizontal distance, then walks the ray in range>>7 steps sampling
    // sight_colide at z + 0x80 (one z-level above the feet).
    WorldPoint origin(pObserver->position());
    WorldPoint target(pTarget->position());

    const int dx = target.x - origin.x;
    const int dy = target.y - origin.y;
    const int dz = target.z - origin.z;
    const int rdist = movement::getRDist(dx, dy);
    if (rdist >= range) {
        return false;
    }
    const int steps = range >> 7;
    if (steps < 1) {
        return false;
    }

    // The original interleaves bullet_try_colide (objects) and sight_colide
    // (tiles) at each sample step, in range>>7 steps.
    const uint8_t heading = static_cast<uint8_t>(
        trig::arctan(static_cast<int16_t>(dx), static_cast<int16_t>(dy)));
    const uint8_t pitch = static_cast<uint8_t>(
        trig::arctan(static_cast<int16_t>(dz), static_cast<int16_t>(rdist)));
    const int stepX = (trig::sin8(heading) << 7) >> 8;
    const int stepY = (trig::cos8(heading) << 7) >> 8;
    const int stepZ = (trig::sin8(pitch) << 7) >> 8;
    int cx = origin.x;
    int cy = origin.y;
    int cz = origin.z;
    for (int i = 0; i < steps; ++i) {
        if (sightColide(cx, cy, cz + 0x80)) {
            return false;
        }
        MapObject *pObj = bulletTryColide(pShootableObserver, cx, cy, cz,
            0x80, 0x80, 0x100);
        if (pObj != nullptr && pObj != pTarget && pObj != pObserver) {
            // The vehicle carrying the target is not a blocker.
            bool isTargetVehicle = false;
            if (auto pPed = dynamic_cast<PedInstance *>(pTarget)) {
                isTargetVehicle = (pPed->inVehicle() == pObj);
            }
            if (!isTargetVehicle) {
                return false;
            }
        }
        cx += stepX;
        cy += stepY;
        cz += stepZ;
        // Stop at the target: the original never samples the columns behind it.
        if (movement::getRDist(cx - origin.x, cy - origin.y) >= rdist) {
            break;
        }
    }
    return true;
}

bool Mission::iCanSeeAndShootVehicle(PedInstance *pObserver, Vehicle *pTarget, int range) {
    // Port of i_can_see_and_shoot_vehicle (0x310c0). It has the same shape as
    // i_can_see_and_shoot_person (0x30eb0) without the person-only state gates:
    // reject at the horizontal distance, then walk `range >> 7` steps sampling
    // sight_colide at z + 0x80 and bullet_try_colide. Unlike the person test,
    // the first thing the object sample returns must be the target vehicle;
    // any other object blocks the shot.
    if (pObserver == nullptr || pTarget == nullptr) {
        return false;
    }
    WorldPoint origin(pObserver->position());
    WorldPoint target(pTarget->position());

    const int dx = target.x - origin.x;
    const int dy = target.y - origin.y;
    const int dz = target.z - origin.z;
    const int rdist = movement::getRDist(dx, dy);
    if (rdist >= range) {
        return false;
    }
    const int steps = range >> 7;
    if (steps < 1) {
        return false;
    }

    const uint8_t heading = static_cast<uint8_t>(
        trig::arctan(static_cast<int16_t>(dx), static_cast<int16_t>(dy)));
    const uint8_t pitch = static_cast<uint8_t>(
        trig::arctan(static_cast<int16_t>(dz), static_cast<int16_t>(rdist)));
    const int stepX = (trig::sin8(heading) << 7) >> 8;
    const int stepY = (trig::cos8(heading) << 7) >> 8;
    const int stepZ = (trig::sin8(pitch) << 7) >> 8;
    int cx = origin.x;
    int cy = origin.y;
    int cz = origin.z;
    for (int i = 0; i < steps; ++i) {
        if (sightColide(cx, cy, cz + 0x80)) {
            return false;
        }
        MapObject *pObj = bulletTryColide(pObserver, cx, cy, cz,
            0x80, 0x80, 0x100);
        if (pObj != nullptr) {
            return pObj == pTarget;
        }
        cx += stepX;
        cy += stepY;
        cz += stepZ;
    }
    return false;
}

MapObject *Mission::bulletTryColide(const ShootableMapObject *pObserver,
        int x, int y, int z, int rx, int ry, int rz) {
    // Original bullet_try_colide (0x14620). The sample is a box; each map thing
    // is tested with the per-type/subtype half-extents of `jpt_146F4` /
    // `jpt_14A5A` (see re/docs/13-oracle.md and the `shotVolume` overrides).
    const int xLo = x - (rx >> 1);
    const int xHi = x + (rx >> 1);
    const int yLo = y - (ry >> 1);
    const int yHi = y + (ry >> 1);
    const int zHi = z + rz;

    Vehicle *pObserverVehicle = nullptr;
    if (pObserver != nullptr && pObserver->is(MapObject::kNaturePed)) {
        pObserverVehicle = static_cast<const PedInstance *>(pObserver)->inVehicle();
    }

    auto overlaps = [&](MapObject *pObj) -> bool {
        if (pObj == pObserver || pObj == pObserverVehicle) {
            return false;
        }
        if (pObj->is(MapObject::kNaturePed)
                && static_cast<PedInstance *>(pObj)->isDead()) {
            return false;
        }
        int halfX = 0, halfY = 0, zHeight = 0;
        if (!pObj->shotVolume(halfX, halfY, zHeight)) {
            return false;
        }
        const WorldPoint p(pObj->position());
        if (p.x + halfX < xLo || p.x - halfX > xHi) return false;
        if (p.y + halfY < yLo || p.y - halfY > yHi) return false;
        // The thing occupies [p.z, p.z + zHeight], the sample [z, z + rz].
        if (p.z + zHeight < z || p.z > zHi) return false;
        return true;
    };

    // Objects are bucketed by tile; scan the tiles the sample box (expanded by
    // the largest half-extent) can reach.
    const int maxHalf = 0x80;
    const int txLo = std::max(0, (xLo - maxHalf) >> 8);
    const int txHi = std::min(mmax_x_ - 1, (xHi + maxHalf) >> 8);
    const int tyLo = std::max(0, (yLo - maxHalf) >> 8);
    const int tyHi = std::min(mmax_y_ - 1, (yHi + maxHalf) >> 8);
    // A thing may reach up to 0x190 above its feet, so the sample's own z
    // range is expanded downward by that largest height.
    const int maxZHeight = 0x190;
    const int tzLo = std::max(0, (z - maxZHeight) >> 7);
    const int tzHi = std::min(mmax_z_ - 1, zHi >> 7);
    for (int tz = tzLo; tz <= tzHi; ++tz) {
        for (int ty = tyLo; ty <= tyHi; ++ty) {
            for (int tx = txLo; tx <= txHi; ++tx) {
                const int idx = tx + ty * mmax_x_ + tz * mmax_m_xy;
                if (static_cast<size_t>(idx) < staticSpatialGrid_.size()) {
                    for (MapObject *pObj : staticSpatialGrid_[idx]) {
                        if (overlaps(pObj)) return pObj;
                    }
                }
                if (static_cast<size_t>(idx) < dynamicSpatialGrid_.size()) {
                    for (MapObject *pObj : dynamicSpatialGrid_[idx]) {
                        if (overlaps(pObj)) return pObj;
                    }
                }
            }
        }
    }
    return nullptr;
}

int Mission::spriteColide(ShootableMapObject *pOwner, DamageType dtype,
        int x, int y, int z, int rx, int ry, int rz) {
    // Port of `sprite_colide` (0x12880). The original tests every thing on the
    // map against the box `[x +/- rx/2, y +/- ry/2, z .. z + rz]` with a fixed
    // 0x20 x/y margin and a 0x100 z margin, then ORs the damage flag into the
    // target's `thing[0xc]`; the target's own update applies the damage once for
    // the tick. The port applies it here, deduplicated per tick, which gives the
    // same one-hit-per-tick result for overlapping ring/fireball boxes.
    const int xLo = x - (rx >> 1) - 0x20;
    const int xHi = x + (rx >> 1) + 0x20;
    const int yLo = y - (ry >> 1) - 0x20;
    const int yHi = y + (ry >> 1) + 0x20;
    const int zLo = z - 0x100;
    const int zHi = z + rz + 0x100;

    DamageToInflict dmg{};
    dmg.dtype = dtype;
    dmg.range = 0;
    dmg.hitCount = 1;
    dmg.penetratingHits = -1;
    dmg.d_owner = pOwner;
    dmg.pWeapon = nullptr;
    dmg.originLocW.x = x;
    dmg.originLocW.y = y;
    dmg.originLocW.z = z;
    dmg.aimedLocW = dmg.originLocW;

    int hits = 0;
    auto test = [&](ShootableMapObject *pObj) {
        if (pObj == nullptr || pObj == pOwner || !pObj->isAlive()) {
            return;
        }
        if (spriteHitsThisTick_.count(pObj) != 0) {
            return;
        }
        const WorldPoint p(pObj->position());
        if (p.x + 0x20 < xLo || p.x - 0x20 > xHi) return;
        if (p.y + 0x20 < yLo || p.y - 0x20 > yHi) return;
        if (p.z > zHi || p.z + 0x190 < zLo) return;
        // A wall between the box centre and the object blocks the blast (the
        // original sweep calls `sight_colide` before each `sprite_colide`).
        WorldPoint target = p;
        if (checkBlockedByTile(dmg.originLocW, &target, false, 0x7fffffff) != 1) {
            return;
        }
        pObj->handleHit(dmg);
        spriteHitsThisTick_.insert(pObj);
        ++hits;
    };

    for (size_t i = 0; i < peds_.size(); ++i) {
        test(peds_[i]);
    }
    for (size_t i = 0; i < vehicles_.size(); ++i) {
        test(vehicles_[i]);
    }
    for (size_t i = 0; i < statics_.size(); ++i) {
        Static *st = statics(i);
        if (st->canBlock()) {
            test(st);
        }
    }
    return hits;
}

/*!
 * Verify that the path from originPosW to pTargetPosW is not blocked by a tile.
 * If such a tile exists, pTargetPosW is updated with the position of the blocking tile.
 * \param originPosW Path starting point
 * \param pTargetPosW Path end point
 * \param updateLoc Set to true to update pTargetPosW when blocking tile is found
 * \param distanceMax Maximum distance we cannot cross. If distanceMax is
 *   reached before pTargetPosW, then path is stopped.
 * \param pInitialDistance This is the distance between origin and initial target position
 * \return a bitfield indicating the type of result:
 *      - bit 0(kBMaskBlockerTargetInRange) : target in range
 *      - bit 3(8) : distanceMax is reached
 *      - bit 4(kBMaskBlockerBlockedByTile): blocker tile, "pTargetLoc" is set
 *      - bit 5(kBMaskBlockerTargetOutOfMap): out of visible reach
 */
uint8_t Mission::checkBlockedByTile(const WorldPoint & originPosW, WorldPoint *pTargetPosW,
                                  bool updateLoc, double distanceMax, double *pInitialDistance) {
    assert(distanceMax >= 0);

    int cx = originPosW.x;
    int cy = originPosW.y;
    int cz = originPosW.z;
    if (cz > (mmax_z_ - 1) * 128)
        return kBMaskBlockerTargetOutOfMap;

    // This variable will store the target location as it may moves if
    // a tile blocks the path.
    WorldPoint tmpTargetWLoc = *pTargetPosW;

    if (tmpTargetWLoc.z > (mmax_z_ - 1) * 128)
        return kBMaskBlockerTargetOutOfMap;

    // This is the distance between the origin and the target
    double distanceToTarget = 0;
    distanceToTarget = sqrt((double)((tmpTargetWLoc.x - cx) * (tmpTargetWLoc.x - cx) + (tmpTargetWLoc.y - cy) * (tmpTargetWLoc.y - cy)
        + (tmpTargetWLoc.z - cz) * (tmpTargetWLoc.z - cz)));
    uint8_t block_mask = kBMaskBlockerTargetInRange;

    if (pInitialDistance)
        *pInitialDistance = distanceToTarget;
    if (distanceToTarget == 0)
        return block_mask;

    double sx =  cx;
    double sy =  cy;
    double sz =  cz;

    if (distanceToTarget >= distanceMax) {
        // the distance we have to cross (distanceToTarget) is higher than the maximum
        // distance we are allowed to cross (distanceMax)

        // update target position according to distanceMax
        double dist_k = distanceMax / distanceToTarget;
        tmpTargetWLoc.x = cx + (int)((tmpTargetWLoc.x - cx) * dist_k);
        tmpTargetWLoc.y = cy + (int)((tmpTargetWLoc.y - cy) * dist_k);
        tmpTargetWLoc.z = cz + (int)((tmpTargetWLoc.z - cz) * dist_k);
        // set mask to indicate distanceMax is reached
        block_mask = 8;
        if (updateLoc) {
            *pTargetPosW = tmpTargetWLoc;
        }
        distanceToTarget = distanceMax;
    }

    // NOTE: these values are less then 1.
    // If they are incremented, time required to check range will be shorter but less precise check,
    // If decremented longer but more precise.
    // Increment is (n * 8)
    double incrX = (tmpTargetWLoc.x - cx) * 8 / distanceToTarget;
    double incrY = (tmpTargetWLoc.y - cy) * 8 / distanceToTarget;
    double incrZ = (tmpTargetWLoc.z - cz) * 8 / distanceToTarget;

    int oldx = cx / 256;
    int oldy = cy / 256;
    int oldz = cz / 128;
    double dist_close = distanceToTarget;
    // look note before, should be same increment
    double dist_dec = 1.0 * 8;

    while (dist_close > dist_dec) {
        int nx = (int)sx / 256;
        int ny = (int)sy / 256;
        int nz = (int)sz / 128;
        SurfaceType surfType = mtsurfaces_[nx + ny * mmax_x_ + nz * mmax_m_xy];
        
        if (oldx != nx || oldy != ny || oldz != nz || SurfaceUtils::isStairs(surfType)) {
            if (SurfaceUtils::isSolid(surfType)) {
                bool is_blocked = false;
                int offz = (int)sz % 128;
                switch (surfType) {
                    case SurfaceType::kSlopeSN:
                        if (offz <= 127 - (((int)sy % 256) >> 1))
                            is_blocked = true;
                        break;
                    case SurfaceType::kSlopeNS:
                        if (offz <= ((int)sy % 256) >> 1)
                            is_blocked = true;
                        break;
                    case SurfaceType::kSlopeEW:
                        if (offz <= ((int)sx % 256) >> 1)
                            is_blocked = true;
                        break;
                    case SurfaceType::kSlopeWE:
                        if (offz <= 127 - (((int)sx % 256) >> 1))
                            is_blocked = true;
                        break;
                    default:
                        is_blocked = true;
                }
                if (is_blocked) {
                    sx -= incrX;
                    sy -= incrY;
                    sz -= incrZ;
                    double dsx = sx - (double)cx;
                    double dsy = sy - (double)cy;
                    double dsz = sz - (double)cz;
                    tmpTargetWLoc.x = (int)sx;
                    tmpTargetWLoc.y = (int)sy;
                    tmpTargetWLoc.z = (int)sz;
                    dist_close = sqrt(dsx * dsx + dsy * dsy + dsz * dsz);
                    // set mask to indicate path is blocked by a tile
                    if (block_mask == kBMaskBlockerTargetInRange)
                        block_mask = kBMaskBlockerBlockedByTile;
                    else
                        block_mask |= kBMaskBlockerBlockedByTile;
                    if (updateLoc) {
                        pTargetPosW->x = (int)sx;
                        pTargetPosW->y = (int)sy;
                        pTargetPosW->z = (int)sz;
                    }
                    break;
                }
            }
            oldx = nx;
            oldy = ny;
            oldz = nz;
        }
        sx += incrX;
        sy += incrY;
        sz += incrZ;
        dist_close -= dist_dec;
    } // end while

    return block_mask;
}

/*!
 * @brief Check if a tile blocks a flying shot between originLoc and pTargetPosW.
 *
 * Port of the `move_effects` projectile tile test: the ammo effect is marched
 * in `range >> 7` steps of one 0x80 unit along the `sin8/cos8` heading and
 * `sight_colide` (0x12150) is sampled at each step. Unlike `checkBlockedByTile`
 * (the movement solid test), slopes (0x01..0x04) and the light handrail (0x0C)
 * are transparent to a shot (see `sightColide`).
 *
 * The returned bitmask has the same meaning as `checkBlockedByTile`'s and
 * `pTargetPosW` is updated to the blocking sample when a tile blocks.
 */
uint8_t Mission::checkBlockedBySight(const WorldPoint &originLoc, WorldPoint *pTargetPosW,
                                  double distanceMax, double *pInitialDistance) {
    assert(distanceMax >= 0);

    int cx = originLoc.x;
    int cy = originLoc.y;
    int cz = originLoc.z;

    WorldPoint tmpTargetWLoc = *pTargetPosW;

    double dx = (double)(tmpTargetWLoc.x - cx);
    double dy = (double)(tmpTargetWLoc.y - cy);
    double dz = (double)(tmpTargetWLoc.z - cz);
    double distanceToTarget = sqrt(dx * dx + dy * dy + dz * dz);

    uint8_t block_mask = kBMaskBlockerTargetInRange;
    if (pInitialDistance)
        *pInitialDistance = distanceToTarget;
    if (distanceToTarget == 0)
        return block_mask;

    if (distanceToTarget >= distanceMax) {
        // Clip the target to the maximum distance we are allowed to cross.
        double dist_k = distanceMax / distanceToTarget;
        tmpTargetWLoc.x = cx + (int)(dx * dist_k);
        tmpTargetWLoc.y = cy + (int)(dy * dist_k);
        tmpTargetWLoc.z = cz + (int)(dz * dist_k);
        block_mask = 8;
        *pTargetPosW = tmpTargetWLoc;
        distanceToTarget = distanceMax;
    }

    // The original projectile step: one 0x80 unit along the 8.8 heading
    // (goto_zangle(..., 0x80)), verified for the LoS sample in 13-oracle.md.
    const uint8_t heading = static_cast<uint8_t>(
        trig::arctan(static_cast<int16_t>(dx), static_cast<int16_t>(dy)));
    const int rdist = movement::getRDist((int)dx, (int)dy);
    const uint8_t pitch = static_cast<uint8_t>(
        trig::arctan(static_cast<int16_t>(dz), static_cast<int16_t>(rdist)));
    const int stepX = (trig::sin8(heading) << 7) >> 8;
    const int stepY = (trig::cos8(heading) << 7) >> 8;
    const int stepZ = (trig::sin8(pitch) << 7) >> 8;

    const int steps = static_cast<int>(distanceToTarget) >> 7;
    int px = cx;
    int py = cy;
    int pz = cz;
    for (int i = 0; i < steps; ++i) {
        px += stepX;
        py += stepY;
        pz += stepZ;
        if (sightColide(px, py, pz)) {
            pTargetPosW->x = px;
            pTargetPosW->y = py;
            pTargetPosW->z = pz;
            double bdx = px - cx;
            double bdy = py - cy;
            double bdz = pz - cz;
            if (pInitialDistance)
                *pInitialDistance = sqrt(bdx * bdx + bdy * bdy + bdz * bdz);
            if (block_mask == kBMaskBlockerTargetInRange)
                block_mask = kBMaskBlockerBlockedByTile;
            else
                block_mask |= kBMaskBlockerBlockedByTile;
            return block_mask;
        }
    }

    return block_mask;
}

/*!
 * \param originLoc
 * \param pTarget
 * \param pTargetPosW
 * \param distTo
 * \return mask where bits are:
 *   - 0b : target in range(1)
 *   - 1b : blocker is object, pTarget is set(2)
 *   - 2b : blocker object, "pn" is set(4)
 *   - 3b : reachable point set (8)
 *   - 4b : blocker tile, "pn" is set(16)
 *   - 5b : out of visible reach(32)
 * NOTE: only if "pn" or "t" are not null, variables are set

*/
uint8_t Mission::checkIfBlockersInShootingLine(const WorldPoint & originLoc,  const BlockerCriteria crits, 
        ShootableMapObject **pTarget, WorldPoint *pTargetPosW, double * distTo)
{
    // search for a tile blocking the path towards the target
    // tmpPosW will hold the updated position after that search
    WorldPoint tmpPosW;
    if (pTarget && *pTarget) {
        tmpPosW.convertFromTilePoint((*pTarget)->position());
    } else {
        tmpPosW = *pTargetPosW;
    }

    uint8_t bfBlockerFound = crits.useSightColide
        ? checkBlockedBySight(originLoc, &tmpPosW, crits.maxr, distTo)
        : checkBlockedByTile(originLoc, &tmpPosW, true, crits.maxr, distTo);
    if (bfBlockerFound == kBMaskBlockerTargetOutOfMap) {
        // coords are out of map limits
        return bfBlockerFound;
    }

    if (crits.setBlocker) {
        *pTargetPosW = tmpPosW;
    }

    if (crits.checkTileOnly)
        return bfBlockerFound;

    WorldPoint tmpOrigin = originLoc;
    WorldPoint tmpEnd = tmpPosW;

    // We search for a possible object blocking the way on the path
    // between origin and the reached position
    int dx = tmpPosW.x - originLoc.x;
    int dy = tmpPosW.y - originLoc.y;
    int dz = tmpPosW.z - originLoc.z;
    double distToBlocker = sqrt((double)(dx * dx + dy * dy + dz * dz));
    MapObject *blockerObj = checkBlockedByObject(&tmpOrigin, &tmpEnd, &distToBlocker, crits.pOrigin, crits.shotMargin);

    if (blockerObj) {
        if (bfBlockerFound == kBMaskBlockerTargetInRange)
            bfBlockerFound = 0;

        if (crits.setBlocker) {
            if (pTargetPosW) {
                *pTargetPosW = tmpOrigin;
                bfBlockerFound |= kBMaskBlockerTargetPosUpdated;
            }
            if (pTarget) {
                *pTarget = (ShootableMapObject *)blockerObj;
                bfBlockerFound |= kBMaskBlockerTargetObjectUpdated;
            }
        } else {
            if (pTarget && *pTarget) {
                if (*pTarget != blockerObj)
                    bfBlockerFound |= kBMaskBlockerTargetObjectUpdated | kBMaskBlockerTargetPosUpdated;
                else
                    bfBlockerFound = kBMaskBlockerTargetInRange;
            } else
                bfBlockerFound |= kBMaskBlockerTargetObjectUpdated | kBMaskBlockerTargetPosUpdated;
        }
    } else {
        if (crits.setBlocker) {
            if (bfBlockerFound != kBMaskBlockerTargetInRange && pTarget)
                *pTarget = nullptr;
        }
    }

    return bfBlockerFound;
}

/*!
 * Returns all dynamic objects present at tile tile this tick.
 * The returned reference is valid until the next call to buildDynamicSpatialGrid().
 * @param tile Tile coordinate
 * @return Reference to the list of MapObject* at that tile in the dynamic grid.
 */
const std::vector<MapObject*>& Mission::getObjectsAtTile(const TilePoint & tile) const {
    return dynamicSpatialGrid_[tile.tx + tile.ty * mmax_x_ + tile.tz * mmax_m_xy];
}

SurfaceType Mission::surfaceAt(int x, int y, int z) const
{
    if (x < 0 || y < 0 || z < 0 || x >= mmax_x_ || y >= mmax_y_ || z >= mmax_z_)
        return SurfaceType::kUnknown;

    return mtsurfaces_[x + y * mmax_x_ + z * mmax_m_xy];
}


/*!
 * Resolves a map click to a tile: the port of the original `click_map`
 * (0x11ea0) -> `func_4a336`. The mouse is projected along the isometric view
 * direction and the first solid surface is kept (occlusion): it starts at the
 * highest tile and decreases tz until a solid surface or slope is found, then
 * adjusts the sub-tile position. The same cursor tile feeds the move and the
 * shoot orders, as in the original.
 * \param basePt In: the clicked point (`Map::screenToTilePoint`); out: the
 *     resolved tile.
 * \return true when a surface was hit.
 */
bool Mission::clickTileFromBase(TilePoint &basePt) {
    bool gotIt = false;
    TilePoint candidate;

    for (int tz = mmax_z_; tz > 0 && !gotIt; tz--) {
        int bzm = tz - 1;

        candidate = p_map_->projectToZLevel(basePt, tz);

        const SurfaceType surfaceType = surfaceAt(candidate.tx, candidate.ty, bzm);
        int dx = 0, dy = 0;

        if (surfaceType == SurfaceType::kSlopeSN) {
            dy = candidate.oy * 2 / 3;
            dx = candidate.ox - dy / 2;
            gotIt = dx >= 0 || tryShiftX(candidate.tx, candidate.ty, bzm, candidate.ox, candidate.oy, -1, dx + 256, dy, SurfaceType::kSlopeSN);
        } else if (surfaceType == SurfaceType::kSlopeNS) {
            dy = (candidate.oy - 128) * 2;
            dx = candidate.ox + dy / 2 - 128;
            if (dy >= 0)
                gotIt = (dx >= 0 && dx < 256) || tryShiftX(candidate.tx, candidate.ty, bzm, candidate.ox, candidate.oy, dx < 0 ? -1 : 1, dx + (dx < 0 ? 256 : -256), dy, SurfaceType::kSlopeNS);
        } else if (surfaceType == SurfaceType::kSlopeEW) {
            dx = (candidate.ox - 128) * 2;
            dy = candidate.oy + dx / 2 - 128;
            if (dx >= 0)
                gotIt = (dy >= 0 && dy < 256) || tryShiftY(candidate.tx, candidate.ty, bzm, candidate.ox, candidate.oy, dy < 0 ? -1 : 1, dx, dy + (dy < 0 ? 256 : -256), SurfaceType::kSlopeEW);
        } else if (surfaceType == SurfaceType::kSlopeWE) {
            dx = candidate.ox * 2 / 3;
            dy = candidate.oy - dx / 2;
            gotIt = dy >= 0 || tryShiftY(candidate.tx, candidate.ty, bzm, candidate.ox, candidate.oy, -1, dx, dy + 256, SurfaceType::kSlopeWE);
        } else {
            gotIt = SurfaceUtils::isSolid(surfaceType);
        }

        if (!gotIt)
            gotIt = tryNeighbourAdjustments(candidate.tx, candidate.ty, bzm, candidate.ox, candidate.oy);
    }

    if (gotIt) {
        finalizeTile(candidate, basePt);
    }

    return gotIt;
}


bool Mission::tryShiftX(int &bx, int by, int bzm, int &box, int &boy, int shift, int newBox, int newBoy, SurfaceType expected) {
    int newBx = bx + shift;
    if (surfaceAt(newBx, by, bzm) == expected) {
        bx = newBx;
        box = newBox;
        boy = newBoy;
        return true;
    }
    return false;
}

bool Mission::tryShiftY(int bx, int &by, int bzm, int &box, int &boy, int shift, int newBox, int newBoy, SurfaceType expected) {
    int newBy = by + shift;
    if (surfaceAt(bx, newBy, bzm) == expected) {
        by = newBy;
        box = newBox;
        boy = newBoy;
        return true;
    }
    return false;
}

bool Mission::tryNeighbourAdjustments(int &bx, int &by, int bzm, int &box, int &boy) {
    auto check = [&](int offsetX, int offsetY) -> bool {
        const SurfaceType twd = surfaceAt(bx + offsetX, by + offsetY, bzm);
        if (twd == SurfaceType::kSlopeSN || twd == SurfaceType::kSlopeWE) {
            int dx = twd == SurfaceType::kSlopeSN ? (boy + 256 * (offsetY != 0)) * 2 / 3 : (box + 256 * (offsetX != 0)) * 2 / 3;
            int dy = twd == SurfaceType::kSlopeSN ? box + 256 * (offsetX != 0) - dx / 2 : boy + 256 * (offsetY != 0) - dx / 2;

            if (dx >= 0 && dx < 256 && dy >= 0 && dy < 256) {
                bx += offsetX;
                by += offsetY;
                box = twd == SurfaceType::kSlopeSN ? dy : dx;
                boy = twd == SurfaceType::kSlopeSN ? dx : dy;
                return true;
            }
        }
        return false;
    };

    return check(-1, 0) || check(0, -1) || check(-1, -1);
}

void Mission::finalizeTile(TilePoint tempTile, TilePoint &pLocT) {
    SurfaceType twd = surfaceAt(tempTile.tx, tempTile.ty, tempTile.tz - 1);

    switch (twd)
    {
    case SurfaceType::kSlopeSN:
        pLocT.oz = 127 - (tempTile.oy >> 1);
        --tempTile.tz;
        break;
    case SurfaceType::kSlopeNS:
        pLocT.oz = tempTile.oy >> 1;
        --tempTile.tz;
        break;
    case SurfaceType::kSlopeEW:
        pLocT.oz = tempTile.ox >> 1;
        --tempTile.tz;
        break;
    case SurfaceType::kSlopeWE:
        pLocT.oz = 127 - (tempTile.ox >> 1);
        --tempTile.tz;
        break;
    default:
        finalizeDefault(tempTile, pLocT);
        break;
    }

    pLocT.tx = tempTile.tx;
    pLocT.ty = tempTile.ty;
    pLocT.tz = tempTile.tz;
    pLocT.ox = tempTile.ox;
    pLocT.oy = tempTile.oy;

    assert(tempTile.tz >= 0);
}

void Mission::finalizeDefault(TilePoint &tempTile, TilePoint &pLocT) {
    SurfaceType twd = surfaceAt(tempTile.tx, tempTile.ty, tempTile.tz);
    if (SurfaceUtils::isSolid(twd))
    {
        pLocT.oz = tempTile.ox > 192 || tempTile.oy > 192 ? (tempTile.ox >= tempTile.oy ? 256 - tempTile.ox : 256 - tempTile.oy) << 1 : 128;
        tempTile.tx = (pLocT.tx * 256 + pLocT.ox + 128 * (tempTile.tz - 1) + pLocT.oz) / 256;
        tempTile.ox = (pLocT.tx * 256 + pLocT.ox + 128 * (tempTile.tz - 1) + pLocT.oz) % 256;
        tempTile.ty = (pLocT.ty * 256 + pLocT.oy + 128 * (tempTile.tz - 1) + pLocT.oz) / 256;
        tempTile.oy = (pLocT.ty * 256 + pLocT.oy + 128 * (tempTile.tz - 1) + pLocT.oz) % 256;
        tempTile.tz += pLocT.oz / 128;
        pLocT.oz %= 128;
    }
    else
    {
        pLocT.oz = 0;
    }
}

/*bool Mission::isTileSolid(const TilePoint &point) {
    SurfaceType surface = surfaceAt(point.tx, point.ty, point.tz);
    switch (surface) {
        case 0x00:
        case 0x0C:
        case 0x10:
            solid = false;
            break;
        case 0x01:
            if (oz > (127 - (oy >> 1)))
                solid = false;
            break;
        case 0x02:
            if (oz > (oy >> 1))
                solid = false;
            break;
        case 0x03:
            if (oz > (ox >> 1))
                solid = false;
            break;
        case 0x04:
            if (oz > (127 - (ox >> 1)))
                solid = false;
            break;
        case SurfaceType::kRoadMark:
            return true;
        default:
            return false;
    }
}*/

/**
 * Gets the linear index for a tile in the map arrays.
 */
int Mission::getTileIndex(const TilePoint &point) const {
    return point.tx + point.ty * mmax_x_ + point.tz * mmax_m_xy;
}

/**
 * Tells whether the tile at the given index is a walkable surface, using the
 * static surface data (the original walkdata plus the large-door patches). This
 * replaces FreeSynd's flood-fill `kWalkable` flag (inventory E2): a tile is
 * walkable when its surface (or, for an empty column, the surface below) is a
 * flat surface or stairs and the tile above does not block it (it is empty or a
 * roof). The reachability filter is gone, so a click is accepted for any
 * walkable tile and the movement primitives handle the obstacles.
 */
bool Mission::isTileWalkable(int tileIndex) const {
    if (mtsurfaces_ == nullptr || tileIndex < 0
            || tileIndex >= mmax_x_ * mmax_y_ * mmax_z_) {
        return false;
    }
    const int z = tileIndex / mmax_m_xy;
    const SurfaceType surface = mtsurfaces_[tileIndex];
    if (surface == SurfaceType::kEmpty) {
        // An empty tile (e.g. a large door patched to kEmpty) is passable when
        // the tile below is traversable and this empty tile does not block it.
        if (z == 0) {
            return false;
        }
        return SurfaceUtils::isTraversable(mtsurfaces_[tileIndex - mmax_m_xy],
            SurfaceType::kEmpty);
    }
    // A tile with no tile above cannot be walked on (the flood fill marked it
    // non-walkable too).
    if (z + 1 >= mmax_z_) {
        return false;
    }
    return SurfaceUtils::isTraversable(surface, mtsurfaces_[tileIndex + mmax_m_xy]);
}

bool Mission::isTileWalkableAt(int tx, int ty, int tz) const {
    if (mtsurfaces_ == nullptr || tx < 0 || ty < 0 || tz < 0
            || tx >= mmax_x_ || ty >= mmax_y_ || tz >= mmax_z_) {
        return false;
    }
    return isTileWalkable(tx + ty * mmax_x_ + tz * mmax_m_xy);
}

bool Mission::isWalkableAt(const WorldPoint &pos, const WorldPoint &objectPos,
        bool forcePoint1) const {
    // Faithful port of `i_can_walk_here` (0x2fd20): the ground altitude is
    // found by the original road/height probes and must be within 0x20 of z.
    if (p_map_ == nullptr) {
        return false;
    }
    int tx = pos.x / 256;
    int ty = pos.y / 256;
    int tz = pos.z / 128;
    if (tx < 0 || ty < 0 || tz < 0
            || tx >= mmax_x_ || ty >= mmax_y_ || tz >= mmax_z_) {
        return false;
    }
    return movement::canWalkHere(this, pos.x, pos.y, pos.z, objectPos,
        forcePoint1);
}

bool Mission::isWalkableAt(const WorldPoint &pos, bool forcePoint1) const {
    return isWalkableAt(pos, pos, forcePoint1);
}

bool Mission::hasTrainAtTile(int tx, int ty) const {
    // Original kTrainStop handler (0x12520 / 0x12720): the MapWho bucket for
    // the tile is scanned for a vehicle (thing type 2) whose sub-type is a
    // train head/body, 5/6 (head, normal/damaged) or 9/10 (body).
    for (size_t i = 0; i < vehicles_.size(); ++i) {
        Vehicle *pVehicle = vehicles_[i];
        if (pVehicle == nullptr) {
            continue;
        }
        switch (pVehicle->getType()) {
            case 0x05:  // Vehicle::kVehicleTypeTrainHead
            case 0x06:  // damaged train head
            case 0x09:  // Vehicle::kVehicleTypeTrainBody
            case 0x0a:  // damaged train body
                if (pVehicle->tileX() == tx && pVehicle->tileY() == ty) {
                    return true;
                }
                break;
            default:
                break;
        }
    }
    return false;
}

}