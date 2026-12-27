/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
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

#ifndef MISSION_H
#define MISSION_H

#include <string>
#include <vector>
#include <set>

#include "fs-utils/common.h"
#include "fs-kernel/model/static.h"
#include "fs-kernel/model/sfxobject.h"
#include "fs-kernel/model/map.h"
#include "fs-kernel/model/leveldata.h"
#include "fs-kernel/model/pathsurfaces.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/ia/cpai.h"
#include "fs-kernel/mgr/weaponmanager.h"

namespace fs_knl {

class Vehicle;
class PedInstance;
class Agent;
class ObjectiveDesc;
class ProjectileShot;
class GaussGunShot;

/*!
 * One entry of the global dangerous-ped list, the port's `data_60674`/
 * `data_60676` pair built by `person_danger` (0x31df0). `flags` is the
 * `data_60676` word: bit 0 `fatal_weapon` non-zero, bit 3 `person[0x46]`
 * (aim gate) non-zero, bit 4 non-CP agent (`person[0x1c] & 0x2`), bit 5
 * CP-controlled (`person[0x1d] & 0x10`). A ped with no bit set is not added.
 */
struct DangerEntry {
    //! The dangerous ped (`data_60674` + `level__things_base`).
    PedInstance *pPed;
    //! The `data_60676` flags word.
    uint8_t flags;
};

/*!
 * A player order packet. The original builds it every frame in
 * `process_players_turn`/`make_packet` and `single_play` (0x25560) executes it
 * through `process_action` (0x25a10) and the `jpt_25A67` handlers. `type` uses
 * the same values as `CPProcessAction`; `tile`/`point` are the destination/aim
 * and `pTarget` is the clicked object (the port replaces the original thing
 * index with a real object pointer).
 */
struct PlayerCommand {
    uint8_t type = kCPActNone;
    TilePoint tile;
    WorldPoint point;
    MapObject *pTarget = nullptr;
    //! Inventory index selected in the weapon panel (packets 0x05/0x25), or the
    //! original weapon type code for 0x16 (weapon of type).
    uint8_t weaponIndex = 0;
    //! Leader of the selection for a weapon-select order (port side): the leader
    //! takes the exact inventory slot while the others follow its weapon type.
    PedInstance *pLeader = nullptr;
    //! True when a Medikit/EnergyShield selection must be applied to everyone.
    bool applySelectionToAll = false;
};

/*!
 * A class that holds mission statistics.
 */
class MissionStats {
public:
    void init(size_t nbAgents);

    int nbOfShots() { return nbOfShots_; }
    int precision() { return nbOfHits_ * 100 / nbOfShots_; }
    int enemyKilled() { return enemyKilled_;}
    int criminalKilled() { return criminalKilled_;}
    int civilKilled() { return civilKilled_;}
    int policeKilled() { return policeKilled_;}
    int guardKilled() { return guardKilled_;}
    int convinced() { return convinced_;}
    /*!
     * Money the persuaded peds pay at mission end (original
     * `transfer_people_into_player`, 0x246d0), summed with
     * `CountryEconomy::persuasionReward`.
     */
    int convincedReward() { return convincedReward_; }
    uint32_t missionDuration() { return missionDuration_; }
    size_t nbAgents() { return nbAgents_; }
    size_t nbAgentCaptured() { return nbAgentCaptured_; }

