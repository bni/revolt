/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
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

#include "fs-kernel/mgr/missionmanager.h"

#include <format>

#include "fs-engine/appcontext.h"
#include "fs-utils/io/file.h"
#include "fs-utils/log/log.h"
#include "fs-utils/misc/random.h"
#include "fs-kernel/ia/cpai.h"
#include "fs-kernel/model/missionbriefing.h"
#include "fs-kernel/model/objectivedesc.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/model/train.h"
#include "fs-kernel/model/squad.h"
#include "fs-kernel/model/mission.h"
#include "fs-kernel/mgr/pedmanager.h"
#include "fs-kernel/mgr/weaponmanager.h"

namespace fs_knl {

//! Pattern for filename for mission briefing
//constexpr std::string kFileMissionPattern = "miss{}{:02}.dat";
//! Pattern for filename for mission game
//constexpr std::string kFileGamePattern = "game{:02}.dat";

class LoadMissionException : public std::exception
{
public:
    LoadMissionException( const char * Msg )
    {
        this->msg = Msg;
    }

    virtual ~LoadMissionException() throw()
    {

    }

    virtual const char * what() const throw()
    {
        return this->msg.c_str();
    }

private:
    std::string msg;
};

MissionManager::MissionManager(fs_eng::TileManager *pTileManager) : mapManager_(pTileManager) {
    pMission_ = nullptr;
}

/*!
 * Loads the briefing for the given mission id.
 * \param n Mission id
 * \return NULL if mission could not be loaded
 */
MissionBriefing *MissionManager::loadBriefing(int n) {
    // Briefing file depends on the current language. The leading digit of the
    // file name selects the language (miss01 = English, miss101 = French,
    // miss201 = Italian, miss301 = German, miss401 = Spanish).
    const char *prefix = "";
    switch (g_Ctx.currLanguage()) {
        case fs_eng::FRENCH:
            prefix = "1";
            break;
        case fs_eng::ITALIAN:
            prefix = "2";
            break;
        case fs_eng::GERMAN:
            prefix = "3";
            break;
        case fs_eng::SPANISH:
            prefix = "4";
            break;
        default:
            prefix = "";
            break;
    }

    std::string filename = std::format("miss{}{:02}.dat", prefix, n);
    size_t size = 0;
    uint8_t *data = fs_utl::File::loadOriginalFile(filename, size);
    if (data == nullptr && prefix[0] != '\0') {
        // Not every data set ships every language (e.g. the floppy release has
        // no Spanish briefings). Fall back to the English briefing instead of
        // failing to show the mission.
        filename = std::format("miss{}{:02}.dat", "", n);
        data = fs_utl::File::loadOriginalFile(filename, size);
    }
    if (data == nullptr) {
        return nullptr;
    }

    // Create Briefing
    auto p_mb = new MissionBriefing();
    // Loads briefing text
    if (!p_mb->loadBriefing(data, size)) {
        delete[] data;
        delete p_mb;
        return nullptr;
    }
    delete[] data;

    // Loads the mission to get the minimap
    LevelData::LevelDataAll level_data;
    if (load_level_data(n, level_data)) {
        Map *p_map = mapManager_.getMap(level_data.mapinfos);
        if (p_map == nullptr) {
            delete p_mb;
            return nullptr;
        }
        p_mb->init_minimap(p_map, level_data);
    } else {
        delete p_mb;
        return nullptr;
    }

    return p_mb;
}

#define copydata(x, y) memcpy(&level_data.x, data + y, sizeof(level_data.x))

/*!
 * Loads a mission.
 * \param n Mission id.
 * \return NULL if Mission could not be loaded.
 */
Mission *MissionManager::loadMission(int missionId, int paletteId)
{
    LOG(Log::k_FLG_IO, "MissionManager", "loadMission()", ("loading mission %i", missionId));

    // Initialize LevelData structure from data read in file
    LevelData::LevelDataAll level_data;
    if (load_level_data(missionId, level_data)) {
        // The original reads the 16-bit RNG seed from the level file: it is the
        // first word of the decompressed file (level__Seed == LevelDataAll+0).
        fs_utl::Random::seed(LevelData::rngSeed(level_data));

        pMission_ = create_mission(level_data);

        if (pMission_) {
            if (pMission_->buildNavigationGraph()) {
                if (mapManager_.loadPalette(paletteId)) {
                    return pMission_;
                }   
            }
        }
    }
    destroyMission();
    return nullptr;
}

void MissionManager::destroyMission() {
    if (pMission_) {
        LOG(Log::k_FLG_IO, "MissionManager", "destroyMission()", ("destroy mission"));
        delete pMission_;
        pMission_ = nullptr;
    }
}

/*!
 * Creates a Mission object from the LevelDataAll structure and fills the overlay for the
 * briefing minimap.
 */
bool MissionManager::load_level_data(int n, LevelData::LevelDataAll &level_data) {
    size_t size;

    std::string filename = std::format("game{:02}.dat", n);
    LOG(Log::k_FLG_IO, "MissionManager", "load_level_data()", ("Loading file %s", filename.c_str()));
    uint8_t *data = fs_utl::File::loadOriginalFile(filename, size);
    if (data == nullptr) {
        return false;
    }

    // The original loads the level file as-is. Do not patch scenario bytes
    // per mission: that hardcoding made the port diverge from the shipped data
    // (and from any expansion, e.g. American Revolt, reusing a mission slot).

    // Initialize LevelData structure from data read in file
    memset(&level_data, 0, sizeof(level_data));
    copydata(u01, 0);
    copydata(map, 6);
    copydata(offset_ref, 32774);
    copydata(people, 32776);
    copydata(cars, 56328);
    copydata(statics, 59016);
    copydata(weapons, 71016);
    copydata(sfx, 89448);
    copydata(scenarios, 97128);
    copydata(u09, 113512);
    copydata(mapinfos, 113960);
    // The runtime `level__Objectives` table starts at 113970: the first slot's
    // status word overlaps the tail of MapInfos, so the first type word is at
    // 113974. 8 slots x 14 bytes end at 114082, where the CP region begins.
    copydata(objectives, 113970);
    copydata(u11, 114082);

    return true;
}

void MissionManager::createComputerPlayers(const LevelData::LevelDataAll &level_data,
        DataIndex &di, Mission *pMission) {
    // The CP region starts with `level__ComputerPlayersCount` (0x9beaa,
    // 8 bytes) and is followed by `level__CPObjectives` (0x9beb2,
    // 128 x 15 bytes).
    const uint8_t *cpRegion = level_data.u11.unkn10;

    pMission->cpManager().setConfig(cpRegion[0], cpRegion[1], cpRegion[2], cpRegion[3]);
    pMission->cpManager().setLevelFlags(cpRegion[6], cpRegion[7], cpRegion[4] != 0, cpRegion[5] != 0);

    auto readI16 = [](const uint8_t *p) {
        return static_cast<int16_t>(static_cast<uint16_t>(p[0]) |
                                    (static_cast<uint16_t>(p[1]) << 8));
    };

    std::vector<CPObjective> objectives;
    objectives.reserve(CPObjectiveList::kMaxObjectives);
    const uint8_t *objData = cpRegion + 8;
    for (int i = 0; i < CPObjectiveList::kMaxObjectives; ++i) {
        const uint8_t *o = objData + i * 15;
        CPObjective obj;
        obj.unkn0 = o[0];
        obj.unkn1 = o[1];
        obj.next = readI16(o + 2);
        obj.flag4 = o[4];
        obj.owner = o[5];
        obj.flags = o[6];
        obj.type = o[7];
        obj.stepType = o[8];
        obj.x = readI16(o + 9);
        obj.y = readI16(o + 11);
        obj.z = readI16(o + 13);
        objectives.push_back(obj);
    }
    pMission->cpManager().setObjectives(CPObjectiveList(std::move(objectives)));

    // Resolve the original "thing" indices (the offsets used by level__People
    // and level__Cars) to the mission objects, so CPSetupNewObjective types
    // 8..10 can store a real target (see re/docs/07-cp-ai.md). The thing values
    // are derived from the level-file layout, not hardcoded.
    std::unordered_map<int16_t, PedInstance *> pedTargets;
    for (int i = 0; i < LevelData::kPeopleThings.count; ++i) {
        if (di.pindx[i] != 0xFFFF) {
            pedTargets[static_cast<int16_t>(
                LevelData::thingValue(LevelData::kPeopleThings, i))] = pMission->ped(di.pindx[i]);
        }
    }
    std::unordered_map<int16_t, Vehicle *> vehicleTargets;
    for (int i = 0; i < LevelData::kVehicleThings.count; ++i) {
        if (di.vindx[i] != 0xFFFF) {
            vehicleTargets[static_cast<int16_t>(
                LevelData::thingValue(LevelData::kVehicleThings, i))] =
                pMission->vehicle(di.vindx[i]);
        }
    }
    pMission->cpManager().setTargets(std::move(pedTargets), std::move(vehicleTargets));

    // Weapon thing indices (level__Weapons offsets) for the equipment
    // objectives and CPDoIOwnWeapon.
    std::unordered_map<int16_t, WeaponInstance *> weaponTargets;
    for (int i = 0; i < LevelData::kWeaponThings.count; ++i) {
        if (di.weapons[i] != nullptr) {
            weaponTargets[static_cast<int16_t>(
                LevelData::thingValue(LevelData::kWeaponThings, i))] = di.weapons[i];
        }
    }
    pMission->cpManager().setWeaponTargets(std::move(weaponTargets));

    // The runtime `level__Objectives` the type-4 CP objective works on. Its
    // state starts as the objective type from the level data.
    std::vector<CPMissionObjective> missionObjectives;
    for (int i = 0; i < LevelData::kObjectiveCount; ++i) {
        const LevelData::ObjectiveSlot &o = level_data.objectives[i];
        CPMissionObjective obj;
        uint16_t type = fs_utl::READ_LE_UINT16(o.type);
        obj.active = type != 0;
        obj.state = static_cast<uint8_t>(type);
        obj.target = static_cast<int16_t>(fs_utl::READ_LE_UINT16(o.offset));
        obj.x = fs_utl::READ_LE_INT16(o.mapposx);
        obj.y = fs_utl::READ_LE_INT16(o.mapposy);
        obj.z = fs_utl::READ_LE_INT16(o.mapposz);
        missionObjectives.push_back(obj);
    }
    pMission->cpManager().setMissionObjectives(std::move(missionObjectives));
}

/*!
 * Creates a Mission object from the LevelDataAll structure.
 */
Mission * MissionManager::create_mission(LevelData::LevelDataAll &level_data) {
    Map *pMap = mapManager_.getMap(level_data.mapinfos);
    if (pMap == nullptr) {
        return nullptr;
    }

    auto p_mission = new Mission();

    // Init indexes
    DataIndex di;
    memset(di.vindx, 0xFF, 2*64);
    memset(di.pindx, 0xFF, 2*256);
    memset(di.driverindx, 0xFF, 2*256);


    try {
        if (!p_mission->init(pMap)) {
            FSERR(Log::k_FLG_GAME, "MissionManager", "loadMission", ("Failed to load mission : init failed\n"));
            return nullptr;
        }
        LOG(Log::k_FLG_GAME, "MissionManager", "create_mission", ("Vehicles creation"));
        createVehicles(level_data, di, p_mission);

        LOG(Log::k_FLG_GAME, "MissionManager", "create_mission", ("Peds creation"));
        createPeds(level_data, di, p_mission);

        LOG(Log::k_FLG_GAME, "MissionManager", "create_mission", ("Static creation"));
        for (uint16_t i = 0; i < 400; i++) {
            LevelData::Statics & sref = level_data.statics[i];
            if(sref.desc == 0)
                continue;
            auto s = Static::loadInstance((uint8_t *) & sref, i, p_mission->map());
            if (s) {
                p_mission->addStatic(std::unique_ptr<Static>(s));
            }
        }

        LOG(Log::k_FLG_GAME, "MissionManager", "create_mission", ("Weapons creation"));
        createWeapons(level_data, di, p_mission);

        LOG(Log::k_FLG_GAME, "MissionManager", "create_mission", ("Objectives creation"));
        createObjectives(level_data, di, p_mission);

        LOG(Log::k_FLG_GAME, "MissionManager", "create_mission", ("Computer players creation"));
        createComputerPlayers(level_data, di, p_mission);

#ifdef SHOW_SCENARIOS_DEBUG
    for (uint16 i = 1; i < 2047; i++) {
        LevelData::Scenarios & scenario = level_data.scenarios[i];
        if (scenario.type == 0)
            break;
        else {
            printf("num %i\n", i);
            printf("next %i\n", READ_LE_INT16(scenario.next) / 8);
            printf("object offset 0x%X\n", READ_LE_INT16(scenario.offset_object));
            printf("x = %i, y = %i, z = %i\n",
                   scenario.tilex >> 1,
                   scenario.tiley >> 1,
                   scenario.tilez);
            printf("type = %i\n\n", scenario.type);
        }
    }
#endif

        // adding visual markers(arrow + 1,2,3,4) above our agents
        // availiable/selected on screen
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_SelArrow, false));
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_SelArrow, false));
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_SelArrow, false));
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_SelArrow, false));
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_AgentFirst));
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_AgentSecond));
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_AgentThird));
        p_mission->addSfxObject(std::make_unique<SFXObject>(p_mission->map(), SFXObject::sfxt_AgentFourth));

        LOG(Log::k_FLG_GAME, "MissionManager", "create_mission", ("End of Mission creation"));
        return p_mission;

    } catch (const LoadMissionException & ex) {
        FSERR(Log::k_FLG_GAME, "MissionManager", "loadMission", ("Failed to load mission %s\n", ex.what()));
        if (p_mission) {
            delete p_mission;
        }
        return nullptr;
    }
}

