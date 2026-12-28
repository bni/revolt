/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2016, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-kernel/model/static.h"

#include "fs-utils/common.h"
#include "fs-utils/log/log.h"
#include "fs-utils/misc/random.h"
#include "fs-engine/gfx/animationmanager.h"
#include "fs-engine/sound/soundmanager.h"
#include "fs-kernel/mgr/missionmanager.h"
#include "fs-kernel/model/ped.h"

namespace fs_knl {

const int Static::kStaticOrientationNS = 0;
const int Static::kStaticOrientationEW = 2;
const uint16_t Semaphore::kSemaphoreMaxColorAnim = 4;
const uint16_t Semaphore::kSemaphoreDamagedOffset = 4;

Static *Static::loadInstance(uint8_t * data, uint16_t id, Map *pMap)
{
    auto gamdata =
        (LevelData::Statics *) data;
    Static *s = nullptr;

    // The level-file `sub_type` byte (+0x19) is the object type *and* its
    // runtime state; `move_objects` (0x2b940) dispatches it through
    // `vtable_2b85c`. Doors therefore encode their open/closed state in the
    // subtype (0x0C closed, 0x0D opening, 0x0E open, 0x0F closing) while the
    // orientation byte (+0x1a) selects the N-S/E-W axis. This byte is kept on
    // the object (`subType_`) so the original `bullet_try_colide` hit-box
    // table (`jpt_14A5A`) can be reproduced (C6).
    uint16_t curanim = fs_utl::READ_LE_UINT16(gamdata->index_current_anim);
    uint16_t baseanim = fs_utl::READ_LE_UINT16(gamdata->index_base_anim);
    uint16_t curframe = fs_utl::READ_LE_UINT16(gamdata->index_current_frame);
    switch(gamdata->sub_type) {
        case 0x01:
            // phone booth
            s = new EtcObj(id, pMap, curanim);
            s->setSize(128, 128, 128);
            break;
        case 0x05:
        case 0x06:
        case 0x07:
        case 0x08:
            // crossroad things
            s = new Semaphore(id, pMap, gamdata->sub_type - 0x05);
            s->setSize(48, 48, 48);
            //s->state_ = sttsem_Stt0 + (gamdata->sub_type - 0x05);
            s->setHealth(1);
            s->setStartHealth(1);
            break;
        case 0x0B:
            // 0x0270 animation, is this object present in original game?
            //s = new EtcObj(m, curanim, curanim, curanim);
            //printf("0x0B anim %X\n", curanim);
            break;
        case 0x0A:
            s = new NeonSign(id, pMap, curanim, curframe);
            break;
        // Doors: the level-file subtype is the door state (original
        // `move_objects` states 0x0C..0x0F) and the orientation byte selects
        // the axis. `Door` already knows how to animate each state.
        case 0x0C: // closed
        case 0x0D: // opening
        case 0x0E: // open
        case 0x0F: // closing
        {
            StateDoors doorState = kStateDoorClosed;
            if (gamdata->sub_type == 0x0D) {
                doorState = kStateDoorOpening;
            } else if (gamdata->sub_type == 0x0E) {
                doorState = kStateDoorOpen;
            } else if (gamdata->sub_type == 0x0F) {
                doorState = kStateDoorClosing;
            }
            if (gamdata->orientation == 0x00 || gamdata->orientation == 0x80
                || gamdata->orientation == 0x7E || gamdata->orientation == 0xFE) {
                s = new Door(id, pMap, baseanim, doorState);
                s->setOrientation(kStaticOrientationNS);
                s->setSize(256, 1, 196);
            } else {
                baseanim++;
                s = new Door(id, pMap, baseanim, doorState);
                s->setOrientation(kStaticOrientationEW);
                s->setSize(1, 256, 196);
            }
            break;
        }
        case 0x11:
            // ???? what is this
            //s = new EtcObj(m, bas, curanim, curanim);
            //printf("0x11 anim %X\n", curanim);
            break;
        case 0x12:  // open window
            s = new WindowObj(id, pMap, WindowObj::kStateWindowOpen, curanim - 2);
            if (gamdata->orientation == 0x00 || gamdata->orientation == 0x80) {
                s->setOrientation(kStaticOrientationNS);
                s->setSize(96, 4, 96);
            } else {
                s->setOrientation(kStaticOrientationEW);
                s->setSize(4, 96, 96);
            }
            s->setHealth(1);
            s->setStartHealth(1);
            break;
        case 0x13: // closed window
            s = new WindowObj(id, pMap, WindowObj::kStateWindowClosed, curanim);
            if (gamdata->orientation == 0x00 || gamdata->orientation == 0x80) {
                s->setOrientation(kStaticOrientationNS);
                s->setSize(96, 4, 96);
            } else {
                s->setOrientation(kStaticOrientationEW);
                s->setSize(4, 96, 96);
            }
            s->setHealth(1);
            s->setStartHealth(1);
            break;
        case 0x15: // damaged window
            s = new WindowObj(id, pMap, WindowObj::kStateWindowDamaged, curanim - 6);
            s->deactivateBlocking();
            s->setHealth(0);
            s->setStartHealth(1);
            break;
        case 0x16:
            // Tree (states 0x16 alive, 0x17 burning, 0x18 burnt). The base
            // animation at +0xe selects one of the four variants; the level
            // file stores the matching current animation, so it is used as
            // the idle base. `Tree` models the burning/burnt states.
            // `jpt_14A5A` gives the alive tree a +0x40 half-extent.
            s = new Tree(id, pMap, curanim);
            s->setSize(64, 64, 256);
            s->setHealth(1);
            s->setStartHealth(1);
            break;
        case 0x19: // trash bin
            s = new EtcObj(id, pMap, curanim);
            s->setSize(64, 64, 96);
            break;
        case 0x1A: // mail box
            s = new EtcObj(id, pMap, curanim);
            s->setSize(64, 64, 96);
            break;
        case 0x1C: // ???? what is this?
            //s = new EtcObj(m, curanim, curanim, curanim);
            //printf("0x1C anim %X\n", curanim);
            break;
        case 0x1F: // advertisement on wall
            s = new EtcObj(id, pMap, curanim, smt_Advertisement);
            s->deactivateBlocking();
            break;

        case 0x20: // window without light
        {
            auto pWin = new AnimWindow(id, pMap, curanim);
            pWin->playLightOffAnimation();
            s = pWin;
        }
            break;
        case 0x21: // window light turns on
        {
            auto pWin = new AnimWindow(id, pMap, curanim - 2);
            pWin->playLightSwitchingAnimation();
            s = pWin;
        }
            break;
        // NOTE : 0x22 should have existed but it doesn't appear anywhere
        case 0x23:
        {
            // window with person's shadow non animated,
            // even though on 1 map person appears I will ignore it
            auto pWin = new AnimWindow(id, pMap, 1959 + ((gamdata->orientation & 0x40) >> 6));
            pWin->playShowPedAnimation();
            s = pWin;
        }
            break;
        case 0x24:
        {
            // Window with a person's shadow that hides again. The original
            // state 0x24 plays animation 0x7af + orientBit (func_2c03f),
            // which is the "ped disappears" slot (base + 8) of the window's
            // animation block whose base is 0x7a7 + orientBit.
            auto pWin = new AnimWindow(id, pMap, 1959 + ((gamdata->orientation & 0x40) >> 6));
            pWin->playedDisappearAnimation();
            s = pWin;
        }
            break;
        case 0x25:
        {
            auto pWin = new AnimWindow(id, pMap, curanim);
            // NOTE : orientation, I assume, plays role of hidding object,
            // orientation 0x40, 0x80 are drawn (gamdata->desc always 7)
            // window without light
            if (gamdata->orientation == 0x40 || gamdata->orientation == 0x80) {
                pWin->playLightOffAnimation();
            } else {
                pWin->playLightOnAnimation();
            }
            s = pWin;
        }
            break;

        case 0x26:
            // 0x00,0x80 south - north = 0
            // 0x40,0xC0 weast - east = 2
            s = new LargeDoor(id, pMap, curanim);
            if (gamdata->orientation == 0x00 || gamdata->orientation == 0x80) {
                s->setOrientation(kStaticOrientationNS);
                s->setSize(384, 64, 192);
            } else {
                s->setOrientation(kStaticOrientationEW);
                s->setSize(64, 384, 192);
            }
            break;
#ifdef _DEBUG
        default:
            printf("uknown static object type %02X , %02X, %X\n",
                gamdata->sub_type, gamdata->orientation,
                fs_utl::READ_LE_UINT16(gamdata->index_current_frame));
            printf("x = %i, xoff = %i, ", gamdata->mapposx[1],
                gamdata->mapposx[0]);
            printf("y = %i, yoff = %i, ", gamdata->mapposy[1],
                gamdata->mapposy[0]);
            printf("z = %i, zoff = %i\n", gamdata->mapposz[1],
                gamdata->mapposz[0]);
            break;
#endif
    }

    if (s) {
        int z = fs_utl::READ_LE_UINT16(gamdata->mapposz) >> 7;
        int oz = gamdata->mapposz[0] & 0x7F;
        // trick to draw
        if (s->type() == smt_Advertisement)
            z += 1;

        s->setPosition(gamdata->mapposx[1], gamdata->mapposy[1],
            z, gamdata->mapposx[0], gamdata->mapposy[0], oz);

        //s->setMainType(gamdata->sub_type);
#if 0
        if (s->tileX() == 66 && s->tileY() == 49)
            oz = 2;
#endif
        s->setDirection(gamdata->orientation);
        s->setSubType(gamdata->sub_type);
    }

    return s;
}

bool Static::shotVolume(int &halfX, int &halfY, int &zHeight) const {
    // Original `bullet_try_colide` static handler `jpt_14A5A` (0x14568)
    // dispatches the object state/type byte at +0x19. Only these subtypes are
    // shot blockers; everything else falls through to `def_146F4` (no hit).
    switch (subType_) {
    case 0x01:  // phone booth
        halfX = halfY = 0x40;
        zHeight = 0x100;
        return true;
    case 0x0B:
        halfX = halfY = 0x20;
        zHeight = 0x190;
        return true;
    case 0x0C:  // closed door
        halfX = halfY = 0x80;
        zHeight = 0x180;
        return true;
    case 0x16:  // tree, alive
        halfX = halfY = 0x40;
        zHeight = 0x170;
        return true;
    case 0x19:  // trash bin
    case 0x1A:  // mail box
        halfX = halfY = 0x40;
        zHeight = 0x100;
        return true;
    case 0x1C:
        halfX = halfY = 0x80;
        zHeight = 0x100;
        return true;
    case 0x28:  // large door, open/closing
    case 0x29:
    case 0x2B:
        halfX = halfY = 0x80;
        zHeight = 0x100;
        return true;
    default:
        return false;
    }
}

bool Door::shotVolume(int &halfX, int &halfY, int &zHeight) const {
    // Only a closed door blocks a shot (original state 0x0C). The opening
    // (0x0D), open (0x0E) and closing (0x0F) states have no handler.
    if (state_ != kStateDoorClosed) {
        return false;
    }
    halfX = halfY = 0x80;
    zHeight = 0x180;
    return true;
}

/*!
 * @brief 
 * @param anId id of the static
 * @param pMap 
 * @param baseAnim The first animation
 * @param initialState initial state of the Door object
 */
Door::Door(uint16_t anId, Map *pMap, uint16_t baseAnim, StateDoors initialState) :
        Static(anId, pMap, smt_Door) {
    
    closedAnim_ = animationPlayer_->addAnimation(baseAnim);
    openingAnim_ = animationPlayer_->addAnimation(baseAnim + 2);
    openedAnim_ = animationPlayer_->addAnimation(baseAnim + 4);
    closingAnim_ = animationPlayer_->addAnimation(baseAnim + 6);

    setStateTo(initialState);
}

/*!
 * Set the state of the static and react to the new state
 * @param newState The new state
 */
void Door::setStateTo(StateDoors newState) {
    // Original: a door's animation frames carry the `DOOR` sample
    // (`frames[..].+4` = original sample 25), played once when the door starts
    // moving. Only play on a real transition: `doUpdateState` re-arms OPEN
    // every tick while a ped is on the tile. The sample is requested while the
    // door is drawn (`draw_pelement`/`func_1d5b3` walk the visible draw list),
    // so a door moving off screen must stay silent.
    bool changed = (newState != state_);
    state_ = newState;
    if (newState == kStateDoorOpen) {
        deactivateBlocking();
        playAnimation(openedAnim_);
    } else if (newState == kStateDoorClosing) {
        activateBlocking();
        playAnimation(closingAnim_);
        if (changed && isVisibleOnScreen()) { g_SoundMgr.play(fs_eng::DOOR); }
    } else if (newState == kStateDoorOpening) {
        activateBlocking();
        playAnimation(openingAnim_);
        if (changed && isVisibleOnScreen()) { g_SoundMgr.play(fs_eng::DOOR); }
    } else if (newState == kStateDoorClosed) {
        activateBlocking();
        playAnimation(closedAnim_);
    }
}

void Door::draw(const Point2D &screenPos) {
    animationPlayer_->draw(addOffs(screenPos), 0);
}

void Door::doUpdateState([[maybe_unused]] uint32_t elapsed) {
    Mission *pMission = g_missionCtrl.mission();
    int x = tileX();
    int y = tileY();
    int z = tileZ();
    bool found = false;

    switch(state_) {
        case kStateDoorOpen: {
            char offsetX = 0, offsetY = 0;
            char *pActiveOffset = nullptr;
            if (orientation_ == kStaticOrientationNS) {
                pActiveOffset = &offsetY;
            } else if (orientation_ == kStaticOrientationEW) {
                pActiveOffset = &offsetX;
            }
            assert(pActiveOffset != nullptr);
            for (*pActiveOffset = 0; *pActiveOffset < 2; *pActiveOffset += 1) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                    if (!obj->is(kNaturePed)) continue;
                    auto *pPed = static_cast<ShootableMovableMapObject *>(obj);
                    if (pPed->isAlive()) {
                        setStateTo(kStateDoorOpen);
                        found = true;
                        pPed->unblockPath();
                    }
                }
            }
            if (!found) {
                setStateTo(kStateDoorClosing);
            }
            break;
        }
        case kStateDoorClosed: {
            char offsetX = 0, offsetY = 0;
            char *pActiveOffset = nullptr;
            if (orientation_ == kStaticOrientationNS) {
                pActiveOffset = &offsetY;
            } else if (orientation_ == kStaticOrientationEW) {
                pActiveOffset = &offsetX;
            }
            assert(pActiveOffset != nullptr);
            *pActiveOffset = 1;
            for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                if (!obj->is(kNaturePed)) continue;
                auto *pPed = static_cast<ShootableMovableMapObject *>(obj);
                if (pPed->isAlive()) {
                    if (!found) { setStateTo(kStateDoorOpening); found = true; }
                    pPed->blockPathWith(this, false, x, y, z);
                }
            }
            *pActiveOffset = 0;
            for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                if (!obj->is(kNaturePed)) continue;
                auto *pPed = static_cast<ShootableMovableMapObject *>(obj);
                if (pPed->isAlive()) {
                    if (!found) { setStateTo(kStateDoorOpening); found = true; }
                    pPed->blockPathWith(this, false, x, y, z);
                }
            }
            break;
        }
        default:
            break;
    }
}

