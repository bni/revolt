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
#include <algorithm>
#include <set>
#include <tuple>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/ia/behaviour.h"
#include "fs-kernel/model/ipastim.h"
#include "fs-kernel/model/shot.h"
#include "testcase.h"

using fs_knl::PedInstance;
using fs_knl::TilePoint;

/*!
 * @brief Returns the ped that a guard or an enemy agent engages.
 * @param pPed A guard or an enemy agent
 * @return Its target, or nullptr if it engages no one
 */
static PedInstance *targetOf(PedInstance *pPed) {
    // The target now lives on the ped (person[0x2a]), set by the state-driven
    // hostile component; the component is only the selection service.
    return pPed->targetPerson();
}

TEST_CASE( "Enemy scans and tracked threats", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;

    SECTION( "a guard notices a player agent on the next scan (every tick)") {
        // The agent starts far from the guard
        PedInstance *pAgent = scenario.addPlayerAgent(30, 30);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        // An unarmed guard never scans (fn_S_PERSON_GUARD_AREA only scans a held weapon).
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        scenario.advance(400);

        // The original person_intel sensor runs every tick, so the guard notices
        // the agent as soon as it is inside its detection range.
        pAgent->setPosition(TilePoint(13, 10, MissionScenario::kWalkLevel));
        REQUIRE_FALSE( pGuard->trackedThreats().contains(pAgent) );

        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE( pGuard->trackedThreats().contains(pAgent) );
    }

    SECTION( "guards and enemy agents scan every tick") {
        PedInstance *pAgent = scenario.addPlayerAgent(10, 10);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 13, 10);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 7, 10);
        // The faithful detection range comes from the best held weapon.
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Pistol);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);

        // person_intel consumes the dangerous-ped list built at the end of the
        // previous tick (the original one-tick lag).
        scenario.advance(2 * MissionScenario::kTickDuration);
        REQUIRE( pEnemyAgent->trackedThreats().contains(pAgent) );
        REQUIRE( pGuard->trackedThreats().contains(pAgent) );
    }

    SECTION( "a guard tracks every threat in range") {
        PedInstance *pFarAgent = scenario.addPlayerAgent(14, 14);
        PedInstance *pNearAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pMiddleAgent = scenario.addPlayerAgent(10, 13);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        // GUARD_AREA (0x33120) uses the Perception-scaled best weapon range.
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Uzi);

        // One tick builds the dangerous-ped list, the next one scans it.
        scenario.advance(2 * MissionScenario::kTickDuration);

        // The original has no per-agent threat limit: all three are tracked.
        REQUIRE( pGuard->trackedThreats().size() == 3 );
        REQUIRE( pGuard->trackedThreats().first() == pNearAgent );
        REQUIRE( pGuard->trackedThreats().contains(pMiddleAgent) );
        REQUIRE( pGuard->trackedThreats().contains(pFarAgent) );
    }
    SECTION( "a long-range weapon in hand lets an agent track a threat beyond a pistol's perception range") {
        PedInstance *pAgent = scenario.addPlayerAgent(18, 10);
        PedInstance *pSniper = scenario.addPed(PedInstance::kPedTypeAgent, 5, 10);
        scenario.giveWeapon(pSniper, fs_knl::Weapon::LongRange);
        PedInstance *pPistolier = scenario.addPed(PedInstance::kPedTypeAgent, 5, 11);
        scenario.giveWeapon(pPistolier, fs_knl::Weapon::Pistol);

        scenario.advance(320);

        // The agent is 3328 units away: within the long-range rifle's range
        // (and the 0xe00 candidate cap), beyond a pistol's Perception-scaled
        // range. A guard instead scans the fixed `get_person_perception(0x800)`.
        REQUIRE( pSniper->trackedThreats().contains(pAgent) );
        REQUIRE_FALSE( pPistolier->trackedThreats().contains(pAgent) );
    }

    SECTION( "detection ignores floors and counts height in the distance") {
        // An enemy agent holding a Uzi has a faithful detection range of
        // get_person_perception(1792) = 1537 units (the level-data IPA).
        PedInstance *pUpstairsAgent = scenario.addPlayerAgent(15, 10);
        PedInstance *pFarUpstairsAgent = scenario.addPlayerAgent(6, 4);
        PedInstance *pFarAgent = scenario.addPlayerAgent(10, 4);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Uzi);
        // 1286 units away on the flat, one level higher
        pUpstairsAgent->setPosition(TilePoint(15, 10, MissionScenario::kWalkLevel + 1, 128, 128, 0));
        // Beyond the Perception-scaled Uzi range (~1582) counting the height
        pFarUpstairsAgent->setPosition(TilePoint(6, 4, MissionScenario::kWalkLevel + 1, 128, 144, 127));
        // 1520 units away on the flat, on the same level
        pFarAgent->setPosition(TilePoint(10, 4, MissionScenario::kWalkLevel, 128, 144, 0));

        scenario.advance(240);

        REQUIRE( pEnemyAgent->trackedThreats().contains(pUpstairsAgent) );
        REQUIRE( pEnemyAgent->trackedThreats().contains(pFarAgent) );
        REQUIRE_FALSE( pEnemyAgent->trackedThreats().contains(pFarUpstairsAgent) );
    }
    SECTION( "an agent's candidate list is capped at 0xe00 (3584) units") {
        // The LongRange rifle's Perception-scaled range (~5280) is larger than
        // the func_318fe candidate cap, so the cap is what bounds detection.
        // 13 tiles = 3328 units: within the cap.
        PedInstance *pNearAgent = scenario.addPlayerAgent(18, 10);
        // 15 tiles = 3840 units: within the weapon range, beyond the cap.
        PedInstance *pFarAgent = scenario.addPlayerAgent(20, 10);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 5, 10);
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::LongRange);

        scenario.advance(240);

        REQUIRE( pEnemyAgent->getPerceptionRange() > 3840 );
        REQUIRE( pEnemyAgent->trackedThreats().contains(pNearAgent) );
        REQUIRE_FALSE( pEnemyAgent->trackedThreats().contains(pFarAgent) );
    }
    SECTION( "a solid wall hides a threat") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 8, 5);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);

        // Without a wall, the guard sees the nearby agent.
        scenario.advance(320);
        REQUIRE( pGuard->trackedThreats().contains(pAgent) );

        // A wall between them blocks the line of sight at the next scan. The
        // faithful sample is person[8] + 0x80, i.e. one z-level above the feet
        // (see re/docs/13-oracle.md), so the wall must span that eye cell.
        scenario.addWall(6, 5, MissionScenario::kWalkLevel + 1);
        scenario.addWall(7, 5, MissionScenario::kWalkLevel + 1);
        scenario.advance(320);
        REQUIRE_FALSE( pGuard->trackedThreats().contains(pAgent) );
    }
    SECTION( "a ped between two peds blocks the line of sight") {
        PedInstance *pAgent = scenario.addPlayerAgent(5, 5);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 8, 5);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);

        // Without anyone between, the guard sees the agent.
        scenario.advance(320);
        REQUIRE( pGuard->trackedThreats().contains(pAgent) );

        // A neutral guard standing between them blocks the line of sight.
        scenario.addPed(PedInstance::kPedTypeGuard, 7, 5);
        scenario.advance(320);
        REQUIRE_FALSE( pGuard->trackedThreats().contains(pAgent) );
    }
    SECTION( "a tracked threat that dies is removed at once, without waiting for a scan") {
        PedInstance *pAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        pAgent->setStartHealth(1, true);
        scenario.advance(320);
        REQUIRE( pGuard->trackedThreats().contains(pAgent) );

        // The agent dies at 560 ms, the next scan comes at 600 ms
        scenario.hit(pAgent, pGuard);
        scenario.advance(240);

        REQUIRE( pAgent->isDead() );
        REQUIRE( pGuard->trackedThreats().isEmpty() );
    }

    SECTION( "a tracked threat that is persuaded is removed at once, without waiting for a scan") {
        PedInstance *pAgent = scenario.addPlayerAgent(10, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 11, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        scenario.advance(2 * MissionScenario::kTickDuration);
        // The original person_intel sensor runs every tick
        fs_knl::TrackedThreats &threats = pAgent->trackedThreats();
        threats.update(520, &scenario.mission(), pAgent);
        REQUIRE( threats.contains(pGuard) );

        scenario.persuade(pGuard, pAgent);
        threats.update(0, &scenario.mission(), pAgent);

        REQUIRE( threats.isEmpty() );
    }
}

