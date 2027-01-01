/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2027  Björn Nilsson <bnilsson@me.com>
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
#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/model/weapon.h"
#include "fs-engine/appcontext.h"

#include "testcase.h"

TEST_CASE( "WeaponInstance", "[kernel][weapon]" ) {
    fs_eng::AppContext appCtx;
    fs_knl::Weapon energyClass(fs_knl::Weapon::EnergyShield);

    // Embedded original table: energy shield ammoPerShot=1, ammo.nb=200
    REQUIRE( energyClass.ammoPerShot() == 1 );

    SECTION( "consumeAmmoForEnergyShield" ) {
        SECTION( "Should not consume ammo before the ammo interval is elapsed" ) {
            fs_knl::WeaponInstance shield(&energyClass, 0, nullptr);

            REQUIRE_FALSE( shield.consumeAmmoForEnergyShield(50) );

            REQUIRE( shield.ammoRemaining() == 200 );
        }

        SECTION( "Should consume one shot of ammo once the ammo interval is elapsed" ) {
            fs_knl::WeaponInstance shield(&energyClass, 0, nullptr);

            shield.consumeAmmoForEnergyShield(50);
            REQUIRE_FALSE( shield.consumeAmmoForEnergyShield(30) );

            REQUIRE( shield.ammoRemaining() == 199 );
        }

        SECTION( "Should consume at most one shot of ammo per call, however large elapsed is" ) {
            fs_knl::WeaponInstance shield(&energyClass, 0, nullptr);

            REQUIRE_FALSE( shield.consumeAmmoForEnergyShield(1000) );

            REQUIRE( shield.ammoRemaining() == 199 );
        }

        SECTION( "Should return true once ammo is depleted" ) {
            fs_knl::WeaponInstance shield(&energyClass, 0, nullptr, 1);

            REQUIRE( shield.consumeAmmoForEnergyShield(80) );

            REQUIRE( shield.ammoRemaining() == 0 );
        }

        SECTION( "Should keep returning true and not go negative once ammo is depleted" ) {
            fs_knl::WeaponInstance shield(&energyClass, 0, nullptr, 1);
            shield.consumeAmmoForEnergyShield(80);

            REQUIRE( shield.consumeAmmoForEnergyShield(80) );

            REQUIRE( shield.ammoRemaining() == 0 );
        }
    }
}

TEST_CASE( "WeaponInstance::handleHit", "[kernel][weapon]" ) {
    fs_eng::AppContext appCtx;
    fs_knl::Weapon pistolClass(fs_knl::Weapon::Pistol);

    SECTION( "combat damage destroys a weapon on the ground" ) {
        fs_knl::WeaponInstance pistol(&pistolClass, 0, nullptr);
        REQUIRE( pistol.health() > 0 );

        fs_knl::DamageToInflict dmg;
        dmg.dtype = fs_knl::kDmgTypeBullet;
        dmg.d_owner = nullptr;
        dmg.pWeapon = nullptr;

        pistol.handleHit(dmg);
        REQUIRE( pistol.health() <= 0 );
    }

    SECTION( "persuasion does not destroy a weapon on the ground" ) {
        fs_knl::WeaponInstance pistol(&pistolClass, 0, nullptr);

        fs_knl::DamageToInflict dmg;
        dmg.dtype = fs_knl::kDmgTypePersuasion;
        dmg.d_owner = nullptr;
        dmg.pWeapon = nullptr;

        pistol.handleHit(dmg);
        REQUIRE( pistol.health() > 0 );
    }
}

/*!
 * @brief D5 / D1: the weapon definition is the embedded original table. The
 * `range` field is the original data_5a6c2 (0x5a6c2, indexed by the original
 * sub-type = port type + 1) used for shooting and detection; it is not the
 * `weapons` table's display value (the Minigun's is 0x900 = 2304 there, while
 * the functional range is 0xb00 = 2816).
 */
TEST_CASE( "Weapon range follows the original data_5a6c2 table", "[kernel][weapon]" ) {
    fs_eng::AppContext appCtx;

    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Pistol).range() == 0x500 );      // 1280
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::GaussGun).range() == 0x1400 );   // 5120
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Shotgun).range() == 0x400 );     // 1024
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Uzi).range() == 0x700 );         // 1792
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Minigun).range() == 0xb00 );     // 2816 not 2304
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Laser).range() == 0x1000 );      // 4096
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::LongRange).range() == 0x1800 );  // 6144
    // D1: the Flamer is now the original 0x200 (512) and cost 1500, not
    // FreeSynd's 1152 / 1000.
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Flamer).range() == 512 );
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Flamer).cost() == 1500 );
    // R1: the Persuadatron is original weapon code 0x01, so its range is
    // data_5a6c2[1] = 0x100 = 256, not FreeSynd's 100.
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Persuadatron).range() == 0x100 );
}

