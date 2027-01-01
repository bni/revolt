/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2013, 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#include <algorithm>
#include <cmath>

#include "fs-utils/common.h"
#include "fs-utils/log/log.h"
#include "fs-utils/misc/random.h"
#include "fs-engine/gfx/animationmanager.h"
#include "fs-engine/events/event.h"
#include "fs-engine/sound/soundmanager.h"
#include "fs-engine/system/system.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/model/shot.h"
#include "fs-kernel/model/movement.h"
#include "fs-kernel/model/capability.h"
#include "fs-kernel/mgr/agentmanager.h"
#include "fs-kernel/mgr/missionmanager.h"
#include "fs-kernel/ia/behaviour.h"

namespace fs_knl {

//*************************************
// Constant definition
//*************************************
const int PedInstance::kAgentMaxHealth = 16;
const uint32_t PedInstance::kPlayerGroupId = 1;
const uint32_t PedInstance::kEnemyAgentGroupId = 2;
const uint32_t PedInstance::kGuardGroupId = 3;
const uint32_t PedInstance::kPoliceGroupId = 4;
const uint32_t PedInstance::kCivilianGroupId = 5;
const uint32_t PedInstance::kCriminalGroupId = 6;

PedInstance::PedInstance(uint16_t anId, Map *pMap, PedType pedType, bool isOur, int maxSpeed) :
    ShootableMovableMapObject(anId, pMap, kNaturePed, maxSpeed),
    type_(pedType),
    in_vehicle_(nullptr),
    baseMaxSpeed_(maxSpeed),
    state_(kPedActionStateStanding),
    obj_group_id_(0),
    owner_(nullptr),
    adrenaline_(IPAStim::Adrenaline),
    perception_(IPAStim::Perception),
    intelligence_(IPAStim::Intelligence)
{
    unblockPath();
    is_our_ = isOur;
    walkToStructure_ = false;
    hugLastDist_ = 0;
    hugDir_ = 0;
    hugCounter_ = 0;
    hugTimer_ = 0;
    hugging_ = false;
    hugOffset_ = 0;
    currentStatePerson_ = 0;
    nextStatePerson_ = 0;
    speedStat_ = 0x20;
    baseSpeedStat_ = 0x20;

    behaviour_.setOwner(this);
    currentAction_ = nullptr;
    defaultAction_ = nullptr;
    altAction_ = nullptr;
    pUseWeaponAction_ = nullptr;
    panicImmuned_ = false;
    pSelectedWeaponBeforeMedikit_ = nullptr;
}

PedInstance::~PedInstance() {
    destroyAllActions();
    destroyUseWeaponAction();
}

bool PedInstance::isInPanic() {
    // TODO : find a way to know if he's panicking
    return false;
}

/*!
 * A ped cannot panic only if:
 * - he's immuned because he's an mission objective
 * - he's in a car
 * - he's persuaded
 * @return True means he can't panic
 */
bool PedInstance::isImmunedToPanic() { 
    return panicImmuned_ || isInVehicle() || isPersuaded();
}

void PedInstance::synchDrawnAnimWithActionState() {
    // A corpse keeps the death/burn animation set by handleDeath(): a state
    // transition (leaveState/goToState) must not put the standing animation
    // back on a dead ped.
    if (isDead()) {
        return;
    }
    switch (state_) {
        case kPedActionStateStanding:
        case kPedActionStateWalking:
            playStandOrWalkAnimation();
            break;
        case kPedActionStateStandingFiring:
            playStandAndShootAnimation();
            break;
        case kPedActionStateWalkingFiring:
            playWalkAndShootAnimation();
            break;
        default:
            // Hit/PickUp/PutDown animations are triggered explicitly by their action.
            break;
    }
}

/*!
 * Returns the weapon whose animation the ped must show.
 *
 * While the ped is firing, the animation follows the weapon actually being
 * fired (the original `move_weapons`, 0x3a970, plays the firing weapon's
 * animation for the owner's wielded weapon `person[0x44]`), not the current
 * selection. A weapon (de)selection during a burst therefore cannot drop the
 * firing animation (and its muzzle flash), and it applies to every weapon and
 * both our agents and rival agents alike. Outside a firing state the selected
 * weapon is used.
 */
WeaponInstance *PedInstance::weaponForAnimation() {
    if ((state_ == kPedActionStateStandingFiring || state_ == kPedActionStateWalkingFiring)
            && pUseWeaponAction_ != nullptr) {
        WeaponInstance *pUsed = pUseWeaponAction_->weapon();
        if (pUsed != nullptr) {
            return pUsed;
        }
    }
    return selectedWeapon();
}

/*!
 * Set the given state as the new state.
 * Update corresponding animation.
 * @param as new state
 * @param forceSync Force a sync of animation even if state did not change
 */
void PedInstance::goToState(PedActionState as, bool forceSync) {
    PedActionState prevState = state_;
    switch(as) {
        case kPedActionStateStanding:
            state_ = kPedActionStateStanding;
            break;
        case kPedActionStateWalking:
            state_ = state_ == kPedActionStateStandingFiring ?
                kPedActionStateWalkingFiring : kPedActionStateWalking;
            break;
        case kPedActionStateHit:
            state_ = kPedActionStateHit;
            break;
        case kPedActionStateFiring:
            state_ = state_ == kPedActionStateWalking ?
                kPedActionStateWalkingFiring : kPedActionStateStandingFiring;
            break;
        case kPedActionStatePickUp:
            state_ = kPedActionStatePickUp;
            break;
        case kPedActionStatePutDown:
            state_ = kPedActionStatePutDown;
            break;
        case kPedActionStateStandingFiring:
        case kPedActionStateWalkingFiring:
            // Not valid targets: reached only through kPedActionStateFiring.
            break;
    }

    if(prevState != state_ || forceSync) {
        synchDrawnAnimWithActionState();
    }
}

/*!
 * Leaves the given state.
 * Update corresponding animation.
 * \param as new state
 */
void PedInstance::leaveState(PedActionState as) {
    PedActionState prevState = state_;
    switch(as) {
        case kPedActionStateStanding:
            break;
        case kPedActionStateWalking:
            state_ = state_ == kPedActionStateWalkingFiring ?
                kPedActionStateStandingFiring : kPedActionStateStanding;
            break;
        case kPedActionStateHit:
            state_ = kPedActionStateStanding;
            break;
        case kPedActionStateFiring:
            state_ = state_ == kPedActionStateWalkingFiring ?
                kPedActionStateWalking : kPedActionStateStanding;
            break;
        case kPedActionStatePickUp:
        case kPedActionStatePutDown:
            state_ = kPedActionStateStanding;
            break;
        default:
            state_ = kPedActionStateStanding;
    }

    if (prevState != state_) {
        synchDrawnAnimWithActionState();
    }
}

/*!
 * @brief Return true if the ped is currently in the given state.
 * @param aState The state to test.
 * @return True if the ped's current state is exactly aState.
 */
bool PedInstance::isState(PedActionState aState) {
    return state_ == aState;
}

void PedInstance::setAnimations(uint16_t baseSpriteAnimationId) {
    animations_.standAnimations[Weapon::Unarmed_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId);
    
    if (baseSpriteAnimationId == 1) { // Animations for agents
        animations_.standAnimations[Weapon::EnergyShield_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 16, fs_eng::kAnimationModeLoop);
        animations_.standAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 32);
        animations_.standAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 40, fs_eng::kAnimationModeLoop);
        animations_.standAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 48);
        
        animations_.walkAnimations[Weapon::Unarmed_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 8, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::EnergyShield_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 56, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 72, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 80, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 88, fs_eng::kAnimationModeLoop);

        // I think 97 was the original pistol shoot anim, but it wasn't sexy enough.
        animations_.standShootAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.standShootAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104, fs_eng::kAnimationModeLoop);
        animations_.standShootAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.standShootAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.standShootAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 112, fs_eng::kAnimationModeLoop);
        animations_.standShootAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 120);
        animations_.standShootAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 128, fs_eng::kAnimationModeLoop);
        animations_.standShootAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 136);
        
        animations_.walkShootAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 152);
        animations_.walkShootAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 152);
        animations_.walkShootAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 152);
        animations_.walkShootAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 160);
        animations_.walkShootAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 168);
        animations_.walkShootAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 176);
        animations_.walkShootAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 184);
    } else {
        // NOTE: peds other then agents have pistol like animations for
        // all weapons
        animations_.standAnimations[Weapon::EnergyShield_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId, fs_eng::kAnimationModeLoop);
        animations_.standAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        animations_.standAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24, fs_eng::kAnimationModeLoop);
        animations_.standAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24);
        
        animations_.walkAnimations[Weapon::Unarmed_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 8, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::EnergyShield_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 24, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);
        animations_.walkAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 64, fs_eng::kAnimationModeLoop);

        animations_.standShootAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.standShootAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104, fs_eng::kAnimationModeLoop);
        animations_.standShootAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.standShootAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.standShootAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104, fs_eng::kAnimationModeLoop);
        animations_.standShootAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.standShootAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104, fs_eng::kAnimationModeLoop);
        animations_.standShootAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        
        animations_.walkShootAnimations[Weapon::Pistol_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::Uzi_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::Shotgun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::Gauss_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::Minigun_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::Laser_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::Flamer_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
        animations_.walkShootAnimations[Weapon::LongRange_Anim]  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 104);
    }

    animations_.pickAnimation  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 192);
    animations_.hitAnimation  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 193,
                                            fs_eng::kAnimationModeSingle, 6);
    animations_.vaporizeAnimation  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 197,
                                            fs_eng::kAnimationModeSingle, 6);
    animations_.dyingAnimation  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 205);
    animations_.deadAgentAnimation  = 
            animationPlayer_->addAnimation(205, fs_eng::kAnimationModeSingle, 2);
    animations_.deadAnimation  = 
            animationPlayer_->addAnimation(baseSpriteAnimationId + 206,
                                            fs_eng::kAnimationModeSingle, 2);
    animations_.walkBurnAnimation  =  animationPlayer_->addAnimation(209, fs_eng::kAnimationModeLoop);
    animations_.dyingBurnAnimation  = 
            animationPlayer_->addAnimation(210, fs_eng::kAnimationModeSingle, 6);
    animations_.smokeBurnAnimation  = 
            animationPlayer_->addAnimation(211, fs_eng::kAnimationModeLoop, 2, 7000);
    animations_.deadBurnAnimation  = 
            animationPlayer_->addAnimation(828, fs_eng::kAnimationModeSingle, 2);

    animations_.persuadedAnimation = animationPlayer_->addAnimation(236);

    /*
    TODO : should we use these animations?
    pedanim->setSinkAnim(201 + baseAnim);
    // 203 - die, 204 - dead, agent only
    pedanim->setDieAgentAnim(203 + baseAnim);
    // when this burning should be used?
    pedanim->setStandBurnAnim(208);
    */
}

void PedInstance::doUpdateState(uint32_t elapsed) {
    Mission *mission = g_missionCtrl.mission();

    if (isDead()) {
        // A dead ped must not run an ordinary action: it would move/animate the
        // corpse. A ped shot dead during the walk phase of `WalkBurnHitAction`
        // (the fire/explosion reaction) kept executing it, went on running
        // along its random heading and replayed the walk-burn animation -- the
        // corpse "came alive again".
        // A hit reaction that is itself killing the ped must be allowed to
        // reach the `handleDeath()` at the end of its sequence (the burn walk
        // takes a while before the fall): it is recognised by `deathHandled_`
        // still being clear. An external hit that kills a ped in a reaction
        // goes through `handleDeath()` at once, so `deathHandled_` is already
        // set and the interrupted reaction is dropped.
        const bool ownDeathSequence = !deathHandled_
                && currentAction_ != nullptr
                && currentAction_->type() == Action::kActTypeHit;
        if (!ownDeathSequence) {
            destroyAllActions(true);
            destroyUseWeaponAction();
            return;
        }
    }

    // Original move_people (0x34110) dispatch (vtable_34054).
    executePersonState(elapsed, mission);

    // Execute current behaviour
    behaviour_.execute(elapsed, mission);

    // Execute any active action
    executeAction(elapsed, mission);

    // cannot shoot if ped is doing something exlusive
    if (currentAction_ == nullptr || !currentAction_->isExclusive()) {
        executeUseWeaponAction(elapsed, mission);
    }
}