TEST_CASE( "Enemy target choice", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;

    SECTION( "a guard engages the nearest player agent, not the first in squad order") {
        PedInstance *pFarAgent = scenario.addPlayerAgent(13, 12);
        PedInstance *pNearAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);

        scenario.advance(200);
        // The scan runs every tick, so the guard already engages the nearest agent.
        REQUIRE( targetOf(pGuard) == pNearAgent );
        REQUIRE( pGuard->trackedThreats().contains(pFarAgent) );
    }
    SECTION( "a guard keeps its target while it is tracked, even when another threat comes closer") {
        PedInstance *pAgent = scenario.addPlayerAgent(13, 10);
        PedInstance *pOtherAgent = scenario.addPlayerAgent(10, 15);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        scenario.advance(320);
        REQUIRE( targetOf(pGuard) == pAgent );

        pOtherAgent->setPosition(TilePoint(10, 11, MissionScenario::kWalkLevel));
        scenario.advance(320);

        REQUIRE( pGuard->trackedThreats().first() == pOtherAgent );
        REQUIRE( pGuard->trackedThreats().contains(pAgent) );
        REQUIRE( targetOf(pGuard) == pAgent );
    }

    SECTION( "a guard keeps chasing its target even when it leaves the tracked threats") {
        PedInstance *pAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pOtherAgent = scenario.addPlayerAgent(10, 13);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        scenario.advance(320);
        REQUIRE( targetOf(pGuard) == pAgent );

        // The target goes out of range. The original keeps `person[0x2a]` while
        // it is alive (person_intel no longer runs in FOLLOW_AND_ATTACK), so the
        // guard keeps chasing it instead of switching to another threat.
        pAgent->setPosition(TilePoint(30, 30, MissionScenario::kWalkLevel));
        scenario.advance(320);

        REQUIRE( targetOf(pGuard) == pAgent );
        REQUIRE( pOtherAgent != nullptr );
    }

    SECTION( "a guard keeps its target while it is tracked") {
        PedInstance *pAgent = scenario.addPlayerAgent(13, 10);
        PedInstance *pSecondAgent = scenario.addPlayerAgent(30, 30);
        PedInstance *pThirdAgent = scenario.addPlayerAgent(30, 32);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        scenario.advance(320);
        REQUIRE( targetOf(pGuard) == pAgent );

        // All threats are tracked, so the guard keeps its current target even
        // when another threat comes closer.
        pSecondAgent->setPosition(TilePoint(12, 12, MissionScenario::kWalkLevel));
        pThirdAgent->setPosition(TilePoint(10, 11, MissionScenario::kWalkLevel));
        scenario.advance(320);

        REQUIRE( pGuard->trackedThreats().contains(pAgent) );
        REQUIRE( targetOf(pGuard) == pAgent );
    }

    SECTION( "a guard whose target dies finishes its burst, puts its weapon away and resumes its default actions") {
        PedInstance *pAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        pGuard->addToDefaultActions(new fs_knl::WaitAction(fs_knl::WaitAction::kWaitTime, 100000));
        pGuard->setCurrentActionWithSource(fs_knl::Action::kActionDefault);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Uzi);

        // The guard fires at once: person_use_weapon opens the aim gate for
        // weapons_time_in_use[type] ticks (the burst), then the
        // `50 - get_person_adrenlin(50)` FOLLOW_AND_ATTACK pause starts. The
        // action is still "in use" during that pause.
        scenario.advance(320);
        REQUIRE( targetOf(pGuard) == pAgent );
        REQUIRE( pGuard->isUsingWeapon() );

        // The agent dies: only a dead target ends the chase.
        pAgent->setHealth(-1);
        scenario.advance(320);
        REQUIRE( targetOf(pGuard) == nullptr );

        // The target is gone: the guard finishes its burst (stopAutonomousBurst
        // in hostileDisengage), puts its weapon away and resumes its default
        // actions. The burst cycle is the FOLLOW_AND_ATTACK
        // `50 - get_person_adrenlin(50)` ticks timer.
        scenario.advance(8000);
        REQUIRE_FALSE( pGuard->isUsingWeapon() );
        REQUIRE_FALSE( pGuard->isArmed() );
        REQUIRE( pGuard->isCurrentActionFromSource(fs_knl::Action::kActionDefault) );
    }

    SECTION( "a persuaded ped is not engaged by anyone (func_318fe skips person[0x20] != 0)") {
        PedInstance *pAgent = scenario.addPlayerAgent(2, 30);
        PedInstance *pPersuadedAgent = scenario.addPersuadedPed(PedInstance::kPedTypeAgent, 3, 30, pAgent);
        // Survive the immediate fire of the guard and the enemy agent
        pPersuadedAgent->setStartHealth(100000, true);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 20, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 20, 13);
        // The Uzi's faithful detection range (1537) covers the 923 to the threat.
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Uzi);
        // Placed clear of both sight lines (the faithful bullet_try_colide
        // volume is wider than a ray).
        scenario.addPed(PedInstance::kPedTypePolice, 21, 8);
        scenario.addPed(PedInstance::kPedTypeCivilian, 21, 15);
        // 810 units from the guard: within its 1024 pistol detection range
        pPersuadedAgent->setPosition(TilePoint(23, 11, MissionScenario::kWalkLevel));

        scenario.advance(320);

        REQUIRE_FALSE( pGuard->trackedThreats().contains(pPersuadedAgent) );
        REQUIRE_FALSE( pEnemyAgent->trackedThreats().contains(pPersuadedAgent) );
    }
}

/*!
 * @brief Places a guard with a pistol in hand, that survives the shots it receives.
 * @param scenario The scenario where the guard is placed
 * @param tx Tile coordinate on the X axis
 * @param ty Tile coordinate on the Y axis
 * @return The new guard
 */
static PedInstance *addArmedGuard(MissionScenario &scenario, int tx, int ty) {
    PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, tx, ty);
    scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
    pGuard->setStartHealth(255, true);
    return pGuard;
}

TEST_CASE( "Guard engagement", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;

    SECTION( "a guard warns (GIVE_WARNING) then chases its target") {
        // 1536 units: within the guard's person_intel detection
        // (get_person_perception(0x800) ~= 1807) and beyond the pistol's 2/3
        // FollowToShoot distance (853), so a chasing guard visibly walks.
        PedInstance *pAgent = scenario.addPlayerAgent(16, 10);
        pAgent->setStartHealth(100000, true);
        // An armed target makes the guard face it during the full warning.
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        pGuard->setStartHealth(255, true);

        scenario.advance(2000);

        REQUIRE( targetOf(pGuard) == pAgent );
        // Original person_intel (0x31830) guard branch: a guard enters
        // GIVE_WARNING (0x22) and faces the target before FOLLOW_AND_ATTACK
        // (0x20). It does not walk during the warning.
        REQUIRE( pGuard->position().tx == 10 );

        // After the warning it walks up to the target.
        scenario.advance(8000);
        REQUIRE( pGuard->position().tx > 10 );
    }
}

/*!
 * @brief Advances time, one game loop at a time, until the ped engages the given target.
 * @param scenario The scenario where the ped is placed
 * @param pPed A guard or an enemy agent
 * @param pTarget The ped it must engage
 */
static void advanceUntilEngaged(MissionScenario &scenario, PedInstance *pPed, PedInstance *pTarget) {
    for (uint32_t elapsed = 0; elapsed < 2000; elapsed += MissionScenario::kTickDuration) {
        if (targetOf(pPed) == pTarget) {
            return;
        }
        scenario.advance(MissionScenario::kTickDuration);
    }
    FAIL( "The ped does not engage its target" );
}

/*!
 * @brief Advances time, one game loop at a time, until the ped fires a shot.
 * A shot is seen as a drop in the ammo of the weapon in its hand.
 * @param scenario The scenario where the ped is placed
 * @param pShooter The ped that must fire, with a weapon in hand
 * @return Time in milliseconds until the shot
 */
static uint32_t advanceUntilShot(MissionScenario &scenario, PedInstance *pShooter) {
    fs_knl::WeaponInstance *pWeapon = pShooter->selectedWeapon();
    REQUIRE( pWeapon != nullptr );
    const int ammo = pWeapon->ammoRemaining();
    uint32_t elapsed = 0;
    while (pWeapon->ammoRemaining() == ammo) {
        if (elapsed > 10000) {
            FAIL( "The ped does not fire" );
        }
        scenario.advance(MissionScenario::kTickDuration);
        elapsed += MissionScenario::kTickDuration;
    }
    return elapsed;
}

/*!
 * Absolute timing slack. The action chain that starts the next step takes a few
 * simulation ticks, so the tolerance is expressed in ticks (the historical 7-tick
 * margin) scaled by the current simulation step.
 */
static constexpr uint32_t kShotSlackMs = 7 * MissionScenario::kTickDuration;

/*!
 * @brief Checks that the time between two shots on the same target is the expected
 * delay between two shots. The time also covers the firing animation, that plays
 * before the delay starts, and the game loops that the chain of actions takes to
 * come back to the shot.
 * @param measured Measured time between the two shots in milliseconds
 * @param expected Expected delay between two shots in milliseconds
 */
static void requireTimeBetweenShots(uint32_t measured, uint32_t expected) {
    INFO( "measured " << measured << " ms, expected " << expected << " ms" );
    REQUIRE( measured >= expected );
    REQUIRE( measured <= expected + kShotSlackMs );
}

/*!
 * @brief Places one of the player's agents that survives the shots it receives.
 * @param scenario The scenario where the agent is placed
 * @param tx Tile coordinate on the X axis
 * @param ty Tile coordinate on the Y axis
 * @return The new agent
 */
static PedInstance *addSturdyPlayerAgent(MissionScenario &scenario, int tx, int ty) {
    PedInstance *pAgent = scenario.addPlayerAgent(tx, ty);
    // Enough health for several Gauss gun shots
    pAgent->setStartHealth(100000, true);
    return pAgent;
}

/*!
 * @brief Advances time, one game loop at a time, and records when each ped fires.
 * A shot is seen as a drop in the ammo of the weapon in the ped's hand.
 * @param scenario The scenario where the peds are placed
 * @param peds The peds that fire, each with a weapon in hand
 * @param duration Time in milliseconds to advance
 * @return For each ped, in the same order, the times of its shots since the call
 */
static std::vector<std::vector<uint32_t>> recordShots(MissionScenario &scenario,
        const std::vector<PedInstance *> &peds, uint32_t duration) {
    std::vector<std::vector<uint32_t>> shots(peds.size());
    std::vector<int> ammo;
    for (PedInstance *pPed : peds) {
        REQUIRE( pPed->selectedWeapon() != nullptr );
        ammo.push_back(pPed->selectedWeapon()->ammoRemaining());
    }
    for (uint32_t elapsed = MissionScenario::kTickDuration; elapsed <= duration;
            elapsed += MissionScenario::kTickDuration) {
        scenario.advance(MissionScenario::kTickDuration);
        for (size_t i = 0; i < peds.size(); i++) {
            const int remaining = peds[i]->selectedWeapon()->ammoRemaining();
            if (remaining < ammo[i]) {
                shots[i].push_back(elapsed);
            }
            ammo[i] = remaining;
        }
    }
    return shots;
}

TEST_CASE( "A dead ped stays down", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;
    PedInstance *pPed = scenario.addPed(PedInstance::kPedTypeCivilian, 5, 5);
    pPed->setStartHealth(1, true);
    PedInstance *pShooter = scenario.addPed(PedInstance::kPedTypeAgent, 10, 5);
    scenario.giveWeapon(pShooter, fs_knl::Weapon::Pistol);

    scenario.hit(pPed, pShooter);
    scenario.advance(5000);

    // The state dispatcher must not re-install a movement action once the fall
    // animation is over, otherwise the corpse stands up again. The dying (fall)
    // animation holds its last frame, which is the dead pose.
    REQUIRE( pPed->isDead() );
    REQUIRE_FALSE( pPed->isState(fs_knl::kPedActionStateWalking) );
    REQUIRE_FALSE( pPed->isState(fs_knl::kPedActionStateStanding) );
    REQUIRE( pPed->currentAnimationBase() == 205 );
}

TEST_CASE( "a ped killed during a hit reaction falls once", "[kernel][scenario][ped]" ) {
    MissionScenario scenario;
    // A police uses base 0x341, so its death animations are the real ones:
    // hit = 0x341+193, dying (fall, ends on the dead pose) = 0x341+205.
    PedInstance *pPed = scenario.addPed(PedInstance::kPedTypePolice, 5, 5);
    pPed->setAnimations(0x341);
    pPed->setStartHealth(1, true);
    PedInstance *pShooter = scenario.addPed(PedInstance::kPedTypeAgent, 10, 5);
    scenario.giveWeapon(pShooter, fs_knl::Weapon::Pistol);

    // The first shot starts the hit reaction; its damage is applied once the
    // flinch is over, so the ped is still alive here.
    scenario.hit(pPed, pShooter);
    scenario.advance(MissionScenario::kTickDuration);
    REQUIRE( pPed->isState(fs_knl::kPedActionStateHit) );
    REQUIRE_FALSE( pPed->isDead() );

    // A burst lands one more projectile while the ped is still flinching: this
    // one is lethal and is applied at once.
    scenario.hit(pPed, pShooter);
    REQUIRE( pPed->isDead() );

    // The death must play exactly one fall, which then holds the dead pose.
    // Before the fix the hit reaction replayed the fall after the corpse was
    // laid down, so it briefly stood up before falling again: the animation
    // left the fall for the hit or standing animation.
    bool sawFall = false;
    for (int i = 0; i < 30; i++) {
        const uint16_t anim = pPed->currentAnimationBase();
        if (sawFall) {
            REQUIRE( anim == 0x341 + 205 );
        }
        if (anim == 0x341 + 205) {
            sawFall = true;
        }
        scenario.advance(MissionScenario::kTickDuration);
    }
    REQUIRE( sawFall );
    REQUIRE( pPed->currentAnimationBase() == 0x341 + 205 );
}