    //! Increments the number of shots by the given amount
    void incrShots(int shots) { nbOfShots_ += shots; }
    //! Increments the number of hits by one
    void incrHits() { nbOfHits_++; }
    //! Increments the number of hits by the given amount
    void incrHits(int hits) { nbOfHits_ += hits; }
    void incrEnemyKilled() { enemyKilled_++; }
    void incrCriminalKilled() { criminalKilled_++; }
    void incrCivilKilled() { civilKilled_++; }
    void incrGuardKilled() { guardKilled_++; }
    void incrPoliceKilled() { policeKilled_++; }
    //!
    void incrAgentCaptured() { nbAgentCaptured_++; }
    //!
    void incrConvinced() { convinced_++; }
    //! Adds the mission-end reward paid by a persuaded ped.
    void incrConvincedReward(int reward) { convincedReward_ += reward; }
    //!
    void incrMissionDuration(uint32_t elapsed) { missionDuration_ += elapsed; }
private:
    /*! How many agents participated in the mission. */
    size_t nbAgents_;
    /*! How many time did the mission last. */
    uint32_t missionDuration_;
    /*! How many opposing agents where captured.*/
    size_t nbAgentCaptured_;
    /*! How many opposing agents where killed.*/
    int enemyKilled_;
    /*! How many criminal where killed.*/
    int criminalKilled_;
    /*! How many civilian where killed.*/
    int civilKilled_;
    /*! How many policemen where killed.*/
    int policeKilled_;
    /*! How many guards where killed.*/
    int guardKilled_;
    /*! How many people where convinced.*/
    int convinced_;
    /*! Money paid by the persuaded peds at mission end.*/
    int convincedReward_;
    /*! How many times did agents shoot.*/
    int nbOfShots_;
    /*! How many times did agents hit.*/
    int nbOfHits_;
};

/*!
 * Contains information read from original mission data file.
 */
class Mission {
public:
    /*!
     * List of all possible mission status.
     */
    enum Status {
        /*! Mission is currently running.*/
        kMissionStatusRunning = 0,
        /*! Player left the mission without finishing it.*/
        kMissionStatusAborted = 1,
        /*! Player finished the mission with failure.*/
        kMissionStatusFailed = 2,
        /*! Player finished the mission with success.*/
        kMissionStatusCompleted = 3
    };

    //! Bit mask for methods on checking on blockers
    static const uint8_t kBMaskBlockerTargetInRange;
    static const uint8_t kBMaskBlockerTargetOutOfMap;
    static const uint8_t kBMaskBlockerTargetObjectUpdated;
    static const uint8_t kBMaskBlockerTargetPosUpdated;
    static const uint8_t kBMaskBlockerBlockedByTile;

    /*!
     * Fixed simulation timestep in milliseconds.
     *
     * The original advances every object by one fixed step per main-loop
     * iteration, and `process_day` (0x18810) throttles the loop: it busy-waits
     * until the timer callback has incremented the frame counter `data_60b50`
     * up to `game_speed` (single-player, `game_speed >= 3`). The timer is
     * programmed at 72 Hz in `OpenIKeyboard_0` (0x27af0): the PIT divisor
     * `0x4000` (~72.8 Hz) with no sound card, or `AIL_set_timer_frequency(timer2,
     * 0x48)` = 72 Hz with sound. With the default `game_speed = 7` one
     * iteration therefore takes `7 / 72 s ≈ 97 ms`, i.e. ~10.3 Hz. The ~70 Hz
     * mode-13h VBI wait (`ASM_LbScreenWaitVbi`) is only an upper bound and does
     * not set the cadence.
     *
     * The port feeds the mission this constant step instead of the variable,
     * FPS-dependent frame time so a mission is deterministic and matches the
     * original. All gameplay durations are expressed in milliseconds and scale
     * linearly with the step.
     */
    static constexpr uint32_t kSimulationTickMs = 1000 * 7 / 72;  // ≈ 97 ms, ~10.3 Hz

    Mission();
    virtual ~Mission();

    //! Initialize the mission with mapInfos and a map
    bool init(Map *pMap);

    /**
     * @name Mission attibutes
     */
    ///@{
    /*!
     * Returns the map used for the mission.
     */
    Map * map() const { return p_map_; }