void PedInstance::executePersonState(uint32_t elapsed, Mission *pMission) {
    // A dead ped keeps its death animation; it must not be re-dispatched to a
    // movement state once the fall action ends (otherwise it stands up again).
    if (isDead()) {
        return;
    }
    // Original move_people (0x34110) runs person_on_block (0x31340) on the
    // ped's own position before dispatching the state.
    personOnBlock(pMission);
    if (isDead()) {
        // The ped drowned this tick (func_313e7): its corpse keeps the animation.
        return;
    }
    // Original move_people (0x34110) dispatches person[0x19] through
    // vtable_34054 to the fn_S_PERSON_* handlers. A handler requests the next
    // state through person[0x58] (nextStatePerson_); 0 means "derive the
    // default" (new_state_person, 0x30250). The port implements the movement
    // states as MovementActions: when no action is running, the state machine
    // starts the action that matches the current state. The combat/vehicle
    // states are handled by their (state-driven) behaviour components, which the
    // dispatcher now runs instead of Behaviour::execute.
    if (nextStatePerson_ != 0) {
        currentStatePerson_ = nextStatePerson_;
    } else {
        newStatePerson();
    }

    // Hostile combat is now a ped state handler. A computer-controlled ped
    // (person[0x1d] & 0x10, InitAComputerPlayer 0x15660) is driven only by the
    // CP turn engine (process_computer_players 0x15b10 / CPDoTurn 0x15c60 /
    // CPShootPerson 0x163f0); the sensor (func_318fe) skips that flag, so the
    // folded hostile tick must not run for it. Non-CP agents (the player's)
    // keep the agent branch (GUARD_AREA); guards run the distinct guard branch
    // of person_intel (GIVE_WARNING 0x22 then FOLLOW_AND_ATTACK 0x20), which
    // walks up to the threat instead of firing in place.
    if (hasHostileCombat() && !cpControlled_) {
        if (type_ == kPedTypeGuard) {
            guardTick(elapsed, pMission);
        } else {
            hostileTick(elapsed, pMission);
        }
    }
    // Police combat (GIVE_WARNING / follow-and-shoot) is a ped state handler too.
    if (type_ == kPedTypePolice) {
        policeTick(elapsed, pMission);
    }
    // Player-agent autonomy is a ped state handler too (folded from its component).
    if (isOurAgent()) {
        agentTick(elapsed, pMission);
    }

    if (currentAction_ != nullptr || pUseWeaponAction_ != nullptr) {
        return;
    }
    switch (currentStatePerson_) {
        case kPersonStateWander:
            addMovementAction(new WanderAction(), false);
            break;
        case kPersonStateRunAway:
            addMovementAction(new RunAwayAction(), false);
            break;
        case kPersonStateGiveWarning:
            addMovementAction(new GiveWarningAction(), false);
            break;
        case kPersonStateWaitToCrossRoad:
            addMovementAction(new WaitToCrossRoadAction(), false);
            break;
        case kPersonStateWalkOffRoad:
            addMovementAction(new WalkOffRoadAction(), false);
            break;
        // STAND (0x00) runs no action: the behaviour components handle its
        // reactions and must be free to install their action chains.
        default:
            break;
    }
}

MovementAction *PedInstance::findAltAction(Action::ActionType type) {
    for (MovementAction *pAction = altAction_; pAction != nullptr; pAction = pAction->next()) {
        if (pAction->type() == type) {
            return pAction;
        }
    }
    return nullptr;
}

void PedInstance::stopAutonomousBurst() {
    auto pFire =
        dynamic_cast<FireWeaponAction *>(findAltAction(Action::kActTypeFire));
    if (pFire != nullptr) {
        pFire->stopBurst(this);
    }
}

void PedInstance::loseAim() {
    auto pAim = dynamic_cast<AimAction *>(findAltAction(Action::kActTypeAim));
    if (pAim == nullptr || pAim->isAiming()) {
        return;
    }
    pAim->loseAim();
    stopAutonomousBurst();
    setCurrentActionWithSource(Action::kActionAlt);
}

void PedInstance::retargetAltActions(PedInstance *pTarget) {
    for (MovementAction *pAction = altAction_; pAction != nullptr; pAction = pAction->next()) {
        switch (pAction->type()) {
        case Action::kActTypeAim:
            static_cast<AimAction *>(pAction)->setTarget(pTarget);
            break;
        case Action::kActTypeFollowToShoot:
            static_cast<FollowToShootAction *>(pAction)->setTarget(pTarget);
            break;
        case Action::kActTypeFire:
            static_cast<FireWeaponAction *>(pAction)->setTarget(pTarget);
            break;
        default:
            break;
        }
    }
}

void PedInstance::hostileEngage(PedInstance *pTarget) {
    combatStatus_ = 1;  // engaging
    setTargetPerson(pTarget);
    stopAutonomousBurst();
    // The agent branch of person_intel (func_318fe 0x318fe) puts the agent in
    // GUARD_AREA and it fires from where it stands. (Guards do NOT come here:
    // PedInstance::guardTick runs their distinct person_intel branch, which
    // warns and then runs FOLLOW_AND_ATTACK 0x337b0.) The port still installs
    // the follow step for the agent so the engage chain can close the gap.
    const bool chases = (type_ == kPedTypeAgent);
    setNextStatePerson(chases ? kPersonStateFollowAndAttack : kPersonStateGuardArea);
    if (altAction_ == nullptr) {
        addToAltActions(new AimAction(pTarget));
        if (chases) {
            addToAltActions(new FollowToShootAction(pTarget));
        }
        addToAltActions(new FireWeaponAction(pTarget, kShotAutonomous));
        addToAltActions(new ResetScriptedAction(Action::kActionAlt));
    } else {
        retargetAltActions(pTarget);
    }
    setCurrentActionWithSource(Action::kActionAlt);
}

void PedInstance::hostileDisengage() {
    setTargetPerson(nullptr);
    setNextStatePerson(kPersonStateGuardArea);
    combatStatus_ = 2;  // disengaging
    // The target is gone (or dying): stop the autonomous burst at once.
    stopAutonomousBurst();
    // The current shot cannot be interrupted: the wait starts once it is over.
    auto pWait = new WaitAction(WaitAction::kWaitWeapon);
    pWait->setWarnBehaviour(true);
    addMovementAction(pWait, false);
}

void PedInstance::hostileResumeDefaultActions() {
    combatStatus_ = 0;  // default
    deselectWeapon();
    setCurrentActionWithSource(Action::kActionDefault);
}

void PedInstance::hostileTick(uint32_t elapsed, Mission *pMission) {
    // Former PlayerHostileBehaviourComponent::execute, now the GUARD_AREA /
    // FOLLOW_AND_ATTACK state handler (folded into the state dispatcher).
    auto pAim = dynamic_cast<AimAction *>(findAltAction(Action::kActTypeAim));
    if (pAim != nullptr) {
        pAim->elapse(elapsed);
    }

    TrackedThreats &threats = trackedThreats();
    threats.update(elapsed, pMission, this);

    if (isInVehicle()) {
        // A ped in a vehicle does not fire on its own.
        setTargetPerson(nullptr);
        if (combatStatus_ != 0) {
            stopAutonomousBurst();
            hostileResumeDefaultActions();
        }
        return;
    }

    PedInstance *pTarget = targetPerson();
    if (pTarget != nullptr && threats.contains(pTarget)) {
        return;
    }

    setTargetPerson(nullptr);
    if (!threats.isEmpty()) {
        hostileEngage(threats.first());
    } else if (combatStatus_ == 1) {
        hostileDisengage();
    } else if (combatStatus_ == 2 && currentAction_ == nullptr) {
        // The last shot is over: the WaitAction has finished.
        combatStatus_ = 3;
    } else if (combatStatus_ == 3) {
        hostileResumeDefaultActions();
    }
}

void PedInstance::hostileHitBy([[maybe_unused]] PedInstance *pShooter) {
    // The original has no per-victim "aggressor" link: being hit only
    // interrupts the current aim. The next `person_intel` pass re-picks the
    // target from the global dangerous-ped list.
    if (combatStatus_ == 1) {
        loseAim();
    }
}

void PedInstance::policeTick(uint32_t elapsed, Mission *pMission) {
    // Former PoliceBehaviourComponent::execute, now a ped state handler.
    if (policeStatus_ == 1) {  // kPoliceStatusAlert
        policeScoutTimer_ -= static_cast<int>(elapsed);
        if (policeScoutTimer_ <= 0) {
            policeScoutTimer_ = 200;
            policeFindAndEngageNewTarget(pMission);
        }
    } else if (policeStatus_ == 4) {  // kPoliceStatusCheckReengageOrDefault
        bool foundNewTarget = policeFindAndEngageNewTarget(pMission);
        if (!foundNewTarget && !isCurrentActionFromSource(Action::kActionDefault)) {
            deselectWeapon();
            setCurrentActionWithSource(Action::kActionDefault);
            policeStatus_ = pMission->numArmedPeds() != 0 ? 1 : 0;
        }
    }
}

void PedInstance::policeEvent(const Behaviour::BehaviourEvent &event) {
    if (type_ != kPedTypePolice) {
        return;
    }
    switch (event.evtType) {
    case Behaviour::kBehvEvtEjectedFromVehicle:
        policeEjectionFromVehicle(event.pPed, event.pCtxt);
        break;
    case Behaviour::kBehvEvtWeaponOut:
        if (policeStatus_ == 0 && !inVehicle()) {
            policeStatus_ = 1;  // alert
        }
        break;
    case Behaviour::kBehvEvtWeaponCleared:
        if (policeStatus_ == 2 && targetPerson() == event.pCtxt) {
            policeStatus_ = 3;  // pending end of follow
            stopShooting();
            auto pWait = new WaitAction(WaitAction::kWaitWeapon, 1500);
            pWait->setWarnBehaviour(true);
            addMovementAction(pWait, false);
        } else if (policeStatus_ == 1) {
            policeStatus_ = 4;  // check re-engage or default
        }
        break;
    case Behaviour::kBehvEvtActionEnded: {
        auto *pType = static_cast<Action::ActionType *>(event.pCtxt);
        policeStatus_ = *pType == Action::kActTypeWait ? 4 : 1;
        break;
    }
    default:
        break;
    }
}

void PedInstance::policeEjectionFromVehicle(PedInstance *pPed, void *pCtxt) {
    pPed->destroyAllActions(true);
    pPed->addToDefaultActions(new WalkToDirectionAction());
    auto pShooter = static_cast<PedInstance *>(pCtxt);
    pPed->setDirectionTowardObject(*pShooter);
    // Add a walk action just to get away from the vehicle so that the ped can
    // shoot without being blocked by the vehicle.
    auto outOfCarAction = new WalkToDirectionAction();
    outOfCarAction->setMaxDistanceToWalk(20);
    outOfCarAction->setWarnBehaviour(true);
    pPed->addMovementAction(outOfCarAction, true);
    policeStatus_ = 5;  // out of vehicle
}

bool PedInstance::policeFindAndEngageNewTarget(Mission *pMission) {
    PedInstance *pArmedGuy = policeFindArmedPedNotPolice(pMission);
    if (pArmedGuy != nullptr) {
        policeFollowAndShootTarget(pMission, pArmedGuy);
    }
    return pArmedGuy != nullptr;
}

PedInstance *PedInstance::policeFindArmedPedNotPolice(Mission *pMission) {
    for (size_t i = 0; i < pMission->numArmedPeds(); i++) {
        PedInstance *pOtherPed = pMission->armedPedAtIndex(i);
        if (this == pOtherPed) {
            continue;
        }
        // Original `person_intel` police branch (`func_318fe` at jump_31ae6):
        // the candidate must carry a lethal weapon (`data_60676` bit 0) AND
        // have bit 4, set by `person_danger` only for a **non-CP agent**
        // (`person[0x1c] & 0x2` with `person[0x1d] & 0x10` clear). A
        // CP-controlled enemy agent gets bit 5 instead, and guards/other
        // police never get bit 4, so the officer only reacts to the player's
        // armed agents.
        if (pOtherPed->type() != kPedTypeAgent || pOtherPed->isCPControlled()) {
            continue;
        }
        if (isCloseTo(pOtherPed, 1500)) {
            return pOtherPed;
        }
    }
    return nullptr;
}

void PedInstance::policeFollowAndShootTarget(Mission *pMission, PedInstance *pArmedGuy) {
    // Original `fn_S_PERSON_FOLLOW_AND_ATTACK` (0x337b0): after
    // `person_use_weapon` the police (like a guard) sets `person[0x2c] =
    // 50 - get_person_adrenlin(50)`, so its cadence is the autonomous reaction
    // delay, not the ordered-shot zero delay.
    warnAndFollowTarget(pArmedGuy, pMission, true, kShotAutonomous);
    policeStatus_ = 2;  // follow and shoot
}