TEST_CASE( "an armed police that engaged keeps its death animation", "[kernel][scenario][ped]" ) {
    MissionScenario scenario;
    // The agents must be added before any other ped.
    PedInstance *pAgent = scenario.addPlayerAgent(13, 10);
    scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
    pAgent->setStartHealth(100000, true);
    // A police that has drawn its weapon and started chasing the agents, so it
    // has an alternative action chain when it dies.
    PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
    pPolice->setAnimations(0x341);
    scenario.giveWeapon(pPolice, fs_knl::Weapon::Pistol);
    pPolice->setStartHealth(100000, true);
    pPolice->goToState(fs_knl::kPedActionStateStanding, true);
    scenario.advance(3000);
    REQUIRE( pPolice->isArmed() );

    pPolice->setStartHealth(1, true);
    scenario.hit(pPolice, pAgent);
    scenario.advance(5000);

    REQUIRE( pPolice->isDead() );
    REQUIRE( pPolice->currentAnimationBase() == 0x341 + 205 );
}

TEST_CASE( "a police corpse never falls back to the standing animation", "[kernel][scenario][ped]" ) {
    MissionScenario scenario;
    struct Case { fs_knl::Weapon::WeaponType type; uint16_t expectedBase; bool drawable; };
    const Case cases[] = {
        {fs_knl::Weapon::Pistol, 0x341 + 205, true},   // normal death
        {fs_knl::Weapon::GaussGun, 828, true},          // dead burn
        {fs_knl::Weapon::Flamer, 828, true},            // dead burn
        {fs_knl::Weapon::Laser, 0x341 + 197, false},    // vaporized (drawable off)
    };
    for (const Case &c : cases) {
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
        pPolice->setAnimations(0x341);
        pPolice->setStartHealth(1, true);
        pPolice->goToState(fs_knl::kPedActionStateStanding, true);
        PedInstance *pShooter = scenario.addPed(PedInstance::kPedTypeAgent, 12, 10);
        scenario.giveWeapon(pShooter, c.type);

        scenario.hit(pPolice, pShooter);
        scenario.advance(5000);

        REQUIRE( pPolice->isDead() );
        // A standing sprite would be 0x341 (or 0x341 + 24 with the pistol).
        REQUIRE( pPolice->currentAnimationBase() != 0x341 );
        REQUIRE( pPolice->currentAnimationBase() == c.expectedBase );
        REQUIRE( pPolice->isDrawable() == c.drawable );
    }
}

TEST_CASE( "Engagement fire timing", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;

    SECTION( "an enemy agent fires its pistol as soon as it spots its target (FOLLOW_AND_ATTACK has no aiming delay)") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Pistol);

        advanceUntilEngaged(scenario, pEnemyAgent, pAgent);

        // Original fn_S_PERSON_FOLLOW_AND_ATTACK (0x337b0) calls person_use_weapon
        // (0x31ec0) on the tick the target is spotted: only the action chain and
        // the fire animation take a couple of game loops.
        REQUIRE( advanceUntilShot(scenario, pEnemyAgent) <= 3 * MissionScenario::kTickDuration );
    }

    SECTION( "a heavy weapon adds no aiming delay either: an enemy agent fires a Gauss gun as soon as it spots its target") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 14, 10);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::GaussGun);

        advanceUntilEngaged(scenario, pEnemyAgent, pAgent);

        // There is no Arms-aim function in the original, so the handling class
        // of the weapon does not delay the first shot.
        REQUIRE( advanceUntilShot(scenario, pEnemyAgent) <= 3 * MissionScenario::kTickDuration );
    }

    SECTION( "a guard warns before firing (GIVE_WARNING 0x22)") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        // An armed target makes the guard face it during the full warning.
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);

        advanceUntilEngaged(scenario, pGuard, pAgent);

        // Original person_intel guard branch: the guard faces the target for
        // `person[0x2c] = 30 - get_person_adrenlin(30)` ticks before
        // FOLLOW_AND_ATTACK starts to fire.
        const uint32_t warning =
            pGuard->getWarningDelayTicks() * MissionScenario::kTickDuration;
        const uint32_t shotTime = advanceUntilShot(scenario, pGuard);
        REQUIRE( shotTime >= warning );
        REQUIRE( shotTime <= warning + 30 * MissionScenario::kTickDuration );
    }

    SECTION( "a police warns for person[0x2c] ticks before firing (GIVE_WARNING 0x22)") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
        scenario.giveWeapon(pPolice, fs_knl::Weapon::Pistol);
        pPolice->setStartHealth(100000, true);
        // The officer draws its weapon (the port's kBehvEvtWeaponOut) and starts
        // scanning the dangerous-ped list for an armed target.
        pPolice->behaviour().handleBehaviourEvent(
            fs_knl::Behaviour::kBehvEvtWeaponOut, nullptr);

        advanceUntilEngaged(scenario, pPolice, pAgent);

        // Original fn_S_PERSON_GIVE_WARNING (0x33740): the officer faces the
        // target for `person[0x2c] = 30 - get_person_adrenlin(30)` ticks before
        // FOLLOW_AND_ATTACK starts to fire. This used to be a FreeSynd 2000 ms
        // wall-clock delay (R7).
        const uint32_t warning =
            pPolice->getWarningDelayTicks() * MissionScenario::kTickDuration;
        const uint32_t shotTime = advanceUntilShot(scenario, pPolice);
        REQUIRE( shotTime >= warning );
        REQUIRE( shotTime <= warning + 30 * MissionScenario::kTickDuration );
    }

    SECTION( "a police keeps the FOLLOW_AND_ATTACK cadence between shots") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
        scenario.giveWeapon(pPolice, fs_knl::Weapon::Pistol);
        pPolice->setStartHealth(100000, true);
        pPolice->behaviour().handleBehaviourEvent(
            fs_knl::Behaviour::kBehvEvtWeaponOut, nullptr);
        advanceUntilEngaged(scenario, pPolice, pAgent);
        // First shot after the GIVE_WARNING countdown.
        advanceUntilShot(scenario, pPolice);

        // fn_S_PERSON_FOLLOW_AND_ATTACK (0x337b0) sets `person[0x2c] =
        // 50 - get_person_adrenlin(50)` between shots, the same autonomous
        // delay as a guard, not the ordered-shot zero delay.
        requireTimeBetweenShots(advanceUntilShot(scenario, pPolice),
            pPolice->getAutonomousReactionDelay());
    }

    SECTION( "a police with an automatic weapon fires only the aim gate per engage") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
        fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pPolice, fs_knl::Weapon::Uzi);
        pPolice->setStartHealth(100000, true);
        pPolice->behaviour().handleBehaviourEvent(
            fs_knl::Behaviour::kBehvEvtWeaponOut, nullptr);
        advanceUntilEngaged(scenario, pPolice, pAgent);
        const int fullAmmo = pUzi->ammoRemaining();
        // First trigger, then the gate keeps the automatic action alive for its
        // remaining ticks before the FOLLOW_AND_ATTACK pause starts.
        advanceUntilShot(scenario, pPolice);

        // Original move_weapons (0x3a970): `person_use_weapon` (0x31ec0) opens
        // `person[0x46] = weapons_time_in_use[type]` and the weapon fires one
        // trigger per tick while it is open. fn_S_PERSON_FOLLOW_AND_ATTACK arms
        // it only once per engage, so the burst is bounded by the gate, not the
        // magazine (the open bug emptied all 50 rounds in a fraction of a
        // second). `move_people` decrements the gate before `move_weapons` runs
        // (syndre.sx 0x344a2), so the gate yields one trigger less than its
        // initial value.
        const int gate = pUzi->getClass()->timeInUse() - 1;
        // Shorter than the 50-tick FOLLOW_AND_ATTACK pause, so a second burst
        // cannot start inside the window: only the gate's worth of triggers fire.
        scenario.advance(10 * MissionScenario::kTickDuration);
        const int fired = fullAmmo - pUzi->ammoRemaining();
        REQUIRE( fired == gate );
    }

    SECTION( "a max-adrenaline police stops its burst when the target dies") {
        // `-m 2` has high-Adrenaline police officers (e.g. the ground minigun
        // is owned by one). Their `50 - get_person_adrenaline(50)`
        // FOLLOW_AND_ATTACK delay is 0, so `addActionShootAt` does not apply
        // the aim-gate cap (it only bounds a non-zero delay) and the automatic
        // burst runs until the magazine is empty. `policeTick` never
        // re-checks the target, so `FireWeaponAction` itself must end the
        // burst the moment the target dies, or the officer keeps emptying the
        // gun at the corpse.
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
        pPolice->setStartHealth(100000, true);
        pPolice->initAllLevelsForIPAType(IPAStim::Adrenaline, 255, 0, 255);
        fs_knl::WeaponInstance *pMinigun =
            scenario.giveWeapon(pPolice, fs_knl::Weapon::Minigun);
        pPolice->behaviour().handleBehaviourEvent(
            fs_knl::Behaviour::kBehvEvtWeaponOut, nullptr);
        REQUIRE( pPolice->getAutonomousReactionDelay() == 0 );
        advanceUntilEngaged(scenario, pPolice, pAgent);
        advanceUntilShot(scenario, pPolice);

        // A few triggers into the burst, the target dies.
        scenario.advance(5 * MissionScenario::kTickDuration);
        const int ammoAtDeath = pMinigun->ammoRemaining();
        pAgent->setHealth(-1);
        REQUIRE( pAgent->isDead() );

        // The burst ends at once: the corpse is not fired at any longer.
        scenario.advance(20 * MissionScenario::kTickDuration);
        REQUIRE( pMinigun->ammoRemaining() == ammoAtDeath );
        REQUIRE_FALSE( pPolice->isUsingWeapon() );
    }

    SECTION( "a police ignores CP-controlled enemy agents (only non-CP agents)") {
        // The player's armed agent is beyond the officer's 1500-unit pick
        // range, so only the CP enemy agent next to it is a candidate.
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 30, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 11, 10);
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Pistol);
        pEnemyAgent->setCPControlled(true);

        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
        scenario.giveWeapon(pPolice, fs_knl::Weapon::Pistol);
        pPolice->setStartHealth(100000, true);
        pPolice->behaviour().handleBehaviourEvent(
            fs_knl::Behaviour::kBehvEvtWeaponOut, nullptr);

        // Original `person_intel` police branch (`func_318fe` jump_31ae6): the
        // candidate must be an armed non-CP agent (`data_60676` bit0|bit4). A
        // CP-controlled enemy agent carries bit5 instead, so the officer never
        // engages it and no police-vs-enemy firefight starts.
        scenario.advance(2000);
        REQUIRE( targetOf(pPolice) == nullptr );
    }

    SECTION( "a hit does not delay a guard: the next shot follows the FOLLOW_AND_ATTACK timer") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        advanceUntilEngaged(scenario, pGuard, pAgent);
        advanceUntilShot(scenario, pGuard);

        scenario.hit(pGuard, pAgent);
        uint32_t recoilTime = 0;
        while (pGuard->isState(fs_knl::kPedActionStateHit) || recoilTime == 0) {
            scenario.advance(MissionScenario::kTickDuration);
            recoilTime += MissionScenario::kTickDuration;
        }

        // The guard keeps its follow-and-shoot chain: the next shot uses the
        // FOLLOW_AND_ATTACK `50 - get_person_adrenlin(50)` ticks timer.
        requireTimeBetweenShots(advanceUntilShot(scenario, pGuard),
            pGuard->getAutonomousReactionDelay());
    }

    SECTION( "an enemy agent in GUARD_AREA fires a pistol at the fire-animation rate, without aiming again") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Pistol);
        advanceUntilEngaged(scenario, pEnemyAgent, pAgent);
        advanceUntilShot(scenario, pEnemyAgent);

        // func_318fe (0x318fe) agent branch: the agent enters GUARD_AREA (0x1c).
        // fn_S_PERSON_GUARD_AREA (0x33120) has no `person[0x2c]` timer, so the
        // cadence is the fire animation only (no reload term).
        REQUIRE( pEnemyAgent->getAutonomousReactionDelay() == 0 );
        requireTimeBetweenShots(advanceUntilShot(scenario, pEnemyAgent), 0);
        requireTimeBetweenShots(advanceUntilShot(scenario, pEnemyAgent), 0);
    }

    SECTION( "an enemy agent in GUARD_AREA fires at the fire-animation rate whatever its Adrenaline") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        PedInstance *pCalmEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.giveWeapon(pCalmEnemyAgent, fs_knl::Weapon::Pistol);
        PedInstance *pStimulatedEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 14, 10);
        scenario.giveWeapon(pStimulatedEnemyAgent, fs_knl::Weapon::Pistol);
        pStimulatedEnemyAgent->initAllLevelsForIPAType(IPAStim::Adrenaline, 255, 0, 255);
        advanceUntilEngaged(scenario, pCalmEnemyAgent, pAgent);
        advanceUntilEngaged(scenario, pStimulatedEnemyAgent, pAgent);
        advanceUntilShot(scenario, pCalmEnemyAgent);
        advanceUntilShot(scenario, pStimulatedEnemyAgent);

        // GUARD_AREA sets no `person[0x2c]` timer: the Adrenaline level does not
        // change the cadence, which is the fire animation only.
        REQUIRE( pCalmEnemyAgent->getAutonomousReactionDelay() == 0 );
        REQUIRE( pStimulatedEnemyAgent->getAutonomousReactionDelay() == 0 );
        const std::vector<std::vector<uint32_t>> shots =
            recordShots(scenario, {pCalmEnemyAgent, pStimulatedEnemyAgent},
                10 * MissionScenario::kTickDuration);
        REQUIRE( shots[0].size() >= 2 );
        REQUIRE( shots[1].size() >= 2 );
        requireTimeBetweenShots(shots[0][1] - shots[0][0], 0);
        requireTimeBetweenShots(shots[1][1] - shots[1][0], 0);
    }

    SECTION( "an autonomous automatic burst fires one shot per game loop until the magazine is empty") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Uzi);
        advanceUntilEngaged(scenario, pEnemyAgent, pAgent);

        // Original move_weapons (0x3a970): the weapon fires one trigger per game
        // loop while the aim gate is open. The burst is not time-bounded; it
        // ends only when the magazine is empty (the target survives here).
        const int fullAmmo = pUzi->ammoRemaining();
        std::vector<uint32_t> shots;
        int previousAmmo = fullAmmo;
        for (uint32_t elapsed = MissionScenario::kTickDuration;
                elapsed <= 100 * MissionScenario::kTickDuration;
                elapsed += MissionScenario::kTickDuration) {
            scenario.advance(MissionScenario::kTickDuration);
            const int ammo = pUzi->ammoRemaining();
            if (ammo < previousAmmo) {
                shots.push_back(elapsed);
            }
            previousAmmo = ammo;
        }

        // All the magazine was fired, one trigger per game loop, with no gap
        REQUIRE( shots.size() == static_cast<size_t>(fullAmmo) );
        for (size_t i = 1; i < shots.size(); i++) {
            REQUIRE( shots[i] - shots[i - 1] <= 2 * MissionScenario::kTickDuration );
        }
        REQUIRE( pUzi->ammoRemaining() == 0 );
    }

}