    //! Return the minimap for this mission
    MiniMap * getMiniMap() { return p_minimap_; }
    /*!
     * Returns the current squad.
     */
    Squad * getSquad() const { return squad_.get(); }
    /*!
     * @brief Returns the members of the player's tactical network.
     * A member is one of the player's agents that is alive, not persuaded,
     * not in a vehicle and has a Brain V3. Enemy agents are never members.
     * @return The members, in squad order
     */
    std::vector<PedInstance *> tacticalNetwork() const;
    /*!
     * @brief Tells whether the given ped is a member of the player's tactical network.
     * @param pPed The ped
     * @return true if pPed is one of the members returned by tacticalNetwork()
     */
    bool isTacticalNetworkMember(PedInstance *pPed) const;
    ///@}

    /**
     * @name Mission life cycle and objectives
     */
    ///@{
    //! Starts the mission.
    void start(WeaponManager& weaponMgr);
    //! Ends mission with the given status
    void endWithStatus(Status status);
    //! Update mission state
    void handleTick(uint32_t elapsed, uint32_t diff);

    /*!
     * Advances the level wind (original `move_worlds`, 0x292d0): once per
     * simulation tick the wind direction wanders by `random(9) - 2` angle
     * units and the vector is recomputed from the 8.8 sine/cosine tables at
     * the fixed magnitude `data_9bc77` (0x10). It is called at the start of
     * the movement phase, before projectiles/effects are advanced, matching
     * `move_it` (0x29250).
     */
    void moveWorlds();
    //! Current wind X drift per tick (original `level__Worlds`, 0x9bc70).
    int windDx() const { return windDx_; }
    //! Current wind Y drift per tick (original `data_9bc72`).
    int windDy() const { return windDy_; }
    //! Current wind direction index (original `data_9bc78`), for tests.
    uint8_t windAngle() const { return windAngle_; }

    //! Original `data_55302`: the police alarm-sample cooldown (0xc8 ticks).
    static constexpr int kPoliceAlarmCooldown = 0xc8;
    /*!
     * Decrements the police alarm cooldown once per tick, the head of
     * `person_intel` (0x31830) called from `move_people` (0x34110).
     */
    void tickPoliceAlarm() { if (policeAlarmCooldown_ > 0) --policeAlarmCooldown_; }
    /*!
     * Original `person_intel`: when a police ped enters GIVE_WARNING the alarm
     * sample is only played (and rearmed to 0xc8) when the cooldown is zero.
     * The port has no alarm sample, but keeps the faithful gate (inventory B5).
     * @return true when the alarm would have played
     */
    bool requestPoliceAlarm() {
        if (policeAlarmCooldown_ != 0) {
            return false;
        }
        policeAlarmCooldown_ = kPoliceAlarmCooldown;
        return true;
    }
    //! Current police alarm cooldown, for tests (original `data_55302`).
    int policeAlarmCooldown() const { return policeAlarmCooldown_; }

    //! Returns true if mission status is failed
    bool failed() { return status_ == kMissionStatusFailed; }
    //! Returns true if mission status is completed
    bool completed() { return status_ == kMissionStatusCompleted; }
    //! Returns true if mission is ongoing
    bool isRunning() { return status_ == kMissionStatusRunning; }
    //! Returns mission status
    Status getStatus() { return status_; }

    //! Adds an objective for the mission
    void addObjective(ObjectiveDesc *pObjective) { objectives_.push_back(pObjective); }
    //! Check if objectives are completed or failed
    void checkObjectives();
    void objectiveMsg(std::string& msg);

    /*!
     * Queues the current player order packet (original `packets[slot]`). Only
     * one order is pending at a time, like the original single-player packet.
     */
    void queuePlayerCommand(const PlayerCommand &cmd, const std::vector<PedInstance *> &agents);
    /*!
     * Executes the queued player order on the selected agents. Mirror of
     * `single_play` (0x25560) -> `process_action`: it runs once per simulation
     * tick, before the ped action/state pass.
     */
    void processPlayerCommands();
    ///@}

    //*************************************
    // Map objects
    //*************************************
    size_t numPeds() { return peds_.size(); }
    PedInstance *ped(size_t i) { return peds_[i]; }
    void addPed(PedInstance *p) { peds_.push_back(p); }