void PedInstance::warnAndFollowTarget(PedInstance *pTarget, Mission *pMission,
        bool playAlarm, ShotKind shotKind) {
    setTargetPerson(pTarget);
    setNextStatePerson(kPersonStateGiveWarning);
    // Original person_intel (0x31830) GIVE_WARNING entry: the alarm sample is
    // played and `data_55302` rearmed to 0xc8 only when the cooldown is zero.
    // The sample is played by the menu from the warning event (which keeps the
    // menu's one-shot gate); it is distance-culled by the officer's visibility
    // through play_distance_sample (0x10360). Guards do not play the alarm.
    if (playAlarm && pMission != nullptr && pMission->requestPoliceAlarm()) {
        EventManager::fire<PoliceWarningEmittedEvent>(this);
    }
    // Original set_who_shot_me: person[0x2c] = 30 - get_person_adrenlin(30).
    setStateTimer(getWarningDelayTicks());
    if (altAction_ == nullptr) {
        addToAltActions(new WaitBeforeShootingAction(pTarget));
        addToAltActions(new FollowToShootAction(pTarget));
        addToAltActions(new FireWeaponAction(pTarget, shotKind));
        addToAltActions(new ResetScriptedAction(Action::kActionAlt));
    } else {
        for (MovementAction *pAction = altAction_; pAction != nullptr; pAction = pAction->next()) {
            switch (pAction->type()) {
            case Action::kActTypeWaitShoot:
                static_cast<WaitBeforeShootingAction *>(pAction)->setTarget(pTarget);
                break;
            case Action::kActTypeFollowToShoot:
                static_cast<FollowToShootAction *>(pAction)->setTarget(pTarget);
                break;
            case Action::kActTypeFire:
                static_cast<FireWeaponAction *>(pAction)->setTarget(pTarget);
                break;
            default:
                break;
            }
        }
    }
    setCurrentActionWithSource(Action::kActionAlt);
}

void PedInstance::guardTick(uint32_t elapsed, Mission *pMission) {
    // Original person_intel (0x31830) guard branch (jump_31cbc). Unlike an
    // agent, which holds in GUARD_AREA (0x33120) and fires from where it
    // stands, a guard enters GIVE_WARNING (0x22) and then FOLLOW_AND_ATTACK
    // (0x20): it walks up to the threat while shooting. The scan is the shared
    // `TrackedThreats` pass (`person_danger` + `func_318fe` candidates).
    TrackedThreats &threats = trackedThreats();
    threats.update(elapsed, pMission, this);

    if (isInVehicle()) {
        setTargetPerson(nullptr);
        if (combatStatus_ != 0) {
            stopAutonomousBurst();
            hostileResumeDefaultActions();
        }
        return;
    }

    PedInstance *pTarget = targetPerson();
    if (pTarget != nullptr && !pTarget->isDead()) {
        // Still engaged: the follow-and-shoot action chain drives the fight.
        // The original keeps `person[0x2a]` while the target is alive and does
        // NOT re-run the sensor once it is in GIVE_WARNING/FOLLOW_AND_ATTACK
        // (neither state is in vtable_31774), so a temporarily blocked line of
        // sight must not make the guard give up the chase and walk back.
        return;
    }
    if (pTarget != nullptr) {
        // The target died: finish the current shot and resume the default.
        hostileDisengage();
        return;
    }

    if (!threats.isEmpty()) {
        selectShootingWeaponWithAmmoIfEmptyHanded();
        if (selectedWeapon() == nullptr) {
            // Original: a guard with no shooting weapon runs away (state 0x1f).
            setTargetPerson(threats.first());
            setNextStatePerson(kPersonStateRunAway);
            return;
        }
        guardEngage(threats.first());
    } else if (combatStatus_ == 1) {
        // No target and no threat left: finish the current shot and resume the
        // default actions.
        hostileDisengage();
    } else if (combatStatus_ == 2 && currentAction_ == nullptr) {
        // Disengaging: the post-shot wait action ended.
        combatStatus_ = 3;
    } else if (combatStatus_ == 3) {
        hostileResumeDefaultActions();
    }
}

void PedInstance::guardEngage(PedInstance *pTarget) {
    // Original person_intel (0x31830) guard branch: a guard enters
    // GIVE_WARNING (0x22) with `person[0x2c] = 30 - get_person_adrenlin(30)`
    // and then runs FOLLOW_AND_ATTACK (0x20), which walks up to the target and
    // fires with the `50 - get_person_adrenlin(50)` cadence.
    combatStatus_ = 1;
    setTargetPerson(pTarget);
    stopAutonomousBurst();
    setNextStatePerson(kPersonStateGiveWarning);
    setStateTimer(getWarningDelayTicks());
    if (altAction_ == nullptr) {
        // The warning countdown is the first link of the chain, so the guard
        // faces the target for the faithful delay before it starts to walk and
        // shoot.
        addToAltActions(new GiveWarningAction());
        addToAltActions(new FollowToShootAction(pTarget));
        addToAltActions(new FireWeaponAction(pTarget, kShotAutonomous));
        addToAltActions(new ResetScriptedAction(Action::kActionAlt));
    } else {
        retargetAltActions(pTarget);
    }
    setCurrentActionWithSource(Action::kActionAlt);
}

PedInstance *PedInstance::agentChooseTarget(bool keepTarget) {
    // Former PlayerAgentBehaviourComponent::chooseTarget.
    if (!reactsToThreats()) {
        return nullptr;
    }
    TrackedThreats &threats = trackedThreats();
    WeaponInstance *pWeapon = selectedWeapon();
    if (!threats.isEmpty()) {
        selectShootingWeaponWithAmmoIfEmptyHanded();
        pWeapon = selectedWeapon();
    }
    if (pWeapon == nullptr || !pWeapon->canShoot() || pWeapon->ammoRemaining() == 0) {
        return nullptr;
    }
    PedInstance *pNearest = threats.nearest(this);
    if (pNearest != nullptr) {
        int distance = static_cast<int>(distanceToPosition(WorldPoint(pNearest->position())));
        if (distance > pWeapon->range()) {
            WeaponInstance *pBetter = selectBestShootingWeaponForDistance(distance);
            if (pBetter != nullptr) {
                pWeapon = pBetter;
            }
        }
    }
    PedInstance *pTarget = targetPerson();
    if (keepTarget && pTarget != nullptr && threats.contains(pTarget)
            && isCloseTo(pTarget, pWeapon->range())) {
        return pTarget;
    }
    return threats.firstWithin(this, pWeapon->range());
}

bool PedInstance::agentUpdateTarget(bool keepTarget) {
    PedInstance *pNewTarget = agentChooseTarget(keepTarget);
    if (pNewTarget == targetPerson()) {
        return false;
    }
    if (pNewTarget != nullptr) {
        agentEngage(pNewTarget);
    } else {
        agentDisengage();
    }
    return true;
}

void PedInstance::agentEngage(PedInstance *pTarget) {
    setTargetPerson(pTarget);
    stopAutonomousBurst();
    if (altAction_ == nullptr) {
        // No approach: the agent fires from where it stands.
        addToAltActions(new AimAction(pTarget));
        addToAltActions(new FireWeaponAction(pTarget, kShotAutonomous));
        addToAltActions(new ResetScriptedAction(Action::kActionAlt));
    } else {
        retargetAltActions(pTarget);
    }
    setCurrentActionWithSource(Action::kActionAlt);
}

void PedInstance::agentDisengage() {
    setTargetPerson(nullptr);
    // The target is gone (or dying): stop the autonomous burst at once.
    stopAutonomousBurst();
    // Player's agents have no default actions: the agent stands still once its
    // current shot, which cannot be interrupted, is over.
    setCurrentActionWithSource(Action::kActionDefault);
}

void PedInstance::agentTick(uint32_t elapsed, Mission *pMission) {
    // Former PlayerAgentBehaviourComponent::execute.
    if (targetPerson() != nullptr) {
        auto pAim = dynamic_cast<AimAction *>(findAltAction(Action::kActTypeAim));
        if (pAim != nullptr) {
            pAim->elapse(elapsed);
        }
    }
    trackedThreats().update(elapsed, pMission, this);

    if (isInVehicle()) {
        if (targetPerson() != nullptr) {
            stopAutonomousBurst();
            agentDisengage();
        }
        return;
    }
    if (isCarryingOutOrder()) {
        if (targetPerson() != nullptr) {
            stopAutonomousBurst();
        }
        setTargetPerson(nullptr);
        return;
    }
    agentUpdateTarget(true);
}

void PedInstance::agentEvent(const Behaviour::BehaviourEvent &event) {
    // Former PlayerAgentBehaviourComponent::handleBehaviourEvent (this ped owns it).
    if (!isOurAgent()) {
        return;
    }
    if (event.evtType != Behaviour::kBehvEvtHit || isDead() || isInVehicle()) {
        return;
    }
    if (isCarryingOutOrder()) {
        return;
    }
    // Being hit no longer forces a target (the original has no aggressor link):
    // re-pick from the dangerous-ped list, and lose the aim if none is left.
    if (!agentUpdateTarget(false) && targetPerson() != nullptr) {
        loseAim();
    }
}

void PedInstance::handleAnimationEnded() {
    // An action was waiting for the animation to finish
    if (currentAction_ && currentAction_->isWaitingForAnimation()) {
        // so continue action
        currentAction_->setRunning();
    }
    if (pUseWeaponAction_ && pUseWeaponAction_->isWaitingForAnimation()) {
        // so continue action
        pUseWeaponAction_->setRunning();
    }
}

void PedInstance::handleSelectedWeaponHasNoAmmo() {
    // when weapon is empty persuaded will drop weapon
    if (isPersuaded()) {
        // we should be able to suspend as by default it should be a follow action
        currentAction_->suspend(this);
        auto pDrop = new PutdownWeaponAction(0);
        pDrop->setWarnBehaviour(true);
        //
        pDrop->link(currentAction_);
        currentAction_ = pDrop;
    } else {
        // first deselect empty weapon
        WeaponInstance *pDeselectedWeapon = deselectWeapon();
        // selection was a shooting weapon so replace with the same type
        // or something else
        if (pDeselectedWeapon->canShoot()) {
            selectShootingWeaponWithSameTypeFirst(pDeselectedWeapon);
        } else if (pDeselectedWeapon->isInstanceOf(Weapon::EnergyShield)) {
            // Use another energy shield
            selectMedikitOrShield(Weapon::EnergyShield);
        } else if (pDeselectedWeapon->isInstanceOf(Weapon::MediKit)) {
            if (pSelectedWeaponBeforeMedikit_ != nullptr) {
                selectWeapon(pSelectedWeaponBeforeMedikit_);
                pSelectedWeaponBeforeMedikit_ = nullptr;
            }
        }
    }
}

/*!
 * Return true if :
 * - is not doing something that prevents him from using weapon
 * - is not already using a weapon
 * - weapon is usable (ie a shooting weapon or a medikit)
 */
bool PedInstance::canAddUseWeaponAction(WeaponInstance *pWeapon) {
    // A ped reacting to a hit (or dying) must not start a new weapon action:
    // the action's state entry re-plays the standing/firing animation over the
    // hit/death animation, so the corpse briefly stood up before falling again.
    // (The original's HIT_BY_*/FLY_BACK/DYING states carry the death flags that
    // `can_i_use_weapon` checks.)
    if (isDead() || isState(kPedActionStateHit)) {
        return false;
    }

    if (currentAction_ != nullptr && currentAction_->isExclusive()) {
        return false;
    }

    if (pUseWeaponAction_ != nullptr) {
        return false;
    }

    WeaponInstance *pWi = pWeapon != nullptr ? pWeapon : selectedWeapon();
    return pWi != nullptr && pWi->usesAmmo() && pWi->ammoRemaining() > 0;
}

bool PedInstance::isFiringAutonomously() {
    // The type of the action tells its class
    return pUseWeaponAction_ != nullptr && pUseWeaponAction_->type() == Action::kActTypeShoot &&
        static_cast<ShootAction *>(pUseWeaponAction_)->kind() == kShotAutonomous;
}

/*!
 * Terminate the current action of using weapon.
 */
void PedInstance::stopUsingWeapon() {
    if (isUsingWeapon()) {
        pUseWeaponAction_->stop();
    }
}