/*!
 * @brief Places one of the player's agents with a Brain mod, that survives the shots it receives.
 * @param scenario The scenario where the agent is placed
 * @param tx Tile coordinate on the X axis
 * @param ty Tile coordinate on the Y axis
 * @param brain Version of its Brain mod
 * @return The new agent
 */
static PedInstance *addAgentWithBrain(MissionScenario &scenario, int tx, int ty,
        fs_knl::Mod::EModVersion brain) {
    PedInstance *pAgent = addSturdyPlayerAgent(scenario, tx, ty);
    pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_BRAIN, brain));
    // The faithful reaction gate is get_person_intelligence(p, 100) > 0; a plain
    // player agent (a passive target in most tests) keeps a neutral Intelligence.
    pAgent->initAllLevelsForIPAType(IPAStim::Intelligence,
        MissionScenario::kTestIPAAmount, MissionScenario::kTestIPADependency,
        MissionScenario::kTestIPAEffect);
    return pAgent;
}

/*!
 * @brief Advances time, one game loop at a time, until the ped has recovered from a hit.
 * @param scenario The scenario where the ped is placed
 * @param pPed The ped that has just been hit
 * @return Time in milliseconds until the end of the recoil
 */
static uint32_t advanceThroughRecoil(MissionScenario &scenario, PedInstance *pPed) {
    uint32_t elapsed = 0;
    while (pPed->isState(fs_knl::kPedActionStateHit) || elapsed == 0) {
        scenario.advance(MissionScenario::kTickDuration);
        elapsed += MissionScenario::kTickDuration;
    }
    return elapsed;
}

/*!
 * @brief Hits the target with a shot from the shooter.
 *
 * The shooter keeps its weapon: the faithful `person_intel` only tracks armed
 * `person_danger` candidates, so disarming it would immediately remove it from
 * the dangerous-ped list.
 * @param scenario The scenario where the peds are placed
 * @param pTarget The ped that is hit
 * @param pShooter The ped that shot, with a weapon in hand
 */
static void hitBy(MissionScenario &scenario, PedInstance *pTarget, PedInstance *pShooter) {
    scenario.hit(pTarget, pShooter);
}

/*!
 * @brief Returns the threat that a player agent fires at on its own.
 * @param pAgent One of the player's agents
 * @return Its target, or nullptr if it fires at no one
 */
static PedInstance *agentTargetOf(PedInstance *pAgent) {
    // The target now lives on the ped (person[0x2a]).
    return pAgent->targetPerson();
}