    size_t numVehicles() const { return vehicles_.size(); }
    Vehicle * vehicle(size_t i) const { return vehicles_[i]; }
    void addVehicle(Vehicle *pVehicle) { vehicles_.push_back(pVehicle); }

    /*!
     * @brief Tells whether a train occupies the given map tile.
     *
     * Port of the `MapWho` scan of the `kTrainStop` column handler
     * (0x12520 / 0x12720): the original looks for a thing of type 2 (vehicle)
     * whose sub-type is 5/6/9/10 (train head/body, normal or damaged). The
     * tile is indexed by the object's world position (x / 256, y / 256).
     * @param tx Tile X coordinate
     * @param ty Tile Y coordinate
     */
    bool hasTrainAtTile(int tx, int ty) const;

    size_t numWeaponsOnGround() { return weaponsOnGround_.size(); }
    WeaponInstance *weaponOnGround(size_t i) { return weaponsOnGround_[i]; }
    void addWeaponToGround(WeaponInstance *w);
    void removeWeaponOnGround(WeaponInstance *pWeapon);

    //! Return the numbers of Static
    size_t numStatics() { return statics_.size(); }
    //! Return a raw pointer to the Static at given position
    Static *statics(size_t i) { return statics_.at(i).get(); }
    //! Add a Static object to manage
    void addStatic(std::unique_ptr<Static> aStatic);

    //! Return the numbers of SfxObjects
    size_t numSfxObjects() {return sfx_objects_.size(); }
    //! Return a raw pointer to the SfXObject at given position
    SFXObject *sfxObjects(size_t i) { return sfx_objects_.at(i).get(); }
    //! Add an SfxObject to manage
    void addSfxObject(std::unique_ptr<SFXObject> so);

    //! Adds the given ProjectileShot to the list of animated shots.
    void addProjectileShot(std::unique_ptr<ProjectileShot> shot);

    /*!
     * Adds the given PedInstance to the list of armed peds.
     * \param pPed The ped to add
     */
    void addArmedPed(PedInstance *pPed) {
        armedPedsVec_.push_back(pPed);
    }
    /*!
     * Rebuilds the global dangerous-ped list, a faithful port of the
     * `person_danger` pass of `move_people` (0x34110, 0x31df0). Once per tick
     * it scans every ped, skips the dead (`person[0xb] & 1`), the non
     * agent/police/guard classes (`person[0x1c] & 0xe == 0`) and the persuaded
     * (`person[0x20] != 0`), then records the `data_60676` flags: bit 0
     * `fatal_weapon` (`Weapon::dangerRating`), bit 3 `person[0x46]` (aim gate,
     * not modelled), bit 4 non-CP agent, bit 5 CP-controlled. A ped with
     * `flags == 0` is not appended. The original builds the list at the end of
     * the people pass and `person_intel` (the sensor/panic trigger) consumes it
     * on the following tick, so the port calls this at the end of `handleTick`;
     * consumers (`PanicComponent`, the police reaction) read the previous tick's
     * list, matching the original's one-tick lag. `armedPedsVec_` is the bit-0
     * subset.
     */
    void buildDangerList();
    //! `data_60676` bit 0: the ped's `fatal_weapon` rating is non-zero.
    static constexpr uint8_t kDangerFlagLethalWeapon = 0x01;
    //! `data_60676` bit 3: `person[0x46]` (aim gate) is non-zero.
    static constexpr uint8_t kDangerFlagWeaponInUse = 0x08;
    //! `data_60676` bit 4: a non-CP agent (`person[0x1c] & 0x2`).
    static constexpr uint8_t kDangerFlagAgent = 0x10;
    //! `data_60676` bit 5: CP-controlled (`person[0x1d] & 0x10`).
    static constexpr uint8_t kDangerFlagCP = 0x20;
    /*!
     * Returns the number of entries in the global dangerous-ped list
     * (`data_60674`), rebuilt each tick by `buildDangerList()`.
     */
    size_t numDangerousPeds() const { return dangerList_.size(); }
    //! Returns the dangerous-ped entry at the given index (`data_60674[i]`).
    const DangerEntry &dangerEntry(size_t i) const { return dangerList_[i]; }
    /*!
     * Returns the number of currently armed peds.
     */
    size_t numArmedPeds() { return armedPedsVec_.size(); }
    /*!
     * Return the PedInstance at the given index.
     * \param i Index of the projectile
     * \return The ped found.
     */
    PedInstance *armedPedAtIndex(size_t i) { return armedPedsVec_[i]; }
    /*!
     * Removes given ped from the list of armed peds.
     * \param pPed The ped to remove
     */
    void removeArmedPed(PedInstance *pPed);