void MissionManager::createWeapons(const LevelData::LevelDataAll &level_data, DataIndex &di, Mission *pMission) {
    for (uint16_t i = 0; i < 512; i++) {
        const LevelData::Weapons & wref = level_data.weapons[i];
        if(wref.desc == 0)
            continue;
        WeaponInstance *w = create_weapon_instance(wref, pMission->map());
        if (w) {
            if (wref.desc == 0x05) {
                uint16_t ownerIndex = 0;
                if (LevelData::thingToIndex(fs_utl::READ_LE_UINT16(wref.offset_owner),
                                            LevelData::kPeopleThings, ownerIndex)
                        && ownerIndex > 7 && di.pindx[ownerIndex] != 0xFFFF) {
                    // NOTE: still there is a problem of weapons setup
                    // some police officers can have more then 1 weapon
                    // others none (pacific Rim)
                    pMission->ped(di.pindx[ownerIndex])->addWeapon(w);
                    w->setOwner(pMission->ped(di.pindx[ownerIndex]));
                    di.weapons[i] = w;
                } else {
                    delete w;
                }
            } else {
                w->setDrawable(true);
                di.weapons[i] = w;
                pMission->addWeaponToGround(w);
            }
        }
    }
}

WeaponInstance * MissionManager::create_weapon_instance(const LevelData::Weapons &gamdata, Map *pMap) {
    Weapon::WeaponType wType = Weapon::Unknown;
    WeaponInstance *pNewWeapon = nullptr;

    switch (gamdata.sub_type) {
        case 0x01:
            wType = Weapon::Persuadatron;
            break;
        case 0x02:
            wType = Weapon::Pistol;
            break;
        case 0x03:
            wType = Weapon::GaussGun;
            break;
        case 0x04:
            wType = Weapon::Shotgun;
            break;
        case 0x05:
            wType = Weapon::Uzi;
            break;
        case 0x06:
            wType = Weapon::Minigun;
            break;
        case 0x07:
            wType = Weapon::Laser;
            break;
        case 0x08:
            wType = Weapon::Flamer;
            break;
        case 0x09:
            wType = Weapon::LongRange;
            break;
        case 0x0A:
            wType = Weapon::Scanner;
            break;
        case 0x0B:
            wType = Weapon::MediKit;
            break;
        case 0x0C:
            wType = Weapon::TimeBomb;
            break;
        case 0x0D:
            wType = Weapon::AccessCard;
            break;
        case 0x11:
            wType = Weapon::EnergyShield;
            break;
        default:
            FSERR(Log::k_FLG_GAME, "Mission", "create_weapon_instance", ("unknown weapon type : %d", gamdata.sub_type));
            return nullptr;
    }

    Weapon *pWeapon = g_weaponMgr.getWeapon(wType);
    if (pWeapon) {
        pNewWeapon = WeaponInstance::createInstance(pWeapon);
        pNewWeapon->setMap(pMap);
        pNewWeapon->setPosition(gamdata.mapposx[1], gamdata.mapposy[1],
            fs_utl::READ_LE_UINT16(gamdata.mapposz) >> 7, gamdata.mapposx[0],
            gamdata.mapposy[0], gamdata.mapposz[0] & 0x7F);
    }

    return pNewWeapon;
}


