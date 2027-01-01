/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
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
#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/model/weaponholder.h"
#include "fs-engine/appcontext.h"

#include "testcase.h"



TEST_CASE( "Weapon holder", "[kernel][weaponholder]" ) {
    fs_eng::AppContext appCtx;
    fs_knl::WeaponHolder holder;
    fs_knl::Weapon scannerClass(fs_knl::Weapon::Scanner);
    fs_knl::Weapon energyClass(fs_knl::Weapon::EnergyShield);
    fs_knl::Weapon pistolClass(fs_knl::Weapon::Pistol);
    fs_knl::WeaponInstance scanner(&scannerClass, 0, nullptr);
    fs_knl::WeaponInstance energy(&energyClass, 1, nullptr);
    fs_knl::WeaponInstance pistol1(&pistolClass, 2, nullptr);
    fs_knl::WeaponInstance pistol2(&pistolClass, 3, nullptr, 0);
    fs_knl::WeaponInstance pistol3(&pistolClass, 4, nullptr);

    SECTION( "Add and remove weapons") {
        REQUIRE( holder.numWeapons() == 0);
        REQUIRE_FALSE( holder.isAnyWeaponSelected() );

        holder.addWeapon(&pistol1);
        REQUIRE( holder.numWeapons() == 1 );

        holder.addWeapon(&energy);
        REQUIRE( holder.numWeapons() == 2 );

        // Adding the same object is not possible
        holder.addWeapon(&energy);
        REQUIRE( holder.numWeapons() == 2 );

        holder.removeWeapon(&pistol1);
        REQUIRE( holder.numWeapons() == 1 );

        holder.removeWeaponAtIndex(0);
        REQUIRE( holder.numWeapons() == 0 );
    }

    SECTION( "has weapons") {
        REQUIRE_FALSE( holder.hasWeapon(fs_knl::Weapon::Scanner) );

        holder.addWeapon(&pistol1);
        REQUIRE_FALSE( holder.hasWeapon(fs_knl::Weapon::Scanner) );

        holder.addWeapon(&scanner);
        REQUIRE( holder.hasWeapon(fs_knl::Weapon::Scanner) );
    }

    SECTION( "Select weapon") {
        holder.addWeapon(&pistol1);
        holder.addWeapon(&energy);
        holder.addWeapon(&scanner);
        holder.addWeapon(&pistol2);

        SECTION( "Should select by index") {
            holder.selectWeapon(1);
            REQUIRE( holder.isAnyWeaponSelected() );
            REQUIRE( holder.isWeaponSelected(&energy) );
            REQUIRE (holder.selectedWeapon() == &energy );
        }

        SECTION( "Should select by instance") {
            holder.selectWeapon(&pistol2);
            REQUIRE( holder.isWeaponSelected(&pistol2) );
            REQUIRE ( holder.deselectWeapon() == &pistol2 );
            REQUIRE_FALSE ( holder.isAnyWeaponSelected() );
        }

        SECTION( "Should not select non selectable weapon") {
            holder.selectWeapon(&scanner);
            REQUIRE_FALSE( holder.isWeaponSelected(&scanner) );
        }

        SECTION( "Should select Energy by criteria of Medikit or shield") {
            holder.selectMedikitOrShield(fs_knl::Weapon::EnergyShield);
            REQUIRE( holder.isWeaponSelected(&energy) );
        }

        SECTION( "Should select loaded gun by criteria of ammo") {
            holder.selectShootingWeaponWithAmmo();
            REQUIRE( holder.isWeaponSelected(&pistol1) );
        }

        SECTION( "Should replace an empty gun by a loaded one") {
            holder.selectWeapon(&pistol2);
            holder.selectShootingWeaponWithAmmoIfEmptyHanded();
            REQUIRE( holder.isWeaponSelected(&pistol1) );
        }

        SECTION( "Should select a loaded gun when nothing is selected") {
            holder.selectShootingWeaponWithAmmoIfEmptyHanded();
            REQUIRE( holder.isWeaponSelected(&pistol1) );
        }

        SECTION( "Should keep a selected weapon that does not shoot") {
            holder.selectWeapon(&energy);
            holder.selectShootingWeaponWithAmmoIfEmptyHanded();
            REQUIRE( holder.isWeaponSelected(&energy) );
        }

        SECTION( "Should select loaded gun by criteria of same type") {
            holder.selectShootingWeaponWithSameTypeFirst(&pistol3);
            REQUIRE( holder.isWeaponSelected(&pistol1) );
        }
    }

    SECTION( "Select same type only") {
        fs_knl::Weapon medikitClass(fs_knl::Weapon::MediKit);
        fs_knl::Weapon laserClass(fs_knl::Weapon::Laser);
        fs_knl::WeaponInstance medikit(&medikitClass, 1, nullptr);
        fs_knl::WeaponInstance laser(&laserClass, 1, nullptr);
        holder.addWeapon(&medikit);

        // Original func_25f53 / choose_best_weapon_or_same: a weapon of the
        // leader's type is wielded when the ped holds one.
        holder.selectWeaponOfSameType(&medikit);
        REQUIRE( holder.isWeaponSelected(&medikit) );

        // No weapon of the reference type: nothing is wielded (no fallback).
        holder.deselectWeapon();
        holder.selectWeaponOfSameType(&laser);
        REQUIRE_FALSE( holder.isAnyWeaponSelected() );
    }

    SECTION( "Remove weapon") {
        holder.addWeapon(&pistol1);
        holder.addWeapon(&energy); 
        holder.addWeapon(&pistol2);
        holder.addWeapon(&scanner);

        SECTION( "Remove selection should leave no selection") {
            holder.selectWeapon(&energy);
            holder.removeWeapon(&energy);
            REQUIRE_FALSE ( holder.isAnyWeaponSelected() );
        }

        SECTION( "Remove weapon should not select new weapon when selection was already empty") {
            holder.removeWeapon(&energy);
            REQUIRE_FALSE ( holder.isAnyWeaponSelected() );
        }

        SECTION( "Remove weapon before selected weapon should not change selection") {
            holder.selectWeapon(&pistol2);
            holder.removeWeapon(&energy);
            REQUIRE ( holder.isWeaponSelected(&pistol2) );
        }

        SECTION( "Remove weapon after selected weapon should not change selection") {
            holder.selectWeapon(&pistol2);
            holder.removeWeapon(&scanner);
            REQUIRE ( holder.isWeaponSelected(&pistol2) );
        }
    }

    SECTION( "Should use the original choose_best_weapon ranking and ranges") {
        // The original choose_best_weapon ranks are Uzi (7) > Pistol (4) >
        // Gauss (1), with pick ranges 1792 / 1280 / 5120.
        fs_knl::Weapon gaussClass(fs_knl::Weapon::GaussGun);
        fs_knl::Weapon uziClass(fs_knl::Weapon::Uzi);
        fs_knl::WeaponInstance gauss(&gaussClass, 10, nullptr);
        fs_knl::WeaponInstance uzi(&uziClass, 11, nullptr);

        holder.addWeapon(&gauss);
        holder.addWeapon(&uzi);
        holder.addWeapon(&pistol1);

        // Within range of all three, the highest ranked weapon wins.
        REQUIRE( holder.selectBestShootingWeaponForDistance(1000) == &uzi );
        // Beyond the Uzi (1792) and pistol (1280), only the Gauss gun reaches.
        REQUIRE( holder.selectBestShootingWeaponForDistance(3000) == &gauss );
    }

    SECTION( "Auto-draw uses the original choose_best_weapon preference") {
        // Auto-draw (selectShootingWeaponWithAmmo) must use choose_best_weapon,
        // not the removed FreeSynd rank. The Shotgun and the LongRange tie at
        // preference 5, so the later weapon in the inventory wins (the original
        // `choose_best_weapon` sets its preference when `best <= preference`).
        fs_knl::Weapon shotgunClass(fs_knl::Weapon::Shotgun);
        fs_knl::Weapon longRangeClass(fs_knl::Weapon::LongRange);
        fs_knl::WeaponInstance shotgun(&shotgunClass, 30, nullptr);
        fs_knl::WeaponInstance longRange(&longRangeClass, 31, nullptr);

        // LongRange first, Shotgun last: the tie goes to the Shotgun.
        holder.addWeapon(&longRange);
        holder.addWeapon(&shotgun);
        holder.selectShootingWeaponWithAmmo();
        REQUIRE( holder.selectedWeapon() == &shotgun );

        // A higher preference still wins regardless of order: the Uzi (7)
        // beats the Shotgun (5).
        holder.deselectWeapon();
        fs_knl::Weapon uziClass(fs_knl::Weapon::Uzi);
        fs_knl::WeaponInstance uzi(&uziClass, 32, nullptr);
        holder.addWeapon(&uzi);
        holder.selectShootingWeaponWithAmmo();
        REQUIRE( holder.selectedWeapon() == &uzi );
    }

    SECTION( "Detection range follows data_5a6c2") {
        // The embedded original table carries data_5a6c2: the Minigun's
        // detection/shot range is 0xb00 (2816), not the `weapons` table's
        // display value 2304.
        fs_knl::Weapon minigunClass(fs_knl::Weapon::Minigun);
        fs_knl::WeaponInstance minigun(&minigunClass, 20, nullptr);
        holder.addWeapon(&minigun);

        REQUIRE( minigunClass.range() == 2816 );
        REQUIRE( holder.bestShootingWeaponRange() == 2816 );

        // The Minigun has the highest choose_best_weapon preference (8), so it
        // stays the best weapon even next to a Uzi (7) and a Gauss (1).
        fs_knl::Weapon uziClass(fs_knl::Weapon::Uzi);
        fs_knl::Weapon gaussClass(fs_knl::Weapon::GaussGun);
        fs_knl::WeaponInstance uzi(&uziClass, 21, nullptr);
        fs_knl::WeaponInstance gauss(&gaussClass, 22, nullptr);
        holder.addWeapon(&uzi);
        holder.addWeapon(&gauss);
        REQUIRE( holder.bestShootingWeaponRange() == 2816 );

        // Without the Minigun, the Uzi's data_5a6c2 entry (0x700 = 1792) is the
        // detection range.
        holder.removeWeapon(&minigun);
        REQUIRE( holder.bestShootingWeaponRange() == 1792 );
    }
}