/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#include "fs-kernel/ia/behaviour.h"
#include "fs-kernel/ia/actions.h"
#include "testcase.h"

namespace {

/*! Test-only behaviour component that records what it receives.*/
class SpyBehaviourComponent : public fs_knl::BehaviourComponent {
public:
    //! Total time the component has been executed
    uint32_t timeExecuted = 0;
    //! Number of hit events received
    int nbHits = 0;
    //! The shooter named by the last hit event
    fs_knl::ShootableMapObject *pLastShooter = nullptr;

    void execute(const fs_knl::Behaviour::BehaviourParam &param) override {
        timeExecuted += param.elapsed;
    }

    void handleBehaviourEvent(const fs_knl::Behaviour::BehaviourEvent &event) override {
        if (event.evtType == fs_knl::Behaviour::kBehvEvtHit) {
            nbHits++;
            pLastShooter = static_cast<fs_knl::ShootableMapObject *>(event.pCtxt);
        }
    }
};

}  // namespace

TEST_CASE( "Mission scenario", "[kernel][scenario]" ) {
    MissionScenario scenario;

    SECTION( "a hit event names the shooter") {
        fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        fs_knl::PedInstance *pGuard = scenario.addPed(fs_knl::PedInstance::kPedTypeGuard, 10, 5);
        SpyBehaviourComponent *pSpy = new SpyBehaviourComponent();
        pGuard->behaviour().addComponent(pSpy);

        scenario.hit(pGuard, pAgent);

        REQUIRE( pSpy->nbHits == 1 );
        REQUIRE( pSpy->pLastShooter == pAgent );
    }

    SECTION( "a hit damages the target as a shot from the shooter's weapon") {
        fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        fs_knl::PedInstance *pProtectedAgent = scenario.addPlayerAgent(6, 5);
        pProtectedAgent->addMod(scenario.mod(fs_knl::Mod::MOD_CHEST, fs_knl::Mod::MOD_V3));
        // A civilian shooter: it never engages on its own, so the only damage
        // applied is the two direct hits below (an armed guard would fire at the
        // agents during the recoil when the shot box lands nearby).
        fs_knl::PedInstance *pShooter = scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 10, 5);
        scenario.giveWeapon(pShooter, fs_knl::Weapon::Pistol);
        REQUIRE( pAgent->health() == 16 );

        // A pistol shot pushes the agent back
        scenario.hit(pAgent, pShooter);
        scenario.hit(pProtectedAgent, pShooter);
        scenario.advance(scenario.kTickDuration);
        REQUIRE( pAgent->isHitByBullet() );

        // then inflicts one point, which a Chest V3 may absorb entirely
        scenario.advance(2000);
        REQUIRE( pAgent->health() == 15 );
        REQUIRE( pProtectedAgent->health() >= 15 );
        REQUIRE( pProtectedAgent->health() <= 16 );
        REQUIRE( pAgent->isState(fs_knl::kPedActionStateStanding) );
    }

    SECTION( "a lethal hit kills the target, who drops its weapon") {
        fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        fs_knl::PedInstance *pGuard = scenario.addPed(fs_knl::PedInstance::kPedTypeGuard, 10, 5);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Uzi);
        pGuard->setStartHealth(1, true);

        scenario.hit(pGuard, pAgent);
        scenario.advance(2000);

        REQUIRE( pGuard->isDead() );
        REQUIRE( pGuard->numWeapons() == 0 );
        REQUIRE( scenario.mission().numWeaponsOnGround() == 1 );
    }

    SECTION( "an explosion that kills a chest-protected agent drops its weapons and falls") {
        // A blast with Chest V2 costs 8 HP: an agent at 8 HP dies. The original
        // runs HIT_BY_EXPLOSION -> FLY_BACK -> DYING, so after the knockback the
        // corpse must play the dying (fall) animation. It used to keep the
        // hit/fly-back frame it died on, looking stuck in a permanent stagger.
        fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        pAgent->setStartHealth(8, true);
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_CHEST, fs_knl::Mod::MOD_V2));

        // A civilian shooter never engages on its own, so the only damage is
        // the explosion below.
        fs_knl::PedInstance *pShooter = scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 10, 5);

        fs_knl::DamageToInflict dmg;
        dmg.dtype = fs_knl::kDmgTypeExplosion;
        dmg.d_owner = pShooter;
        dmg.originLocW.convertFromTilePoint(pShooter->position());
        pAgent->handleHit(dmg);

        // The recoil plays the hit animation first, then applies the damage.
        scenario.advance(2000);

        REQUIRE( pAgent->isDead() );
        REQUIRE( pAgent->numWeapons() == 0 );
        REQUIRE( scenario.mission().numWeaponsOnGround() == 1 );
        // Dying (fall) animation, not the hit/fly-back one.
        REQUIRE( pAgent->currentAnimationBase() == 1 + 205 );
    }

    SECTION( "an agent that survives an explosion keeps its weapons and leaves the hit state") {
        // Full health (16) minus the Chest V2 blast damage (8) leaves the agent
        // alive. A living agent must not drop its weapons, and its flinch must
        // end so it can walk again.
        fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_CHEST, fs_knl::Mod::MOD_V2));

        fs_knl::PedInstance *pShooter = scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 10, 5);

        fs_knl::DamageToInflict dmg;
        dmg.dtype = fs_knl::kDmgTypeExplosion;
        dmg.d_owner = pShooter;
        dmg.originLocW.convertFromTilePoint(pShooter->position());
        pAgent->handleHit(dmg);

        scenario.advance(2000);

        REQUIRE( pAgent->isAlive() );
        REQUIRE( pAgent->health() == 8 );
        REQUIRE( pAgent->numWeapons() == 1 );
        REQUIRE( scenario.mission().numWeaponsOnGround() == 0 );
        REQUIRE( pAgent->isState(fs_knl::kPedActionStateStanding) );
    }

    SECTION( "advancing time runs the behaviour of every type of ped") {
        fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        std::vector<fs_knl::PedInstance *> peds {
            pAgent,
            scenario.addPed(fs_knl::PedInstance::kPedTypeAgent, 20, 20),
            scenario.addPed(fs_knl::PedInstance::kPedTypeGuard, 22, 20),
            scenario.addPed(fs_knl::PedInstance::kPedTypePolice, 24, 20),
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 26, 20),
            scenario.addPed(fs_knl::PedInstance::kPedTypeCriminal, 28, 20),
            scenario.addPersuadedPed(fs_knl::PedInstance::kPedTypeGuard, 6, 5, pAgent)
        };
        REQUIRE( peds.back()->owner() == pAgent );

        std::vector<SpyBehaviourComponent *> spies;
        for (fs_knl::PedInstance *pPed : peds) {
            spies.push_back(new SpyBehaviourComponent());
            pPed->behaviour().addComponent(spies.back());
        }

        scenario.advance(1000);

        // advance() runs whole fixed steps, so it may advance slightly more
        // than the requested 1000 ms (up to one step).
        for (SpyBehaviourComponent *pSpy : spies) {
            REQUIRE( pSpy->timeExecuted >= 1000 );
            REQUIRE( pSpy->timeExecuted <= 1000 + MissionScenario::kTickDuration );
        }
    }
}