/*!
 * @brief D4: the port's ammo capacity is the original `weapons` table
 * (0x57bf4) `ammo` field, and `weapon_max_ammo` (0x5a73a, 20 words, indexed by
 * the runtime type) is the same value minus one. For every ammo-using weapon
 * `ammoCapacity() == originalMaxAmmo() + 1`.
 */
TEST_CASE( "Weapon ammo capacity follows the original tables", "[kernel][weapon]" ) {
    fs_eng::AppContext appCtx;

    struct Expected { fs_knl::Weapon::WeaponType type; int capacity; int maxAmmo; };
    const Expected expected[] = {
        {fs_knl::Weapon::Pistol,       13,   12},
        {fs_knl::Weapon::GaussGun,      3,    2},
        {fs_knl::Weapon::Shotgun,      12,   11},
        {fs_knl::Weapon::Uzi,          50,   49},
        {fs_knl::Weapon::Minigun,     500,  499},
        {fs_knl::Weapon::Laser,         5,    4},
        {fs_knl::Weapon::Flamer,     1000,  999},
        {fs_knl::Weapon::LongRange,    30,   29},
        {fs_knl::Weapon::EnergyShield, 200, 199},
    };

    for (const Expected &e : expected) {
        fs_knl::Weapon w(e.type);
        REQUIRE( w.ammoCapacity() == e.capacity );
        REQUIRE( w.originalMaxAmmo() == e.maxAmmo );
        REQUIRE( w.ammoCapacity() == w.originalMaxAmmo() + 1 );
    }
}

/*!
 * @brief D3: `weapon_weights` (0x5a7b4) is indexed by the raw weapon type,
 * i.e. port `WeaponType + 1`. A light load (pistol + shotgun = 20 + 90) must
 * stay well under the `+1000` base of `get_person_speed`, otherwise an agent
 * with no Legs mod is wrongly overloaded and walks at the floor speed.
 */
TEST_CASE( "Weapon weights follow the original weapon_weights table", "[kernel][weapon]" ) {
    fs_eng::AppContext appCtx;

    struct Expected { fs_knl::Weapon::WeaponType type; int weight; };
    const Expected expected[] = {
        {fs_knl::Weapon::Pistol,        20},
        {fs_knl::Weapon::GaussGun,    3000},
        {fs_knl::Weapon::Shotgun,       90},
        {fs_knl::Weapon::Uzi,          150},
        {fs_knl::Weapon::Minigun,     3000},
        {fs_knl::Weapon::Laser,       2500},
        {fs_knl::Weapon::Flamer,      3500},
        {fs_knl::Weapon::LongRange,    100},
        {fs_knl::Weapon::Scanner,       30},
        {fs_knl::Weapon::MediKit,       50},
        {fs_knl::Weapon::TimeBomb,     500},
        {fs_knl::Weapon::AccessCard,    10},
        {fs_knl::Weapon::EnergyShield,  10},
        {fs_knl::Weapon::Persuadatron,  10},
    };

    for (const Expected &e : expected) {
        fs_knl::Weapon w(e.type);
        REQUIRE( w.originalWeight() == e.weight );
    }

    // The reported bug: 1 pistol + 1 shotgun must not overload the agent.
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Pistol).originalWeight()
        + fs_knl::Weapon(fs_knl::Weapon::Shotgun).originalWeight() < 1000 );
}

/*!
 * @brief The Shotgun handler func_3ac03 (vtable_3a920[4]) loops
 * `create_ammo_effect` with esi = -3..3, i.e. seven pellets, not six. The
 * Minigun handler func_3add0 loops esi = 0..4, i.e. five impacts.
 */
TEST_CASE( "Shotgun fires seven pellets, minigun five", "[kernel][weapon]" ) {
    fs_eng::AppContext appCtx;

    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Shotgun).impactsPerAmmo() == 7 );
    REQUIRE( fs_knl::Weapon(fs_knl::Weapon::Minigun).impactsPerAmmo() == 5 );
}

/*!
 * @brief The Time Bomb handler func_3b301 counts down weapon_max_ammo[0x0c]
 * (199) once per simulation tick, re-armed every tick while held. The fuse
 * must therefore be 199 ticks (~19.3 s) and not the old hard-coded 15000 ms.
 */
TEST_CASE( "Time Bomb fuse is the original tick count", "[kernel][weapon]" ) {
    fs_eng::AppContext appCtx;
    fs_knl::Weapon bomb(fs_knl::Weapon::TimeBomb);

    REQUIRE( bomb.originalMaxAmmo() == 199 );
    REQUIRE( bomb.explosionDelay()
        == static_cast<uint32_t>(bomb.originalMaxAmmo())
            * fs_knl::Mission::kSimulationTickMs );
    REQUIRE( bomb.explosionDelay() > 15000 );
}
