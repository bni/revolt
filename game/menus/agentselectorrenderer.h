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

#ifndef MENUS_AGENTSELECTORRENDERER_H_
#define MENUS_AGENTSELECTORRENDERER_H_

#include "fs-kernel/model/ipastim.h"

#include "menus/hudlayout.h"
#include "menus/squadselection.h"

/*!
 * The SelectorEvent class is the event that is used
 * to tell where the player has clicked on the control panel.
 */
class SelectorEvent {
public:
    /*!
     * This enumeration lists the different types of event.
     */
    enum EType {
        kNone,
        kSelectAgent,
        kSelectIpa
    };

    /*! The type of the event.*/
    EType eventType;
    /*! What agent was clicked.*/
    size_t agentSlot;
    /*! The type of IPA selected for eventType = kSelectIpa.*/
    IPAStim::IPAType IpaType;
    /*! for eventType = kSelectIpa: the raw effect byte to set (0..255),
     * as the original click mapping `(x - barLeft) * 256 / 55` does. */
    uint8_t rawLevel;
};

/*!
 * This renderer manages the drawing of agent selector on the control panel
 * in the gameplay menu.
 */
class AgentSelectorRenderer
{
public:
    //! Check if player has clicked on a agent selector
    bool hasClickedOnAgentSelector(int x, int y, const HudLayout &layout, SelectorEvent & evt);
    //! Renders the agent's selectors
    void render(SquadSelection & selection, fs_knl::Squad * pSquad,
            const fs_eng::Palette &palette, const HudLayout &layout);

    //! gets the raw IPA effect byte (0..255) for any x coord
    uint8_t getRawLevelAnyX(size_t agent, int x, const HudLayout &layout) {
        int barLeft = layout.agentSlot(agent).pos.x + kIpaBarInset;
        if (x < barLeft)
            x = barLeft;
        if (x > barLeft + kIpaBarWidth)
            x = barLeft + kIpaBarWidth;

        return getRawLevel(barLeft, x);
    }

private:
    //! Draws all the elements for one bar, relative to the slot origin
    void drawIPABar(const IPAStim &stim,
            const fs_eng::Palette &palette, const Point2D &origin);

    /*!
     * Returns the Y offset (relative to the slot origin) of the top left
     * corner of the IPA bar for the given IPA type.
     */
    static int getIpaBarTopOffset(IPAStim::IPAType type)
    {
        switch (type) {
            case IPAStim::Adrenaline:
                return kIpaBarTop;
            case IPAStim::Perception:
                return kIpaBarTop + kIpaYOffset;
            case IPAStim::Intelligence:
                return kIpaBarTop + 2 * kIpaYOffset;
            default:
                assert(false);
        }
        return kIpaBarTop;
    }

    /*!
     * Returns the color for drawing the IPA bar of given type.
     */
    fs_eng::FSColor colourForIpaType(IPAStim::IPAType type, const fs_eng::Palette &palette);

    fs_eng::FSColor dim_colour(IPAStim::IPAType type, const fs_eng::Palette &palette);


    /*!
     *
     */
    uint8_t getRawLevel(int left, int x)
    {
        // Original bar click (0x2e1d6): the raw effect byte is
        // `(mouse_x - bar_left) * 0x100 / 0x37`, clamped to 0x00..0xff. The bar
        // spans 0x37 = 55 pixels, so the far right maps to 0x100 -> 0xff.
        int offset = x - left;
        if (offset < 0) {
            offset = 0;
        }
        int value = (offset << 8) / 0x37;
        return static_cast<uint8_t>(value > 0xff ? 0xff : value);
    }

    void drawSelectorForAgent(size_t agentSlot, fs_knl::PedInstance *pAgent,
            bool isSelected, const fs_eng::Palette &palette, const Point2D &origin);
    

    static const int kIpaBarWidth;
    static const int kIpaBarHeight;
    //! Horizontal inset of the IPA bars inside an agent slot.
    static const int kIpaBarInset;
    //! Vertical offset of the first IPA bar from the top of the slot.
    static const int kIpaBarTop;
    static const int kIpaYOffset;
};

#endif  // MENUS_AGENTSELECTORRENDERER_H_