/*!
 * @copydoc MapObject::handleAnimationEnded()
 */
void Door::handleAnimationEnded() {
    if (animationPlayer_->isCurrentAnimation(closingAnim_)) {
        setStateTo(kStateDoorClosed);
    } else if (animationPlayer_->isCurrentAnimation(openingAnim_)) {
        setStateTo(kStateDoorOpen);
    }
}


/*!
 * @brief 
 * @param anId 
 * @param pMap 
 * @param baseAnim 
 */
LargeDoor::LargeDoor(uint16_t anId, Map *pMap, uint16_t baseAnim):
        Static(anId, pMap, smt_LargeDoor) {
    
    closedAnim_ = animationPlayer_->addAnimation(baseAnim);
    closingAnim_ = animationPlayer_->addAnimation(baseAnim + 2);
    openingAnim_ = animationPlayer_->addAnimation(baseAnim + 4);

    setStateTo(kStateDoorClosed);
}

/*!
 * Set the state of the static and react to the new state
 * @param newState The new state
 */
void LargeDoor::setStateTo(StateDoors newState) {
    // Original: the large door animation carries the `DOOR_2` sample
    // (`frames[..].+4` = original sample 27), requested while the door is
    // drawn, so an off-screen large door stays silent.
    bool changed = (newState != state_);
    state_ = newState;
    if (newState == kStateDoorOpen) {
        deactivateBlocking();
        // I set the closedAnim just to have an animation set as no frame
        // is drawn when the state is Open
        playAnimation(closedAnim_);
    } else if (newState == kStateDoorClosing) {
        activateBlocking();
        playAnimation(closingAnim_);
        if (changed && isVisibleOnScreen()) { g_SoundMgr.play(fs_eng::DOOR_2); }
    } else if (newState == kStateDoorOpening) {
        activateBlocking();
        playAnimation(openingAnim_);
        if (changed && isVisibleOnScreen()) { g_SoundMgr.play(fs_eng::DOOR_2); }
    } else if (newState == kStateDoorClosed) {
        activateBlocking();
        playAnimation(closedAnim_);
    }
}