    //! Return true if ped has escaped the map
    bool hasEscaped(PedInstance *pPed);
    //! Indicate that the ped has escaped
    void escape(PedInstance *pPed);

    //! Search for an object of given nature and given position
    MapObject * findObjectWithNatureAtPos(int tilex, int tiley, int tilez,
        MapObject::ObjectNature nature, size_t *searchIndex);

    /*! Return the mission statistics. */
    MissionStats *stats() { return &stats_; }

    //! The computer-player (rival syndicate) AI turn loop.
    CPManager &cpManager() { return cp_manager_; }

    //! Build the walkability graph used for pedestrian pathfinding.
    bool buildNavigationGraph();
    void clrNavigationGraph();
    //! Return true if we can find a tile that is reachable by ped
    bool findReachableTileFromBase(TilePoint &mtp);
    bool getWalkableClosestByZ(TilePoint &mtp);
    //! Exposed for tests: the flood-fill `kWalkable` flag at a tile.
    bool isTileReachableAt(int tx, int ty, int tz) const;

    /*!
     * @brief Adjusts a clicked sub-tile position onto an isometric slope.
     * The four helpers handle one slope direction each; they are exposed so the
     * slope position tests can check the whole sub-tile range (both halves).
     * They return `TilePoint::invalid()` when the adjusted point falls outside
     * a reachable tile of the same slope.
     */
    TilePoint adjustForSlopeSN(const TilePoint &point);
    TilePoint adjustForSlopeNS(const TilePoint &point);
    TilePoint adjustForSlopeEW(const TilePoint &point);
    TilePoint adjustForSlopeWE(const TilePoint &point);

    /*!
     * @brief Tells whether a ped can stand at the given world position.
     *
     * This is the port of the original `i_can_walk_here`: the ground altitude
     * found by the `get_altitude_point1/2` probes must be within 0x20 of z.
     * @param pos The probe (cursor) world position to test
     * @param objectPos The object's own world position; its tile gives the
     *     dispatch column type
     * @param forcePoint1 The object-flag short-circuit (see
     *     `PedInstance::walkProbeUsesPoint1`): always use
     *     `get_altitude_point1`.
     * @return true if the tile at the position is walkable
     */
    bool isWalkableAt(const WorldPoint &pos, const WorldPoint &objectPos,
            bool forcePoint1 = false) const;

    /*!
     * Convenience overload where the probe point is also the object tile.
     */
    bool isWalkableAt(const WorldPoint &pos, bool forcePoint1 = false) const;

    /**
     * @name Shooting verification
     */
    ///@{
    //! A list of criterias to search for a blocker
    struct BlockerCriteria {
        //! Set to true to get the blocker in return
        bool setBlocker;
        //! Check blockers only for map elements not objects.
        bool checkTileOnly;
        //! Use the original flying-shot tile sample (`sight_colide`, 0x12150)
        //! instead of `checkBlockedByTile`. Slopes (0x01..0x04) and the light
        //! handrail (0x0C) are transparent to a shot, while the movement solid
        //! test blocks them. Set by the shot impact resolution (see C2 in
        //! re/docs/12-fidelity-inventory.md).
        bool useSightColide;
        //! maximum distance to check for blockers
        double maxr;
        //! The object that is at the origin of the shoot
        ShootableMapObject *pOrigin;
        //! Constructor
        BlockerCriteria() : setBlocker(false), checkTileOnly(false), useSightColide(false), maxr(-1.0), pOrigin(nullptr) {}
    };