TEST_CASE( "Player agent autonomy", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;

    SECTION( "an agent holding a loaded pistol fires back at a guard that hit it within pistol range, as soon as the recoil is over") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        REQUIRE( pAgent->reactsToThreats() );
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);

        hitBy(scenario, pAgent, pGuard);
        // The armed guard would keep the agent in recoil, so it moves out of
        // range; a passive (unarmed) enemy agent stays as the tracked threat.
        pGuard->setPosition(TilePoint(30, 30, MissionScenario::kWalkLevel));
        scenario.addPed(PedInstance::kPedTypeAgent, 13, 10);
        advanceThroughRecoil(scenario, pAgent);

        // No aiming delay: the agent fires as soon as the recoil is over.
        REQUIRE( advanceUntilShot(scenario, pAgent) <= 3 * MissionScenario::kTickDuration );
    }

    SECTION( "an agent fires back at an armed police officer that hit it") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        REQUIRE( pAgent->reactsToThreats() );
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        const int ammo = pPistol->ammoRemaining();
        // Police get their own group and a loaded pistol. person_danger (0x31df0)
        // admits the armed officer to the sensor candidate list.
        PedInstance *pPolice = scenario.addPed(PedInstance::kPedTypePolice, 10, 10);
        scenario.giveWeapon(pPolice, fs_knl::Weapon::Pistol);
        pPolice->setStartHealth(100000, true);

        scenario.hit(pAgent, pPolice);
        advanceThroughRecoil(scenario, pAgent);
        advanceUntilShot(scenario, pAgent);

        REQUIRE( pAgent->trackedThreats().contains(pPolice) );
        REQUIRE( agentTargetOf(pAgent) == pPolice );
        REQUIRE( pPistol->ammoRemaining() < ammo );
    }

    SECTION( "an agent with no Intelligence boost hit by a guard never fires back on its own") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        // func_318fe gates on get_person_intelligence(p, 100) > 0.
        pAgent->initAllLevelsForIPAType(IPAStim::Intelligence, 0, 255, 0);
        REQUIRE_FALSE( pAgent->reactsToThreats() );
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        const int ammo = pPistol->ammoRemaining();
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);

        scenario.hit(pAgent, pGuard);
        scenario.advance(4000);

        // The unreactive agent does nothing about the threat.
        REQUIRE( pPistol->ammoRemaining() == ammo );
    }

    SECTION( "an agent with no weapon in hand draws a loaded weapon and fires back") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        pAgent->deselectWeapon();
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);

        scenario.hit(pAgent, pGuard);
        scenario.advance(4000);

        // Without an autonomy tier, the agent draws its loaded weapon like any
        // other reacting agent.
        REQUIRE( pAgent->selectedWeapon() == pPistol );
    }

    SECTION( "an agent hit by a threat beyond its weapon's range waits and does not move") {
        // 2560 units away: beyond the 1280 of the agent's pistol
        PedInstance *pAgent = addAgentWithBrain(scenario, 20, 10, fs_knl::Mod::MOD_V1);
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        const int ammo = pPistol->ammoRemaining();
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::LongRange);
        const TilePoint position = pAgent->position();

        scenario.hit(pAgent, pGuard);
        scenario.advance(4000);

        REQUIRE_FALSE( pAgent->trackedThreats().contains(pGuard) );
        REQUIRE( pPistol->ammoRemaining() == ammo );
        REQUIRE( pAgent->position().tx == position.tx );
        REQUIRE( pAgent->position().ty == position.ty );
    }

    SECTION( "an agent fires at a tracked threat that has not hit it") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        // A passive (unarmed) enemy agent within pistol range never hits the agent
        PedInstance *pThreat = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pThreat->setStartHealth(100000, true);

        advanceUntilShot(scenario, pAgent);

        // Without an autonomy tier, any tracked threat is engaged.
        REQUIRE( pAgent->trackedThreats().contains(pThreat) );
        REQUIRE( agentTargetOf(pAgent) == pThreat );
    }

    SECTION( "an agent under a move order does not stop to fire back, but still tracks threats; once it arrives, it fires back at once") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        const int ammo = pPistol->ammoRemaining();
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        // Build the static surface/spatial data the movement and LoS use.
        scenario.mission().buildNavigationGraph();
        // The destination stays within pistol range of the guard
        pAgent->addActionWalk(TilePoint(14, 10, MissionScenario::kWalkLevel), false);
        scenario.advance(MissionScenario::kTickDuration);

        hitBy(scenario, pAgent, pGuard);
        // One tick builds the dangerous-ped list, the next one scans it.
        scenario.advance(2 * MissionScenario::kTickDuration);
        REQUIRE( pAgent->trackedThreats().contains(pGuard) );

        // The agent walks to its destination without firing
        uint32_t walkTime = 0;
        while (pAgent->currentAction() != nullptr) {
            REQUIRE( walkTime < 5000 );
            REQUIRE( pPistol->ammoRemaining() == ammo );
            scenario.advance(MissionScenario::kTickDuration);
            walkTime += MissionScenario::kTickDuration;
        }
        REQUIRE( pAgent->position().tx == 14 );
        REQUIRE( pAgent->trackedThreats().contains(pGuard) );

        // No aiming delay: the agent fires as soon as it arrives.
        REQUIRE( advanceUntilShot(scenario, pAgent) <= 3 * MissionScenario::kTickDuration );
    }

    SECTION( "a player's order to fire takes over the agent's autonomous fire at once") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        hitBy(scenario, pAgent, pGuard);
        advanceUntilShot(scenario, pAgent);
        const fs_knl::WorldPoint guardLocW(pGuard->position());
        REQUIRE( pAgent->isFiringAutonomously() );

        // func_2601f (0x2601f) -> person_use_weapon (0x31ec0) -> state 0x2b
        // (USE_WEAPON): the shot fired on its own becomes an ordered one on the
        // spot and no longer counts as an autonomous burst.
        pAgent->addActionShootAt(guardLocW);
        REQUIRE_FALSE( pAgent->isFiringAutonomously() );

        // The autonomous fire resumes after the ordered shot (GUARD_AREA 0x33120
        // has no reaction timer, so it keeps firing at the fire-animation rate).
        advanceUntilShot(scenario, pAgent);
        REQUIRE( pAgent->isFiringAutonomously() );
    }

    SECTION( "ordered shots keep firing with no aim and no reaction delay") {
        // A plain agent (neutral Intelligence) does not react on its own, so every
        // shot here comes from the player's order.
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        const fs_knl::WorldPoint guardLocW(pGuard->position());
        REQUIRE_FALSE( pAgent->reactsToThreats() );

        // The player keeps ordering the agent to fire at the guard
        std::vector<uint32_t> shots;
        int ammo = pPistol->ammoRemaining();
        const uint32_t window = 20 * MissionScenario::kTickDuration;
        for (uint32_t elapsed = 0; elapsed < window; elapsed += MissionScenario::kTickDuration) {
            pAgent->addActionShootAt(guardLocW);
            scenario.advance(MissionScenario::kTickDuration);
            if (pPistol->ammoRemaining() < ammo) {
                shots.push_back(elapsed);
            }
            ammo = pPistol->ammoRemaining();
        }

        // No aim before the first shot, and no reaction delay between ordered
        // shots: each shot comes after the fire animation only.
        REQUIRE( shots.size() >= 3 );
        REQUIRE( shots[0] == 0 );
        for (size_t i = 1; i < shots.size(); i++) {
            requireTimeBetweenShots(shots[i] - shots[i - 1], 0);
        }
    }

    SECTION( "a move order given during an autonomous burst is carried out") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        scenario.mission().buildNavigationGraph();
        hitBy(scenario, pAgent, pGuard);
        advanceUntilShot(scenario, pAgent);

        pAgent->addActionWalk(TilePoint(14, 12, MissionScenario::kWalkLevel), false);

        uint32_t elapsed = 0;
        while (pAgent->position().tx != 14 || pAgent->position().ty != 12) {
            REQUIRE( elapsed < 20000 );
            scenario.advance(MissionScenario::kTickDuration);
            elapsed += MissionScenario::kTickDuration;
        }
    }

    SECTION( "an agent with no weapon in hand draws its best loaded weapon when it tracks a threat") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        REQUIRE( pAgent->reactsToThreats() );
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi);
        pAgent->deselectWeapon();
        scenario.advance(1000);
        REQUIRE( pAgent->selectedWeapon() == nullptr );

        // A passive (unarmed) enemy agent within the agent's perception range
        scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        scenario.advance(1000);

        REQUIRE( pAgent->selectedWeapon() == pUzi );
    }

    SECTION( "an agent holding an empty weapon draws a loaded one when it tracks a threat") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        fs_knl::WeaponInstance *pEmptyUzi = scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi, 0);
        REQUIRE( pAgent->selectedWeapon() == pEmptyUzi );

        // A passive (unarmed) enemy agent never hits the agent
        scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        uint32_t elapsed = 0;
        while (pAgent->selectedWeapon() != pPistol) {
            REQUIRE( elapsed < 2000 );
            scenario.advance(MissionScenario::kTickDuration);
            elapsed += MissionScenario::kTickDuration;
        }

        advanceUntilShot(scenario, pAgent);
        REQUIRE( pEmptyUzi->ammoRemaining() == 0 );
    }

    SECTION( "an agent holding a weapon keeps it, even if a better one is in its inventory") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Minigun);
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        // A passive (unarmed) enemy agent never hits the agent
        scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        advanceUntilShot(scenario, pAgent);

        REQUIRE( pAgent->selectedWeapon() == pPistol );
    }

    SECTION( "an agent draws a longer-range weapon when the selected one cannot reach the threat") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        // Eyes V3 so the agent tracks a guard beyond the pistol range
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V3));
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        fs_knl::WeaponInstance *pRifle = scenario.giveWeapon(pAgent, fs_knl::Weapon::LongRange);
        pAgent->deselectWeapon();
        pAgent->selectWeapon(pPistol);

        // A passive enemy agent 1792 units away: beyond the pistol (1280) but
        // within the long-range rifle (6144) and the agent's Eyes V3 perception.
        scenario.addPed(PedInstance::kPedTypeAgent, 19, 10);

        uint32_t elapsed = 0;
        while (pAgent->selectedWeapon() != pRifle) {
            REQUIRE( elapsed < 3000 );
            scenario.advance(MissionScenario::kTickDuration);
            elapsed += MissionScenario::kTickDuration;
        }
    }

    SECTION( "an agent holding a Persuadotron keeps it and does not fire") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        fs_knl::WeaponInstance *pPersuadotron = scenario.giveWeapon(pAgent, fs_knl::Weapon::Persuadatron);
        PedInstance *pThreat = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        scenario.advance(4000);

        REQUIRE( pAgent->trackedThreats().contains(pThreat) );
        REQUIRE( pAgent->selectedWeapon() == pPersuadotron );
        REQUIRE( agentTargetOf(pAgent) == nullptr );
    }

    SECTION( "an agent whose target dies fires at another tracked threat in range") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        // Eyes V1 track 2 threats
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V1));
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pTarget = scenario.addPed(PedInstance::kPedTypeAgent, 11, 10);
        PedInstance *pOther = scenario.addPed(PedInstance::kPedTypeAgent, 15, 10);
        pOther->setStartHealth(100000, true);
        advanceUntilShot(scenario, pAgent);
        REQUIRE( agentTargetOf(pAgent) == pTarget );

        pTarget->setHealth(0);
        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE( pTarget->isDead() );
        advanceUntilShot(scenario, pAgent);

        REQUIRE( agentTargetOf(pAgent) == pOther );
    }

    SECTION( "an agent fires at the nearest threat within its weapon's range without having been hit") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        // Passive (unarmed) enemy agents never hit the agent
        scenario.addPed(PedInstance::kPedTypeAgent, 16, 10);
        PedInstance *pNearest = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);

        advanceUntilShot(scenario, pAgent);

        REQUIRE( agentTargetOf(pAgent) == pNearest );
    }

    SECTION( "an agent keeps its target while it is tracked and in range, even when another threat comes closer") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        // Eyes V1 track 2 threats
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V1));
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pTarget = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pTarget->setStartHealth(100000, true);
        advanceUntilShot(scenario, pAgent);
        REQUIRE( agentTargetOf(pAgent) == pTarget );

        PedInstance *pCloser = scenario.addPed(PedInstance::kPedTypeAgent, 13, 10);
        pCloser->setStartHealth(100000, true);
        const int ammo = pPistol->ammoRemaining();
        scenario.advance(20 * MissionScenario::kTickDuration);

        REQUIRE( pAgent->trackedThreats().first() == pCloser );
        REQUIRE( pPistol->ammoRemaining() < ammo );
        REQUIRE( agentTargetOf(pAgent) == pTarget );
    }

    SECTION( "an agent with a shotgun ignores a tracked threat beyond 1024 units and fires at a closer one") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        // Eyes V1 track 2 threats within 1536 units
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V1));
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Shotgun);
        // 1280 units away: beyond the shotgun's 1024 range, still tracked
        scenario.addPed(PedInstance::kPedTypeAgent, 7, 10);
        PedInstance *pCloser = scenario.addPed(PedInstance::kPedTypeAgent, 14, 10);
        pCloser->setStartHealth(100000, true);

        advanceUntilShot(scenario, pAgent);

        REQUIRE( agentTargetOf(pAgent) == pCloser );
    }

    SECTION( "an agent with no tracked threat in range waits and does not move") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        // Eyes V2 perceive threats within 1792 units
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V2));
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        const int ammo = pPistol->ammoRemaining();
        // 1536 units away: beyond the faithful pistol detection range (1098)
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeAgent, 6, 10);
        const TilePoint position = pAgent->position();

        scenario.advance(4000);

        REQUIRE_FALSE( pAgent->trackedThreats().contains(pGuard) );
        REQUIRE( agentTargetOf(pAgent) == nullptr );
        REQUIRE( pPistol->ammoRemaining() == ammo );
        REQUIRE( pAgent->position().tx == position.tx );
        REQUIRE( pAgent->position().ty == position.ty );
    }

    SECTION( "an agent keeps its target when another threat appears farther away") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        // Eyes V1 track 2 threats within 1536 units
        pAgent->addMod(scenario.mod(fs_knl::Mod::MOD_EYES, fs_knl::Mod::MOD_V1));
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pNearest = scenario.addPed(PedInstance::kPedTypeAgent, 11, 10);
        pNearest->setStartHealth(100000, true);
        advanceUntilShot(scenario, pAgent);
        REQUIRE( agentTargetOf(pAgent) == pNearest );

        // A farther threat does not steal the target while it is still tracked.
        scenario.addPed(PedInstance::kPedTypeAgent, 16, 10);
        scenario.advance(MissionScenario::kTickDuration * 4);
        REQUIRE( agentTargetOf(pAgent) == pNearest );
    }

    SECTION( "an agent's automatic burst kills a weak enemy in a single burst") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi);
        // An armed guard is a person_danger candidate (an unarmed one is not);
        // with 1 HP and no armour it dies in the first burst.
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeGuard, 11, 10);
        scenario.giveWeapon(pEnemy, fs_knl::Weapon::Pistol);
        pEnemy->setStartHealth(1, true);

        // Original move_weapons (0x3a970): the weapon fires one trigger per game
        // loop while the aim gate is open and stops when the target dies. A weak
        // enemy therefore dies in one continuous burst, with no second burst after
        // the reaction delay.
        const std::vector<std::vector<uint32_t>> shots =
            recordShots(scenario, {pAgent}, 30 * MissionScenario::kTickDuration);

        REQUIRE( pEnemy->isDead() );
        REQUIRE_FALSE( shots[0].empty() );
        for (size_t i = 1; i < shots[0].size(); i++) {
            REQUIRE( shots[0][i] - shots[0][i - 1] <= 2 * MissionScenario::kTickDuration );
        }
        // The burst is over: the weapon fires no shot after the enemy died
        REQUIRE( pUzi->ammoRemaining() >= pUzi->getClass()->ammoCapacity() - 10 );
    }

    SECTION( "a player agent's autonomous automatic burst fires one shot per game loop until the magazine is empty") {
        // A player agent is sensor-driven: func_318fe (0x318fe) re-enters
        // GUARD_AREA (0x1c) every game loop the target is in sight, and
        // fn_S_PERSON_GUARD_AREA (0x33120) re-opens person[0x46] through
        // person_use_weapon. move_weapons (0x3a970) then fires one trigger per
        // game loop, so the burst is not time-bounded.
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi);
        // A sturdy unarmed enemy agent: the target survives, so the burst runs
        // until the magazine is empty.
        PedInstance *pEnemy = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pEnemy->setStartHealth(100000, true);

        const int fullAmmo = pUzi->ammoRemaining();
        std::vector<uint32_t> shots;
        int previousAmmo = fullAmmo;
        const uint32_t window = 100 * MissionScenario::kTickDuration;
        for (uint32_t elapsed = MissionScenario::kTickDuration; elapsed <= window;
                elapsed += MissionScenario::kTickDuration) {
            scenario.advance(MissionScenario::kTickDuration);
            const int ammo = pUzi->ammoRemaining();
            if (ammo < previousAmmo) {
                shots.push_back(elapsed);
            }
            previousAmmo = ammo;
        }

        REQUIRE( shots.size() == static_cast<size_t>(fullAmmo) );
        for (size_t i = 1; i < shots.size(); i++) {
            REQUIRE( shots[i] - shots[i - 1] <= 2 * MissionScenario::kTickDuration );
        }
        REQUIRE( pUzi->ammoRemaining() == 0 );
    }

    SECTION( "a strongly stimulated agent behaves like any other reacting agent") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        pAgent->initAllLevelsForIPAType(IPAStim::Intelligence, 255, 0, 255);
        REQUIRE( pAgent->reactsToThreats() );
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        fs_knl::WeaponInstance *pUzi = scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi);
        pAgent->deselectWeapon();
        scenario.addPed(PedInstance::kPedTypeAgent, 16, 10);
        PedInstance *pNearest = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        pNearest->setStartHealth(100000, true);

        // The agent draws its weapon at its first scan
        scenario.advance(1000);
        advanceUntilShot(scenario, pAgent);

        // It draws its best weapon and fires at the nearest threat without having been hit
        REQUIRE( pAgent->selectedWeapon() == pUzi );
        REQUIRE( agentTargetOf(pAgent) == pNearest );
    }
}

