/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2013, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-kernel/model/sfxobject.h"

#include <cmath>

#include "fs-utils/log/log.h"
#include "fs-utils/misc/random.h"
#include "fs-engine/gfx/animationmanager.h"
#include "fs-kernel/model/mission.h"
#include "fs-kernel/model/movement.h"
#include "fs-kernel/model/trig.h"

namespace fs_knl {
uint16_t SFXObject::sfxIdCnt = 0;

/*!
 * Constructor of the class.
 * \param pMap a pointer to the map
 * \param type Type of SfxObject (see SFXObject::SfxTypeEnum)
 * \param drawable True means the object will be drawn by default
 * \param addShow Used for fire animation to add randomized time to animation
 */
SFXObject::SFXObject(Map *pMap, SfxType type, bool drawable, uint32_t addShow) : 
        MapObject(sfxIdCnt++, pMap, kNatureUndefined), type_(type), sfx_life_over_(false), elapsed_left_(0) {
    setDrawable(drawable);
    
    switch(type) {
        case sfxt_Unknown:
            FSERR(Log::k_FLG_UI, "SFXObject", "SFXObject", ("Sfx object of type Unknown created"));
            sfx_life_over_ = true;
            break;
        case sfxt_BulletHit:
            animationId_ = animationPlayer_->addAnimation(382);
            break;
        case sfxt_FlamerFire:
            animationId_ = animationPlayer_->addAnimation(383, fs_eng::kAnimationModeLoop, 12);
            break;
        case sfxt_Smoke:
            animationId_ = animationPlayer_->addAnimation(244);
            break;
        case sfxt_Fire_LongSmoke:
            // point of impact for laser
            animationId_ = animationPlayer_->addAnimation(389);
            break;
        case sfxt_ExplosionFire:
            animationId_ = animationPlayer_->addAnimation(390, fs_eng::kAnimationModeSingle, 6);
            break;
        case sfxt_ExplosionBall:
            animationId_ = animationPlayer_->addAnimation(391, fs_eng::kAnimationModeSingle, 6);
            break;
        case sfxt_LargeFire:
            animationId_ = animationPlayer_->addAnimation(243, fs_eng::kAnimationModeLoop, 8, 3000 + addShow);
            break;
        case sfxt_SelArrow:
            animationId_ = animationPlayer_->addAnimation(601, fs_eng::kAnimationModeSingle, 6);
            break;
        case sfxt_AgentFirst:
            animationId_ = animationPlayer_->addAnimation(1951, fs_eng::kAnimationModeLoop, 4);
            break;
        case sfxt_AgentSecond:
            animationId_ = animationPlayer_->addAnimation(1952, fs_eng::kAnimationModeLoop, 4);
            break;
        case sfxt_AgentThird:
            animationId_ = animationPlayer_->addAnimation(1953, fs_eng::kAnimationModeLoop, 4);
            break;
        case sfxt_AgentFourth:
            animationId_ = animationPlayer_->addAnimation(1954, fs_eng::kAnimationModeLoop, 4);
            break;
    }
}

void SFXObject::draw(const Point2D &screenPos) {
    animationPlayer_->draw(addOffs(screenPos), 0);
}

void SFXObject::doUpdateState(uint32_t elapsed) {
    if (type_ == sfxt_ExplosionBall) {
        int z = pos_.tz * 128 + pos_.oz;
        // 250 per sec
        z += (elapsed + elapsed_left_) >> 2;
        elapsed_left_ = elapsed &3;
        if (z > (pMap_->maxTz() - 1) * 128)
            z = (pMap_->maxTz() - 1) * 128;
        pos_.tz = z / 128;
        pos_.oz = z % 128;
    }
}

void SFXObject::handleAnimationEnded() {
    sfx_life_over_ = true;
}

void SFXObject::setEffectState(uint8_t state, int16_t timer, uint16_t e1c,
        uint8_t e1a, uint8_t e1b) {
    hasEffectState_ = true;
    state_ = state;
    timer_ = timer;
    e1c_ = e1c;
    e1a_ = e1a;
    e1b_ = e1b;
}

void SFXObject::updateEffect(Mission *pMission, uint32_t elapsed) {
    if (!hasEffectState_) {
        // Legacy animation-driven effect (a projectile trace, the selection
        // arrow, the agent markers).
        animate(elapsed);
        return;
    }
    animEnded_ = false;
    dispatchEffectState(pMission);
}

void SFXObject::animateModel() {
    if (animationPlayer_->step()) {
        animEnded_ = true;
    }
}

void SFXObject::playEffectAnimation(SfxType) {
    // Original `jump_1fb10`: the handler's desired animation index switches the
    // effect's `e[0x10]` frame cursor to `starts_ani[index]` only when the
    // animation **changes** (`e[0x12] != index`). The effect is already built
    // with (and playing) its animation, so this must not restart the frame:
    // a handler that waits for `animate_model` to reach the end (e.g. state
    // 0xe/`func_1eecb`) would otherwise loop forever and spawn ten fireballs
    // every tick.
    if (animationPlayer_->currentAnimationId() != animationId_) {
        animationPlayer_->play(animationId_);
    }
}

void SFXObject::setWorld(int x, int y, int z) {
    // Wind drift and `goto_angle` can push a cursor off the map; keep the tile
    // coordinates non-negative and below the map top (the original
    // `move_mapwho` clamps the packed coordinate the same way).
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    const int maxZ = (pMap_->maxTz() - 1) * 128 + 127;
    if (z < 0) z = 0;
    if (z > maxZ) z = maxZ;
    pos_.tx = x / 256;
    pos_.ty = y / 256;
    pos_.tz = z / 128;
    pos_.ox = x % 256;
    pos_.oy = y % 256;
    pos_.oz = z % 128;
}

void SFXObject::spawnFireball(Mission *pMission, int x, int y, int z) {
    // `init_fireball` (0x1ea30) creates an effect with state 0x29 (41).
    auto ball = std::make_unique<SFXObject>(pMission->map(), sfxt_ExplosionBall);
    ball->setWorld(x, y, z);
    ball->setDamageOwner(pDamageOwner_);
    ball->setEffectState(41);
    pMission->addSfxObject(std::move(ball));
}

void SFXObject::spawnRingOfFire(Mission *pMission) {
    // Port of `func_1f88c` (state 0x34): a fixed ring of 4/8/16 elements at
    // radii 0x9c/0x138/0x1d4 (plus up to 32 optional outer ones). The inner
    // elements are state 0xd (they emit the ten `init_fireball` balls on their
    // next tick); the outer ones are state 0x10.
    WorldPoint base;
    base.x = worldX();
    base.y = worldY();
    base.z = worldZ() + 4;
    if (base.z > (pMission->map()->maxTz() - 1) * 128) {
        base.z = (pMission->map()->maxTz() - 1) * 128;
    }
    WorldPoint origin = base;
    origin.z -= 4;

    auto spawnElement = [&](int radius, double angle, uint8_t state) {
        WorldPoint p;
        p.x = base.x + (int)(radius * cos(angle));
        p.y = base.y + (int)(radius * sin(angle));
        p.z = base.z;
        if (pMission->checkBlockedByTile(origin, &p, true, 0x400) == 32) {
            return;
        }
        auto flame = std::make_unique<SFXObject>(pMission->map(), sfxt_ExplosionFire);
        flame->setPosition(p);
        flame->setDamageOwner(pDamageOwner_);
        flame->setEffectState(state);
        pMission->addSfxObject(std::move(flame));
    };

    static const struct { int count; int radius; uint8_t state; } rings[] = {
        {4, 0x9c, 13},
        {8, 0x138, 16},
        {16, 0x1d4, 16},
    };
    for (const auto &ring : rings) {
        for (int j = 0; j < ring.count; ++j) {
            spawnElement(ring.radius, 2.0 * fs_utl::kPI * j / ring.count, ring.state);
        }
    }
    for (int j = 0; j < 0x20; ++j) {
        if (fs_utl::Random::nextU(7) == 0) {
            spawnElement(0x1d4, 2.0 * fs_utl::kPI * j / 0x20, 16);
        }
    }
}

void SFXObject::dispatchEffectState(Mission *pMission) {
    WorldPoint cursor;
    cursor.x = worldX();
    cursor.y = worldY();
    cursor.z = worldZ();

    switch (state_) {
        case 0:
            break;
        // 1..6: `func_1ebe5`, idle animation only.
        case 1: case 2: case 3: case 4: case 5: case 6:
            animateModel();
            break;
        // 7: `func_1ebf0`, the fire/explosion start. Sets the 0x28+random(10)
        // timer, then falls through to the state-8 per-tick damage box.
        case 7: {
            int extra = static_cast<int>(fs_utl::Random::nextU(7));
            for (int i = 0; i < extra; ++i) {
                animateModel();
            }
            timer_ = static_cast<int16_t>(0x28 + fs_utl::Random::nextU(10));
            state_ = 8;
            [[fallthrough]];
        }
        // 8: `func_1ecbc`, burn/explosion box each tick for the timer.
        case 8: {
            --timer_;
            if (timer_ < 0) {
                state_ = 9;
            }
            animateModel();
            pMission->spriteColide(pDamageOwner_, kDmgTypeExplosion, cursor.x, cursor.y,
                                   cursor.z, 0x100, 0x100, 0x200);
            break;
        }
        case 9:
            removeEffect();
            break;
        // 10: `func_1ed0d`, wide sweep then the ring-flame animation.
        case 10: {
            pMission->spriteColide(pDamageOwner_, kDmgTypeExplosion, cursor.x, cursor.y,
                                   cursor.z, 0x280, 0x280, 0x200);
            playEffectAnimation(sfxt_ExplosionFire);
            state_ = 11;
            break;
        }
        // 11: `func_1edb7`, two fireballs then remove on animation end.
        case 11: {
            spawnFireball(pMission, cursor.x - 0x80 + static_cast<int>(fs_utl::Random::nextU(0x100)),
                          cursor.y - 0x80 + static_cast<int>(fs_utl::Random::nextU(0x100)),
                          cursor.z + 0x80);
            spawnFireball(pMission, cursor.x - 0x80 + static_cast<int>(fs_utl::Random::nextU(0x100)),
                          cursor.y - 0x80 + static_cast<int>(fs_utl::Random::nextU(0x100)),
                          cursor.z + 0x80);
            animateModel();
            if (animEnded_) state_ = 12;
            break;
        }
        case 12:
            removeEffect();
            break;
        // 13: `func_1ee2f`, inner ring sweep then the fireball burst.
        case 13: {
            pMission->spriteColide(pDamageOwner_, kDmgTypeExplosion, cursor.x, cursor.y,
                                   cursor.z, 0x180, 0x180, 0x200);
            state_ = 14;
            break;
        }
        // 14: `func_1eecb`, ten fireballs then remove on animation end.
        case 14: {
            for (int i = 0; i < 10; ++i) {
                spawnFireball(pMission, cursor.x - 0x80 + static_cast<int>(fs_utl::Random::nextU(0x100)),
                              cursor.y - 0x80 + static_cast<int>(fs_utl::Random::nextU(0x100)),
                              cursor.z + 0x80);
            }
            playEffectAnimation(sfxt_ExplosionFire);
            animateModel();
            if (animEnded_) state_ = 15;
            break;
        }
        case 15:
            removeEffect();
            break;
        // 16: `func_1ef51`, outer ring sweep + ring-flame animation.
        case 16: {
            pMission->spriteColide(pDamageOwner_, kDmgTypeExplosion, cursor.x, cursor.y,
                                   cursor.z, 0x180, 0x180, 0x200);
            playEffectAnimation(sfxt_ExplosionFire);
            state_ = 17;
            break;
        }
        // 17: `func_1efa9`, remove on animation end.
        case 17: {
            animateModel();
            if (animEnded_) state_ = 18;
            break;
        }
        case 18:
            removeEffect();
            break;
        // 19..28: unused no-op slots in the original vtable.
        case 19: case 20: case 21: case 22: case 23: case 24: case 25:
        case 26: case 27: case 28:
            break;
        // 29: `func_1efc3`, bullet impact: animation + world flag, then march.
        case 29: {
            worldFlags_ |= 0x1;
            playEffectAnimation(sfxt_BulletHit);
            state_ = 30;
            [[fallthrough]];
        }
        // 30: `func_1f034`. The port resolves instant shots at fire time, so
        // this effect is the already-arrived impact: one bullet box, no march.
        case 30: {
            pMission->spriteColide(pDamageOwner_, kDmgTypeBullet, cursor.x, cursor.y,
                                   cursor.z, 0x80, 0x80, 0x100);
            worldFlags_ &= ~0x1;
            state_ = 31;
            break;
        }
        // 31: `func_1f473`, remove on animation end.
        case 31: {
            animateModel();
            if (animEnded_) removeEffect();
            break;
        }
        // 32: `func_1f1c9`, flamer impact animation.
        case 32: {
            playEffectAnimation(sfxt_FlamerFire);
            state_ = 33;
            break;
        }
        // 33: `func_1f1dc`, four burn sub-steps per tick for the timer.
        case 33: {
            for (int i = 0; i < 4; ++i) {
                movement::gotoAngle(cursor, 0x26 + static_cast<int>(fs_utl::Random::nextU(0xb)),
                          static_cast<uint8_t>(e1a_));
                cursor.x += pMission->windDx();
                cursor.y += pMission->windDy();
                pMission->spriteColide(pDamageOwner_, kDmgTypeBurn, cursor.x, cursor.y,
                                       cursor.z, 0x40, 0x40, 0x40);
            }
            --timer_;
            if (timer_ <= 0) state_ = 34;
            break;
        }
        // 34: `func_1f2b8`, remove on animation end.
        case 34: {
            animateModel();
            if (animEnded_) removeEffect();
            break;
        }
        case 35: case 36: case 37:
            break;
        // 38: `func_1f2d8`, laser impact start.
        case 38: {
            worldFlags_ |= 0x1;
            state_ = 39;
            [[fallthrough]];
        }
        // 39: `func_1f341`, laser box + smoke animation.
        case 39: {
            pMission->spriteColide(pDamageOwner_, kDmgTypeLaser, cursor.x, cursor.y,
                                   cursor.z, 0x80, 0x80, 0x200);
            playEffectAnimation(sfxt_Fire_LongSmoke);
            worldFlags_ &= ~0x1;
            state_ = 40;
            break;
        }
        // 40: `func_1f473`, remove on animation end.
        case 40: {
            animateModel();
            if (animEnded_) removeEffect();
            break;
        }
        // 41: `func_1f48a`, fireball start.
        case 41: {
            playEffectAnimation(sfxt_ExplosionBall);
            timer_ = 0;
            state_ = 42;
            break;
        }
        // 42: `func_1f4a0`, wind drift, small box, rise and animate every other
        // tick.
        case 42: {
            cursor.x += pMission->windDx();
            cursor.y += pMission->windDy();
            pMission->spriteColide(pDamageOwner_, kDmgTypeExplosion, cursor.x, cursor.y,
                                   cursor.z, 0x40, 0x40, 0x40);
            cursor.z += 0x30;
            ++timer_;
            if (timer_ == 2) {
                animateModel();
                if (animEnded_) removeEffect();
                timer_ = 0;
            }
            break;
        }
        case 43: case 44:
            break;
        // 45: `func_1f539`, guided missile. The port has no guided missile
        // effect, so advance directly to the fire cluster.
        case 45:
            state_ = 46;
            break;
        // 46: `func_1f65e`, sixteen state-7 fires in a circle, then state 10.
        case 46: {
            for (int i = 0; i < 16; ++i) {
                int ang = static_cast<int>(fs_utl::Random::nextU(0x100));
                int r = static_cast<int>(fs_utl::Random::nextU(0x1b8));
                int fx = cursor.x + ((trig::sin8(static_cast<uint8_t>(ang)) * r) >> 8);
                int fy = cursor.y + ((trig::cos8(static_cast<uint8_t>(ang)) * r) >> 8);
                auto fire = std::make_unique<SFXObject>(pMission->map(), sfxt_LargeFire, true,
                                                        100 * fs_utl::Random::nextU(16));
                fire->setWorld(fx, fy, cursor.z);
                fire->setDamageOwner(pDamageOwner_);
                fire->setEffectState(7, 0, e1c_);
                pMission->addSfxObject(std::move(fire));
            }
            worldFlags_ &= ~0x1;
            state_ = 10;
            break;
        }
        // 47: `func_1f754`, smoke animation.
        case 47: {
            playEffectAnimation(sfxt_Smoke);
            state_ = 48;
            break;
        }
        // 48: `func_1f763`, drift + animate, then world flag on end.
        case 48: {
            movement::gotoAngle(cursor, 0x64 + static_cast<int>(fs_utl::Random::nextU(0x1e)),
                      static_cast<uint8_t>(e1a_ + 0x80));
            cursor.x += pMission->windDx();
            cursor.y += pMission->windDy();
            animateModel();
            if (animEnded_) {
                worldFlags_ |= 0x1;
                state_ = 49;
            }
            break;
        }
        case 49:
            removeEffect();
            break;
        // 50: `func_1f7d9`, explosive round box, then remove.
        case 50: {
            pMission->spriteColide(pDamageOwner_, kDmgTypeExplosion, cursor.x, cursor.y,
                                   cursor.z, 0x100, 0x100, 0x100);
            state_ = 51;
            break;
        }
        case 51:
            removeEffect();
            break;
        // 52: `func_1f88c`, ring of fire; spawns the ring and removes itself.
        case 52: {
            spawnRingOfFire(pMission);
            removeEffect();
            break;
        }
        default:
            removeEffect();
            break;
    }

    setWorld(cursor.x, cursor.y, cursor.z);
}

}