void MissionManager::createVehicles(const LevelData::LevelDataAll &level_data, DataIndex &di, Mission *pMission) {
    TrainHead *pTrainHead = nullptr;
    for (uint16_t i = 0; i < 64; i++) {
        const LevelData::Cars & car = level_data.cars[i];
        // car.sub_type 0x09 - train
        if (car.type == 0x0)
            continue;
        Vehicle *v =
            createVehicleInstance(car, i, pMission->map());
        if (v) {
            di.vindx[i] = pMission->numVehicles();
            pMission->addVehicle(v);
            uint16_t driverIndex = 0;
            if (LevelData::thingToIndex(fs_utl::READ_LE_UINT16(car.offset_of_driver),
                                        LevelData::kPeopleThings, driverIndex)) {
                di.driverindx[driverIndex] = di.vindx[i];
            }

            if (v->getType() == Vehicle::kVehicleTypeTrainHead) {
                auto pHead = dynamic_cast<TrainHead *>(v);
                if (pTrainHead == nullptr) {
                    pTrainHead = pHead;
                } else {
                    pTrainHead->appendTrainBody(pHead);
                }
            } else if (v->getType() == Vehicle::kVehicleTypeTrainBody) {
                pTrainHead->appendTrainBody(dynamic_cast<TrainBody *>(v));
            }
        }
    }
}
/*!
 *
 */
