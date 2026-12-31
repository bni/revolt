/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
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

#ifndef MENUS_HUDLAYOUT_H
#define MENUS_HUDLAYOUT_H

#include "fs-engine/enginecommon.h"

/*!
 * Identifies the eight independent components that make up the in-game HUD.
 * The order is used as the index into HudLayout's rectangle table.
 */
enum class HudPart {
    AgentSlot1 = 0,
    AgentSlot2,
    AgentSlot3,
    AgentSlot4,
    SelectAll,
    StatusBar,
    Inventory,
    Minimap,
    Count
};

/*!
 * Position (top-left corner) and size of a single HUD component, in game
 * coordinates.
 */
struct HudPartRect {
    Point2D pos;
    Point2D size;

    //! True when the point is inside this rectangle.
    bool contains(const Point2D &p) const {
        return p.x >= pos.x && p.x < pos.x + size.x &&
               p.y >= pos.y && p.y < pos.y + size.y;
    }
};

/*!
 * Stores the on-screen placement of every HUD component so each one can be
 * moved independently. A layout is just a table of rectangles: the drawing
 * and hit-testing code look up positions here instead of hard-coding them.
 *
 * Layouts are pure data, so a future F12 handler can simply cycle between
 * several pre-built layouts (top-left, top-right, bottom-left, ...).
 */
class HudLayout {
public:
    /*! Margin (in pixels) between the HUD and the screen edges.*/
    static constexpr int kMargin = 0;
    /*! Spacing (in pixels) between two adjacent HUD components.*/
    static constexpr int kComponentGap = 0;

    /*! Size of one agent slot (card + its three IPA bars).
     *  The card is 46 px tall and the IPA meter panel below it is 44 px. */
    static constexpr int kAgentSlotWidth = 64;
    static constexpr int kAgentSlotHeight = 90;
    /*! Height of the agent card proper, at the top of a slot.*/
    static constexpr int kAgentCardHeight = 46;

    /*! Width of the full-width components (select-all, status, inventory).*/
    static constexpr int kPanelWidth = 128;
    static constexpr int kSelectAllHeight = 10;
    /*! Height of the mission-hint banner text, including its 2px black/grey
     *  separation bar, but excluding the inventory's top border.*/
    static constexpr int kStatusBarHeight = 14;
    /*! The inventory's top border, drawn with the inventory.*/
    static constexpr int kInventoryHeaderHeight = 4;
    /*! Height of the 4x2 weapon selector grid.*/
    static constexpr int kInventoryGridHeight = 64;
    static constexpr int kInventoryHeight = kInventoryHeaderHeight + kInventoryGridHeight;
    static constexpr int kMinimapSize = 128;

    /*!
     * Builds the default layout: anchored to the top-left corner, every part
     * inset kMargin from the screen edges and separated from its neighbours by
     * kMargin.
     */
    static HudLayout makeDefault();

    //! Rectangle of the given component.
    const HudPartRect &part(HudPart p) const {
        return parts_[static_cast<size_t>(p)];
    }

    //! Rectangle of the agent slot for the given squad slot (0..3).
    const HudPartRect &agentSlot(size_t slot) const {
        return part(static_cast<HudPart>(static_cast<int>(HudPart::AgentSlot1) +
                                         static_cast<int>(slot)));
    }

    //! Bounding box that contains every component.
    void bounds(Point2D &origin, Point2D &size) const;

    //! True when the point is over any HUD component.
    bool contains(const Point2D &p) const;

    /*!
     * Minimum game viewport needed so the whole layout, plus the outer margin,
     * stays visible. Used to cap the display scale.
     */
    void requiredViewport(int &width, int &height) const;

private:
    //! Mutating accessor used by makeDefault() only.
    HudPartRect &mutablePart(HudPart p) {
        return parts_[static_cast<size_t>(p)];
    }

    HudPartRect parts_[static_cast<size_t>(HudPart::Count)] {};
};

#endif // MENUS_HUDLAYOUT_H