/*!
 * R2: the scenario command chain. Each type is pinned to the action that ports
 * its original `fn_S_PERSON_NEXT_COMMAND` handler.
 */
TEST_CASE( "Scenario commands", "[kernel][scenario]" ) {
    SECTION( "R2: every shipped command type has a handler" ) {
        for (uint8_t type = 1; type <= 11; ++type) {
            REQUIRE( fs_knl::MissionManager::isKnownScenarioCommand(type) );
        }
        REQUIRE_FALSE( fs_knl::MissionManager::isKnownScenarioCommand(0) );
        REQUIRE_FALSE( fs_knl::MissionManager::isKnownScenarioCommand(12) );
        REQUIRE_FALSE( fs_knl::MissionManager::isKnownScenarioCommand(255) );
    }

    SECTION( "R2 type 8: the trigger scans a 5-tile band over six rows" ) {
        MissionScenario scenario;
        fs_knl::PedInstance *pWatcher = scenario.addPed(fs_knl::PedInstance::kPedTypeGuard, 20, 20);
        scenario.addPed(fs_knl::PedInstance::kPedTypeAgent, 12, 12);

        fs_knl::TriggerAction trigger(
            fs_knl::TilePoint(10, 10, MissionScenario::kWalkLevel));
        // The agent sits at x=12 (in [10,14]) and y=12 (in [10,15]): the
        // scanning row reaches it within six ticks.
        for (int i = 0; i < 6 && !trigger.isFinished(); ++i) {
            trigger.execute(MissionScenario::kTickDuration, &scenario.mission(), pWatcher);
        }
        REQUIRE( trigger.isFinished() );
        REQUIRE_FALSE( trigger.hasFailed() );
    }

    SECTION( "R2 type 8: an agent outside the band does not trigger" ) {
        MissionScenario scenario;
        fs_knl::PedInstance *pWatcher = scenario.addPed(fs_knl::PedInstance::kPedTypeGuard, 20, 20);
        scenario.addPed(fs_knl::PedInstance::kPedTypeAgent, 16, 16);

        fs_knl::TriggerAction trigger(
            fs_knl::TilePoint(10, 10, MissionScenario::kWalkLevel));
        for (int i = 0; i < 6; ++i) {
            trigger.execute(MissionScenario::kTickDuration, &scenario.mission(), pWatcher);
        }
        REQUIRE_FALSE( trigger.isFinished() );
    }

    SECTION( "R2 type 3: a ped leaves its vehicle" ) {
        MissionScenario scenario;
        fs_knl::GenericCar *pCar = scenario.addCar(5, 5);
        fs_knl::PedInstance *pPed = scenario.addPed(fs_knl::PedInstance::kPedTypeAgent, 5, 5);
        pCar->setDriver(pPed);
        REQUIRE( pPed->inVehicle() == pCar );

        fs_knl::ExitVehicleAction action;
        action.execute(MissionScenario::kTickDuration, &scenario.mission(), pPed);

        REQUIRE( action.isFinished() );
        REQUIRE_FALSE( action.hasFailed() );
        REQUIRE( pPed->inVehicle() == nullptr );
    }

    SECTION( "R2 type 6: a ped walks to the goto-structure target" ) {
        MissionScenario scenario;
        fs_knl::PedInstance *pWalker =
            scenario.addPed(fs_knl::PedInstance::kPedTypeAgent, 5, 5);
        fs_knl::PedInstance *pTarget =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 9, 5);

        fs_knl::GotoStructureAction action(pTarget->id());
        for (int i = 0; i < 500 && !action.isFinished(); ++i) {
            action.execute(MissionScenario::kTickDuration, &scenario.mission(), pWalker);
        }
        REQUIRE( action.isFinished() );
        REQUIRE_FALSE( action.hasFailed() );
        REQUIRE( pWalker->isCloseTo(pTarget, 256) );
    }

    SECTION( "R2 type 4: wait-for-model ends on the target's tile" ) {
        MissionScenario scenario;
        fs_knl::PedInstance *pPed =
            scenario.addPed(fs_knl::PedInstance::kPedTypeAgent, 5, 5);
        fs_knl::PedInstance *pTarget =
            scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 5, 5);

        fs_knl::WaitForModelAction action(pTarget->id());
        action.execute(MissionScenario::kTickDuration, &scenario.mission(), pPed);
        REQUIRE( action.isFinished() );
        REQUIRE_FALSE( action.hasFailed() );
    }
}