Vehicle * MissionManager::createVehicleInstance(const LevelData::Cars &gamdata, uint16_t id, Map *pMap) {

    int hp = fs_utl::READ_LE_INT16(gamdata.health);

    // The original `move_vehicles` (0x39890) selects the animation as
    // `base + directionIndex`, the direction index depending on the vehicle
    // sub-type (2, 4 or 8 isometric directions). The level stores the
    // animation matching the vehicle's loaded orientation, so normalize it
    // back to the direction-0 base animation. The sprite orientation of a
    // vehicle is independent from its movement heading (see TrainHead::doMove).
    uint8_t directionCount = Vehicle::directionCountForType(gamdata.sub_type);
    uint8_t directionIndex = Vehicle::directionIndexForOrientation(
        gamdata.orientation, directionCount);

    uint16_t cur_anim = fs_utl::READ_LE_UINT16(gamdata.index_current_anim) - directionIndex;
    bool playBurnAnimation = false;

    Vehicle *pVehicle = nullptr;
    if (gamdata.sub_type == Vehicle::kVehicleTypeTrainHead) {
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", ("Create Train Head %d", id))
        // The train's max per-tick step is its level-data `speed` byte
        // (person[0x55] = vehicle[0x28] on entry, 0x32300).
        pVehicle = new TrainHead(id, Vehicle::kVehicleTypeTrainHead, pMap, hp, gamdata.orientation == 192, gamdata.speed);
    } else if (gamdata.sub_type == Vehicle::kVehicleTypeTrainBody) {
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", ("Create Train Body %d", id))
        pVehicle = new TrainBody(id, Vehicle::kVehicleTypeTrainBody, pMap, hp, gamdata.orientation == 192);
    } else {
        // standard car
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", ("Create generic car %d", id))
        // The car's max speed is its level-data `speed` byte: the original sets
        // person[0x55] (the per-tick movement step) from `vehicle[0x28]` when a
        // driver enters (fn_S_PERSON_MOVE_INTO_VEHICLE, 0x32300).
        pVehicle = new GenericCar(id, gamdata.sub_type, pMap, gamdata.speed);
        pVehicle->setHealth(hp);
        pVehicle->setStartHealth(hp);

        switch (gamdata.sub_type) {
            case 0x04:
                // The level stores the burnt large-armored base animation
                // (sub-type 4); the port rebuilds the burnt animation from the
                // normal base (base + 12), so step back to the normal base.
                cur_anim = cur_anim - 12;
                playBurnAnimation = true;
                pVehicle->setStartHealth(0);
                pVehicle->setHealth(-1);
                break;
            // remaining cases are just here to detect unknown vehicle types
            case 0x01: // large armored
            case 0x0D: // grey vehicle
            case 0x11: // firefighters vehicle
            case 0x1C: // small armored vehicle
            case 0x24: // police vehicle
            case 0x28: // medical vehicle
                break;
            default:
                FSERR(Log::k_FLG_GAME, "Mission", "createVehicleInstance", ("Unknown Car subtype : %d", gamdata.sub_type));
                break;

        }
    }

    if (pVehicle) {
        int z = fs_utl::READ_LE_UINT16(gamdata.mapposz) >> 7;

        // The original has no stored vehicle size: the port derives it from
        // the current animation frame (per type and orientation) in
        // `Vehicle::refreshSize`, called once the animation is played below.

        int oz = gamdata.mapposz[0] & 0x7F;
        pVehicle->setPosition(gamdata.mapposx[1], gamdata.mapposy[1],
                                z, gamdata.mapposx[0],
                                gamdata.mapposy[0], oz);
        pVehicle->setDirection(gamdata.orientation);

        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", (" - position %d, %d, %d, %d, %d, %d", gamdata.mapposx[1], gamdata.mapposy[1], z, gamdata.mapposx[0],gamdata.mapposy[0], oz))
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", (" - field unknown 1 %u", gamdata.unkn1))
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", (" - field unknown 2 %u", gamdata.unkn2))
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", (" - field unknown 3 %u", gamdata.unkn3))
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", (" - field unknown 4 %u", gamdata.unkn4))
        LOG(Log::k_FLG_GAME, "MissionManager","createVehicleInstance", (" - field unknown 6 %u", gamdata.unkn6))

        pVehicle->setAnimations(cur_anim, directionCount);
        pVehicle->playAnimation(playBurnAnimation ? 
                                    pVehicle->burntAnimation() : pVehicle->regularAnimation());
        pVehicle->refreshSize();
    }

    return pVehicle;
}