void LargeDoor::draw(const Point2D &screenPos) {
   // When a large door is opened, we just don't draw it
    if (state_ != kStateDoorOpen) {
        animationPlayer_->draw(addOffs(screenPos), 0);
    }
}

void LargeDoor::doUpdateState([[maybe_unused]] uint32_t elapsed) {
    // TODO: there must be somewhere locked door
    Mission *pMission = g_missionCtrl.mission();
    int x = tileX();
    int y = tileY();
    int z = tileZ();
    char offsetX = 0, offsetY = 0;
    char *pActiveOffset = nullptr, *pFixedOffset = nullptr;
    bool found = false;
    std::vector<PedInstance *> found_peds;
    found_peds.reserve(256);
    std::vector<PedInstance *> found_peds_mid;
    found_peds_mid.reserve(256);
    char sign;
    bool terminatePath = false;

    switch(state_) {
        case kStateDoorOpen: {
            if (orientation_ == kStaticOrientationNS) {
                pActiveOffset = &offsetY;
                pFixedOffset = &offsetX;
            } else if (orientation_ == kStaticOrientationEW) {
                pActiveOffset = &offsetX;
                pFixedOffset = &offsetY;
            }
            assert(pActiveOffset != nullptr && pFixedOffset != nullptr);
            // Vehicles: tile coords use (x + offsetX, y + offsetY)
            *pFixedOffset = -1;
            for (*pActiveOffset = -2; *pActiveOffset < 3; (*pActiveOffset)++) {
                bool vehicleAtTile = false;
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                    if (obj->nature() != kNatureVehicle) continue;
                    auto *pVehicle = static_cast<ShootableMovableMapObject *>(obj);
                    setStateTo(kStateDoorOpen);
                    found = true;
                    vehicleAtTile = true;
                    pVehicle->unblockPath();
                    break;
                }
                if (!vehicleAtTile && !found) {
                    setStateTo(kStateDoorClosing);
                }
            }
            *pFixedOffset = 1;
            for (*pActiveOffset = -2; *pActiveOffset < 3; (*pActiveOffset)++) {
                bool vehicleAtTile = false;
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                    if (obj->nature() != kNatureVehicle) continue;
                    auto *pVehicle = static_cast<ShootableMovableMapObject *>(obj);
                    setStateTo(kStateDoorOpen);
                    found = true;
                    vehicleAtTile = true;
                    pVehicle->unblockPath();
                    break;
                }
                if (!vehicleAtTile && !found) {
                    setStateTo(kStateDoorClosing);
                }
            }
            // Peds: tile coords use (x + offsetY, y + offsetX) — axes are swapped vs vehicles
            *pFixedOffset = -1;
            for (*pActiveOffset = -1; *pActiveOffset <= 1; (*pActiveOffset)++) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetY, y + offsetX, z))) {
                    if (obj->nature() != kNaturePed) continue;
                    auto *pPed = static_cast<PedInstance *>(obj);
                    found_peds.push_back(pPed);
                    if (!found && pPed->hasAccessCard()) {
                        setStateTo(kStateDoorOpen);
                        found = true;
                    }
                }
            }
            *pFixedOffset = 1;
            for (*pActiveOffset = -1; *pActiveOffset <= 1; (*pActiveOffset)++) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetY, y + offsetX, z))) {
                    if (obj->nature() != kNaturePed) continue;
                    auto *pPed = static_cast<PedInstance *>(obj);
                    found_peds.push_back(pPed);
                    if (!found && pPed->hasAccessCard()) {
                        setStateTo(kStateDoorOpen);
                        found = true;
                    }
                }
            }
            *pFixedOffset = 0;
            for (*pActiveOffset = -1; *pActiveOffset <= 1; (*pActiveOffset)++) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetY, y + offsetX, z))) {
                    if (obj->nature() != kNaturePed) continue;
                    auto *pPed = static_cast<PedInstance *>(obj);
                    found_peds_mid.push_back(pPed);
                    if (!found && pPed->hasAccessCard()) {
                        setStateTo(kStateDoorOpen);
                        found = true;
                    }
                }
            }
            if (state_ == kStateDoorOpen) {
                for (PedInstance *foundPed : found_peds) {
                    foundPed->unblockPath();
                }
                for (PedInstance *foundPedMid : found_peds_mid) {
                    foundPedMid->unblockPath();
                }
            } else {
                {
                    int xadj = orientation_ == kStaticOrientationNS ? 1 : 0;
                    int yadj = orientation_ == kStaticOrientationEW ? 1 : 0;
                    for (PedInstance *pFoundPed : found_peds) {
                        pFoundPed->blockPathWith(this, true, x, y, z, xadj, yadj);
                    }
                }
                for (PedInstance *pFoundPedMid : found_peds_mid) {
                    DamageToInflict d;
                    d.dtype = kDmgTypeCollision;
                    d.d_owner = nullptr;
                    d.ddir = -1;
                    pFoundPedMid->handleHit(d);
                }
            }
            break;
        }
        case kStateDoorClosed: {
            if (orientation_ == kStaticOrientationNS) {
                pActiveOffset = &offsetY;
                pFixedOffset = &offsetX;
                sign = 1;
            } else if (orientation_ == kStaticOrientationEW) {
                pActiveOffset = &offsetX;
                pFixedOffset = &offsetY;
                sign = -1;
            }
            assert(pActiveOffset != nullptr && pFixedOffset != nullptr);
            *pFixedOffset = static_cast<char>(-1 * sign);
            *pActiveOffset = -2;
            for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                if (obj->nature() != kNatureVehicle) continue;
                auto *pVehicle = static_cast<ShootableMovableMapObject *>(obj);
                if (!found) { setStateTo(kStateDoorOpening); found = true; }
                pVehicle->blockPathWith(this);
                break;
            }
            *pFixedOffset = static_cast<char>(1 * sign);
            *pActiveOffset = 2;
            for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                if (obj->nature() != kNatureVehicle) continue;
                auto *pVehicle = static_cast<ShootableMovableMapObject *>(obj);
                if (!found) { setStateTo(kStateDoorOpening); found = true; }
                pVehicle->blockPathWith(this);
                break;
            }
            *pFixedOffset = -1;
            for (*pActiveOffset = -1; *pActiveOffset <= 1; (*pActiveOffset)++) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetY, y + offsetX, z))) {
                    if (obj->nature() != kNaturePed) continue;
                    auto *pPed = static_cast<PedInstance *>(obj);
                    found_peds.push_back(pPed);
                    if (!found && pPed->hasAccessCard()) {
                        setStateTo(kStateDoorOpening);
                        found = true;
                    }
                }
            }
            *pFixedOffset = 1;
            for (*pActiveOffset = -1; *pActiveOffset <= 1; (*pActiveOffset)++) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetY, y + offsetX, z))) {
                    if (obj->nature() != kNaturePed) continue;
                    auto *pPed = static_cast<PedInstance *>(obj);
                    found_peds.push_back(pPed);
                    if (!found && pPed->hasAccessCard()) {
                        setStateTo(kStateDoorOpening);
                        found = true;
                    }
                }
            }
            terminatePath = state_ != kStateDoorOpening;
            {
                int xadj = orientation_ == kStaticOrientationNS ? 1 : 0;
                int yadj = orientation_ == kStaticOrientationEW ? 1 : 0;
                for (PedInstance *pFoundPed : found_peds) {
                    pFoundPed->blockPathWith(this, terminatePath, x, y, z, xadj, yadj);
                }
            }
            break;
        }
        case kStateDoorOpening: {
            if (orientation_ == kStaticOrientationNS) {
                pActiveOffset = &offsetY;
                pFixedOffset = &offsetX;
                sign = 1;
            } else if (orientation_ == kStaticOrientationEW) {
                pActiveOffset = &offsetX;
                pFixedOffset = &offsetY;
                sign = -1;
            }
            assert(pActiveOffset != nullptr && pFixedOffset != nullptr);
            *pFixedOffset = static_cast<char>(-1 * sign);
            *pActiveOffset = -2;
            terminatePath = state_ != kStateDoorOpening;
            for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                if (obj->nature() != kNatureVehicle) continue;
                auto *pVehicle = static_cast<ShootableMovableMapObject *>(obj);
                pVehicle->blockPathWith(this);
                break;
            }
            *pFixedOffset = static_cast<char>(1 * sign);
            *pActiveOffset = 2;
            for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetX, y + offsetY, z))) {
                if (obj->nature() != kNatureVehicle) continue;
                auto *pVehicle = static_cast<ShootableMovableMapObject *>(obj);
                pVehicle->blockPathWith(this);
                break;
            }
            *pFixedOffset = -1;
            for (*pActiveOffset = -1; *pActiveOffset <= 1; (*pActiveOffset)++) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetY, y + offsetX, z))) {
                    if (obj->nature() != kNaturePed) continue;
                    auto *pPed = static_cast<PedInstance *>(obj);
                    found_peds.push_back(pPed);
                }
            }
            *pFixedOffset = 1;
            for (*pActiveOffset = -1; *pActiveOffset <= 1; (*pActiveOffset)++) {
                for (MapObject *obj : pMission->getObjectsAtTile(TilePoint(x + offsetY, y + offsetX, z))) {
                    if (obj->nature() != kNaturePed) continue;
                    auto *pPed = static_cast<PedInstance *>(obj);
                    found_peds.push_back(pPed);
                }
            }
            {
                int xadj = orientation_ == kStaticOrientationNS ? 1 : 0;
                int yadj = orientation_ == kStaticOrientationEW ? 1 : 0;
                for (PedInstance *pFoundPed : found_peds) {
                    pFoundPed->blockPathWith(this, terminatePath, x, y, z, xadj, yadj);
                }
            }
            break;
        }
        default:
            break;
    }
}
    