/*!
 * Terminate the current action of using weapon that shoots.
 */
void PedInstance::stopShooting() {
    if (isUsingWeapon()&& pUseWeaponAction_->type() == Action::kActTypeShoot) {
        // stop shooting in case of automatic shooting
        pUseWeaponAction_->stop();
    }
}

/*!
 * Terminate the shooting of the peds persuaded by this ped, when its shot or burst ends.
 */
void PedInstance::stopPersuadedPedsShooting() {
    for (PedInstance *pPersuaded : persuadedSet_) {
        pPersuaded->stopShooting();
    }
}

/*!
 * Update the ped's shooting target.
 * \param aimedPt New target position
 */
void PedInstance::updateShootingTarget(const WorldPoint &aimedPt) {
    if (pUseWeaponAction_->type() == Action::kActTypeShoot) {
        auto pShoot = dynamic_cast<ShootAction *>(pUseWeaponAction_);
        pShoot->setAimedAt(aimedPt);
    }
}

void PedInstance::retargetShooting(PedInstance *pTarget) {
    if (pUseWeaponAction_ == nullptr || pTarget == nullptr) {
        return;
    }
    WeaponInstance *pWeapon = selectedWeapon();
    if (pWeapon == nullptr) {
        return;
    }
    WorldPoint targetLocW(pTarget->position());
    targetLocW.z += pTarget->sizeZ() >> 1;
    clipAimedPtToWeaponRange(pWeapon->getClass(), &targetLocW);
    updateShootingTarget(targetLocW);
}

/*!
 * Returns the mean time between two shoots.
 * \param pWeapon The weapon used to shoot
 * \return Time to wait
 */
int PedInstance::getTimeBetweenShoots([[maybe_unused]] WeaponInstance *pWeapon) {
    // Original func_2601f (0x2601f, the player's use-weapon packet) and the CP's
    // process_action 0x08 both call person_use_weapon (0x31ec0), which sets state
    // 0x2b (USE_WEAPON). fn_S_PERSON_USE_WEAPON (0x33fb0) fires, waits for the
    // fire animation and ends; it never sets the `person[0x2c]` timer. That
    // timer is the FOLLOW_AND_ATTACK cadence (fn_S_PERSON_FOLLOW_AND_ATTACK
    // 0x337b0), i.e. an autonomous behaviour only. An ordered shot therefore has
    // no reaction delay: the fire animation waited by ShootAction is the cadence.
    return 0;
}

int PedInstance::getTimeBetweenAutonomousShots([[maybe_unused]] WeaponInstance *pWeapon) const {
    return getAutonomousReactionDelay();
}

/*!
 * Forces an agent to commit suicide.
 * If he's equiped with the good version of Mod Chest, he will
 * explode causing damage on nearby Peds and all his weapons will
 * be destroyed.
 * Else he dies alone leaving his weapons on the ground.
 */
void PedInstance::commitSuicide() {
    if (hasMinimumVersionOfMod(Mod::MOD_CHEST, Mod::MOD_V2)) {
        // Having a chest v2 makes agent explode
        Explosion::createExplosion(g_missionCtrl.mission(), this, 512.0);
    } else {
        // else he just shoot himself
        DamageToInflict dit;
        dit.dtype = kDmgTypeBullet;
        dit.d_owner = this;

        handleHit(dit);
    }
}

/*!
 * Energy Shield is activated when it is selected.
 * @return true if energy shield is activated
 */
bool PedInstance::isEnergyShieldActivated() {
    WeaponInstance *pWeapon = selectedWeapon();

    return pWeapon && pWeapon->isInstanceOf(Weapon::EnergyShield);
}

bool isOnScreen(int scrollX, int scrollY, int x, int y) {
    return x >= scrollX && y >= scrollY
            && x < scrollX + fs_eng::kScreenWidth - 129
            && y < scrollY + fs_eng::kScreenHeight;
}

bool getOnScreen(int scrollX, int scrollY, Point2D &scPt, const Point2D &tScPt) {
    bool off = false;

    // get x, y on screen
    while (!isOnScreen(scrollX, scrollY, scPt.x, scPt.y)) {
        if (abs(tScPt.x - scPt.x) != 0)
            scPt.x += (tScPt.x - scPt.x) / abs(tScPt.x - scPt.x);

        if (abs(tScPt.y - scPt.y) != 0)
            scPt.y += (tScPt.y - scPt.y) / abs(tScPt.y - scPt.y);

        off = true;
    }

    return off;
}

void PedInstance::showPath(int scrollX, int scrollY, fs_eng::FSColor color) {
    Point2D pedScPt;
    pMap_->tileToScreenPoint(pos_, &pedScPt);
    pedScPt.y = pedScPt.y - pos_.tz * fs_eng::Tile::kTileHeight/3 + fs_eng::Tile::kTileHeight/3;

    for (auto it = dest_path_.begin();
            it != dest_path_.end(); ++it) {
        TilePoint & d = *it;
        Point2D pathSp;
        pMap_->tileToScreenPoint(d, &pathSp);
        pathSp.y = pathSp.y - d.tz * fs_eng::Tile::kTileHeight/3 + fs_eng::Tile::kTileHeight/3;

        int ox = pathSp.x;
        int oy = pathSp.y;
        if (isOnScreen(scrollX, scrollY, pathSp.x, pathSp.y))
            getOnScreen(scrollX, scrollY, pedScPt, pathSp);
        else if (isOnScreen(scrollX, scrollY, pedScPt.x, pedScPt.y))
            getOnScreen(scrollX, scrollY, pathSp, pedScPt);
        else {
            pedScPt.x = pathSp.x;
            pedScPt.y = pathSp.y;
            continue;
        }

        g_System.drawLine(pedScPt.add(-scrollX + 129, - scrollY),
                            pathSp.add(- scrollX + 129, - scrollY), color);
        g_System.drawLine(pedScPt.add(-scrollX + 129 -1, - scrollY),
                            pathSp.add(- scrollX + 129 -1, - scrollY), color);
        /* g_System.drawLine(pedScPt.x - scrollX + 129 - 1, pedScPt.y - scrollY,
                pathSp.x - scrollX + 129 - 1, pathSp.y - scrollY, cl); */
        g_System.drawLine(pedScPt.add(-scrollX + 129, - scrollY- 1),
                            pathSp.add(- scrollX + 129, - scrollY -1), color);
        /* g_Sg_System.drawLine(pedScPt.x - scrollX + 129, pedScPt.y - scrollY - 1,
                pathSp.x - scrollX + 129, pathSp.y - scrollY - 1, cl); */
        g_System.drawLine(pedScPt.add(-scrollX + 129 - 1, - scrollY- 1),
                            pathSp.add(- scrollX + 129 - 1, - scrollY -1), color);
        /* g_System.drawLine(pedScPt.x - scrollX + 129 - 1, pedScPt.y - scrollY - 1,
                pathSp.x - scrollX + 129 - 1, pathSp.y - scrollY - 1, cl); */

        pedScPt.x = ox;
        pedScPt.y = oy;
    }
}

/*!
 * Play a stand or walk animation whether the ped is moving or not and depending
 * on the selected weapon. 
 */
void PedInstance::playStandOrWalkAnimation() {
    Weapon::WeaponAnimIndex weapon_idx =
        selectedWeapon() ? selectedWeapon()->index() : Weapon::Unarmed_Anim;
    // The walking animation follows the action state, not `speed_`: the faithful
    // movement (gotoPointStep/stepToward/stepAlongHeading) does not go through
    // the removed A* path that used to set `speed_`. `synchDrawnAnimWithActionState`
    // only calls this for the standing/walking states, so `state_` is the
    // authority.
    if (state_ == kPedActionStateWalking) {
        animationPlayer_->play(animations_.walkAnimations[weapon_idx]);
    } else {
        animationPlayer_->play(animations_.standAnimations[weapon_idx]);
    }
}

void PedInstance::playStandAndShootAnimation() {
    Weapon::WeaponAnimIndex weapon_idx =
        weaponForAnimation() ? weaponForAnimation()->index() : Weapon::Unarmed_Anim;
    animationPlayer_->play(animations_.standShootAnimations[weapon_idx]);
}

void PedInstance::playWalkAndShootAnimation() {
    Weapon::WeaponAnimIndex weapon_idx =
        weaponForAnimation() ? weaponForAnimation()->index() : Weapon::Unarmed_Anim;
    animationPlayer_->play(animations_.walkShootAnimations[weapon_idx]);
}

void PedInstance::playPickupOrDropAnimation() {
    animationPlayer_->play(animations_.pickAnimation);
}

void PedInstance::playHitAnimation() {
    animationPlayer_->play(animations_.hitAnimation);
}

void PedInstance::playDyingAnimation() {
    animationPlayer_->play(animations_.dyingAnimation);
}

void PedInstance::playDeadAnimation() {
    animationPlayer_->play(animations_.deadAnimation);
}

void PedInstance::playVaporizeAnimation() {
    animationPlayer_->play(animations_.vaporizeAnimation);
}

void PedInstance::playDeadAgentAnimation() {
    animationPlayer_->play(animations_.deadAgentAnimation);
}

void PedInstance::playWalkBurnAnimation() {
    animationPlayer_->play(animations_.walkBurnAnimation);
}

void PedInstance::playDyingBurnAnimation() {
    animationPlayer_->play(animations_.dyingBurnAnimation);
}

void PedInstance::playSmokeBurnAnimation() {
    animationPlayer_->play(animations_.smokeBurnAnimation);
}

void PedInstance::playDeadBurnAnimation() {
    animationPlayer_->play(animations_.deadBurnAnimation);
}

void PedInstance::playPersuadedAnimation() {
    animationPlayer_->play(animations_.persuadedAnimation);
}

void PedInstance::draw(const Point2D &screenPos) {

    // ensure on map
    if (screenPos.y < 0 || !isDrawable())
        return;

    Weapon::WeaponAnimIndex weapon_idx =
        weaponForAnimation() ? weaponForAnimation()->index() : Weapon::Unarmed_Anim;
    Point2D posWithOffs = addOffs(screenPos);

    if (animationPlayer_->isCurrentAnimation(animations_.standAnimations[weapon_idx])) {
        animationPlayer_->draw(posWithOffs, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.walkAnimations[weapon_idx])) {
        animationPlayer_->draw(posWithOffs, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.standShootAnimations[weapon_idx])) {
        animationPlayer_->draw(posWithOffs, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.walkShootAnimations[weapon_idx])) {
        animationPlayer_->draw(posWithOffs, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.hitAnimation)) {
        // There are only 4 animations for hit
        animationPlayer_->draw(posWithOffs, getDiscreteDirection(4));
    } else if (animationPlayer_->isCurrentAnimation(animations_.vaporizeAnimation)) {
        // There are only 4 animations for vaporized
        animationPlayer_->draw(posWithOffs, getDiscreteDirection(4));
    } else {
        animationPlayer_->draw(posWithOffs, 0);
    }
}

void PedInstance::drawSelectorAnim(const Point2D &screenPos) {

    Weapon::WeaponAnimIndex weapon_idx =
        weaponForAnimation() ? weaponForAnimation()->index() : Weapon::Unarmed_Anim;

    if (animationPlayer_->isCurrentAnimation(animations_.standAnimations[weapon_idx])) {
        animationPlayer_->draw(screenPos, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.walkAnimations[weapon_idx])) {
        animationPlayer_->draw(screenPos, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.standShootAnimations[weapon_idx])) {
        animationPlayer_->draw(screenPos, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.walkShootAnimations[weapon_idx])) {
        animationPlayer_->draw(screenPos, getDiscreteDirection());
    } else if (animationPlayer_->isCurrentAnimation(animations_.hitAnimation)) {
        // There are only 4 animations for hit
        animationPlayer_->draw(screenPos, getDiscreteDirection(4));
    } else if (animationPlayer_->isCurrentAnimation(animations_.vaporizeAnimation)) {
        // There are only 4 animations for vaporized
        animationPlayer_->draw(screenPos, getDiscreteDirection(4));
    } else {
        animationPlayer_->draw(screenPos, 0);
    }
}

/*!
 * Called before a weapon is selected to check if weapon can be selected.
 * \param wi The weapon to select
 */
bool PedInstance::canSelectWeapon(WeaponInstance *pNewWeapon) {
    if (pNewWeapon->isInstanceOf(Weapon::MediKit)) {
        // we cas use medikit only if ped is hurt
        return health() != startHealth() &&
            canAddUseWeaponAction(pNewWeapon);
    } else if (pNewWeapon->isInstanceOf(Weapon::EnergyShield)) {
        return canAddUseWeaponAction(pNewWeapon);
    }

    return WeaponHolder::canSelectWeapon(pNewWeapon);
}

