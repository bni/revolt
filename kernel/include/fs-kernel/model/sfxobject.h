/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net> 
 *   Copyright (C) 2013, 2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#ifndef KERNEL_SFXOBJECT_H
#define KERNEL_SFXOBJECT_H

#include "fs-kernel/model/mapobject.h"
#include "fs-kernel/model/map.h"

namespace fs_knl {

class Mission;

/*!
 * SFXObject are elements that are small animations with a small lifetime.
 * Once the lifetime is reached, the object can be destroyed.
 *
 * An SFXObject can also run the original `move_effects` (0x1eb80) state
 * machine: `setEffectState()` stores the initial `e[0x19]` state and
 * `updateEffect()` is called once per simulation tick from
 * `Mission::handleTick`, dispatching through the same 53-state table. The
 * original `e[0x14]` tick timer, `e[0xa]` world flags and `e[0x1c]` owner
 * index are modelled; the animation is advanced by `animate_model` one frame
 * per call (`AnimationPlayer::step`).
 */
class SFXObject : public MapObject {
public:
    /*!
     * Type of SfxObject.
     */
    enum SfxType {
        sfxt_Unknown = 0,
        sfxt_BulletHit = 1,
        sfxt_FlamerFire = 2,
        sfxt_Smoke = 3,
        sfxt_Fire_LongSmoke = 4,
        sfxt_ExplosionFire = 5,
        sfxt_ExplosionBall = 6,
        sfxt_LargeFire = 7,
        sfxt_SelArrow = 8,
        sfxt_AgentFirst = 9,
        sfxt_AgentSecond = 10,
        sfxt_AgentThird = 11,
        sfxt_AgentFourth = 12
    };

    SFXObject(Map *pMap, SfxType type, bool drawable = true, uint32_t addShow = 0);
    virtual ~SFXObject() = default;

    //! Return true if object can be destroyed
    bool sfxLifeOver() { return sfx_life_over_; }
    //! Return the type of this SfxObject (see SFXObject::SfxType)
    SfxType sfxType() const { return type_; }
    //! Used to force the end of object
    void forceEndofLife() { sfx_life_over_ = true; }

    void draw(const Point2D &screenPos) override;

    void playMainAnimation() {
        animationPlayer_->play(animationId_);
    }

    /*!
     * Configure the original `move_effects` state machine.
     * @param state Initial `e[0x19]` state
     * @param timer Initial `e[0x14]` tick timer
     * @param e1c The `e[0x1c]` owner/target index (People index for effects that
     *            follow a thing)
     * @param e1a `e[0x1a]` heading (0..255)
     * @param e1b `e[0x1b]` pitch (0..255)
     */
    void setEffectState(uint8_t state, int16_t timer = 0, uint16_t e1c = 0,
                        uint8_t e1a = 0, uint8_t e1b = 0);

    //! Run one simulation tick of the effect state machine.
    void updateEffect(Mission *pMission, uint32_t elapsed);

    //! Set the object used as `d_owner` for this effect's `sprite_colide`
    //! damage (the bomb/car/weapon that spawned it).
    void setDamageOwner(ShootableMapObject *pOwner) { pDamageOwner_ = pOwner; }

    //! True when this object runs the `move_effects` state machine.
    bool hasEffectState() const { return hasEffectState_; }
    //! Current `e[0x19]` state.
    uint8_t effectState() const { return state_; }
    //! Current `e[0x14]` tick timer.
    int16_t effectTimer() const { return timer_; }
    //! Current `e[0xa]` world flags.
    uint8_t effectWorldFlags() const { return worldFlags_; }
    //! The `e[0x1c]` owner/target index.
    uint16_t effectOwner() const { return e1c_; }

protected:
    //! @copydoc MapObject::doUpdateState()
    void doUpdateState(uint32_t elapsed) override;
    //! @copydoc MapObject::handleAnimationEnded()
    void handleAnimationEnded() override;

    //! `animate_model` (0x29290): advance the animation one frame.
    void animateModel();
    //! Dispatch the current state through the `vtable_1eaa8` handlers.
    void dispatchEffectState(Mission *pMission);
    //! Spawn one `init_fireball` (state 0x29) ball at the given world point.
    void spawnFireball(Mission *pMission, int x, int y, int z);
    //! Spawn the ring of fire (`func_1f88c`, state 0x34) around the effect.
    void spawnRingOfFire(Mission *pMission);
    //! Switch the played animation to the given SfxType's animation id.
    void playEffectAnimation(SfxType type);
    //! End the effect (original `remove_model`).
    void removeEffect() { sfx_life_over_ = true; }

    //! World-space position helpers.
    int worldX() const { return pos_.tx * 256 + pos_.ox; }
    int worldY() const { return pos_.ty * 256 + pos_.oy; }
    int worldZ() const { return pos_.tz * 128 + pos_.oz; }
    void setWorld(int x, int y, int z);

    static uint16_t sfxIdCnt;
    /*! The type of SfxObject.*/
    SfxType type_;
    //! Animation to use for this SfxObject
    uint16_t animationId_;
    //! When true, SFXObject life is over and object can be destroyed
    bool sfx_life_over_;

    uint32_t elapsed_left_;

    //! True when the `move_effects` state machine drives this object.
    bool hasEffectState_ = false;
    //! Original `e[0x19]` state.
    uint8_t state_ = 0;
    //! Original `e[0x14]` tick timer.
    int16_t timer_ = 0;
    //! Original `e[0x1a]` heading.
    uint8_t e1a_ = 0;
    //! Original `e[0x1b]` pitch.
    uint8_t e1b_ = 0;
    //! Original `e[0x1c]` owner/target index.
    uint16_t e1c_ = 0;
    //! Original `e[0xa]` world flags.
    uint8_t worldFlags_ = 0;
    //! Set by `animateModel()` when a single-shot animation ended.
    bool animEnded_ = false;
    //! `d_owner` for the damage this effect deals.
    ShootableMapObject *pDamageOwner_ = nullptr;
};

}
#endif  //KERNEL_SFXOBJECT_H