    //! Check if a tile is blocking the line between originLoc and pTargetPosW
    uint8_t checkBlockedByTile(const WorldPoint & originLoc, WorldPoint *pTargetPosW, bool updateLoc, double distanceMax, double *pFinalDest = nullptr);
    /*!
     * @brief Check if a tile blocks a flying shot between originLoc and pTargetPosW.
     *
     * Like `checkBlockedByTile`, but the column test is the original `sight_colide`
     * sample (0x12150) and the ray is marched in `range >> 7` steps along the
     * `sin8/cos8` heading, matching the `move_effects` projectile step. Slopes are
     * transparent (see `sightColide`). Used by the shot impact resolution.
     * @return the same bitmask as `checkBlockedByTile`
     */
    uint8_t checkBlockedBySight(const WorldPoint & originLoc, WorldPoint *pTargetPosW,
        double distanceMax, double *pFinalDest = nullptr);
    //! Check if an object is blocking the line between originLoc and pTargetPosW
    MapObject * checkBlockedByObject(WorldPoint * originLoc, WorldPoint * pTargetPosW,
        double *dist, const ShootableMapObject *pOrigin);
    //! Check if tile or object blocks the line between originLoc and pTarget
    uint8_t checkIfBlockersInShootingLine(const WorldPoint & originLoc, BlockerCriteria crits,
        ShootableMapObject **pTarget, WorldPoint *pTargetPosW = nullptr, double * distTo = nullptr);
    /*!
     * @brief Tells whether the observer has a clear line of sight to the target
     * within the given range.
     *
     * Port of `i_can_see_and_shoot_person` (0x30eb0). It rejects at
     * `getrdist(p, target) >= range`, then marches the ray in `range >> 7`
     * steps, sampling `sight_colide` at `z + 0x80` (one z-level above the
     * feet). The object part (`bullet_try_colide`) is approximated by the
     * port's `checkBlockedByObject`.
     * @param pObserver The observing object
     * @param pTarget The observed object
     * @param range Maximum distance to check
     * @return true if the line is clear
     */
    bool isLineOfSightClear(MapObject *pObserver, MapObject *pTarget, int range);
    /*!
     * @brief Port of the original `i_can_see_and_shoot_vehicle` (0x310c0).
     *
     * The same `range >> 7` ray march as `i_can_see_and_shoot_person`, but the
     * object sample must return the target vehicle: the first thing
     * `bullet_try_colide` returns must be `pTarget`, otherwise the shot is
     * blocked. Used by `CPDestroyVehicle` (0x16930) with
     * `range = data_5a6c2[weapon] * 9 / 10`.
     * @param pObserver The shooting ped
     * @param pTarget The target vehicle
     * @param range Maximum shot distance
     * @return true when the whole path is clear and ends on the vehicle
     */
    bool iCanSeeAndShootVehicle(PedInstance *pObserver, Vehicle *pTarget, int range);
    /*!
     * @brief Port of the original `sight_colide` (0x12150).
     *
     * Samples the map column type at world point (x, y, z) and returns true
     * when the type is in the `data_5a510` sight-blocking set (verified at
     * runtime by the DOSBox-X oracle, see `re/docs/13-oracle.md`). Slopes
     * (0x01..0x04) and the light handrail (0x0C) are transparent.
     * @return true if the point's column blocks sight
     */
    bool sightColide(int x, int y, int z) const;
    /*!
     * @brief Port of the original `bullet_try_colide` (0x14620).
     *
     * Tests the sample box `[x ± rx/2] × [y ± ry/2] × [z, z + rz]` against
     * every object on the map. Each thing is tested with the per-type /
     * per-subtype half-extents of `MapObject::shotVolume` (original
     * `jpt_146F4` / `jpt_14A5A`); the observer, the observer's vehicle and dead
     * peds are skipped. The caller passes `(0x80, 0x80, 0x100)`, so the sample
     * box is `x ± 0x40, y ± 0x40, z .. z + 0x100`.
     * @return the first overlapping object, or nullptr
     */
    MapObject * bulletTryColide(const ShootableMapObject *pObserver,
        int x, int y, int z, int rx, int ry, int rz);
    //! Returns all dynamic objects present at tile this tick.
    const std::vector<MapObject*>& getObjectsAtTile(const TilePoint & tile) const;
    bool findShootableTileFromBase(TilePoint &basePt);
    ///@}