/*!
 * Called when a weapon has been deselected.
 * \param wi The deselected weapon
 */
void PedInstance::handleWeaponDeselected(WeaponInstance * wi) {
    // Dropping the corpse's weapons (or a weapon change while reacting to a hit)
    // must not restore the standing animation.
    if (isDead() || isState(kPedActionStateHit)) {
        return;
    }
    if (wi->isInstanceOf(Weapon::Persuadatron)) {
        behaviour_.handleBehaviourEvent(Behaviour::kBehvEvtPersuadotronDeactivated);
    } else if (wi->canShoot() && (type_ != kPedTypePolice || isPersuaded())) {
        // don't warn if ped is police to limit calls
        EventManager::fire<ShootingWeaponSelectedEvent>(this, false);
    }
    // Update animation. A weapon change must not drop an in-progress firing
    // animation: synchDrawnAnimWithActionState() keeps the firing state.
    synchDrawnAnimWithActionState();
}

/*!
 * Called when a weapon has been selected.
 * \param wi The selected weapon
 * \param previousWeapon The previous selected weapon (can be null if no weapon was selected)
 */
void PedInstance::handleWeaponSelected(WeaponInstance * wi, WeaponInstance * previousWeapon) {
    // Selecting a weapon during a hit/death reaction must not re-play the
    // standing/shooting animation over the hit/death animation.
    if (isDead() || isState(kPedActionStateHit)) {
        return;
    }
    switch(wi->getClass()->getType()) {
    case Weapon::EnergyShield:
        addActionUseEnergyShield(wi);
        synchDrawnAnimWithActionState();
        break;
    case Weapon::MediKit:
        if (previousWeapon != nullptr &&
            previousWeapon->getClass()->canShoot() &&
            previousWeapon->ammoRemaining() > 0) {
            pSelectedWeaponBeforeMedikit_ = previousWeapon;
        }
        addActionUseMedikit(wi);
        break;
    case Weapon::Persuadatron:
        behaviour_.handleBehaviourEvent(Behaviour::kBehvEvtPersuadotronActivated);
        break;
    default:
        if (wi->canShoot()) {
            synchDrawnAnimWithActionState();
        }
        break;
    }

    if (type_ != kPedTypePolice || isPersuaded()) {
        if ((previousWeapon == nullptr || !previousWeapon->canShoot()) && selectedWeapon()->canShoot()) {
            // alert if the ped shows a shooting weapon and either was not holding anything or a non shooting weapon
            EventManager::fire<ShootingWeaponSelectedEvent>(this, true);
        } else if (previousWeapon != nullptr && previousWeapon->canShoot() && !selectedWeapon()->canShoot()) {
            // or alert if ped go from a shooting weapon to a no shooting weapon like the persuadotron
            EventManager::fire<ShootingWeaponSelectedEvent>(this, false);
        }
    }
}

/*!
 * Called when a mod has been added/upgraded.
 * \param pNewMod The added mod
 */
void PedInstance::handleModAdded(Mod *pNewMod) {
    if (type_ != kPedTypeAgent) {
        FSERR(Log::k_FLG_GAME, "PedInstance", "handleModAdded", ("Mod has been added to a non agent Ped"))
        return;
    }

    if (pNewMod->getType() == Mod::MOD_LEGS) {
        updateMaxSpeed();
    }
}

/*!
 * Called when all mods have been removed.
 */
void PedInstance::handleModsCleared() {
    updateMaxSpeed();
}

/*!
 * Drops the weapon at given index on the ground.
 * \param index Index of weapon in the agent inventory.
 * \return the instance of dropped weapon
 */
WeaponInstance * PedInstance::dropWeapon(uint8_t index) {
    if (isWeaponSelected(weapon(index))) {
        stopUsingWeapon();
    }
    WeaponInstance *pWeapon = removeWeaponAtIndex(index);

    if(pWeapon) {
        pWeapon->setMap(map());
        pWeapon->setDrawable(true);
        pWeapon->setPosition(pos_);
        g_missionCtrl.mission()->addWeaponToGround(pWeapon);
    }

    return pWeapon;
}

/*!
 * Drop all the ped's weapons on the ground around him.
 * \return void
 *
 */
void PedInstance::dropAllWeapons() {
    while (!weapons_.empty()) {
        WeaponInstance *w = dropWeapon(0);

        // randomizing location for drop
        int ox = fs_utl::Random::nextU(256);
        int oy = fs_utl::Random::nextU(256);
        w->setPosition(pos_.tx, pos_.ty, pos_.tz, ox, oy);
        w->adjustPositionForSlope();
    }
}

bool PedInstance::pickupWeapon() {
    return state_ == kPedActionStatePickUp;
}

Vehicle *PedInstance::inVehicle() const {
    return in_vehicle_;
}

void PedInstance::putInVehicle(Vehicle * pVehicle)
{
    setDrawable(false);
    in_vehicle_ = pVehicle;
    // Original fn_S_PERSON_MOVE_INTO_VEHICLE (0x32300): person[0xa] bits 0x1
    // (linked/inside) and 0x8 (contact), person[0x24] = the thing entered.
    flagsA_ |= 0x9;
    linkedThingId_ = pVehicle != nullptr ? pVehicle->id() : 0;
}

void PedInstance::leaveVehicle() {
    setDrawable(true);
    setPosition(in_vehicle_->position());
    in_vehicle_ = nullptr;
    // Original fn_S_PERSON_MOVE_OUT_OF_VEHICLE (0x32480) clears person[0xa]
    // bit 0x1 and the person[0x24] link; fn_S_PERSON_PASSENGER (0x32560)
    // then clears the 0x8 contact bit. The port has no separate PASSENGER
    // tick, so both are cleared here to avoid a stale road-reaction guard.
    flagsA_ &= static_cast<uint16_t>(~0x9);
    linkedThingId_ = 0;
    // Original MOVE_OUT_OF_VEHICLE: `person[0x55] = person[0x56]` (the
    // vehicle interaction may have overwritten the current speed stat).
    speedStat_ = baseSpeedStat_;
}

/*!
 * Return the damage after applying reduction of Mod protection.
 * @param damage Damage description
 * @return True if Ped has died due to damage received
 */
bool PedInstance::takeDamage(DamageToInflict &damage) {
    if (damage.dtype == kDmgTypeBullet) {
        // Each projectile costs one health point, and chest armour gives a
        // chance to absorb it entirely (penetration probability 1/2, 1/4 or
        // 1/6 for mod versions V1, V2 and V3). The roll is usually made by
        // handleHit so that an absorbed bullet does not trigger a reaction;
        // direct callers still get the roll here.
        int penetrations = damage.penetratingHits >= 0
                ? damage.penetratingHits
                : rollBulletPenetration(damage.hitCount);
        decreaseHealth(penetrations);
        return isDead();
    }

    if (damage.dtype == kDmgTypeExplosion || damage.dtype == kDmgTypeLaser
            || damage.dtype == kDmgTypeCollision) {
        // Explosions, lasers and vehicle collisions share the same model: they
        // are lethal unless the chest armour absorbs most of it. Armour levels
        // 0 and 1 die instantly, level 2 loses 8 points and level 3 loses 4.
        int level = getChestArmourLevel();
        if (level < 2) {
            setHealth(0);
        } else if (level == 2) {
            decreaseHealth(8);
        } else {
            decreaseHealth(4);
        }
        return isDead();
    }

    if (damage.dtype == kDmgTypeBurn) {
        // Fire is lethal with no chest armour, and loses 8, 4 or 2 points for
        // armour levels 1, 2 and 3.
        static const int kFireDamage[4] = {0, 8, 4, 2};
        int level = getChestArmourLevel();
        if (level == 0) {
            setHealth(0);
        } else {
            decreaseHealth(kFireDamage[level]);
        }
        return isDead();
    }

    // Every combat damage type is handled above, and persuasion is applied by
    // PersuadedHitAction. Any other type causes no health loss, like the
    // original handlers.
    return isDead();
}

/*!
 * Method called when object is hit by a weapon shot.
 * \param d Damage description
 */
void PedInstance::handleHit(DamageToInflict &d) {
    // Original func_13bdb: the chest-armour penetration is rolled once per
    // projectile and the pending damage flag is set from that same roll. A
    // fully absorbed bullet therefore sets no flag and must trigger no
    // reaction: resolve the roll here and return without any effect when
    // nothing penetrated. The number is carried in the damage record so the
    // reaction applies exactly the projectiles that landed.
    DamageToInflict hit = d;
    if (d.dtype == kDmgTypeBullet) {
        hit.penetratingHits = rollBulletPenetration(d.hitCount);
        if (hit.penetratingHits == 0) {
            return;
        }
    }

    if (canTakeAction(Action::kActTypeHit)) {
        insertHitAction(hit);

        // Alert behaviour
        if (hasHostileCombat() && hit.d_owner != nullptr
                && hit.d_owner->nature() == kNaturePed) {
            hostileHitBy(static_cast<PedInstance *>(hit.d_owner));
        }
        behaviour_.handleBehaviourEvent(Behaviour::kBehvEvtHit, hit.d_owner);
        return;
    }

    // The ped is already reacting to a hit, so no new reaction is inserted, but
    // the damage still applies: in the original every projectile reduces health
    // regardless of the current animation, otherwise a burst would be absorbed
    // by the flinch.
    if (isAlive() && takeDamage(hit)) {
        handleDeath(hit);
    }
}

int PedInstance::rollBulletPenetration(int projectiles) const {
    int divisor = getBulletArmourDivisor();
    if (projectiles < 1) {
        projectiles = 1;
    }
    int penetrations = 0;
    for (int i = 0; i < projectiles; i++) {
        if (fs_utl::Random::nextU(static_cast<uint32_t>(divisor)) == 0) {
            penetrations++;
        }
    }
    return penetrations;
}


/*!
 * This method do all things when a ped dies
 * @param damage The damage that caused the death 
 */
void PedInstance::handleDeath(const DamageToInflict &damage) {
    // A death is handled exactly once: a burst can land several lethal projectiles
    // (one while the flinch reaction is still running). Running this again would
    // restart the death animation, so the corpse briefly stood up before falling
    // again.
    if (deathHandled_) {
        return;
    }
    deathHandled_ = true;

    clearDestination();
    
    switch (damage.dtype) {
        case kDmgTypeBullet:
            dropAllWeapons();
            // The dying animation is the fall; it is single-shot and its last
            // frame is the dead pose, so the corpse holds it.
            playDyingAnimation();
            break;
        case kDmgTypeLaser:
            if (is_our_) {
                // Drop first: deselecting the weapon must not leave the corpse
                // on the standing animation.
                dropAllWeapons();
                playDeadAgentAnimation();
            } else {
                setDrawable(false);
            }
            break;
        case kDmgTypeExplosion:
        case kDmgTypeBurn:
            // weapons are dropped only if ped had enough protection or don't die by suicide
            if (hasMinimumVersionOfMod(Mod::MOD_CHEST, Mod::MOD_V2) && damage.d_owner != this) {
                dropAllWeapons();
                // A protected ped dies from the blast without burning. The
                // original's HIT_BY_EXPLOSION -> FLY_BACK -> DYING chain plays
                // the fall after the knockback; the port's RecoilHitAction only
                // plays the hit/fly-back animation, so the corpse must be given
                // the dying animation here. Without it the ped kept the hit
                // frame it died on and looked stuck in a permanent stagger.
                // (Fire already ends on its looping smoke animation.)
                if (damage.dtype == kDmgTypeExplosion) {
                    playDyingAnimation();
                }
            } else {
                playDeadBurnAnimation();
                // Original: the burning-death animation frames carry the
                // `FLAMING_DEATH` sample (`frames[..].+4` = original sample 6),
                // requested while the ped is drawn - so only when on screen.
                if (isVisibleOnScreen()) {
                    g_SoundMgr.play(fs_eng::FLAMING_DEATH);
                }
            }
            break;
        case kDmgTypeCollision:
            // Hit by a vehicle (fn_S_PERSON_HIT_BY_VEHICLE 0x32f60): the ped is
            // flown back and dies with the normal death (fall) animation.
            dropAllWeapons();
            playDyingAnimation();
            break;
        default:
            FSERR(Log::k_FLG_GAME, "PedInstance", "handleDeath", ("Unhandled damage type: %d\n", damage.dtype))
    }

    updatePersuadedRelations(g_missionCtrl.mission()->getSquad());

    // send an event to alert agent died
    if (isOurAgent()) {
        EventManager::fire<AgentDiedEvent>(this);
    }
}