void LargeDoor::handleAnimationEnded() {
    if (animationPlayer_->isCurrentAnimation(closingAnim_)) {
        setStateTo(kStateDoorClosed);
    } else if (animationPlayer_->isCurrentAnimation(openingAnim_)) {
        setStateTo(kStateDoorOpen);
    }
}


/*!
 * @brief 
 * @param anId 
 * @param pMap 
 * @param baseAnim 
 */
Tree::Tree(uint16_t anId, Map *pMap, uint16_t baseAnim) :
        Static(anId, pMap, smt_Tree) {
    idleAnim_ = animationPlayer_->addAnimation(baseAnim);
    burningAnim_ = animationPlayer_->addAnimation(baseAnim + 1);
    burntAnim_ = animationPlayer_->addAnimation(baseAnim + 2, fs_eng::kAnimationModeSingle, 2, 10000);
    animationPlayer_->play(idleAnim_);
}

void Tree::draw(const Point2D &screenPos) {
    Point2D posWithOffs = addOffs(screenPos);
    animationPlayer_->draw(posWithOffs, 0);
}

void Tree::handleAnimationEnded() {
    if (animationPlayer_->isCurrentAnimation(burningAnim_)) {
        animationPlayer_->play(burntAnim_);
    }
}

/*!
 * Implementation for the Tree. Tree burns only when hit by laser of fire.
 * \param d Damage information
 */