    // map-directions points
    FloodNode *mdpoints_;
    // for copy in pathfinding
    FloodNode *mdpoints_cp_;
    // initialized in set_map, used for in-class calculations
    // map maximum x,y,z values
    int mmax_x_, mmax_y_, mmax_z_;
    // initialized in buildNavigationGraph, used for in-class calculations
    int mmax_m_xy;
    //! Level wind vector and its wandering direction/magnitude, matching
    //! the original globals `level__Worlds`/`data_9bc72` (vector) and
    //! `data_9bc77`/`data_9bc78` (magnitude/direction index).
    int windDx_, windDy_;
    uint8_t windAngle_, windMagnitude_;
    //! Original `data_55302`: police alarm-sample cooldown, decremented per tick.
    int policeAlarmCooldown_ = 0;

protected:
    void buildSurfaces();
    SurfaceType surfaceAt(int x, int y, int z) const;
    int getTileIndex(const TilePoint &point) const;
    bool isTileReachable(int tileIndex) const;
    //! Apply one player order packet to one selected agent (process_action mirror).
    void applyPlayerCommand(PedInstance *pPed, const PlayerCommand &cmd, int memberIndex);

    //! Build the spatial grid for dynamic objects (called at the start of each tick)
    void buildDynamicSpatialGrid();
    //! Insert an object into all cells of a spatial grid that its bounding box overlaps
    void insertIntoSpatialGrid(std::vector<std::vector<MapObject*>>& grid, MapObject* obj);

    //! Run a flood fill of the walkability graph from a single seed tile.
    void floodFillFromSeed(const TilePoint &seed);
    /*! @brief fp is undefined, mark it as pending and push raw tile coords onto the flood-fill queue.
     * x is a raw tile index; y and z are stride-multiplied (y*mmax_x_ and z*mmax_m_xy).*/
    void enqueueIfUndefined(FloodNode *fp, int x, int y, int z, std::vector<WorldPoint>& queue);
    //! Classify a single tile during the flood-fill pass of buildNavigationGraph().
    void classifyTile(int x, int y, int z,
                      int xm, int xp, int ym, int yp, int zm, int zp,
                      SurfaceType this_s, int mmax_m_all,
                      FloodNode* cfp, std::vector<WorldPoint>& vtodefine);

    //! Selects the two best-ranked weapons from a list.
    std::pair<int, int> findTopTwoWeapons(const std::vector<Weapon*>& weapons);
    //! Assigns the best available weapons (and optionally a bomb) to enemy agents without weapons.
    void assignWeaponsToEnemyAgents(const std::vector<Weapon*>& weapons, Weapon* bomb, WeaponManager &weaponMgr);

    bool tryShiftX(int &bx, int by, int bzm, int &box, int &boy, int shift, int newBox, int newBoy, SurfaceType expected);
    bool tryShiftY(int bx, int &by, int bzm, int &box, int &boy, int shift, int newBox, int newBoy, SurfaceType expected);
    bool tryNeighbourAdjustments(int &bx, int &by, int bzm, int &box, int &boy);
    void finalizeTile(TilePoint tempTile, TilePoint &pLocT);
    void finalizeDefault(TilePoint &tempTile, TilePoint &pLocT);