void PedInstance::playDistanceSample(size_t sample) {
    // Original play_distance_sample (0x10360): the thing's ownership is tested
    // first (our agents are always audible), then the view-relative bounds.
    // The port uses the renderer's on-screen flag for the bounds, so the cull
    // follows the actual viewport (which can be larger than the original's
    // fixed 640x400).
    if (isOurAgent() || isVisibleOnScreen()) {
        g_SoundMgr.play(sample);
    }
}

bool PedInstance::isHitByBullet() {
    if (isState(kPedActionStateHit)) {
        return dynamic_cast<RecoilHitAction *>(currentAction_) != nullptr;
    }

    return false;
}

/*!
 * Initiate the amount, depend and effect level for a given type of IPA.
 * Levels passed to this method should come from original values and will be transformed into pourcentage.
 * @param type The type of IPA to init for this ped
 * @param amount The amount level
 * @param depend The depend level
 * @param effect The effect level
 */
void PedInstance::initAllLevelsForIPAType(IPAStim::IPAType type, uint8_t amount, uint8_t depend,
        uint8_t effect, uint8_t hold) {
    switch (type)
    {
    case IPAStim::IPAType::Adrenaline:
        adrenaline_.setLevels256(amount, depend, effect);
        adrenaline_.setHoldFlag(hold);
        break;
    case IPAStim::IPAType::Perception:
        perception_.setLevels256(amount, depend, effect);
        perception_.setHoldFlag(hold);
        break;
    case IPAStim::IPAType::Intelligence:
        intelligence_.setLevels256(amount, depend, effect);
        intelligence_.setHoldFlag(hold);
        break;
    default:
        break;
    }
}

void PedInstance::forceIPAEscape() {
    // Original escape_passengers_and_wander (0x39592): person[0x49]/[0x4a],
    // [0x4d]/[0x4e] and [0x51]/[0x52] are all set to 0xff. The dependency bytes
    // are not touched; the next adjust_bar tick pins effect to holdFlag + 0x80.
    adrenaline_.setEffect256(0xff);
    adrenaline_.setHoldFlag(0xff);
    intelligence_.setEffect256(0xff);
    intelligence_.setHoldFlag(0xff);
    perception_.setEffect256(0xff);
    perception_.setHoldFlag(0xff);
}


/*!
 * Set amount for given IPA.
 * @param ipaType The type of IPA
 * @param percentage The amount expressed as a percentage
 */
void PedInstance::setIPAAmount(IPAStim::IPAType ipaType, uint8_t percentage) {
    switch(ipaType) {
        case IPAStim::Adrenaline:
            adrenaline_.setAmount(percentage);
            break;
        case IPAStim::Perception:
            perception_.setAmount(percentage);
            break;
        case IPAStim::Intelligence:
            intelligence_.setAmount(percentage);
            break;
    }
}

void PedInstance::setIPAEffectRaw(IPAStim::IPAType ipaType, uint8_t effect) {
    // Original command packets / bar click write person+0x49/0x4d/0x51 with a
    // raw 0..255 byte (func_264c8, 0x2e1d6), not a percentage.
    switch(ipaType) {
        case IPAStim::Adrenaline:
            adrenaline_.setEffect256(effect);
            break;
        case IPAStim::Perception:
            perception_.setEffect256(effect);
            break;
        case IPAStim::Intelligence:
            intelligence_.setEffect256(effect);
            break;
    }
}

void PedInstance::updateAllIPA(uint32_t elapsed) {
    // Original adjust_bar_levels (0x2fae0) runs once per tick; the game loop and
    // the test scenario pass the fixed simulation step. Accumulate so a
    // fine-grained caller still ticks at the original ~70 Hz cadence.
    ipaAccumulator_ += elapsed;
    while (ipaAccumulator_ >= Mission::kSimulationTickMs) {
        ipaAccumulator_ -= Mission::kSimulationTickMs;
        adjustBarLevels();
    }
}

void PedInstance::adjustBarLevels() {
    // Original adjust_bar_levels (0x2fae0).
    auto counter = static_cast<uint8_t>(ipaCounter_ + 1);
    ipaCounter_ = counter;
    // A very low adrenaline effect makes the shared counter wrap every 8 ticks.
    if (adrenaline_.effect256() < 10) {
        counter &= 0x7;
        ipaCounter_ = counter;
    }

    // Health tick: a living agent heals on the Chest version period (128/64/32
    // ticks for V1/V2/V3), up to the agent max health.
    // The original condition is `0 <= health < 16` because there death is
    // `health < 0` (0 is still alive). In this port lethal damage leaves the
    // corpse at 0, which *is* the dead value, so the tick must require a live
    // agent: otherwise a killed agent healed itself back to 1 and stood up
    // again with its weapons already dropped.
    if (type_ == kPedTypeAgent && isAlive() && health() < kAgentMaxHealth) {
        switch (getModVersionBits(Mod::MOD_CHEST)) {
            case 1: if ((counter & 0x7f) == 0) increaseHealth(1); break;
            case 2: if ((counter & 0x3f) == 0) increaseHealth(1); break;
            case 3: if ((counter & 0x1f) == 0) increaseHealth(1); break;
            default: break;
        }
    }

    // Each bar's rate comes from its linked mod version (Heart/Brain/Eyes).
    adrenaline_.adjustBar(counter,
        static_cast<uint8_t>(getModVersionBits(Mod::MOD_HEART)));
    intelligence_.adjustBar(counter,
        static_cast<uint8_t>(getModVersionBits(Mod::MOD_BRAIN)));
    perception_.adjustBar(counter,
        static_cast<uint8_t>(getModVersionBits(Mod::MOD_EYES)));
}

int PedInstance::getPersonStat(int v, int base, int cur) {
    // Original get_person_* (0x30060 / 0x300c0 / 0x30120).
    int diff = cur - base;
    if (diff == 0) {
        return 0;
    }
    if (diff < 0) {
        return base == 0 ? 0 : v * diff / base;
    }
    return v * diff / (255 - base);
}

int PedInstance::getPersonAdrenaline(int v) const {
    return getPersonStat(v, adrenaline_.dependency256(),
        adrenaline_.effect256());
}

int PedInstance::getPersonIntelligence(int v) const {
    return getPersonStat(v, intelligence_.dependency256(),
        intelligence_.effect256());
}

int PedInstance::getPersonPerception(int v) const {
    return getPersonStat(v, perception_.dependency256(),
        perception_.effect256());
}

int PedInstance::applyIPA(int baseValue, const IPAStim &ipa,
        bool largerIsBetter) const {
    int delta = getPersonStat(baseValue, ipa.dependency256(),
        ipa.effect256());
    return largerIsBetter ? baseValue + delta : baseValue - delta;
}

int PedInstance::getPersonSpeed(int arg, int flags, int legsBits,
        int weaponsWeight, int adrBase, int adrCur) {
    // Original get_person_speed (0x30180).
    bool agentPath = (flags & 0x1002) != 0;
    int effectiveArg = arg;
    if (agentPath) {
        int base = 10000 * (legsBits >> 3) + 1000 - weaponsWeight;
        if (base < 0) {
            // Overloaded: reduce the speed stat before the adrenaline scaling.
            effectiveArg = (1000 - std::abs(base)) * arg / 1000;
            if (effectiveArg < 0x10) {
                effectiveArg = 0x10;
            }
        }
    }
    int speed = getPersonStat(effectiveArg, adrBase, adrCur);
    int floor = agentPath ? 0x10 : 0xc;
    if (speed < floor) {
        speed = floor;
    }
    return speed;
}

int PedInstance::newStatePerson() {
    // Original new_state_person (0x30250).
    int next = nextStatePerson_;
    if (next == currentStatePerson_ || next == 0) {
        if (isPersuaded()) {
            next = 0x1e;  // PERSUADED
        } else if (dynamic_cast<WalkAction *>(currentAction_) != nullptr ||
                   dynamic_cast<FollowAction *>(currentAction_) != nullptr ||
                   dynamic_cast<EnterVehicleAction *>(currentAction_) != nullptr ||
                   dynamic_cast<DriveVehicleAction *>(currentAction_) != nullptr) {
            // A map order (func_25c00/func_25c58 walk/drive, func_25d74 walk to
            // thing/vehicle, func_261c0 follow) leaves the person in an order
            // state while its action runs (fn_S_PERSON_GOTO_POINT /
            // fn_S_PERSON_GOTO_STRUCTURE; a driver uses the vehicle branch).
            // Keeping that state is what makes a second click accepted by
            // give_person_new_command (jpt_25910[0x02]/[0x04]) and replace the
            // current order. Deriving WANDER (0x1d, rejected) from the walking
            // animation appended the new destination instead, so the agent
            // finished the first order first - and a follow/enter-vehicle order
            // on a moving target never finished, leaving the agent
            // uncontrollable.
            next = kPersonStateGotoPoint;
        } else if (walks_ || isState(kPedActionStateWalking)) {
            next = 0x1d;  // WANDER
        } else if (defaultAction_ != nullptr) {
            next = 0x01;  // NEXT_COMMAND
        } else {
            next = 0x00;  // STAND
        }
    }
    currentStatePerson_ = next;
    return currentStatePerson_;
}

namespace {
// Original `jpt_25910` (0x25910): for each `person[0x19]` state, whether
// `give_person_new_command` accepts a new command. Indices 36/40/41/42 fall
// through to `jump_2591d`, which returns the caller's (non-zero) `eax`, so they
// are treated as accepted. States above 0x2c are accepted as well.
constexpr bool kAcceptNewCommandState[0x2d] = {
    /* 0x00 */ true,  /* 0x01 */ false, /* 0x02 */ true,  /* 0x03 */ true,
    /* 0x04 */ true,  /* 0x05 */ true,  /* 0x06 */ false, /* 0x07 */ false,
    /* 0x08 */ false, /* 0x09 */ false, /* 0x0a */ false, /* 0x0b */ false,
    /* 0x0c */ false, /* 0x0d */ false, /* 0x0e */ true,  /* 0x0f */ true,
    /* 0x10 */ false, /* 0x11 */ false, /* 0x12 */ false, /* 0x13 */ false,
    /* 0x14 */ false, /* 0x15 */ false, /* 0x16 */ false, /* 0x17 */ false,
    /* 0x18 */ false, /* 0x19 */ false, /* 0x1a */ false, /* 0x1b */ false,
    /* 0x1c */ true,  /* 0x1d */ false, /* 0x1e */ false, /* 0x1f */ true,
    /* 0x20 */ false, /* 0x21 */ false, /* 0x22 */ false, /* 0x23 */ false,
    /* 0x24 */ true,  /* 0x25 */ false, /* 0x26 */ true,  /* 0x27 */ false,
    /* 0x28 */ true,  /* 0x29 */ true,  /* 0x2a */ true,  /* 0x2b */ false,
    /* 0x2c */ true,
};
}  // namespace

bool PedInstance::givePersonNewCommand() {
    // Original person[0x20]: a persuaded/linked person never takes a command.
    if (owner_ != nullptr) {
        return false;
    }
    int state = currentStatePerson_;
    if (state > 0x2c) {
        return true;
    }
    if (state < 0) {
        return false;
    }
    return kAcceptNewCommandState[state];
}

int PedInstance::movementStep() {
    // Original get_person_speed applied to this ped's data. `init_players_people`
    // overwrites **every agent's** speed stat from the Legs mod (0x28/0x30/
    // 0x38/0x40); non-agent peds keep the level file value (usually 0x20).
    // This includes the computer players, whose Legs come from
    // `level__CPLvlInit` (see MissionManager::createPeds).
    int speedStat = speedStat_;
    if (type_ == kPedTypeAgent) {
        speedStat = 0x28 + (getLegsModBits() >> 3) * 8;
    }
    int flags = type_ == kPedTypeAgent ? 0x1002 : 0;
    return getPersonSpeed(speedStat, flags, getLegsModBits(),
        weaponsInWeight(), adrenaline_.dependency256(),
        adrenaline_.effect256());
}

bool PedInstance::initMovementToDestination([[maybe_unused]] Mission *m,
        [[maybe_unused]] const TilePoint &destinationPt) {
    // Peds move with the original cursor primitives (gotoPointStep/stepToward);
    // there is no planned path. Kept to satisfy ShootableMovableMapObject.
    return false;
}