void Tree::handleHit(DamageToInflict &d) {
    if (isAlive() &&
        (d.dtype == kDmgTypeLaser || d.dtype == kDmgTypeBurn || d.dtype == kDmgTypeExplosion)) {
        // Fixed affect_object damage, not the weapon's own value (inventory B3).
        decreaseHealth(objectHitDamage(d.dtype));
        if (isDead()) {
            animationPlayer_->play(burningAnim_);
            deactivateBlocking();
        }
    }
}

/*!
 * Constructor for the class
 * @param anId 
 * @param pMap 
 * @param state Initial state for the window
 * @param anim base animation. Other animations are always 2 after
 */
WindowObj::WindowObj(uint16_t anId, Map *pMap, StateWindows state, uint16_t anim):
        Static(anId, pMap, smt_Window) {
    // We don't need to retain the id of the open/close anim as we
    // never come back to them after we move to breaking/damage anim
    if (state == kStateWindowOpen) {
        playAnimation(animationPlayer_->addAnimation(anim + 2));
    } else if (state == kStateWindowClosed) {
        playAnimation(animationPlayer_->addAnimation(anim));
    }
    breakingAnim_ = animationPlayer_->addAnimation(anim + 4, fs_eng::kAnimationModeSingle, 6);
    damagedAnim_ = animationPlayer_->addAnimation(anim + 6);

    if (state == kStateWindowDamaged) {
        playAnimation(damagedAnim_);
    }
}