/*!
 * @brief Places a ped persuaded by the given agent, with a weapon in hand, that survives
 * the shots it receives.
 * @param scenario The scenario where the ped is placed
 * @param type Type of ped
 * @param tx Tile coordinate on the X axis
 * @param ty Tile coordinate on the Y axis
 * @param pPersuader The player's agent that persuades the ped
 * @param weapon Type of the weapon in its hand
 * @return The new persuaded ped
 */
static PedInstance *addArmedPersuadedPed(MissionScenario &scenario, PedInstance::PedType type,
        int tx, int ty, PedInstance *pPersuader, fs_knl::Weapon::WeaponType weapon) {
    PedInstance *pPed = scenario.addPersuadedPed(type, tx, ty, pPersuader);
    pPed->setStartHealth(100000, true);
    scenario.giveWeapon(pPed, weapon);
    return pPed;
}

TEST_CASE( "Persuaded peds firing", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;

    SECTION( "when an agent fires back on its own, its persuaded peds fire with it, without aiming") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        PedInstance *pCivilian = addArmedPersuadedPed(scenario, PedInstance::kPedTypeCivilian,
            12, 11, pAgent, fs_knl::Weapon::Pistol);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        hitBy(scenario, pAgent, pGuard);

        // Long enough for at least two autonomous shots of the agent
        std::vector<std::vector<uint32_t>> shots =
            recordShots(scenario, {pAgent, pCivilian}, 20 * MissionScenario::kTickDuration);

        // The agent aims then fires on the reaction timer; the civilian fires with each shot
        REQUIRE( shots[0].size() >= 2 );
        REQUIRE( shots[1].size() == shots[0].size() );
        for (size_t i = 0; i < shots[0].size(); i++) {
            REQUIRE( shots[1][i] <= shots[0][i] + MissionScenario::kTickDuration );
        }
    }

    SECTION( "persuaded peds still fire with an ordered shot, at the same point as their persuader") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pCivilian = addArmedPersuadedPed(scenario, PedInstance::kPedTypeCivilian,
            12, 11, pAgent, fs_knl::Weapon::Pistol);
        const int ammo = pCivilian->selectedWeapon()->ammoRemaining();

        pAgent->addActionShootAt(fs_knl::WorldPoint(TilePoint(10, 10, MissionScenario::kWalkLevel)));
        scenario.advance(MissionScenario::kTickDuration);

        REQUIRE( pCivilian->selectedWeapon()->ammoRemaining() == ammo - 1 );
    }

    SECTION( "a persuaded ped fires at its owner's cadence, whatever its own Reactivity") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        PedInstance *pCivilian = addArmedPersuadedPed(scenario, PedInstance::kPedTypeCivilian,
            12, 11, pAgent, fs_knl::Weapon::Pistol);
        // Unpersuaded, an enemy agent with Arms V3 would fire again after 125 + 600 ms
        // Placed so the two peds' fire lines do not cross each other (the shot
        // box makes an adjacent ped a valid target).
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 14, 13);
        pEnemyAgent->addMod(scenario.mod(fs_knl::Mod::MOD_ARMS, fs_knl::Mod::MOD_V3));
        pEnemyAgent->setStartHealth(100000, true);
        scenario.persuade(pEnemyAgent, pAgent);
        scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Pistol);
        const fs_knl::WorldPoint aimedLocW(TilePoint(10, 11, MissionScenario::kWalkLevel));

        // A persuaded ped has no timer of its own (fn_S_PERSON_PERSUADED 0x33370):
        // it fires with its owner. Both follow the same cadence however different
        // their own Reactivity would be.
        const uint32_t ownerDelay = static_cast<uint32_t>(pAgent->getAutonomousReactionDelay());
        REQUIRE( pCivilian->getAutonomousReactionDelay() == static_cast<int>(ownerDelay) );
        REQUIRE( pEnemyAgent->getAutonomousReactionDelay() == static_cast<int>(ownerDelay) );
        const std::vector<PedInstance *> persuaded = {pCivilian, pEnemyAgent};
        std::vector<std::vector<uint32_t>> shots(persuaded.size());
        for (uint32_t elapsed = 0; elapsed < 20 * MissionScenario::kTickDuration;
                elapsed += MissionScenario::kTickDuration) {
            std::vector<int> ammo;
            bool canFire = true;
            for (PedInstance *pPed : persuaded) {
                fs_knl::WeaponInstance *pWeapon = pPed->selectedWeapon();
                if (pWeapon == nullptr || pWeapon->ammoRemaining() <= 0) {
                    canFire = false;
                    break;
                }
                ammo.push_back(pWeapon->ammoRemaining());
            }
            if (!canFire) {
                break;
            }
            for (PedInstance *pPed : persuaded) {
                pPed->addActionShootAt(aimedLocW);
            }
            scenario.advance(MissionScenario::kTickDuration);
            for (size_t p = 0; p < persuaded.size(); p++) {
                fs_knl::WeaponInstance *pWeapon = persuaded[p]->selectedWeapon();
                if (pWeapon != nullptr && pWeapon->ammoRemaining() < ammo[p]) {
                    shots[p].push_back(elapsed);
                }
            }
        }

        REQUIRE( shots[0].size() >= 3 );
        REQUIRE( shots[1] == shots[0] );
        for (size_t i = 1; i < shots[0].size(); i++) {
            requireTimeBetweenShots(shots[0][i] - shots[0][i - 1], 0);
        }
    }
    SECTION( "a persuaded ped with an automatic weapon fires one shot per game loop with its persuader") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        PedInstance *pCivilian = addArmedPersuadedPed(scenario, PedInstance::kPedTypeCivilian,
            12, 11, pAgent, fs_knl::Weapon::Uzi);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Uzi);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        hitBy(scenario, pAgent, pGuard);

        // The original (move_weapons 0x3a970) fires one trigger per game loop
        // while the owner's aim gate is open: an automatic burst is not
        // time-bounded, and the persuaded ped fires with each of the shots.
        const std::vector<std::vector<uint32_t>> shots =
            recordShots(scenario, {pAgent, pCivilian}, 30 * MissionScenario::kTickDuration);

        REQUIRE( shots[0].size() >= 5 );
        REQUIRE( shots[1].size() == shots[0].size() );
        for (size_t i = 0; i < shots[0].size(); i++) {
            REQUIRE( shots[1][i] <= shots[0][i] + MissionScenario::kTickDuration );
        }
        for (size_t i = 1; i < shots[0].size(); i++) {
            REQUIRE( shots[0][i] - shots[0][i - 1] <= 2 * MissionScenario::kTickDuration );
        }
    }
    SECTION( "a persuaded ped with an automatic weapon ends its burst with its persuader's single shot") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V1);
        PedInstance *pCivilian = addArmedPersuadedPed(scenario, PedInstance::kPedTypeCivilian,
            12, 11, pAgent, fs_knl::Weapon::Uzi);
        scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);
        hitBy(scenario, pAgent, pGuard);

        // The agent fires as soon as it engages, then at the fire-animation rate
        const uint32_t window = 30 * MissionScenario::kTickDuration;
        const std::vector<std::vector<uint32_t>> shots =
            recordShots(scenario, {pAgent, pCivilian}, window);

        // Each burst of the civilian starts with a shot of the agent and is over before the next one
        REQUIRE( shots[0].size() >= 2 );
        size_t next = 0;
        for (size_t a = 0; a < shots[0].size(); a++) {
            // Past the window, so a civilian shot recorded on the last tick is
            // still attributed to the agent's last burst.
            const uint32_t end = a + 1 < shots[0].size()
                ? shots[0][a + 1] : window + MissionScenario::kTickDuration;
            INFO( "agent shot " << a << " at " << shots[0][a] << " ms" );
            REQUIRE( next < shots[1].size() );
            REQUIRE( shots[1][next] <= shots[0][a] + MissionScenario::kTickDuration );
            while (next < shots[1].size() && shots[1][next] < end) {
                next++;
            }
        }
        REQUIRE( next == shots[1].size() );
    }

    SECTION( "a threat near a persuaded ped but outside its persuader's tracked threats triggers no fire") {
        // Far from the guard, the agent does not track it, and would fire at it if it did
        PedInstance *pAgent = addAgentWithBrain(scenario, 2, 30, fs_knl::Mod::MOD_V3);
        REQUIRE( pAgent->reactsToThreats() );
        fs_knl::WeaponInstance *pAgentPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        PedInstance *pCivilian = addArmedPersuadedPed(scenario, PedInstance::kPedTypeCivilian,
            3, 30, pAgent, fs_knl::Weapon::Pistol);
        // An unarmed guard within pistol range of the civilian never hits it
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        pCivilian->setPosition(TilePoint(12, 10, MissionScenario::kWalkLevel));
        const int agentAmmo = pAgentPistol->ammoRemaining();
        const int civilianAmmo = pCivilian->selectedWeapon()->ammoRemaining();

        scenario.advance(4000);

        REQUIRE_FALSE( pAgent->trackedThreats().contains(pGuard) );
        REQUIRE( pAgentPistol->ammoRemaining() == agentAmmo );
        REQUIRE( pCivilian->selectedWeapon()->ammoRemaining() == civilianAmmo );
    }
}