bool PedInstance::doMove([[maybe_unused]] uint32_t elapsed) {
    return false;
}

bool PedInstance::gotoPointStep(Mission *pMission, const WorldPoint &destW, int hugTimer) {
    // Original person_goto (0x2fc10) + person_colide (0x2fc70), then the
    // fn_S_PERSON_GOTO_POINT step. The cursor is the port's own position.
    WorldPoint pos(position());
    int dx = destW.x - pos.x;
    int dy = destW.y - pos.y;
    const int step = movementStep();
    const bool forcePoint1 = walkProbeUsesPoint1();
    // Original goto_point (0x29480): the cursor snaps exactly onto the
    // destination (and GOTO finishes) only when `step^2 > dx^2 + dy^2`;
    // otherwise it advances `step` along the heading. A Chebyshev test
    // (max(|dx|,|dy|) <= step) arrives early on diagonals and can snap the ped
    // into a wall corner, because only the destination is probed, not the path.
    if (static_cast<long long>(step) * step
            > static_cast<long long>(dx) * dx
                + static_cast<long long>(dy) * dy) {
        // goto_point moved the cursor exactly by (dx, dy) and returned -1.
        stopHug();
        int z = pos.z;
        movement::personColide(pMission, this, pos.x + dx, pos.y + dy, z);
        return true;
    }

    // While blocked, the original enters the HUG_RIGHT/HUG_LEFT state
    // (`person[0x19]` 0x0e/0x0f) and `do_a_hug` (0x30cc0) drives the slide for
    // several ticks before GOTO resumes. Re-deciding the wall direction every
    // tick instead makes the ped wiggle at the wall.
    if (isHugging()) {
        if (!movement::doAHug(pMission, this, step, hugOffset_, destW)) {
            stopHug();
            return false;
        }
        WorldPoint cursor = pos;
        movement::gotoAngle(cursor, step, static_cast<uint8_t>(direction()));
        int z = cursor.z;
        movement::personColide(pMission, this, cursor.x, cursor.y, z);
        return false;
    }

    int heading = movement::getAngle(dx, dy);
    // The original `person_goto` (0x2fc10) stores the target heading on the
    // person before the collision test, so `decide_on_hug_direction` quantizes
    // it (not the previous heading).
    setDirection(heading);
    if (!movement::canWalkInDirection(pMission, pos, step,
            static_cast<uint8_t>(heading), forcePoint1)) {
        auto newHeading = static_cast<uint8_t>(heading);
        int side = movement::decideOnHugDirection(pMission, this, step, hugTimer, destW, newHeading);
        setDirection(newHeading);
        if (side != 0) {
            // A wall was found: enter the HUG state and stay put this tick, as
            // the original does after `decide_on_hug_direction`.
            startHug(side == 0x0e ? -0x40 : 0x40);
            return false;
        }
        // Fully blocked: the original moves directly along the jittered
        // heading, staying in GOTO.
        heading = newHeading;
    }
    WorldPoint cursor = pos;
    movement::gotoAngle(cursor, step, static_cast<uint8_t>(heading));
    setDirection(heading);
    int z = cursor.z;
    movement::personColide(pMission, this, cursor.x, cursor.y, z);
    return false;
}

namespace {
/*!
 * The person states whose vtable_31244 entry is func_3135f, i.e. the states
 * that run the column-type (drown / walk-off-road) check in person_on_block:
 * 0x00..0x08, 0x16..0x1b, 0x1d, 0x1f, 0x20 and 0x23.
 */
bool isWalkingStateForOnBlock(int state) {
    return state <= 0x08
            || (state >= 0x16 && state <= 0x1b)
            || state == 0x1d || state == 0x1f || state == 0x20 || state == 0x23;
}
}  // namespace

void PedInstance::personOnBlock(Mission *pMission) {
    // Original person_on_block (0x31340): `move_people` (0x34110) dispatches
    // `person[0x19]` through vtable_31244. Only the walking states reach
    // func_3135f, which looks the column type up at (x, y, z - 1) and jumps
    // through jpt_313DF: a road type (6..9, 0x0b) runs the func_3140e road
    // reaction, type 0x0A (kWall / no ground) runs func_313e7 (DROWN).
    if (isInVehicle()) {
        return;
    }
    if (!isWalkingStateForOnBlock(currentStatePerson_)) {
        return;
    }
    WorldPoint pos(position());
    const int type = movement::tileTypeAt(pMission, pos.x, pos.y, pos.z - 1);

    if (type == 0x0A) {
        // func_313e7: a ped already linked/flagged (person[0xa] bit 0x1) does
        // not drown; otherwise set person[0xa] |= 0x108, quantity -1, DROWN
        // (state 0x21).
        if ((flagsA_ & 0x1) != 0) {
            return;
        }
        flagsA_ |= 0x108;
        setHealth(-1);
        currentStatePerson_ = kPersonStateDrown;
        nextStatePerson_ = 0;
        playDyingAnimation();
        return;
    }

    const bool isRoad = (type >= 0x06 && type <= 0x09) || type == 0x0b;
    if (!isRoad) {
        return;
    }

    // func_3140e: step off the road when a car is coming. Bail while the ped
    // is linked to a thing (person[0x24]) or already carries the person[0xa]
    // 0x108 linked/drowned bits, and when already in WALK_OFF_ROAD (0x27).
    if (isDead() || currentStatePerson_ == kPersonStateWalkOffRoad) {
        return;
    }
    if (linkedThingId_ != 0 || (flagsA_ & 0x108) != 0) {
        return;
    }
    if (!movement::checkForOnComingCars(pMission, pos.x, pos.y, pos.z)) {
        return;
    }
    // person[0x5b] keeps the previous heading, person[0x1a] takes the exit one.
    setRoadDirection(direction());
    setDirection(movement::decideRoadExitDirection(pMission, pos.x, pos.y, pos.z));
    setNextStatePerson(kPersonStateWalkOffRoad);
}

int PedInstance::stepAlongHeading(Mission *pMission, int heading, int maxStep) {
    WorldPoint pos(position());
    int step = movementStep();
    if (maxStep > 0 && step > maxStep) {
        step = maxStep;
    }
    if (step <= 0) {
        return 0;
    }
    const bool forcePoint1 = walkProbeUsesPoint1();
    if (!movement::canWalkInDirection(pMission, pos, step,
            static_cast<uint8_t>(heading), forcePoint1)) {
        auto newHeading = static_cast<uint8_t>(heading);
        movement::quickDecideOnHugDirection(pMission, pos, step,
            static_cast<uint8_t>(heading), newHeading, forcePoint1);
        heading = newHeading;
    }
    WorldPoint cursor = pos;
    movement::gotoAngle(cursor, step, static_cast<uint8_t>(heading));
    setDirection(static_cast<uint8_t>(heading));
    int z = cursor.z;
    movement::personColide(pMission, this, cursor.x, cursor.y, z);
    WorldPoint newPos(position());
    return movement::getDist(newPos.x - pos.x, newPos.y - pos.y);
}

void PedInstance::stepToward(Mission *pMission, const WorldPoint &destW, int hugTimer) {
    // fn_S_PERSON_FOLLOW_AND_ATTACK: face the target, step the speed stat along
    // the heading and, when a wall blocks the way, run the HUG_RIGHT/HUG_LEFT
    // state (`quick_decide_on_hug_direction` 0x306d0 + `do_a_hug` 0x30cc0) so
    // the ped slides along the wall instead of stopping against it.
    WorldPoint pos(position());
    const int step = movementStep();
    const bool forcePoint1 = walkProbeUsesPoint1();

    if (isHugging()) {
        if (!movement::doAHug(pMission, this, step, hugOffset_, destW)) {
            stopHug();
            return;
        }
        WorldPoint cursor = pos;
        movement::gotoAngle(cursor, step, static_cast<uint8_t>(direction()));
        int z = cursor.z;
        movement::personColide(pMission, this, cursor.x, cursor.y, z);
        return;
    }

    int heading = movement::getAngle(destW.x - pos.x, destW.y - pos.y);
    // fn_S_PERSON_FOLLOW_AND_ATTACK stores the target heading in `person[0x1a]`
    // at the top, before the collision test, so `quick_decide_on_hug_direction`
    // quantizes that heading.
    setDirection(heading);
    if (!movement::canWalkInDirection(pMission, pos, step,
            static_cast<uint8_t>(heading), forcePoint1)) {
        auto newHeading = static_cast<uint8_t>(heading);
        int side = movement::quickDecideOnHugDirection(pMission, this, step,
            hugTimer, destW, newHeading);
        setDirection(newHeading);
        if (side != 0) {
            // A wall was found: enter the HUG state and stay put this tick, as
            // the original does after `quick_decide_on_hug_direction`.
            startHug(side == 0x0e ? -0x40 : 0x40);
            return;
        }
        heading = newHeading;
    }
    WorldPoint cursor = pos;
    movement::gotoAngle(cursor, step, static_cast<uint8_t>(heading));
    setDirection(heading);
    int z = cursor.z;
    movement::personColide(pMission, this, cursor.x, cursor.y, z);
}

/*!
 * Triggers Panic Mode: the amount of each IPA level is pushed to the maximum.
 * Nothing else changes, levels then evolve under the normal rules.
 */
void PedInstance::triggerPanicMode() {
    if (isDead()) {
        return;
    }

    adrenaline_.setAmount(IPAStim::kMaxAmount);
    perception_.setAmount(IPAStim::kMaxAmount);
    intelligence_.setAmount(IPAStim::kMaxAmount);
}

/*!
 * Recomputes the max speed as the speed baseline given by the Legs mod.
 * IPA and load penalty are applied dynamically in applySpeedModifier().
 * Called whenever the Legs mod changes.
 */
void PedInstance::updateMaxSpeed() {
    float speed_new = static_cast<float>(baseMaxSpeed_) * getLegsSpeedFactor();

    setMaxSpeed(static_cast<int>(speed_new));
}

/*!
 * Movement speed calculated from the (already Legs adjusted) max speed,
 * further modified dynamically by panic, IPA and persuasion. The
 * `weapons_in_weight` encumbrance is already applied by `get_person_speed`
 * in `movementStep()` (the original has no separate load penalty).
 */
int PedInstance::applySpeedModifier(int speed) {
    if (isInPanic()) {
        return 256;
    }

    int speed_new = speed;

    if (type_ == kPedTypeAgent) {
        // Faithful get_person_*: an Adrenaline boost increases the speed.
        speed_new = applyIPA(speed_new, adrenaline_, true);
    }

    if (isPersuaded()) {
        speed_new = owner_->applyIPA(speed_new, owner_->adrenaline_, true);
    }

    return speed_new;
}

/*!
 * Clips the aimed point to the weapon's range.
 *
 * The original does not roll the shot spread here: `move_weapons` (0x3a970)
 * offsets each projectile's heading at fire time, one deviation per trigger
 * (`InstantImpactShot::diffuseImpact`). Doing it at aim time would bake a
 * single deviation into a whole automatic burst and (for the multi-projectile
 * weapons) widen the pattern twice.
 * \param pWeaponClass The type of weapon used to shoot
 * \param aimedPt Where the player has clicked on the map.
 */
void PedInstance::clipAimedPtToWeaponRange(Weapon *pWeaponClass, WorldPoint *pAimedLocW) {
    // Adjust range
    WorldPoint originLocW(pos_);
    if (originLocW.z > (pMap_->maxTz() - 1) * 128)
        return;

    if (pAimedLocW->z > (pMap_->maxTz() - 1) * 128)
        return;

    double d = distanceToPosition(*pAimedLocW);

    if (d == 0)
        return;

    double maxr =  pWeaponClass->range();
    if (d >= maxr) {
        // weapon's range is less than the distance to aimed point
        // so compute new aimed point that is clipped by the range
        double dist_k = maxr / d;
        pAimedLocW->x = originLocW.x + (int)((pAimedLocW->x - originLocW.x) * dist_k);
        pAimedLocW->y = originLocW.y + (int)((pAimedLocW->y - originLocW.y) * dist_k);
        pAimedLocW->z = originLocW.z + (int)((pAimedLocW->z - originLocW.z) * dist_k);
    }
}

int PedInstance::getAccuracyDeviation() const {
    // Original move_weapons (0x3a970): deviation = 15 - get_person_perception(p, 15).
    // A neutral Perception level gives the full deviation, a boost reduces it.
    int deviation = 15 - getPersonPerception(15);
    return deviation < 0 ? 0 : deviation;
}