void WindowObj::handleAnimationEnded() {
    if (animationPlayer_->isCurrentAnimation(breakingAnim_)) {
        animationPlayer_->play(damagedAnim_);
    }
}

void WindowObj::draw(const Point2D &screenPos) {
    animationPlayer_->draw(addOffs(screenPos), 0);
}

/*!
 * @brief 
 * @param d 
 */
void WindowObj::handleHit(DamageToInflict &d) {
    if (isAlive() &&
        (d.dtype == kDmgTypeBullet || d.dtype == kDmgTypeExplosion)) {
        // Fixed affect_object damage, not the weapon's own value (inventory B3).
        decreaseHealth(objectHitDamage(d.dtype));
        if (isDead()) {
            deactivateBlocking();
            playAnimation(breakingAnim_);
            // Original: the window-break animation frames carry the
            // `GLASS_BREAKING` sample (`frames[..].+4` = original sample 7),
            // requested while the window is drawn - so only when on screen.
            if (isVisibleOnScreen()) {
                g_SoundMgr.play(fs_eng::GLASS_BREAKING);
            }
        }
    }
}

/*!
 * Constructor
 * @param anId 
 * @param pMap 
 * @param baseAnim 
 * @param aType 
 */
EtcObj::EtcObj(uint16_t anId, Map *pMap, uint16_t baseAnim, StaticType aType) :
        Static(anId, pMap, aType) {
    fs_eng::AnimationMode mode = aType == smt_Advertisement ?
            fs_eng::kAnimationModeLoop : fs_eng::kAnimationModeSingle;
    idleAnim_ = animationPlayer_->addAnimation(baseAnim, mode);
    animationPlayer_->play(idleAnim_);
}