    TilePoint adjustPositionForSurface(const TilePoint &point, int tileIndex);
    TilePoint tryProjectOntoLowerSlope(const TilePoint &point);
    TilePoint projectOntoSlopeSN(const TilePoint &point, int lowerZ);
    TilePoint projectOntoSlopeNS(const TilePoint &point, int lowerZ);
    TilePoint projectOntoSlopeEW(const TilePoint &point, int lowerZ);
    TilePoint projectOntoSlopeWE(const TilePoint &point, int lowerZ);
    TilePoint tryAdjacentTile(const TilePoint &point, int deltaX, int deltaY,
                             int newOffsetX, int newOffsetY, 
                             SurfaceType expectedSurfaceType);

    //! At the end of the mission calculate all stats
    void updateStats();



    /*! List of all vehicles, cars and train.*/
    std::vector<Vehicle *> vehicles_;
    std::vector<PedInstance *> peds_;
    //! List of all weapons that have no owner
    std::vector<WeaponInstance *> weaponsOnGround_;
    //! List of all Static to animate
    std::vector<std::unique_ptr<Static>> statics_;
    //! List of SFXObject that need to be animated
    std::vector<std::unique_ptr<SFXObject>> sfx_objects_;
    //! List of ProjectileShot that need to be animated
    std::vector<std::unique_ptr<ProjectileShot>> projectileShots_;
    /*!
     * A vector constantly updated with the peds that hold a weapon.
     * It's used for performance reasons.
     */
    std::vector<PedInstance *> armedPedsVec_;
    //! Global dangerous-ped list (`data_60674`/`data_60676`), rebuilt by
    //! `buildDangerList()` at the end of each tick.
    std::vector<DangerEntry> dangerList_;

    /*!
     * Spatial grids for checkBlockedByObject() optimisation.
     * Index: tx + ty * mmax_x_ + tz * mmax_m_xy (same as mtsurfaces_).
     * staticSpatialGrid_ is built once in buildNavigationGraph(); statics never move.
     * dynamicSpatialGrid_ is rebuilt each tick in handleTick().
     */
    std::vector<std::vector<MapObject*>> staticSpatialGrid_;
    std::vector<std::vector<MapObject*>> dynamicSpatialGrid_;

    std::vector <ObjectiveDesc *> objectives_;
    /*!
     * The pending player order packet and the agents it applies to (original
     * `packets[slot]` + the player's selected-agent field, `person[0xb5]/[0xb6]`).
     */
    PlayerCommand playerCommand_;
    std::vector <PedInstance *> playerCommandAgents_;
    /*!
     * Stores peds that have escaped and checked for objective success.
     */
    std::vector <PedInstance *> escapedPeds_;
    uint16_t cur_objective_;
    /*!
     * Mission status.
     * By default, a mission is running but it can be
     * aborted if user escapes the mission, failed if
     * missions objectives are not fullfilled or completed.
     */
    Status status_;

    /*!
     * A pointer to the map.
     */
    Map *p_map_;

    /*! Statistics : time, shots, ...*/
    MissionStats stats_;
    //! Computer-player turn loop (original process_computer_players / CPDoTurn).
    CPManager cp_manager_;
    /*!
     * minimap in colours, map z = 0 tiles transformed based on
     * walkdata->minimap_colours_ in function createMinimap
     */
    MiniMap *p_minimap_;
    /*!
     * The squad selected for the mission. It contains only active agents.
     */
    std::unique_ptr<Squad> squad_;

    //! map-tile surfaces : x + y * mmax_x_ + z * mmax_m_xy
    SurfaceType *mtsurfaces_;
};

/** \brief Event sent when a mission has ended.
 */
struct MissionEndedEvent {
    // mission status
    Mission::Status status;
};

}
#endif