TEST_CASE( "Peds in vehicles", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;

    SECTION( "a guard tracks and engages a player agent driving a car within its detection range") {
        PedInstance *pAgent = scenario.addPlayerAgent(12, 10);
        fs_knl::GenericCar *pCar = scenario.addCar(12, 10);
        pCar->setDriver(pAgent);
        REQUIRE( pAgent->isInVehicle() );
        PedInstance *pGuard = addArmedGuard(scenario, 10, 10);

        scenario.advance(320);

        REQUIRE( pGuard->trackedThreats().contains(pAgent) );
        REQUIRE( targetOf(pGuard) == pAgent );
    }

    SECTION( "an enemy agent in a vehicle neither scans nor fires on its own") {
        PedInstance *pAgent = addSturdyPlayerAgent(scenario, 12, 10);
        PedInstance *pEnemyAgent = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pEnemyAgent, fs_knl::Weapon::Pistol);
        const int ammo = pPistol->ammoRemaining();
        fs_knl::GenericCar *pCar = scenario.addCar(10, 10);
        pCar->setDriver(pEnemyAgent);

        scenario.advance(4000);

        REQUIRE( pEnemyAgent->trackedThreats().isEmpty() );
        REQUIRE( targetOf(pEnemyAgent) == nullptr );
        REQUIRE( pPistol->ammoRemaining() == ammo );
        REQUIRE( pAgent->health() == pAgent->startHealth() );
    }

    SECTION( "a player agent in a vehicle does not fire on its own") {
        PedInstance *pAgent = addAgentWithBrain(scenario, 12, 10, fs_knl::Mod::MOD_V3);
        REQUIRE( pAgent->reactsToThreats() );
        fs_knl::WeaponInstance *pPistol = scenario.giveWeapon(pAgent, fs_knl::Weapon::Pistol);
        const int ammo = pPistol->ammoRemaining();
        fs_knl::GenericCar *pCar = scenario.addCar(12, 10);
        pCar->setDriver(pAgent);
        // An unarmed guard within pistol range never hits the agent
        scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);

        scenario.advance(4000);

        REQUIRE( pAgent->trackedThreats().isEmpty() );
        REQUIRE( agentTargetOf(pAgent) == nullptr );
        REQUIRE( pPistol->ammoRemaining() == ammo );
    }

    SECTION( "after leaving the vehicle, a guard tracks threats again from its next scan") {
        PedInstance *pAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        fs_knl::GenericCar *pCar = scenario.addCar(10, 10);
        pCar->setDriver(pGuard);
        scenario.advance(1000);
        REQUIRE( pGuard->trackedThreats().isEmpty() );

        pCar->dropPassenger(pGuard);
        REQUIRE_FALSE( pGuard->isInVehicle() );
        // The original steps the pedestrian out beside the vehicle; the port
        // currently leaves it on the car's tile, where the car itself blocks
        // the sight ray. Place the guard beside the car to test the scan.
        pGuard->setPosition(TilePoint(10, 9, MissionScenario::kWalkLevel));

        // The sensor runs every tick: the guard scans as soon as it leaves the car.
        scenario.advance(MissionScenario::kTickDuration);
        REQUIRE( pGuard->trackedThreats().contains(pAgent) );
    }

    SECTION( "a guard put in a vehicle while engaging puts its weapon away and resumes its default actions") {
        PedInstance *pAgent = scenario.addPlayerAgent(12, 10);
        PedInstance *pGuard = scenario.addPed(PedInstance::kPedTypeGuard, 10, 10);
        pGuard->addToDefaultActions(new fs_knl::WaitAction(fs_knl::WaitAction::kWaitTime, 100000));
        pGuard->setCurrentActionWithSource(fs_knl::Action::kActionDefault);
        scenario.giveWeapon(pGuard, fs_knl::Weapon::Pistol);
        scenario.advance(1000);
        REQUIRE( targetOf(pGuard) == pAgent );

        fs_knl::GenericCar *pCar = scenario.addCar(10, 10);
        pCar->setDriver(pGuard);
        // The current shot is not interrupted: wait out the FOLLOW_AND_ATTACK
        // `50 - get_person_adrenlin(50)` ticks cycle before the chain resets.
        scenario.advance(8000);

        REQUIRE( targetOf(pGuard) == nullptr );
        REQUIRE_FALSE( pGuard->isArmed() );
        REQUIRE( pGuard->isCurrentActionFromSource(fs_knl::Action::kActionDefault) );
    }
}

TEST_CASE( "sight_colide uses the original data_5a510 column table", "[kernel][scenario][los]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();

    const int wx = 5 * 256 + 128;
    const int wy = 5 * 256 + 128;
    // The sight sample is person[8] + 0x80, i.e. the eye cell one level above
    // the walk level.
    const int ztile = MissionScenario::kWalkLevel + 1;
    const int wz = ztile * 128 + 64;

    // Empty column -> clear.
    REQUIRE_FALSE( mission.sightColide(wx, wy, wz) );

    // A slope is transparent to sight (original data_5a510[1..4] == 0), unlike
    // the movement-solidity test.
    scenario.patchTile(5, 5, ztile, MemoryTileManager::kTileIdSlopeSN);
    scenario.mission().buildNavigationGraph();
    REQUIRE_FALSE( mission.sightColide(wx, wy, wz) );

    // A wall blocks.
    scenario.patchTile(5, 5, ztile, MemoryTileManager::kTileIdWall);
    scenario.mission().buildNavigationGraph();
    REQUIRE( mission.sightColide(wx, wy, wz) );

    // z at/above 0x600 is off the top of the map -> no block.
    REQUIRE_FALSE( mission.sightColide(wx, wy, 0x600) );
}

/*!
 * @brief The flying-shot tile test (`checkBlockedBySight`) samples the original
 * `sight_colide`, so a slope crossed by a shot is transparent while the
 * movement-solid test would block it. Directly exercises
 * `checkIfBlockersInShootingLine` with `BlockerCriteria::useSightColide`, which
 * is what `InstantImpactShot` and `ProjectileShot` now use.
 */
TEST_CASE( "instant shot tile test follows sight_colide", "[kernel][scenario][shot]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();

    const int ztile = MissionScenario::kWalkLevel + 1;
    const int wx = 5 * 256 + 128;
    const int wy = 5 * 256 + 128;
    const int wz = ztile * 128 + 64;

    fs_knl::WorldPoint origin;
    origin.x = wx;
    origin.y = wy;
    origin.z = wz;
    fs_knl::WorldPoint target;
    target.x = 12 * 256 + 128;
    target.y = wy;
    target.z = wz;

    // Returns true when the shot is stopped before reaching the aim point.
    auto shotMask = [&]() {
        fs_knl::Mission::BlockerCriteria crits;
        crits.setBlocker = true;
        crits.useSightColide = true;
        crits.maxr = 4096;
        fs_knl::ShootableMapObject *pTarget = nullptr;
        fs_knl::WorldPoint impact = target;
        uint8_t mask = mission.checkIfBlockersInShootingLine(origin, crits, &pTarget, &impact);
        return std::make_tuple(mask, impact.x);
    };
    auto shotBlocked = [&]() {
        auto r = shotMask();
        return std::get<0>(r) != 1 || std::get<1>(r) != target.x;
    };

    // Empty column along the whole line -> the shot reaches the aim point.
    REQUIRE_FALSE( shotBlocked() );

    // A slope on the line is transparent to a shot (sight_colide type 1..4).
    scenario.patchTile(8, 5, ztile, MemoryTileManager::kTileIdSlopeSN);
    mission.buildNavigationGraph();
    REQUIRE_FALSE( shotBlocked() );

    // A wall on the line stops the shot; the impact is the blocking sample.
    scenario.patchTile(8, 5, ztile, MemoryTileManager::kTileIdWall);
    mission.buildNavigationGraph();
    REQUIRE( mission.sightColide(8 * 256 + 128, wy, wz) );
    REQUIRE( shotBlocked() );
}

/*!
 * @brief The explosion composition follows the original `func_1f88c` ring of
 * fire (state 0x34) instead of drawing a ball above every object that was hit.
 * The inner ring (radius 0x9c) emits ten `init_fireball` rising balls each, and
 * the outer rings only add ring-flame animations. This pins the R11 fix: the
 * fireballs come from the explosion origin, not from each hit object.
 */
TEST_CASE( "an explosion spawns the ring of fire and its rising fireballs",
           "[kernel][scenario][shot]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();

    fs_knl::WorldPoint origin;
    origin.x = 10 * 256 + 128;
    origin.y = 10 * 256 + 128;
    origin.z = MissionScenario::kWalkLevel * 128 + 64;
    fs_knl::Explosion::createExplosion(&mission, nullptr, origin, 512);

    // The state machine spawns the ring on the next tick, the inner ring emits
    // its ten fireballs on the tick after that. Advance exactly three ticks so
    // the fireballs exist before their short animation removes them.
    scenario.advance(3 * MissionScenario::kTickDuration);

    int balls = 0;
    int flames = 0;
    for (size_t i = 0; i < mission.numSfxObjects(); ++i) {
        auto *sfx = mission.sfxObjects(i);
        if (sfx->sfxType() == fs_knl::SFXObject::sfxt_ExplosionBall) {
            ++balls;
            // The ball is spawned one z-level above the ring, never four levels
            // above (the removed `correctZ` added 512).
            REQUIRE( sfx->tileZ() <= MissionScenario::kWalkLevel + 1 );
        } else if (sfx->sfxType() == fs_knl::SFXObject::sfxt_ExplosionFire) {
            ++flames;
        }
    }

    // 4 inner ring elements x 10 fireballs.
    REQUIRE( balls >= 40 );
    // 4 + 8 + 16 deterministic ring flames (plus up to 32 optional outer ones).
    REQUIRE( flames >= 28 );
}