void EtcObj::draw(const Point2D &screenPos) {
    animationPlayer_->draw(addOffs(screenPos), 0);
}

/*!
 * @brief Constructor of the class
 * @param anId 
 * @param pMap 
 * @param anim 
 */
NeonSign::NeonSign(uint16_t anId, Map *pMap, uint16_t anim, uint16_t currentFrame) : 
        Static(anId, pMap, smt_NeonSign) {
    uint16_t animation = animationPlayer_->addAnimation(anim, fs_eng::kAnimationModeLoop);
    animationPlayer_->play(animation, g_SpriteMgr.getFrameFromFrameIndx(currentFrame));
    deactivateBlocking();
    setSize(32, 1, 48);
}

void NeonSign::draw(const Point2D &screenPos) {
    animationPlayer_->draw(addOffs(screenPos), 0);
}

/*!
 * Constructor
 * @param anId 
 * @param pMap 
 * @param animationOffset offset to the base animation which is 1040. Should not be higher than 4
 */
Semaphore::Semaphore(uint16_t anId, Map *pMap, uint16_t animationOffset) :
        Static(anId, pMap, smt_Semaphore),
        elapsed_left_smaller_(0), elapsed_left_bigger_(0), up_down_(1),
        colorTimer_(700), animOffset_(animationOffset) {
    // regular animation
    playAnimation(animationPlayer_->addAnimation(1040));
}