void MissionManager::createPeds(const LevelData::LevelDataAll &level_data, DataIndex &di, Mission *pMission) {

#ifdef _DEBUG
    std::map <uint32_t, std::string> obj_ids;
    // NOTE: not very useful way of remembering "Who is who"
    obj_ids[0] = "Undefined";
    obj_ids[PedInstance::kPlayerGroupId] = "Players Agents or Persuaded";
    obj_ids[2] = "Enemy Agents";
    obj_ids[3] = "Enemy Guards";
    obj_ids[4] = "Policemen";
    obj_ids[5] = "Civilians";
#endif

    PedManager peds;
    for (uint16_t i = 0; i < 256; i++) {
        const LevelData::People & pedref = level_data.people[i];

        PedInstance *p =
            peds.loadInstance(pedref, i, pMission->map(), PedInstance::kPlayerGroupId);
        if (p) {
            di.pindx[i] = pMission->numPeds();
            pMission->addPed(p);

            if (pedref.location == LevelData::kPeopleLocInVehicle) {
                uint16_t vid = 0xFFFF;  // Id of the vehicle
                bool setDriver = false;  // Tells if ped should be the driver
                if (di.driverindx[i] != 0xFFFF) {
                    // Current ped is the driver
                    vid = di.driverindx[i];
                    setDriver = true;
                } else {
                    // Current ped is just a passenger
                    uint16_t vin = fs_utl::READ_LE_UINT16(pedref.offset_of_vehicle);
                    uint16_t vindex = 0;
                    if (LevelData::thingToIndex(vin, LevelData::kVehicleThings, vindex)) {
                        vid = di.vindx[vindex];
                    }
                }

                if(vid == 0xFFFF) {
                    throw LoadMissionException("Vehicle not found");
                }
                Vehicle *pVehicle = pMission->vehicle(vid);

                pVehicle->addPassenger(p);
                if (setDriver) {
                    auto pCar = dynamic_cast<GenericCar *>(pVehicle);
                    pCar->setDriver(p);
                }
            }

            if (p->isOurAgent()) {
                // adds the agent to the mission squad
                pMission->getSquad()->setMember(i, p);
            } else {
                // Set scenarios for non player ped
                createScriptedActionsForPed(pMission, di, level_data, p);
            }
        }
    }
}

bool MissionManager::isKnownScenarioCommand(uint8_t type) {
    // vtable_31f8c: index (type - 1) in 0..10 -> func_3200b..func_32105.
    return type >= 1 && type <= 11;
}

