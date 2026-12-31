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

#include "menus/hudlayout.h"

#include <algorithm>

/*
 * Default layout (game coordinates):
 *
 *   x=0          x=64       x=128
 *   +------------+------------+
 *   | agent 1    | agent 2    |  y=0
 *   +------------+------------+
 *   | select all (128 wide)   |  y=90
 *   +------------+------------+
 *   | agent 3    | agent 4    |  y=100
 *   +------------+------------+
 *   | status bar (128 wide)   |  y=190
 *   +-------------------------+
 *   | inventory  (128 wide)   |  y=204
 *   +-------------------------+
 *   | minimap    (128 wide)   |  y=272
 *   +-------------------------+
 *
 * Every component is kMargin away from the screen edge and kComponentGap
 * away from its neighbours.
 */
HudLayout HudLayout::makeClassic() {
    HudLayout layout;

    const int leftColumn = kMargin;
    const int rightColumn = leftColumn + kAgentSlotWidth + kComponentGap;

    // Agent slots: 2x2 grid. The select-all bar sits between the two rows.
    const int row1 = kMargin;
    const int selectAllTop = row1 + kAgentSlotHeight + kComponentGap;
    const int row2 = selectAllTop + kSelectAllHeight + kComponentGap;

    layout.mutablePart(HudPart::AgentSlot1) = {{leftColumn, row1},
                                               {kAgentSlotWidth, kAgentSlotHeight}};
    layout.mutablePart(HudPart::AgentSlot2) = {{rightColumn, row1},
                                               {kAgentSlotWidth, kAgentSlotHeight}};
    layout.mutablePart(HudPart::AgentSlot3) = {{leftColumn, row2},
                                               {kAgentSlotWidth, kAgentSlotHeight}};
    layout.mutablePart(HudPart::AgentSlot4) = {{rightColumn, row2},
                                               {kAgentSlotWidth, kAgentSlotHeight}};

    layout.mutablePart(HudPart::SelectAll) = {{leftColumn, selectAllTop},
                                              {kPanelWidth, kSelectAllHeight}};

    int y = row2 + kAgentSlotHeight + kComponentGap;
    layout.mutablePart(HudPart::StatusBar) = {{leftColumn, y},
                                              {kPanelWidth, kStatusBarHeight}};
    y += kStatusBarHeight + kComponentGap;
    layout.mutablePart(HudPart::Inventory) = {{leftColumn, y},
                                              {kPanelWidth, kInventoryHeight}};
    y += kInventoryHeight + kComponentGap;
    layout.mutablePart(HudPart::Minimap) = {{leftColumn, y},
                                            {kMinimapSize, kMinimapSize}};

    return layout;
}

HudLayout HudLayout::makeModern(int screenWidth, int screenHeight) {
    HudLayout layout;

    // --- Bottom-left: minimap, with the status bar directly above it.
    const int minimapX = kMargin;
    const int minimapY = screenHeight - kMargin - kMinimapSize;
    layout.mutablePart(HudPart::Minimap) = {{minimapX, minimapY},
                                            {kMinimapSize, kMinimapSize}};
    layout.mutablePart(HudPart::StatusBar) = {{minimapX,
                                               minimapY - kComponentGap - kStatusBarHeight},
                                              {kPanelWidth, kStatusBarHeight}};

    // --- Bottom-right cluster: the four agent slots in a single row, with the
    //     select-all bar (widened to span the row) directly below them, and the
    //     inventory just to the row's left.
    const int rowWidth = 4 * kAgentSlotWidth;
    const int rowX = screenWidth - kMargin - rowWidth;
    const int selectAllY = screenHeight - kMargin - kSelectAllHeight;
    const int rowY = selectAllY - kComponentGap - kAgentSlotHeight;

    layout.mutablePart(HudPart::SelectAll) = {{rowX, selectAllY},
                                              {rowWidth, kSelectAllHeight}};

    for (int i = 0; i < 4; ++i) {
        layout.mutablePart(static_cast<HudPart>(static_cast<int>(HudPart::AgentSlot1) + i)) =
            {{rowX + i * kAgentSlotWidth, rowY}, {kAgentSlotWidth, kAgentSlotHeight}};
    }

    const int inventoryX = rowX - kComponentGap - kPanelWidth;
    const int inventoryY = screenHeight - kMargin - kInventoryHeight;
    layout.mutablePart(HudPart::Inventory) = {{inventoryX, inventoryY},
                                              {kPanelWidth, kInventoryHeight}};

    return layout;
}

HudLayout HudLayout::makeHidden() {
    HudLayout layout;
    layout.visible_ = false;
    return layout;
}

void HudLayout::bounds(Point2D &origin, Point2D &size) const {
    int minX = parts_[0].pos.x;
    int minY = parts_[0].pos.y;
    int maxX = minX + parts_[0].size.x;
    int maxY = minY + parts_[0].size.y;

    for (size_t i = 1; i < static_cast<size_t>(HudPart::Count); ++i) {
        const HudPartRect &r = parts_[i];
        minX = std::min(minX, r.pos.x);
        minY = std::min(minY, r.pos.y);
        maxX = std::max(maxX, r.pos.x + r.size.x);
        maxY = std::max(maxY, r.pos.y + r.size.y);
    }

    origin = {minX, minY};
    size = {maxX - minX, maxY - minY};
}

bool HudLayout::contains(const Point2D &p) const {
    for (size_t i = 0; i < static_cast<size_t>(HudPart::Count); ++i) {
        if (parts_[i].contains(p)) {
            return true;
        }
    }
    return false;
}

void HudLayout::requiredViewport(int &width, int &height) const {
    Point2D origin, size;
    bounds(origin, size);
    width = origin.x + size.x + kMargin;
    height = origin.y + size.y + kMargin;
}
