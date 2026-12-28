/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net> 
 *   Copyright (C) 2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#ifndef PATHSURFACES_H
#define PATHSURFACES_H

#include "fs-utils/common.h"
#include "fs-kernel/model/position.h"

namespace fs_knl {
    /*!
     * SurfaceType is an information used for pathfinding to help
     * with dealing for each type of tile. 
     */
    enum class SurfaceType : uint8_t
    {
        kEmpty    = 0x00,
        kSlopeSN   = 0x01,
        kSlopeNS   = 0x02,
        kSlopeEW   = 0x03,
        kSlopeWE   = 0x04,
        kFloor    = 0x05,   //!< ex: ground
        kRoad  = 0x06,      //!< road are like floor but not safe for pedestrian
        kHandrailLight   = 0x0C,
        kRoof    = 0x0D,    //!< a flat surface that does not block the room below
        kTrainPlatformNS   = 0x11,  //!< train entering surface
        kTrainPlatformEW   = 0x12,  //!< 
        kNonWalkable,          //!< ex: walls
        kUnknown
    };

    class SurfaceUtils {
    public:
            static bool isStairs(SurfaceType surfaceType) {
                return surfaceType >= SurfaceType::kSlopeSN && surfaceType <= SurfaceType::kSlopeWE;
            }

            static bool isSolid(SurfaceType type) {
                return !(type == SurfaceType::kEmpty ||
                        type == SurfaceType::kHandrailLight);
            }

            static bool isFlatSurface(SurfaceType type) {
                return type == SurfaceType::kFloor ||
                        type == SurfaceType::kRoad ||
                        type == SurfaceType::kRoof ||
                        type == SurfaceType::kTrainPlatformNS || type == SurfaceType::kTrainPlatformEW;
            }

            //! Return true if thisTile is walkable by Ped and if the tile
            //! above is empty or a roof (a room under a roof is still walkable).
            static bool isTraversable(SurfaceType thisTile, SurfaceType upperTile) {
                // checking flat surface or stairs
                return
                    (isFlatSurface(thisTile) || isStairs(thisTile)) &&
                    (upperTile == SurfaceType::kEmpty || upperTile == SurfaceType::kRoof);
            }
    };

}

#endif