void MissionManager::createScriptedActionsForPed(Mission *pMission, DataIndex &di, const LevelData::LevelDataAll &level_data, PedInstance *pPed) {
    const LevelData::People & peopleData = level_data.people[pPed->id()];
    uint16_t offset_start = fs_utl::READ_LE_UINT16(peopleData.offset_scenario_start);
    uint16_t offset_nxt = offset_start;
    Vehicle *v = pPed->inVehicle();
    bool isInVehicle = v != nullptr;

#ifdef _DEBUG
    if (offset_nxt) {
        LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", ("Scenarios for ped : %d", pPed->id()))
    }
#endif

    // A type-5/6 command stores a value in `person[0x2c]`: a tick count for
    // WAIT_FOR_TIME (type 5) but a thing offset for GOTO_STRUCTURE (type 6).
    // The shipped type-6 offsets are People indices (things_base =
    // level__People - 2, People stride 92).
    auto commandTargetPeopleIndex = [](const LevelData::Scenarios &cmd) -> uint16_t {
        uint16_t index = 0;
        if (!LevelData::thingToIndex(fs_utl::READ_LE_UINT16(cmd.offset_object),
                                     LevelData::kPeopleThings, index)) {
            return 0xFFFF;
        }
        return index;
    };
    // `person[0x2c]` is a simulation-tick countdown.
    auto ticksToMs = [](uint16_t ticks) -> uint32_t {
        return static_cast<uint32_t>(ticks) * Mission::kSimulationTickMs;
    };

    while (offset_nxt) {
        // Original command semantics (`fn_S_PERSON_NEXT_COMMAND`, 0x31fc0,
        // dispatched through vtable_31f8c):
        //   1  GOTO_POINT (state 2/3): walk/drive to the command location
        //   2  USE_VEHICLE (state 5/6): enter the vehicle then drive
        //   3  MOVE_OUT_OF_VEHICLE (state 7)
        //   4  WAIT_FOR_MODEL (state 0xc)
        //   5  WAIT_FOR_TIME (state 0xd) + command timer
        //   6  GOTO_STRUCTURE (state 5) to the command object
        //   7  ESCAPE -> level_failed
        //   8  WAIT_FOR_TRIGGER (state 0x28)
        //   9  WANDER (state 0x1d)
        //   10 ALLOW_PASSENGERS (state 0x2a) then WAIT_FOR_TIME (0x32 ticks)
        //   11 level_complete
        LevelData::Scenarios sc = level_data.scenarios[offset_nxt / 8];
        LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", ("At offset %d, type : %d", offset_nxt, sc.type))

        offset_nxt = fs_utl::READ_LE_UINT16(sc.next);
        if (offset_nxt == offset_start) {
            throw LoadMissionException("Bad scenario offset");
        }

        switch (sc.type) {
            case 1: {  // GOTO_POINT: walk / drive to the command location
                // Original func_3200b (0x3200b) copies cmd x/y/z into
                // person[0x2e..0x32]: x = tilex*128 + 0x40, y = tiley*128 +
                // 0x40, z = tilez*128. The +0x40 is the quarter-tile centre
                // offset; without it every GOTO lands 64 units short in both
                // axes (the guards' own-tile GOTOs then pushed them into the
                // wall).
                TilePoint locT(sc.tilex >> 1, sc.tiley >> 1, sc.tilez,
                    ((sc.tilex & 0x01) << 7) + 0x40,
                    ((sc.tiley & 0x01) << 7) + 0x40);
                if (v) {
                    if (v->isCar()) {
                        LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Drive car %d to (%d, %d, %d) (%d, %d)", v->id(), locT.tx, locT.ty, locT.tz, locT.ox, locT.oy))
                        auto pCar = dynamic_cast<GenericCar *>(v);
                        pPed->addToDefaultActions(new DriveVehicleAction(pCar, locT));
                    } else {
                        LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Drive train (a) %d to (%d, %d, %d) (%d, %d)", v->id(), locT.tx, locT.ty, locT.tz, locT.ox, locT.oy))
                        auto pTrain = dynamic_cast<TrainHead *>(v);
                        pPed->addToDefaultActions(new DriveTrainAction(pTrain, locT));
                    }
                } else {
                    LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Walk toward location (%d, %d, %d)", locT.tx, locT.ty, locT.tz))
                    pPed->addToDefaultActions(new WalkAction(locT));
                }
                if (isInVehicle && offset_nxt == 0) {
                    LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Repeat driving scenario"))
                    pPed->addToDefaultActions(new ResetScriptedAction(Action::kActionDefault));
                }
                break;
            }
            case LevelData::kScenarioTypeUseVehicle: {
                if (!isInVehicle) {
                    LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Enter vehicle"))
                    uint16_t bindx = fs_utl::READ_LE_UINT16(sc.offset_object);
                    uint16_t vindex = 0;
                    if (LevelData::thingToIndex(bindx, LevelData::kVehicleThings, vindex) &&
                            di.vindx[vindex] != 0xFFFF) {
                        v = pMission->vehicle(di.vindx[vindex]);
                        isInVehicle = true; // set this to true so next scenarios knows we are in a car
                        // go to car and enter inside
                        MovementAction *pAction =
                            pPed->createActionEnterVehicle(v);
                        pPed->addToDefaultActions(pAction);
                    }
                } else {
                    if (v->isCar()) {
                        LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Drive car %d to (%d, %d, %d) (%d, %d)", v->id(), v->tileX(), v->tileY(), v->tileZ(), v->offX(), v->offY()))
                        auto pCar = dynamic_cast<GenericCar *>(v);
                        pPed->addToDefaultActions(
                            new DriveVehicleAction(pCar, v->position()));
                    } else {
                        LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Drive train (b) %d to (%d, %d, %d) (%d, %d)", v->id(), v->tileX(), v->tileY(), v->tileZ(), v->offX(), v->offY()))
                        // NOTE : this action is redundant with action of type 1
                    }
                }
                break;
            }
            case 3:  // MOVE_OUT_OF_VEHICLE (func_32066)
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Exit vehicle"))
                pPed->addToDefaultActions(new ExitVehicleAction());
                v = nullptr;
                isInVehicle = false;
                break;
            case 4:  // WAIT_FOR_MODEL (func_32073, never shipped)
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Wait for model"))
                pPed->addToDefaultActions(new WaitForModelAction(commandTargetPeopleIndex(sc)));
                break;
            case 5:  // WAIT_FOR_TIME (func_32088)
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Wait for time (%d ticks)", fs_utl::READ_LE_UINT16(sc.offset_object)))
                pPed->addToDefaultActions(new WaitAction(WaitAction::kWaitTime,
                    ticksToMs(fs_utl::READ_LE_UINT16(sc.offset_object))));
                break;
            case 6:  // GOTO_STRUCTURE (func_3209d)
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Goto structure (ped %d)", commandTargetPeopleIndex(sc)))
                pPed->addToDefaultActions(new GotoStructureAction(commandTargetPeopleIndex(sc)));
                break;
            case LevelData::kScenarioTypeEscape:  // func_320af
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Escape"))
                pPed->addToDefaultActions(new EscapeAction());
                // Original scenario type 7 issues `fn_S_PERSON_NEXT_COMMAND` command
                // 0x07, which calls level_failed directly, independently of any
                // objective. Add the explicit failure so non-assassinate scripts
                // behave faithfully too.
                pPed->addToDefaultActions(new MissionFailedAction());
                break;
            case LevelData::kScenarioTypeTrigger: {  // func_320cd
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Trigger at (%d, %d, %d)", sc.tilex >> 1, sc.tiley >> 1, sc.tilez))
                TilePoint center(sc.tilex >> 1, sc.tiley >> 1, sc.tilez, 0, 0);
                pPed->addToDefaultActions(new TriggerAction(center));
                break;
            }
            case LevelData::kScenarioTypeReset:  // func_320f9: WANDER
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Wander"))
                pPed->addToDefaultActions(new WanderAction());
                break;
            case 10:  // ALLOW_PASSENGERS (func_32105), then WAIT_FOR_TIME
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - Allow passengers"))
                pPed->addToDefaultActions(new WaitAction(WaitAction::kWaitTime, ticksToMs(2 * 0x32)));
                if (offset_nxt == 0) {
                    // on the last action, add a reset
                    pPed->addToDefaultActions(new ResetScriptedAction(Action::kActionDefault));
                }
                break;
            case 11:  // func_320be: level_complete
                // Original scenario type 11 emits `fn_S_PERSON_NEXT_COMMAND` command
                // 0x0B, which calls level_complete: the protected target reached
                // its destination, the mission is won.
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" scenario type 11 (protected target reached destination)"))
                pPed->addToDefaultActions(new MissionCompleteAction());
                break;
            default:
                // Types 1..11 above; 0 is the unset terminator.
                LOG(Log::k_FLG_GAME, "MissionManager","createScriptedActionsForPed", (" - unknown type %d", sc.type))
                break;
        }
    } // end while

    MovementAction *pScriptAction = pPed->defaultAction();
    if (pScriptAction == nullptr) {
        // When ped has no scenario, check its state : if ped is walking then
        // mark it so that the state dispatch (executePersonState) starts the
        // original wander state (fn_S_PERSON_WANDER).
        if (peopleData.state == LevelData::kPeopleStateWalking) {
            pPed->setWalks(true);
        }
    }

    // set any default action as the current action
    // don't matter if there is no default action, we check if null
    pPed->addMovementAction(pScriptAction, false);
}

