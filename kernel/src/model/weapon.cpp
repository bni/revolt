/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2011  Mark <mentor66@users.sourceforge.net>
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

#include "fs-kernel/model/weapon.h"

#include "fs-engine/appcontext.h"
#include "fs-engine/gfx/animationmanager.h"
#include "fs-engine/sound/soundmanager.h"
#include "fs-utils/log/log.h"
#include "fs-kernel/model/ped.h"
#include "fs-kernel/mgr/missionmanager.h"
#include "fs-kernel/model/shot.h"

namespace fs_knl {

uint16_t WeaponInstance::weaponIdCnt = 0;

// Port-side EnergyShield ammo drain interval (the original EnergyShield is not
// a firing weapon; the former FreeSynd `auto.fire_rate` is removed).
const uint32_t WeaponInstance::kEnergyShieldAmmoIntervalMs = 75;

// Extracted original weapon_weights (0x5a7b4), index = raw weapon type 0..19.
// The raw type is the port WeaponType + 1, so `originalWeight` offsets by one.
const int Weapon::kOriginalWeights[20] = {
    0, 100, 20, 3000, 90, 150, 3000, 2500, 3500, 100, 30,
    50, 500, 10, 10, 10, 20, 100, 100, 100
};

// Extracted original weapons_time_in_use (0x5a7xx), index = raw weapon type.
const int Weapon::kTimeInUse[20] = {
    0, 2, 2, 2, 2, 2, 2, 2, 3, 2, 0,
    0, 0, 0, 0, 0, 0, 2, 2, 2
};

// Extracted original weapon_max_ammo (0x5a73a), index = port WeaponType. This
// is the `weapons` table `ammo - 1`, i.e. the capacity minus one (D4).
const int Weapon::kWeaponMaxAmmo[15] = {
    0,    // Unknown
    12,   // Pistol
    2,    // GaussGun
    11,   // Shotgun
    49,   // Uzi
    499,  // Minigun
    4,    // Laser
    999,  // Flamer
    29,   // LongRange
    19,   // Scanner
    0,    // MediKit
    199,  // TimeBomb
    0,    // AccessCard
    199,  // EnergyShield
    50,   // Persuadatron
};

// Extracted original fatal_weapon ratings (0x5a686), index = port WeaponType.
// The original table is indexed by raw weapon type, which is the port type + 1.
const int Weapon::kDangerRatings[15] = {
    0,  // Unknown
    1,  // Pistol
    9,  // GaussGun
    2,  // Shotgun
    3,  // Uzi
    8,  // Minigun
    1,  // Laser
    7,  // Flamer
    5,  // LongRange
    0,  // Scanner
    0,  // MediKit
    0,  // TimeBomb
    0,  // AccessCard
    0,  // EnergyShield
    0,  // Persuadatron
};

Weapon::WeaponType Weapon::fromOriginalType(uint8_t originalType) {
    // Original `thing[0x19]` weapon type codes (the CP `CPGetWeaponType` and the
    // player `choose_best_weapon_or_same` packet 0x16 use the same values).
    switch (originalType) {
        case 0x01: return Persuadatron;
        case 0x02: return Pistol;
        case 0x03: return GaussGun;
        case 0x04: return Shotgun;
        case 0x05: return Uzi;
        case 0x06: return Minigun;
        case 0x07: return Laser;
        case 0x08: return Flamer;
        case 0x09: return LongRange;
        case 0x0A: return Scanner;
        case 0x0B: return MediKit;
        case 0x0C: return TimeBomb;
        case 0x0D: return AccessCard;
        case 0x11: return EnergyShield;
        default: return Unknown;
    }
}

uint8_t Weapon::toOriginalType(WeaponType type) {
    switch (type) {
        case Persuadatron:  return 0x01;
        case Pistol:        return 0x02;
        case GaussGun:      return 0x03;
        case Shotgun:       return 0x04;
        case Uzi:           return 0x05;
        case Minigun:       return 0x06;
        case Laser:         return 0x07;
        case Flamer:        return 0x08;
        case LongRange:     return 0x09;
        case Scanner:       return 0x0A;
        case MediKit:       return 0x0B;
        case TimeBomb:      return 0x0C;
        case AccessCard:    return 0x0D;
        case EnergyShield:  return 0x11;
        default:            return 0x00;
    }
}

Weapon::Weapon(WeaponType w_type)
{
    type_ = w_type;
    submittedToSearch_ = false;

    switch(w_type) {
        case Pistol:
            idx_ = Pistol_Anim;
            sample_ = fs_eng::PISTOL;
            dmg_type_ = kDmgTypeBullet;
            shot_property_ = wspt_Pistol;
            impactAnims_.groundHit = SFXObject::sfxt_BulletHit;
            impactAnims_.objectHit = SFXObject::sfxt_BulletHit;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case Minigun:
            idx_ = Minigun_Anim;
            sample_ = fs_eng::MINIGUN;
            dmg_type_ = kDmgTypeBullet;
            shot_property_ = wspt_Minigun;
            impactAnims_.groundHit = SFXObject::sfxt_BulletHit;
            impactAnims_.objectHit = SFXObject::sfxt_BulletHit;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case Flamer:
            idx_ = Flamer_Anim;
            sample_ = fs_eng::FLAME;
            dmg_type_ = kDmgTypeBurn;
            shot_property_ = wspt_Flamer;
            impactAnims_.groundHit = SFXObject::sfxt_FlamerFire;
            impactAnims_.objectHit = SFXObject::sfxt_FlamerFire;
            impactAnims_.trace_anim = SFXObject::sfxt_FlamerFire;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case LongRange:
            idx_ = LongRange_Anim;
            sample_ = fs_eng::LONGRANGE;
            dmg_type_ = kDmgTypeBullet;
            shot_property_ = wspt_LongRange;
            impactAnims_.groundHit = SFXObject::sfxt_BulletHit;
            impactAnims_.objectHit = SFXObject::sfxt_BulletHit;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case EnergyShield:
            idx_ = EnergyShield_Anim;
            sample_ = fs_eng::NO_SOUND;
            dmg_type_ = kDmgTypeNone;
            shot_property_ = wspt_EnergyShield;
            impactAnims_.groundHit = SFXObject::sfxt_Unknown;
            impactAnims_.objectHit = SFXObject::sfxt_Unknown;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case Uzi:
            idx_ = Uzi_Anim;
            sample_ = fs_eng::UZI;
            dmg_type_ = kDmgTypeBullet;
            shot_property_ = wspt_Uzi;
            impactAnims_.groundHit = SFXObject::sfxt_BulletHit;
            impactAnims_.objectHit = SFXObject::sfxt_BulletHit;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case Laser:
            idx_ = Laser_Anim;
            sample_ = fs_eng::LASER;
            dmg_type_ = kDmgTypeLaser;
            shot_property_ = wspt_Laser;
            impactAnims_.groundHit = SFXObject::sfxt_Fire_LongSmoke;
            impactAnims_.objectHit = SFXObject::sfxt_Unknown;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case GaussGun:
            idx_ = Gauss_Anim;
            sample_ = fs_eng::GAUSSGUN;
            dmg_type_ = kDmgTypeExplosion;
            shot_property_ = wspt_GaussGun;
            impactAnims_.groundHit = SFXObject::sfxt_ExplosionFire;
            impactAnims_.objectHit = SFXObject::sfxt_ExplosionBall;
            impactAnims_.trace_anim = SFXObject::sfxt_Smoke;
            impactAnims_.rd_anim = SFXObject::sfxt_LargeFire;
            break;
        case Shotgun:
            idx_ = Shotgun_Anim;
            sample_ = fs_eng::SHOTGUN;
            dmg_type_ = kDmgTypeBullet;
            shot_property_ = wspt_Shotgun;
            impactAnims_.groundHit = SFXObject::sfxt_BulletHit;
            impactAnims_.objectHit = SFXObject::sfxt_BulletHit;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case MediKit:
            idx_ = Unarmed_Anim;
            sample_ = fs_eng::NO_SOUND;
            dmg_type_ = kDmgTypeNone;
            shot_property_ = wspt_MediKit;
            impactAnims_.groundHit = SFXObject::sfxt_Unknown;
            impactAnims_.objectHit = SFXObject::sfxt_Unknown;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case Scanner:
            idx_ = Unarmed_Anim;
            sample_ = fs_eng::NO_SOUND;
            dmg_type_ = kDmgTypeNone;
            shot_property_ = wspt_Scanner;
            impactAnims_.groundHit = SFXObject::sfxt_Unknown;
            impactAnims_.objectHit = SFXObject::sfxt_Unknown;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case AccessCard:
            idx_ = Unarmed_Anim;
            sample_ = fs_eng::NO_SOUND;
            dmg_type_ = kDmgTypeNone;
            shot_property_ = wspt_AccessCard;
            impactAnims_.groundHit = SFXObject::sfxt_Unknown;
            impactAnims_.objectHit = SFXObject::sfxt_Unknown;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        case TimeBomb:
            idx_ = Unarmed_Anim;
            sample_ = fs_eng::EXPLOSION;
            dmg_type_ = kDmgTypeExplosion;
            shot_property_ = wspt_TimeBomb;
            impactAnims_.groundHit = SFXObject::sfxt_ExplosionFire;
            impactAnims_.objectHit = SFXObject::sfxt_ExplosionBall;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_ExplosionFire;
            break;
        case Persuadatron:
            idx_ = Unarmed_Anim;
            sample_ = fs_eng::PERSUADE;
            dmg_type_ = kDmgTypePersuasion;
            shot_property_ = wspt_Persuadatron;
            impactAnims_.groundHit = SFXObject::sfxt_Unknown;
            impactAnims_.objectHit = SFXObject::sfxt_Unknown;
            impactAnims_.trace_anim = SFXObject::sfxt_Unknown;
            impactAnims_.rd_anim = SFXObject::sfxt_Unknown;
            break;
        default:
#if _DEBUG
            printf("unknown weapon loaded(%i), NULL passed", w_type);
#endif
            break;
    }

    // initialize the numeric/presentation fields from the embedded table
    initFromDefinition();
}

namespace {
/*!
 * @brief Embedded weapon definition, replacing FreeSynd's `data/ref/weapons.dat`.
 *
 * The original weapon definition is the `weapons` table at 0x57bf4 in
 * MAIN.EXE (name index, cost, ammo-1, ammo price, range) plus the per-type
 * tables (`data_5a6c2`, `data_5a6ea`, `weapons_time_in_use`, `weapon_weights`).
 * Since MAIN.EXE is not shipped, the values are embedded here. The fields the
 * original table does not carry (FreeSynd combat tuning) are kept only where
 * the port still consumes them and are marked as such; the dead FreeSynd
 * fields (handling, shot accuracy, weight and the unused `dmg_per_shot`) have
 * been removed. `shotAngle` and `impactsPerAmmo` are port-side encodings of the
 * original per-type `move_weapons` handlers (the number of projectiles and the
 * non-ped spread) and are tracked under inventory C10.
 *
 * Fields: nameKey, smallIcon, bigIcon, cost, ammoCapacity, ammoCost, range
 * (data_5a6c2), ammoPerShot, explosionDelayMs, reloadTimeMs, rangeDmg,
 * shotAngle, shotSpeed, impactsPerAmmo, anim.
 */
struct WeaponDefinition {
    const char *nameKey;
    int smallIcon, bigIcon;
    int cost;
    int ammoCapacity;
    int ammoCost;
    int range;
    int ammoPerShot;
    int explosionDelay;
    int reloadTime;
    int rangeDmg;
    //! Port-side spread (degrees) used only for non-ped shooters; the original
    //! ped path uses the shooter's `get_person_perception` deviation (C10).
    double shotAngle;
    int shotSpeed;
    //! Port-side projectiles per shot, encoding the original per-type
    //! `move_weapons`/`create_ammo_effect` counts (shotgun 7, minigun 5, ...).
    int impactsPerAmmo;
    int anim;
};

// Index = Weapon::WeaponType. Cost/ammo/price/range are the original values
// (Flamer fixed to the original 1500/512, D1).
const WeaponDefinition kWeaponDefinitions[] = {
    /*Unknown*/        {nullptr,                    0,  0,     0,    0,   0,    0,  0,     0,    0,   0,   0.0,     0,  0,   0},
    /*Pistol*/         {"WEAPON_PISTOL",          15, 65,     0,   13,   0, 1280,  1,     0,  600,   0,   5.0,     0,  1, 368},
    /*GaussGun*/       {"WEAPON_GAUSS_GUN",       16, 66, 50000,    3,15000, 5120,  1,     0, 1500, 512,   5.0,  6000, 10, 369},
    /*Shotgun*/        {"WEAPON_SHOTGUN",         17, 67,   250,   12,   2, 1024,  1,     0,  200,   0,  45.0,     0,  7, 370},
    /*Uzi*/            {"WEAPON_UZI",             18, 68,   750,   50,   2, 1792,  1,     0,  100,   0,  20.0,     0,  1, 371},
    /*Minigun*/        {"WEAPON_MINI_GUN",        19, 69, 10000,  500,  10, 2816,  5,     0,   75,   0,  15.0,     0,  5, 372},
    /*Laser*/          {"WEAPON_LASER",           20, 70, 35000,    5,2000, 4096,  1,     0,  200, 512,   5.0,     0,  1, 373},
    /*Flamer*/         {"WEAPON_FLAMER",          21, 71,  1500, 1000,   1,  512, 10,     0,   50,   0,   2.0,  1000,  1, 374},
    /*LongRange*/      {"WEAPON_LONG_RANGE",      22, 72,  1000,   30,   2, 6144,  1,     0,  400,   0,   1.0,     0,  1, 375},
    /*Scanner*/        {"WEAPON_SCANNER",         23, 73,   500,    0,   0, 4096,  0,     0,    0,   0,   0.0,     0,  0, 376},
    /*MediKit*/        {"WEAPON_MEDIKIT",         24, 74,   500,    1,   1,  256,  1,     0,    1,   0,   0.0,     0,  0, 377},
    // explosionDelay is unused for the TimeBomb: initFromDefinition() derives
    // the fuse from `weapon_max_ammo[0x0c]` (199 simulation ticks).
    /*TimeBomb*/       {"WEAPON_TIME_BOMB",       25, 75, 25000,    0,7500, 1000,  0,     0,  800, 512,   0.0,     0,  0, 378},
    /*AccessCard*/     {"WEAPON_ACCESS_CARD",     26, 76,  1000,    0,   0,  256,  0,     0,    1,   0,   0.0,     0,  0, 379},
    /*EnergyShield*/   {"WEAPON_ENERGY_SHIELD",   28, 78,  8000,  200,  15,  768,  1,     0,    0,   0,   0.0,     0,  1, 381},
    // Original data_5a6c2[1] = 0x100 = 256 (the Persuadatron is original
    // weapon code 0x01). FreeSynd used 100.
    /*Persuadatron*/   {"WEAPON_PERSUADERTRON",   14, 64,  5000,    0,   0,  256,  0,     0,   25,   0,   0.0,     0,  0, 367},
};
}  // namespace

void Weapon::initFromDefinition() {
    const WeaponDefinition &d = kWeaponDefinitions[type_];
    name_ = d.nameKey != nullptr ? g_Ctx.getMessage(d.nameKey) : "";
    small_icon_ = d.smallIcon;
    big_icon_ = d.bigIcon;
    cost_ = d.cost;
    ammoCapacity_ = d.ammoCapacity;
    ammo_cost_ = d.ammoCost;
    range_ = d.range;
    ammo_per_shot_ = d.ammoPerShot;
    // Original Time Bomb (func_3b301, vtable_3a920[12]): the fuse is the
    // `weapon_max_ammo[0x0c]` value (199) counted down once per simulation
    // tick, re-armed every tick while the bomb is still held. The old
    // hard-coded 15000 ms was ~154 ticks and ~25% too short.
    if (type_ == TimeBomb) {
        explosionDelay_ = static_cast<uint32_t>(kWeaponMaxAmmo[TimeBomb])
            * Mission::kSimulationTickMs;
    } else {
        explosionDelay_ = static_cast<uint32_t>(d.explosionDelay);
    }
    reloadTime_ = d.reloadTime;
    range_dmg_ = d.rangeDmg;
    shot_angle_ = d.shotAngle;
    shot_speed_ = d.shotSpeed;
    impactsPerAmmo_ = d.impactsPerAmmo;
    anim_ = d.anim;
}

int Weapon::calculateReloadingCost(int remaingAmmo) {
    return (ammoCapacity_ - remaingAmmo) * ammo_cost_;
}

/*!
 * Creates a new instance of Weapon instance for the given weapon class.
 * \param pWeaponClass Class of weapon
 * \param Current amount of ammo. If value is -1, ammo is full
 * \return an instance of WeaponInstance
 */
WeaponInstance *WeaponInstance::createInstance(Weapon *pWeaponClass, int remainingAmmo) {
    return new WeaponInstance(pWeaponClass, weaponIdCnt++, nullptr, remainingAmmo);
}

WeaponInstance::WeaponInstance(Weapon * pWeaponClass, uint16_t anId, Map *pMap, int remainingAmmo) :
        ShootableMapObject(anId, pMap, kNatureWeapon),
        bombSoundTimer(pWeaponClass->reloadTime()), bombExplosionTimer(pWeaponClass->explosionDelay()),
        flamerTimer_(180), shieldTimer_(kEnergyShieldAmmoIntervalMs) {
    pWeaponClass_ = pWeaponClass;
    ammo_remaining_ = remainingAmmo == -1 ? pWeaponClass->ammoCapacity() : remainingAmmo;
    pOwner_ = nullptr;
    activated_ = false;
    if (pWeaponClass->getType() == Weapon::TimeBomb
        || pWeaponClass->getType() == Weapon::Flamer) {
        setSize(32, 32, 32);
    }
    health_ = 1;
    start_health_ = 1;
    pFlamerShot_ = nullptr;

    onGroundAnim_ = animationPlayer_->addAnimation(
                                        pWeaponClass_->onGroundAnimationId(),
                                        fs_eng::kAnimationModeLoop);
}

bool WeaponInstance::shotVolume(int &halfX, int &halfY, int &zHeight) const {
    // Original `bullet_try_colide` type 4 (weapon) only blocks for level
    // subtype 0x0C, which the port maps to the TimeBomb (the level-file codes
    // are one above the port enum). All other ground weapons let shots pass.
    if (pWeaponClass_->getType() != Weapon::TimeBomb) {
        return false;
    }
    halfX = halfY = 0x40;
    zHeight = 0x100;
    return true;
}

/*!
 * Scanner is not selectable
 * @return 
 */
bool WeaponInstance::isSelectable() {
    return pWeaponClass_->getType() != Weapon::Scanner;
}

void WeaponInstance::doUpdateState(uint32_t elapsed) {
    if (isInstanceOf(Weapon::TimeBomb) && activated_) {
        if (bombSoundTimer.update(elapsed)) {
            g_SoundMgr.play(fs_eng::TIMEBOMB);
        }

        if (bombExplosionTimer.update(elapsed)) {
            DamageToInflict dmg;
            fire(g_missionCtrl.mission(), dmg, elapsed);
        }
    } else if (isInstanceOf(Weapon::EnergyShield) && activated_) {
        if (consumeAmmoForEnergyShield(elapsed)) {
            // no more ammo
            deactivate();
        }
    }
}

/*!
 * Consumes EnergyShield ammo at `kEnergyShieldAmmoIntervalMs` per shot.
 * At most one shot's worth of ammo is consumed per call.
 * \param elapsed uint32_t Time elapsed since last call, in milliseconds.
 * \return bool True if there is no more ammo left.
 */
bool WeaponInstance::consumeAmmoForEnergyShield(uint32_t elapsed) {
    if (shieldTimer_.update(elapsed) && ammo_remaining_ > 0) {
        ammo_remaining_ -= pWeaponClass_->ammoPerShot();
        if (ammo_remaining_ < 0) {
            ammo_remaining_ = 0;
        }
    }
    return ammo_remaining_ == 0;
}

void WeaponInstance::draw(const Point2D &screenPos) {
    animationPlayer_->draw(addOffs(screenPos), 0);
}

/*!
 * Plays the sound associated with that weapon.
 */
void WeaponInstance::playSound() {
    // Original move_weapons (0x3a970) plays the report through
    // play_distance_sample (0x10360) with the weapon thing: the owner's
    // ownership/view test decides whether it is heard. A weapon with no owner
    // (e.g. a bomb on the ground) keeps the plain playback.
    if (pOwner_ != nullptr) {
        pOwner_->playDistanceSample(pWeaponClass_->getSound());
    } else {
        g_SoundMgr.play(pWeaponClass_->getSound());
    }
}

void WeaponInstance::activate() {
    activated_ = true;
    if (isInstanceOf(Weapon::EnergyShield) && pOwner_ != nullptr) {
        shieldTimer_.reset();
        playSound();
    }
}

void WeaponInstance::deactivate() {
    activated_ = false;
}

/*!
 * Use weapon and decrease ammo.
 * This method is used only for shooting weapons and Medikit.
 * \param pMission Mission data
 * \param dmg Information on the damage to perform
 * \param elapsed Time since last frame
 */
void WeaponInstance::fire(Mission *pMission, DamageToInflict &dmg, uint32_t elapsed) {
    bool updateStats = true;
    if (isInstanceOf(Weapon::MediKit)) {
        dmg.d_owner->resetHealth();
        updateStats = false;
    } else if (isInstanceOf(Weapon::GaussGun)) {
        pMission->addProjectileShot(std::make_unique<GaussGunShot>(dmg));
    } else if (isInstanceOf(Weapon::Flamer)) {
        // when targeting a point with the flamer, the point of impact
        // circles around the target.
        // We use the weapon's direction field to store a logical direction
        // which will give the current moving point of impact
        switch(direction()) {
        case 0:
            dmg.aimedLocW.y += 160;
            break;
        case 1:
            dmg.aimedLocW.x += 96;
            dmg.aimedLocW.y += 96;
            break;
        case 2:
            dmg.aimedLocW.x += 160;
            break;
        case 3:
            dmg.aimedLocW.x += 96;
            dmg.aimedLocW.y -= 96;
            break;
        case 4:
            dmg.aimedLocW.y -= 160;
            break;
        case 5:
            dmg.aimedLocW.x -= 96;
            dmg.aimedLocW.y -= 96;
            break;
        case 6:
            dmg.aimedLocW.x -= 160;
            break;
        case 7:
            dmg.aimedLocW.x -= 96;
            dmg.aimedLocW.y += 96;
            break;
        }

        pMission->addProjectileShot(std::make_unique<FlamerShot>(pMission, dmg));

        // Change direction for next time
        if (flamerTimer_.update(elapsed)) {
            setDirection((direction() + 1) % 8);
        }
    }  else if (isInstanceOf(Weapon::TimeBomb)) {
        updateStats = false;
        setDrawable(false);
        health_ = 0;
        deactivate();
        Explosion::createExplosion(pMission, this, pWeaponClass_->rangeDmg());
    } else {
        // For other weapons, damage are done immediatly because projectile speed
        // is too high to draw them
        InstantImpactShot shot(dmg);
        shot.inflictDamage(pMission);
    }

    int ammoUsed = pWeaponClass_->ammoPerShot();
    ammo_remaining_ -= ammoUsed;
    if (ammo_remaining_ < 0) {
        ammo_remaining_ = 0;
    }

    if (updateStats) {
        if (pOwner_ && pOwner_->isOurAgent()) {
            pMission->stats()->incrShots(1);
        }
    }
}

void WeaponInstance::handleHit(DamageToInflict & d)
{
    if (health_ <= 0) {
        return;
    }

    // When a bomb is hit, it explodes
    if (isInstanceOf(Weapon::TimeBomb)) {
        if (d.dtype == kDmgTypeLaser || d.dtype == kDmgTypeBullet || d.dtype == kDmgTypeExplosion) {
            // we pass the given DamageToInflict just for the compiler
            // as it is not used by the fire method for a Bomb
            // same for elapsed
            fire(g_missionCtrl.mission(), d, 0);
        }
        return;
    }

    // Any combat damage destroys a weapon on the ground; persuasion does not.
    if (d.dtype & (kDmgTypeBullet | kDmgTypeLaser | kDmgTypeBurn | kDmgTypeExplosion | kDmgTypeCollision)) {
        setHealth(-1);
    }
}
}