/*!
 * @brief R11: the explosion now applies damage through the effect state
 * machine's per-tick `sprite_colide` boxes instead of one range-damage at
 * creation. A civilian on the blast tile is killed when the ring runs.
 */
TEST_CASE( "an explosion damages through the effect state machine",
           "[kernel][scenario][shot]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::PedInstance *pVictim =
        scenario.addPed(fs_knl::PedInstance::kPedTypeCivilian, 10, 10);

    fs_knl::WorldPoint origin;
    origin.x = 10 * 256 + 128;
    origin.y = 10 * 256 + 128;
    origin.z = MissionScenario::kWalkLevel * 128 + 64;
    fs_knl::Explosion::createExplosion(&mission, nullptr, origin, 512);

    // The damage is no longer applied when the explosion is created.
    REQUIRE( pVictim->isAlive() );

    scenario.advance(30 * MissionScenario::kTickDuration);
    REQUIRE_FALSE( pVictim->isAlive() );
}

/*!
 * @brief R11 check: the explosion state machine must still damage vehicles
 * through `sprite_colide`. A car at the blast tile takes the fixed 300
 * explosion damage.
 */
TEST_CASE( "an explosion damages a vehicle through sprite_colide",
           "[kernel][scenario][shot]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::GenericCar *pCar = scenario.addCar(10, 10);
    pCar->setStartHealth(600, true);

    fs_knl::WorldPoint origin;
    origin.x = 10 * 256 + 128;
    origin.y = 10 * 256 + 128;
    origin.z = MissionScenario::kWalkLevel * 128 + 64;
    fs_knl::Explosion::createExplosion(&mission, nullptr, origin, 512);

    const int before = pCar->health();
    scenario.advance(4 * MissionScenario::kTickDuration);
    REQUIRE( pCar->health() < before );
}

/*!
 * @brief A car is returned by the shot ray, so a bullet weapon reaches
 * `GenericCar::handleHit` (original `bullet_colide`/`func_13d1e`). This is
 * the path the minigun uses to whittle a vehicle down.
 */
TEST_CASE( "a car is a shot blocker", "[kernel][scenario][shot]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();
    fs_knl::GenericCar *pCar = scenario.addCar(12, 10);
    pCar->setStartHealth(600, true);
    // The shot object scan uses the dynamic spatial grid, rebuilt each tick.
    scenario.advance(MissionScenario::kTickDuration);

    fs_knl::WorldPoint origin;
    origin.x = 5 * 256 + 128;
    origin.y = 10 * 256 + 128;
    origin.z = MissionScenario::kWalkLevel * 128 + 64;
    fs_knl::WorldPoint aim;
    aim.x = 12 * 256 + 128;
    aim.y = 10 * 256 + 128;
    aim.z = MissionScenario::kWalkLevel * 128 + 64;

    fs_knl::Mission::BlockerCriteria crits;
    crits.setBlocker = true;
    crits.useSightColide = true;
    crits.maxr = 4096;
    crits.shotMargin = 0x40;
    fs_knl::ShootableMapObject *pTarget = nullptr;
    fs_knl::WorldPoint impact = aim;
    mission.checkIfBlockersInShootingLine(origin, crits, &pTarget, &impact);
    INFO( "pTarget=" << (void *)pTarget << " car=" << (void *)pCar );
    REQUIRE( pTarget == pCar );
}

/*!
 * @brief A destroyed car must stop burning: the burning animation loops for the
 * original 0x64-tick fire timer then `Vehicle::handleAnimationEnded` plays the
 * burnt frame.
 */
TEST_CASE( "a burning car switches to the burnt frame after the fire timer",
           "[kernel][scenario][vehicle]" ) {
    MissionScenario scenario;
    fs_knl::GenericCar *pCar = scenario.addCar(5, 5);
    pCar->setAnimations(2, 8);
    pCar->setStartHealth(0, true);
    pCar->playAnimation(pCar->burningAnimation());
    REQUIRE( pCar->currentAnimationId() == pCar->burningAnimation() );

    scenario.advance(11000);
    REQUIRE( pCar->currentAnimationId() == pCar->burntAnimation() );
}

/*!
 * @brief Regression for the R11 fireball fountain: a state handler that calls
 * `playEffectAnimation` and then waits for `animate_model` to end must not
 * restart the animation every tick, otherwise it spawns fireballs forever (the
 * columns of fire seen on screen).
 */
TEST_CASE( "explosion effects expire instead of spawning fireballs forever",
           "[kernel][scenario][shot]" ) {
    MissionScenario scenario;
    fs_knl::Mission &mission = scenario.mission();

    fs_knl::WorldPoint origin;
    origin.x = 10 * 256 + 128;
    origin.y = 10 * 256 + 128;
    origin.z = MissionScenario::kWalkLevel * 128 + 64;
    fs_knl::Explosion::createExplosion(&mission, nullptr, origin, 512);

    // The ring, ring flames and rising fireballs all run their animation to the
    // end and remove themselves; nothing may be left (and, with the bug, the
    // list would keep growing).
    scenario.advance(80 * MissionScenario::kTickDuration);
    REQUIRE( mission.numSfxObjects() == 0 );
}

/*!
 * The Minigun handler (func_3add0, 0x3add0) fires five projectiles per trigger,
 * each with its own `random(dev) - dev/2` heading offset. The port must roll a
 * fresh deviation per projectile (`InstantImpactShot::diffuseImpact`), not once
 * per burst, so the five impacts do not stack on one point.
 */
TEST_CASE( "a minigun spreads one deviation per projectile", "[kernel][scenario][engagement]" ) {
    MissionScenario scenario;
    PedInstance *pTarget = scenario.addPlayerAgent(20, 10);
    pTarget->setStartHealth(100000, true);
    PedInstance *pShooter = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    pShooter->setStartHealth(100000, true);
    // A neutral Perception level gives the full deviation (15 - 0).
    pShooter->initAllLevelsForIPAType(IPAStim::Perception, 128, 128, 128);
    REQUIRE( pShooter->getAccuracyDeviation() == 15 );
    scenario.giveWeapon(pShooter, fs_knl::Weapon::Minigun);

    pShooter->addActionShootAt(fs_knl::WorldPoint(pTarget->position()),
        fs_knl::kShotOrdered);
    scenario.advance(MissionScenario::kTickDuration);

    REQUIRE( scenario.mission().numSfxObjects() >= 5 );
    std::set<std::pair<int, int>> impactPoints;
    for (size_t i = 0; i < scenario.mission().numSfxObjects(); i++) {
        const fs_knl::TilePoint &tp = scenario.mission().sfxObjects(i)->position();
        impactPoints.insert({tp.tx * 256 + tp.ox, tp.ty * 256 + tp.oy});
    }
    // Five independent deviations cannot all land on one point.
    REQUIRE( impactPoints.size() > 1 );
}

TEST_CASE( "a ped killed while burning stops and keeps its death animation", "[kernel][scenario][ped]" ) {
    // Regression for the `-m 2` session where a killed agent kept "running
    // around and came alive again". A ped shot dead while it is still in the
    // walk phase of `WalkBurnHitAction` (the fire/explosion reaction) used to
    // keep executing that action: it went on sliding along its random heading
    // and replaying the walk-burn animation over the death pose.
    MissionScenario scenario;
    PedInstance *pPed = scenario.addPed(PedInstance::kPedTypePolice, 5, 5);
    // Real police animation base, so the death pose is a distinct id.
    pPed->setAnimations(0x341);
    pPed->setStartHealth(1, true);
    PedInstance *pFlamer = scenario.addPed(PedInstance::kPedTypeAgent, 10, 5);
    scenario.giveWeapon(pFlamer, fs_knl::Weapon::Flamer);
    PedInstance *pShooter = scenario.addPed(PedInstance::kPedTypeAgent, 5, 10);
    scenario.giveWeapon(pShooter, fs_knl::Weapon::Pistol);

    // The flamer starts the burning reaction (the ped runs around on fire).
    scenario.hit(pPed, pFlamer);
    scenario.advance(3 * MissionScenario::kTickDuration);
    REQUIRE_FALSE( pPed->isDead() );
    REQUIRE( pPed->isState(fs_knl::kPedActionStateHit) );

    // A bullet kills it while that reaction is still in its walk phase.
    scenario.hit(pPed, pShooter);
    REQUIRE( pPed->isDead() );

    const fs_knl::WorldPoint atDeath(pPed->position());
    const uint16_t animAtDeath = pPed->currentAnimationBase();
    REQUIRE( animAtDeath == 0x341 + 205 );

    // The corpse stays where it fell and holds the dead pose.
    scenario.advance(10 * MissionScenario::kTickDuration);
    const fs_knl::WorldPoint after(pPed->position());
    REQUIRE( after.x == atDeath.x );
    REQUIRE( after.y == atDeath.y );
    REQUIRE( pPed->currentAnimationBase() == animAtDeath );
}

/*!
 * The original sets a single pending damage flag that `affect_person` consumes
 * once per state pass, so a whole burst (or a whole CP team's miniguns) landing
 * in the same tick causes ONE reaction. The port used to stack a
 * `RecoilHitAction` per shooter because `kPedActionStateHit` is only entered
 * when the queued action starts its `executeAction` pass, which pinned the
 * target for as many animation lengths as there were shooters.
 */
TEST_CASE( "simultaneous hits queue a single reaction", "[kernel][engagement]" ) {
    MissionScenario scenario;
    PedInstance *pTarget = addSturdyPlayerAgent(scenario, 12, 10);
    PedInstance *pShooter = scenario.addPed(PedInstance::kPedTypeAgent, 10, 10);
    // A passive shooter: it must not fire back and add hits of its own.
    pShooter->setHostileCombat(false);
    scenario.giveWeapon(pShooter, fs_knl::Weapon::Pistol);

    // Three projectiles from different shooters resolve before the target's
    // next ped pass: they must collapse into one queued reaction.
    scenario.hit(pTarget, pShooter);
    scenario.hit(pTarget, pShooter);
    scenario.hit(pTarget, pShooter);

    int queuedReactions = 0;
    for (fs_knl::MovementAction *pAction = pTarget->currentAction();
            pAction != nullptr && pAction->type() == fs_knl::Action::kActTypeHit;
            pAction = pAction->next()) {
        ++queuedReactions;
    }
    REQUIRE( queuedReactions == 1 );
}