void Semaphore::doUpdateState(uint32_t elapsed) {
    if (isDead()) {
        if (elapsed_left_bigger_ == 0)
            return;
        int chng = (elapsed + elapsed_left_smaller_) >> 1;
        elapsed_left_smaller_ = elapsed & 2;
        elapsed_left_bigger_ -= chng;
        if (elapsed_left_bigger_ < 0) {
            chng += elapsed_left_bigger_;
            elapsed_left_bigger_ = 0;
        }
        int z = pos_.tz * 128 + pos_.oz - chng;
        pos_.tz = z / 128;
        pos_.oz = z % 128;
        return;
    }

    int chng = (elapsed + elapsed_left_smaller_) >> 2;
    elapsed_left_smaller_ = elapsed & 4;
    if (chng) {
        int oz = pos_.oz + chng * up_down_;
        if (oz > 127) {
            oz = 127 - (oz & 0x7F);
            up_down_ -= 2;
        } else if (oz < 64) {
            oz = 64 + (64 - oz);
            up_down_ += 2;
        }
        pos_.oz = oz;
    }

    if (colorTimer_.update(elapsed)) {
        animOffset_++;
        if (animOffset_ >= kSemaphoreMaxColorAnim)
            animOffset_ = 0;
    }
}

/*!
 * Implementation for the Semaphore.
 * \param d Damage information
 */
void Semaphore::handleHit(DamageToInflict &d) {
    if (isAlive() &&
        (d.dtype == kDmgTypeLaser || d.dtype == kDmgTypeExplosion)) {
        // Fixed affect_object damage, not the weapon's own value (inventory B3).
        decreaseHealth(objectHitDamage(d.dtype));
        if (isDead()) {
            animOffset_ = kSemaphoreDamagedOffset;
            // When the semaphore is dead, it falls on the ground
            // In this case we use elapsed_left_bigger as the distance to the ground
            // to animate the falling of the semaphore
            elapsed_left_bigger_ = 0;
            TilePoint groundPoint = pos_;

            // look for the first tile below that is a ground
            while (groundPoint.tz >= 0) {
                groundPoint.tz--;
                if (pMap_->getTileAt(groundPoint)->isRoadMark()) {
                    elapsed_left_bigger_ = (pos_.tz - groundPoint.tz - 1) * 128 + pos_.oz;
                    break;
                }
            }
            
            
            deactivateBlocking();
        }
    }
}

void Semaphore::draw(const Point2D &screenPos) {
    animationPlayer_->draw(addOffs(screenPos), animOffset_);
}

AnimWindow::AnimWindow(uint16_t anId, Map *pMap, uint16_t anim) : Static(anId, pMap, smt_AnimatedWindow) {
    deactivateBlocking();
    //setFramesPerSec(4);
    animLigthOff_ = animationPlayer_->addAnimation(anim);
    animLigthSwitching_ = animationPlayer_->addAnimation(anim + 2);
    animPedAppears_ = animationPlayer_->addAnimation(anim + 4);
    animShowPed_ = animationPlayer_->addAnimation(anim + 6);
    animPedDisappears_ = animationPlayer_->addAnimation(anim + 8);
    animLightOn_ = animationPlayer_->addAnimation(anim);
}

void AnimWindow::draw(const Point2D &screenPos) {
    // When light is on, don't draw window
    // because lighted window is part of the map
    if (animationPlayer_->isCurrentAnimation(animLightOn_))
        return;

    animationPlayer_->draw(addOffs(screenPos), 0);
}

void AnimWindow::handleAnimationEnded() {
    if (animationPlayer_->isCurrentAnimation(animLigthOff_)) {
        // decide to start switching lights on
        // or continue being in dark
        if (fs_utl::Random::nextU(100) > 60) {
            playLightOffAnimation();
        } else {
            playLightSwitchingAnimation();
        }
    } else if (animationPlayer_->isCurrentAnimation(animLigthSwitching_)) {
        playLightOnAnimation();
    } else if (animationPlayer_->isCurrentAnimation(animPedAppears_)) {
        playShowPedAnimation();
    } else if (animationPlayer_->isCurrentAnimation(animShowPed_)) {
        // continue showing ped or hide it
        if (fs_utl::Random::nextU(100) > 50) {
            playShowPedAnimation();
        } else {
            animationPlayer_->play(animPedDisappears_);
        }
    } else if (animationPlayer_->isCurrentAnimation(animPedDisappears_)) {
        playLightOnAnimation();
    } else if (animationPlayer_->isCurrentAnimation(animLightOn_)) {
        // we will continue showing lightson or switch
        // lights off or show ped
        int rnd_v = fs_utl::Random::nextU(100);
        if (rnd_v > 80) {
            playLightOnAnimation();
        } else if (rnd_v > 60) {
            animationPlayer_->play(animPedAppears_);
        } else if (rnd_v > 10) {
            playLightOffAnimation();
        } else {
            playLightSwitchingAnimation();
        }
    }
}

}