int PedInstance::getPerceptionRange() const {
    const int weaponRange = bestShootingWeaponRange();
    if (type_ != kPedTypeAgent) {
        // Original fn_S_PERSON_GUARD_AREA (0x33120): the guard computes the
        // range in tiles (`data_5a6c2[sub_type] >> 8`), scales it by Perception
        // and converts back to world units (`<< 8`). This is lossier than
        // func_318fe (agents), which scales the full weapon range directly;
        // guards are not twice as far-seeing.
        const int range = getPersonPerception(weaponRange >> 8) << 8;
        return range < 0 ? 0 : range;
    }

    // Original func_318fe (person_intel): the range is the Perception-scaled
    // range of the best held shooting weapon (choose_best_weapon), not of the
    // currently selected weapon. It is 0 when the ped holds no shooting weapon.
    const int range = getPersonPerception(weaponRange);
    return range < 0 ? 0 : range;
}

int PedInstance::getDetectionRange() {
    if (type_ == kPedTypeGuard) {
        // Original person_intel (0x31830) guard branch (jump_31cbc): the guard
        // walks the dangerous-ped list and keeps a target within
        // `get_person_perception(self, 0x800)`, after the caller's `rdist <
        // 0xa00` filter. This is the range at which a guard starts to warn and
        // chase. (The GUARD_AREA 0x33120 state has its own, narrower
        // weapon-based arc; the port shares this one `TrackedThreats` pass.)
        int range = getPersonPerception(0x800);
        if (range < 0) {
            range = 0;
        }
        return range > 0xa00 ? 0xa00 : range;
    }
    // func_318fe (person_intel agent branch): the Perception-scaled range of the
    // best held shooting weapon.
    return getPerceptionRange();
}

int PedInstance::getAutonomousReactionDelay() const {
    if (isPersuaded()) {
        // Original fn_S_PERSON_PERSUADED (0x33370): a persuaded ped does not
        // choose targets and has no timer of its own; it fires through its
        // owner's addActionShootAt recursion, so its cadence is the owner's.
        return owner_->getAutonomousReactionDelay();
    }

    if (type_ == kPedTypeAgent) {
        // Original func_318fe (0x318fe) agent branch: on spotting an enemy the
        // agent enters GUARD_AREA (`movb $0x1c,0x19(%ebx)`). fn_S_PERSON_GUARD_AREA
        // (0x33120) sets no `person[0x2c]` timer: it clears `person[0x46]`, scans
        // its arc and calls person_use_weapon the tick an enemy is in it, so the
        // cadence is only the weapon fire animation.
        return 0;
    }

    if (type_ != kPedTypeGuard && type_ != kPedTypePolice) {
        // GUARD_AREA (0x33120) and the civilian states have no reaction timer.
        return 0;
    }

    // Original person_intel (0x31830) guard/police branch: both enter
    // GIVE_WARNING (0x22) and then FOLLOW_AND_ATTACK (0x20).
    // fn_S_PERSON_FOLLOW_AND_ATTACK (0x337b0) sets
    // `person[0x2c] = 50 - get_person_adrenlin(50)` ticks (state 0xd,
    // WAIT_FOR_TIME) between shots. Convert to milliseconds for the port's
    // action timers.
    int ticks = 50 - getPersonAdrenaline(50);
    if (ticks < 0) {
        ticks = 0;
    }
    return ticks * static_cast<int>(Mission::kSimulationTickMs);
}

bool PedInstance::reactsToThreats() const {
    // Original func_318fe: `if get_person_intelligence(p, 100) <= 0: return`.
    return getPersonIntelligence(100) > 0;
}

/*!
 * Original per-person persuasion points (can_i_persuad_you, 0x302a0).
 * A squad's total is the sum of these over its living members. The table used
 * when the persuasion target is an enemy agent values police 4 / guard 3,
 * whereas the one-sided check used against civilians, criminals, guards and
 * police values both at 2.
 * \param type Type of the person contributing points.
 * \param agentTarget True when the persuasion target is an enemy agent.
 */
int PedInstance::persuasionPoints(PedType type, bool agentTarget) {
    if (agentTarget) {
        switch (type) {
        case kPedTypeAgent:    return 5;
        case kPedTypePolice:   return 4;
        case kPedTypeGuard:    return 3;
        case kPedTypeCriminal: return 2;
        default:               return 1;
        }
    }
    switch (type) {
    case kPedTypeAgent:    return 5;
    case kPedTypePolice:   return 2;
    case kPedTypeGuard:    return 2;
    case kPedTypeCriminal: return 1;
    default:               return 1;
    }
}

/*!
 * Return true if this agent can persuade the given ped.
 * This is the faithful `can_i_persuad_you` (0x302a0) model: instead of
 * comparing a per-target threshold against an accumulated total, it sums the
 * persuasion points of every living person of the persuader's squad and of the
 * target's squad. Squads are the eight-person blocks of the level's People
 * array (`person index / 8`), so a team occupies one block and the player's
 * four agents share block 0. The persuader's total is then scaled by its Eyes
 * mod (`person[0x3c]` bits 9-10, 0..3) plus one: against an agent it must
 * reach 32 and beat the target's scaled total; against a civilian, criminal,
 * guard or police officer it only has to reach that type's fixed threshold.
 * \param pOtherPed Ped to persuade.
 * \param persuadotronRange Distance under which a ped can be persuaded
 */
bool PedInstance::canPersuade(PedInstance *pOtherPed, const int persuadotronRange) {
    if (pOtherPed == nullptr || pOtherPed == this) {
        return false;
    }

    Action *pAction = pOtherPed->currentAction();
    if (pAction != nullptr && pAction->type() == Action::kActTypeHit) {
        // cannot persuade a ped if he's currently being hit
        return false;
    }

    if (pOtherPed->isPersuaded() || !pOtherPed->isAlive() ||
            !isCloseTo(pOtherPed, persuadotronRange)) {
        return false;
    }

    Mission *pMission = g_missionCtrl.mission();
    if (pMission == nullptr) {
        return false;
    }

    const bool targetIsAgent = pOtherPed->type() == kPedTypeAgent;
    const int mySquad = id() / 8;
    const int targetSquad = pOtherPed->id() / 8;
    int myPoints = 0;
    int targetPoints = 0;
    for (size_t i = 0; i < pMission->numPeds(); ++i) {
        PedInstance *pPed = pMission->ped(i);
        if (pPed == nullptr || !pPed->isAlive()) {
            continue;
        }
        const int squad = pPed->id() / 8;
        if (squad == mySquad) {
            myPoints += persuasionPoints(pPed->type(), targetIsAgent);
        } else if (targetIsAgent && squad == targetSquad) {
            targetPoints += persuasionPoints(pPed->type(), targetIsAgent);
        }
    }

    // The original applies the Eyes modifier to the squad totals and adds one
    // to both sides before comparing (`inc %ecx` / `inc %esi`).
    const int myPower = myPoints * (getModVersionBits(Mod::MOD_EYES) + 1);

    if (targetIsAgent) {
        const int targetPower = targetPoints
            * (pOtherPed->getModVersionBits(Mod::MOD_EYES) + 1);
        return myPower + 1 >= 0x20 && myPower > targetPower;
    }

    int threshold;
    switch (pOtherPed->type()) {
    case kPedTypeCivilian: threshold = 1; break;
    case kPedTypeCriminal: threshold = 2; break;
    case kPedTypeGuard:    threshold = 4; break;
    case kPedTypePolice:   threshold = 8; break;
    default:               return false;
    }
    return myPower + 1 >= threshold;
}

/*!
 * Called when an agent tries to persuad this ped.
 * \param pAgent Agent trying to persuad
 */
void PedInstance::handlePersuadedBy(PedInstance *pAgent) {
    pAgent->addPersuaded(this);
    setObjGroupID(pAgent->objGroupID());
    owner_ = pAgent;
    setPanicImmuned();

    behaviour_.replaceAllcomponentsBy(new PersuadedBehaviourComponent());
}

void PedInstance::adoptOwnerStats() {
    if (owner_ == nullptr) {
        return;
    }
    // Original fn_S_PERSON_PERSUADED (0x33370): only the effect bytes
    // (0x49/0x4d/0x51) are copied; the persuaded keeps its own amounts and
    // dependencies. The copy runs every tick so the owner's drug changes follow.
    adrenaline_.setLevels256(adrenaline_.amount256(), adrenaline_.dependency256(),
        owner_->adrenaline_.effect256());
    intelligence_.setLevels256(intelligence_.amount256(), intelligence_.dependency256(),
        owner_->intelligence_.effect256());
    perception_.setLevels256(perception_.amount256(), perception_.dependency256(),
        owner_->perception_.effect256());
}

/*!
 * Adds given ped to the list of persuaded peds by this agent.
 * \param p Persuaded ped
 */
void PedInstance::addPersuaded(PedInstance *p) {
    persuadedSet_.insert(p);
}

/*!
 * Removes the given ped p from the list of persuaded peds
 * @param p The PedInstance to remove
 */
void PedInstance::removePersuaded(PedInstance *p) {
    auto it =  persuadedSet_.find(p);
    if (it != persuadedSet_.end())
        persuadedSet_.erase(it);
}

/*!
 * After a ped died (agent or other), updates the relation between the owner
 * and the peds he has persuaded.
 * If dead ped is a persuaded, just removed him from the list of his owner.
 * If dead ped is our agent, transfer all his persuaded to another living agent.
 * \param pSquad List of available agents
 */
void PedInstance::updatePersuadedRelations(Squad *pSquad) {
    if (isPersuaded()) {
        owner_->removePersuaded(this);
        owner_ = nullptr;
    } else if (isOurAgent()) {
        // our agent is dead, assign all persuaded to another living agent
        for (uint8_t i = 0; i < Squad::kMaxSlot; ++i) {
            PedInstance *pAgent = pSquad->member(i);
            if (pAgent && pAgent->isAlive()) {
                while(!persuadedSet_.empty()) {
                    auto it = persuadedSet_.begin();
                    PedInstance *pPed = *it;
                    persuadedSet_.erase(it);
                    pPed->setNewOwner(pAgent);
                }
                break;
            }
        }
    }
}

void PedInstance::informPersuadedToEnterVehicle(Vehicle *pVehicle) {
    ;
    for (auto it = persuadedSet_.begin();
        it != persuadedSet_.end(); ++it) {
            (*it)->behaviour().handleBehaviourEvent(Behaviour::kBehvEvtEnterVehicle, pVehicle);
    }
}

void PedInstance::dropPersuadedFromCar(Vehicle *pCar) {
    for (auto it = persuadedSet_.begin();
        it != persuadedSet_.end(); ++it) {
            pCar->dropPassenger(*it);
            // default action is to follow owner
            (*it)->setCurrentActionWithSource(Action::kActionDefault);
    }
}

/*!
 * @brief Tells whether the ped is a guard that has not been persuaded.
 * @param pPed The ped to check
 * @return true if pPed is a guard still in its original group
 */
static bool isUnpersuadedGuard(const PedInstance *pPed) {
    return pPed->type() == PedInstance::kPedTypeGuard && !pPed->isPersuaded();
}

bool PedInstance::isThreat(PedInstance *pPed) {
    if (pPed == this || pPed->isDead() || isPersuaded() || !isCombatant()) {
        return false;
    }
    if (pPed->objGroupID() == obj_group_id_) {
        return false;
    }
    if (!pPed->isCombatant()) {
        // person_danger (0x31df0) admits agent / police / guard candidates
        // (`person[0x1c] & 0xe`) and skips persuaded peds; police and guards
        // are added only when they carry a lethal weapon (`fatal_weapon`),
        // while agents are always candidates. Police are not `isCombatant()`
        // for the hostile-combat state machine, but an armed officer is a
        // threat like an agent: a player agent must return fire at police
        // shooting it.
        if (pPed->type() == kPedTypePolice && !pPed->isPersuaded()) {
            return pPed->fatalWeaponRating() != 0;
        }
        // Civilians, criminals and persuaded peds stay neutral (the original
        // skips `person[0x20] != 0`; there is no aggressor exception).
        return false;
    }
    // Guards take no part in the rivalry between syndicates: they fight only the player's group
    if (isUnpersuadedGuard(this)) {
        return pPed->objGroupID() == kPlayerGroupId;
    }
    if (isUnpersuadedGuard(pPed)) {
        return obj_group_id_ == kPlayerGroupId;
    }
    return true;
}

}