void MissionManager::createObjectives(const LevelData::LevelDataAll &level_data,
                                        DataIndex &di, Mission *pMission) {
    // Each slot's `offset` is a "thing" value (file offset - kThingsBase); the
    // section it belongs to depends on the objective type, so the target is
    // resolved through the level-data layout (see LevelData::thingToIndex).
    //
    // Type 0x00 is the original's "complete immediately" handler
    // (vtable_10550[0] = func_10781): it never gates completion and is used
    // both for disabled goals and for the zeroed trailing slots, so it is
    // skipped. Every slot is processed independently, matching
    // `check_end_level` (0x105e0); American Revolt uses the last two slots
    // (e.g. game32 stores destroy-vehicle objectives in slots 6 and 7).
    //
    // Targets of the earlier type-0x01 (persuade) and type-0x05 (acquire)
    // slots, forwarded to a later type-0x10 (evacuate) slot. `func_10b65`
    // re-scans the earlier objective slots through `vtable_10594`, which only
    // gates completion on those two types; a use-vehicle (0x0F) target is a
    // no-op there and must not be added (see the 0x0F case below).
    std::vector <ObjEvacuate::Target> evacuate_targets;
    for (uint8_t i = 0; i < LevelData::kObjectiveCount; i++) {
        ObjectiveDesc *objd = nullptr;

        const LevelData::ObjectiveSlot & obj = level_data.objectives[i];
        uint16_t bindx = fs_utl::READ_LE_UINT16(obj.offset), cindx = 0;

        switch (fs_utl::READ_LE_UINT16(obj.type)) {
            case LevelData::kObjectiveTypeNonAgentAction:
                // The original handler (vtable_10550[0x00] = func_10781) only
                // marks the slot as completed; it never gates completion nor
                // fails the mission, and it carries no target of its own. We
                // therefore simply skip the slot (equivalent to an objective
                // that is already complete). Do not log an error here: trailing
                // unused objective slots are zeroed and therefore read as type
                // 0x00 in every mission.
                break;
            case LevelData::kObjectiveTypePersuade:
                if (LevelData::thingToIndex(bindx, LevelData::kPeopleThings, cindx) &&
                        di.pindx[cindx] != 0xFFFF) {
                    PedInstance *p = pMission->ped(di.pindx[cindx]);
                    objd = new ObjPersuade(p);
                    p->setPanicImmuned();
                    // Earlier type-0x01 target for a later evacuate slot
                    // (`vtable_10594[1] = func_10c99`; a dead target is
                    // ignored by the evacuate sub-check).
                    evacuate_targets.push_back({p, false});
                    LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Persuad", i));
                } else {
                    FSERR(Log::k_FLG_GAME, "MissionManager", "createObjectives", ("0x01 incorrect ped thing %X", bindx));
                }
                break;
            case LevelData::kObjectiveTypeAssassinate: // Assassinate a civilian
                if (LevelData::thingToIndex(bindx, LevelData::kPeopleThings, cindx) &&
                        di.pindx[cindx] != 0xFFFF) {
                    PedInstance *p = pMission->ped(di.pindx[cindx]);
                    p->setPanicImmuned();
                    objd = new ObjAssassinate(p);
                    LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Assassinate", i));
                } else {
                    FSERR(Log::k_FLG_GAME, "MissionManager", "createObjectives", ("0x02 incorrect ped thing %X", bindx));
                }
                break;
            case LevelData::kObjectiveTypeProtect:
                if (LevelData::thingToIndex(bindx, LevelData::kPeopleThings, cindx) &&
                        di.pindx[cindx] != 0xFFFF) {
                    PedInstance *p = pMission->ped(di.pindx[cindx]);
                    p->setPanicImmuned();
                    objd = new ObjProtect(p);
                    LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Protect", i));
                } else {
                    FSERR(Log::k_FLG_GAME, "MissionManager", "createObjectives", ("0x03 incorrect ped thing %X", bindx));
                }
                break;
            case LevelData::kObjectiveTypeEquipmentAcquisition:
                if (LevelData::thingToIndex(bindx, LevelData::kWeaponThings, cindx) &&
                        di.weapons[cindx] != nullptr) {
                    objd = new ObjTakeWeapon(di.weapons[cindx]);
                    // Earlier type-0x05 target for a later evacuate slot
                    // (`vtable_10594[5] = func_10cd9`): the acquired weapon's
                    // position follows its owner.
                    evacuate_targets.push_back({di.weapons[cindx], true});
                    LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : TakeWeapon", i));
                } else {
                    FSERR(Log::k_FLG_GAME, "MissionManager", "createObjectives", ("0x05 incorrect weapon thing %X", bindx));
                }
                break;
            case LevelData::kObjectiveTypeCombatSweepPolice:
                objd = new ObjEliminate(PedInstance::kPedTypePolice);
                LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Eliminate Police", i));
                break;
            case LevelData::kObjectiveTypeCombatSweep:
                objd = new ObjEliminate(PedInstance::kPedTypeAgent);
                LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Eliminate Agent", i));
                break;
            case LevelData::kObjectiveTypeDestroyVehicle:
                if (LevelData::thingToIndex(bindx, LevelData::kVehicleThings, cindx) &&
                        di.vindx[cindx] != 0xFFFF) {
                    objd = new ObjDestroyVehicle(pMission->vehicle(di.vindx[cindx]));
                    LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Destroy Vehicle", i));
                } else {
                    FSERR(Log::k_FLG_GAME, "MissionManager", "createObjectives", ("0x0E incorrect vehicle thing %X", bindx));
                }
                break;
            case LevelData::kObjectiveTypeUseVehicle:
                if (LevelData::thingToIndex(bindx, LevelData::kVehicleThings, cindx) &&
                        di.vindx[cindx] != 0xFFFF) {
                    // Deliberately NOT pushed to `evacuate_targets`: the
                    // original evacuate sub-check (`vtable_10594`, called from
                    // `func_10b65`) has no entry for type 0x0F -- it is
                    // `jump_10d15`, a no-op -- so a use-vehicle target never
                    // gates an evacuation.
                    objd = new ObjUseVehicle(pMission->vehicle(di.vindx[cindx]));
                    LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Use Vehicle", i));
                } else {
                    FSERR(Log::k_FLG_GAME, "MissionManager", "createObjectives", ("0x0F incorrect vehicle thing %X", bindx));
                }
                break;
            case LevelData::kObjectiveTypeEvacuate:
                // realworld coordinates, not tile based
                objd = new ObjEvacuate(fs_utl::READ_LE_INT16(obj.mapposx),
                    fs_utl::READ_LE_INT16(obj.mapposy),
                    fs_utl::READ_LE_INT16(obj.mapposz),
                    evacuate_targets);
                LOG(Log::k_FLG_GAME, "MissionManager", "createObjectives", (" - %d : Evacuate ped", i));

                break;
#ifdef _DEBUG
            default:
                FSERR(Log::k_FLG_GAME, "MissionManager", "createObjectives", ("Unknown objective %X", fs_utl::READ_LE_UINT16(obj.type)));
                break;
#endif
        }

        // An objective has been created, adds it to the list
        // of objectives. A slot we could not build (unknown/unsupported type,
        // or a known type with a bad offset) is skipped: the original
        // `check_end_level` evaluates every slot independently, so a bad slot
        // must not stop the slots that follow it from being loaded.
        if (objd != nullptr) {
            pMission->addObjective(objd);
        }
    }

    // Clear temp list
    evacuate_targets.clear();
}

}