/*!
 * @brief AUD-4: the original `play_distance_sample` (0x10360) plays a thing's
 * sample when the thing belongs to the local player (our agents are always
 * audible) or when it is inside the view volume. The port uses the renderer's
 * on-screen flag for the view test, so an off-screen enemy's report is silent.
 */
TEST_CASE( "A positional sample is distance-culled for non-player things",
        "[kernel][scenario][sound]" ) {
    MissionScenario scenario;
    // The player's agents must be the first peds of the mission.
    fs_knl::PedInstance *pAgent = scenario.addPlayerAgent(6, 5);
    fs_knl::PedInstance *pEnemy =
        scenario.addPed(fs_knl::PedInstance::kPedTypeGuard, 5, 5);
    scenario.soundManager().clearPlayed();

    SECTION( "an off-screen enemy ped is silent" ) {
        pEnemy->setVisibleOnScreen(false);
        pEnemy->playDistanceSample(fs_eng::PISTOL);
        REQUIRE( scenario.soundManager().played().empty() );
    }

    SECTION( "an on-screen enemy ped is audible" ) {
        pEnemy->setVisibleOnScreen(true);
        pEnemy->playDistanceSample(fs_eng::PISTOL);
        REQUIRE( scenario.soundManager().played().size() == 1 );
        REQUIRE( scenario.soundManager().played()[0] == fs_eng::PISTOL );
    }

    SECTION( "our agent is always audible, even off screen" ) {
        pAgent->setVisibleOnScreen(false);
        pAgent->playDistanceSample(fs_eng::PISTOL);
        REQUIRE( scenario.soundManager().played().size() == 1 );
    }

    SECTION( "an enemy weapon report follows its owner's visibility" ) {
        fs_knl::WeaponInstance *pWeapon =
            scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        pEnemy->setVisibleOnScreen(false);
        scenario.soundManager().clearPlayed();
        pWeapon->playSound();
        REQUIRE( scenario.soundManager().played().empty() );

        pEnemy->setVisibleOnScreen(true);
        pWeapon->playSound();
        REQUIRE( scenario.soundManager().played().size() == 1 );
    }
}
