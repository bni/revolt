/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2011  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *   Copyright (C) 2011  Mark <mentor66@users.sourceforge.net>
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

#include <stdio.h>
#include <assert.h>

#include "selectmenu.h"
#include "fs-engine/menus/menumanager.h"
#include "menus/gamemenuid.h"
#include "core/gamecontroller.h"
#include "core/gamesession.h"
#include "fs-engine/system/system.h"

using fs_eng::FontManager;

const int SelectMenu::kSegmentSize = 4;

SelectMenu::SelectMenu(fs_eng::MenuManager * m):
        Menu(m, fs_game_menus::kMenuIdSelect, fs_game_menus::kMenuIdBrief, true),
        cur_agent_(0), timerSelector_(250), dashOffset_(0), sel_all_(false) {
    cursorOnShow_ = kMenuCursor;
    
    tab_ = TAB_EQUIPS;
    pSelectedWeap_ = nullptr;
    pSelectedWInstance_ = nullptr;
    pSelectedMod_ = nullptr;
    weapon_dragged_ = nullptr;

    addStatic(0, 18, fs_eng::kMenuWidth, "#SELECT_TITLE", FontManager::SIZE_4, false);
    txtTimeId_ = addStatic(250, 4, "", FontManager::SIZE_2, true);       // Time
    moneyTxtId_ = addStatic(250, 43, 64, "0", FontManager::SIZE_2, true);     // Money

    addOption(8, 117, 64, 12, "#SELECT_RES_BUT", FontManager::SIZE_2, fs_game_menus::kMenuIdResearch);
    teamButId_ = addToggleAction(8, 131, 64, 12, "#SELECT_TEAM_BUT", FontManager::SIZE_2, false);
    modsButId_ = addToggleAction(8, 145, 64, 12, "#MENU_MODS_BUT", FontManager::SIZE_2, false);
    equipButId_ = addToggleAction(8, 159, 64, 12, "#MENU_EQUIP_BUT", FontManager::SIZE_2, true);
    acceptButId_ = addOption(8, 173, 64, 12, "#MENU_ACC_BUT", FontManager::SIZE_2, fs_game_menus::kMenuIdLoading);
    addOption(250, 173,  64, 12, "#MENU_MAIN_BUT", FontManager::SIZE_2, fs_game_menus::kMenuIdMain);

    // Team list
    pTeamLBox_ = addTeamListBox(251, 53, 62, 118, false);
    pTeamLBox_->setModel(g_gameCtrl.agents().getAgents());
    // Available weapons list
    pWeaponsLBox_ = addListBox(252, 55,  61, 115, tab_ == TAB_EQUIPS);
    pWeaponsLBox_->setModel(g_gameCtrl.weaponManager().getAvailableWeapons());
    // Available mods list
    pModsLBox_ = addListBox(252, 55,  61, 115, tab_ == TAB_MODS);
    pModsLBox_->setModel(g_gameCtrl.mods().getAvalaibleMods());

    cancelButId_ = addOption(250, 135,  63, 11, "#MENU_CANCEL_BUT",
        FontManager::SIZE_2, kMenuIdNoMenu, false);
    reloadButId_ = addOption(250, 148,  63, 11, "#SELECT_RELOAD_BUT",
        FontManager::SIZE_2, kMenuIdNoMenu, false);
    purchaseButId_ = addOption(250, 160,  63, 11, "#SELECT_BUY_BUT",
        FontManager::SIZE_2, kMenuIdNoMenu, false);
    sellButId_ = addOption(250, 160,  63, 11, "#SELECT_SELL_BUT",
        FontManager::SIZE_2, kMenuIdNoMenu, false);

    // Agent name selected
    txtAgentId_ = addStatic(79, 43, "", FontManager::SIZE_2, true);
}

SelectMenu::~SelectMenu()
{
}

/*!
 * Draws a dashed rectangle around the currently selected agent selector.
 * \param pos Coordinates of the top left corner
 */
void SelectMenu::drawAgentSelector(Point2D pos) {
    // We draw the rectangle by drawing 4 dashed lines (1px).
    // dashoffset is used for animation.
    const int w = 29, h = 32;
    g_System.drawDashedHLine(pos, w, kSegmentSize, dashOffset_, menu_manager_->kMenuColorDarkGreen);
    g_System.drawDashedVLine(pos.add(w, 0), h, kSegmentSize, dashOffset_, menu_manager_->kMenuColorDarkGreen);

    int reverseOffset = 2 * kSegmentSize - dashOffset_;
    g_System.drawDashedHLine(pos.add(0, h), w, kSegmentSize, reverseOffset, menu_manager_->kMenuColorDarkGreen);
    g_System.drawDashedVLine(pos, h, kSegmentSize, reverseOffset, menu_manager_->kMenuColorDarkGreen);
}

void SelectMenu::drawAgent()
{
    fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(cur_agent_);
    if (selected == nullptr)
        return;

    int torso, arms, legs;
    int armsx = 94;
    int armsy = 76;
    int torsoy = 58;
    int legsy = 109;
    if (selected->isMale()) {
        torso = 30;
        arms = 40;
        legs = 32;
    } else {
        torso = 31;
        arms = 44;
        legs = 36;
        armsx += 5;
        armsy += 3;
        torsoy += 1;
        legsy -= 2;
    }

    if (selected->slot(fs_knl::Mod::MOD_LEGS)) {
        legs = selected->slot(fs_knl::Mod::MOD_LEGS)->icon(selected->isMale());
        getMenuFont(FontManager::SIZE_1)->drawText(183, 125,
            selected->slot(fs_knl::Mod::MOD_LEGS)->getName(),
            false);
    }
    if (selected->slot(fs_knl::Mod::MOD_ARMS)) {
        arms = selected->slot(fs_knl::Mod::MOD_ARMS)->icon(selected->isMale());
        getMenuFont(FontManager::SIZE_1)->drawText(183, 113,
            selected->slot(fs_knl::Mod::MOD_ARMS)->getName(),
            false);
    }

    menuSprites().drawSprite(arms, armsx, armsy, false);
    menuSprites().drawSprite(torso, 112, torsoy, false);
    menuSprites().drawSprite(legs, 112, legsy, false);

    if (selected->slot(fs_knl::Mod::MOD_CHEST)) {
        int chest = selected->slot(fs_knl::Mod::MOD_CHEST)->icon(selected->isMale());
        getMenuFont(FontManager::SIZE_1)->drawText(183, 101,
            selected->slot(fs_knl::Mod::MOD_CHEST)->getName(), false);
        int chestx = 108;
        int chesty = 73;
        if (!selected->isMale()) {
            chestx += 4;
            chesty += 1;
        }
        menuSprites().drawSprite(chest, chestx, chesty, false);
    }

    if (selected->slot(fs_knl::Mod::MOD_HEART)) {
        int heart = selected->slot(fs_knl::Mod::MOD_HEART)->icon(selected->isMale());
        getMenuFont(FontManager::SIZE_1)->drawText(183, 80,
            selected->slot(fs_knl::Mod::MOD_HEART)->getName(), false);
        menuSprites().drawSprite(heart, 127, 83, false);
    }

    if (selected->slot(fs_knl::Mod::MOD_EYES)) {
        int eyes = selected->slot(fs_knl::Mod::MOD_EYES)->icon(selected->isMale());
        getMenuFont(FontManager::SIZE_1)->drawText(183, 68,
            selected->slot(fs_knl::Mod::MOD_EYES)->getName(), false);
        int eyesx = 119;
        if (!selected->isMale()) {
            eyesx += 1;
        }
        menuSprites().drawSprite(eyes, eyesx, 58, false);
    }

    if (selected->slot(fs_knl::Mod::MOD_BRAIN)) {
        int brain = selected->slot(fs_knl::Mod::MOD_BRAIN)->icon(selected->isMale());
        getMenuFont(FontManager::SIZE_1)->drawText(183, 56,
            selected->slot(fs_knl::Mod::MOD_BRAIN)->getName(), false);
        int brainx = 119;
        if (!selected->isMale()) {
            brainx += 1;
        }
        menuSprites().drawSprite(brain, brainx, 57, false);
    }
    // restore lines over agent
    menu_manager_->copyFromBackground({127, 62}, 15, 1);
    menu_manager_->copyFromBackground({132, 66}, 15, 1);
    menu_manager_->copyFromBackground({133, 87}, 18, 1);
    menu_manager_->copyFromBackground({126, 105}, 28, 1);
    menu_manager_->copyFromBackground({151, 116}, 5, 1);
    menu_manager_->copyFromBackground({132, 128}, 15, 1);

    // draw inventory
    Point2D pos[8];
    fs_knl::WeaponInstance * draw_weapons[8];
    for (uint8_t i = 0; i < 8; ++i) {
        draw_weapons[i] = nullptr;
    }
    for (uint8_t j = 0, k = 0; j < 2; ++j) {
        for (uint8_t i = 0; i < 4 && j * 4u + i < selected->numWeapons(); ++i)
        {
            fs_knl::WeaponInstance *wi = selected->weapon(j * 4u + i);
            if (wi == weapon_dragged_ && menu_manager_->isMouseDragged()) {
                pos[7] = weapon_pos_;
                draw_weapons[7] = wi;
            } else {
                draw_weapons[k] = wi;
                Point2D pos_l = {183 + i * 16, 154 + j * 16};
                pos[k] = pos_l;
                ++k;
            }

        }
    }

    // Draw weapons for the selected agent
    for (uint8_t i = 0; i < 8; ++i) {
        fs_knl::WeaponInstance *wi = draw_weapons[i];

        if (wi) {
            fs_knl::Weapon *pWeaponClass = wi->getClass();
            menuSprites().drawSprite(pWeaponClass->getSmallIconId(), pos[i].x, pos[i].y, false);

            if (pWeaponClass->usesAmmo()) {
                int n = wi->ammoRemaining();
                n *= 12;
                n /= pWeaponClass->ammoCapacity();

                g_System.drawFillRect(pos[i].add(2, 11), n, 3, menu_manager_->kMenuColorWhite);
            }
        }
    }
}

bool SelectMenu::handleTick(uint32_t elapsed)
{
    // Updates the moving agent selector
    if (timerSelector_.update(elapsed)) {
        dashOffset_ = (dashOffset_ + 1) % (2*kSegmentSize);
    }

    // Update the clock. Strategic menu: original `process_day` budget 0xfc0
    // (168 frames/hour).
    if (g_gameCtrl.updateTime(elapsed, true)) {
        updateClock();
    }

    return true;
}

/*!
 * Update the game time display
 */
void SelectMenu::updateClock() {
    std::string newTime;

    g_Session.currentTime().getTimeAsStr(newTime);
    getStatic(txtTimeId_)->setText(newTime.c_str());

    // update money
    getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
}

void SelectMenu::drawSelectedWeaponInfos(int x, int y) {
    char tmp[100];

    // Draw a border around action buttons
    g_System.drawRect({251, 134}, 62, 1, menu_manager_->kMenuColorDarkGreen);
    g_System.drawRect({251, 146}, 62, 1, menu_manager_->kMenuColorDarkGreen);
    g_System.drawRect({251, 159}, 62, 1, menu_manager_->kMenuColorDarkGreen);

    // Draw the selected weapon big icon
    menuSprites().drawSprite(pSelectedWeap_->getBigIconId(), 251, 53, false);

    const int shifted_x = x + 26;
    getMenuFont(FontManager::SIZE_1)->drawText(x, y, pSelectedWeap_->getName(), true);
    y += 6;
    snprintf(tmp, sizeof(tmp), ":%d", pSelectedWeap_->cost());
    getMenuFont(FontManager::SIZE_1)->drawText(x, y,
        getMessage("SELECT_WPN_COST"), true);
    getMenuFont(FontManager::SIZE_1)->drawText(shifted_x, y, tmp, true);
    y += 6;

    if (pSelectedWeap_->usesAmmo()) {
        snprintf(tmp, sizeof(tmp), ":%d", pSelectedWeap_->ammoCapacity());
        getMenuFont(FontManager::SIZE_1)->drawText(x, y,
            getMessage("SELECT_WPN_AMMO"), true);
        getMenuFont(FontManager::SIZE_1)->drawText(shifted_x, y, tmp, true);
        y += 6;
    }

    if (pSelectedWeap_->range() > 0) {
        snprintf(tmp, sizeof(tmp), ":%d", pSelectedWeap_->range());
        getMenuFont(FontManager::SIZE_1)->drawText(x, y,
            getMessage("SELECT_WPN_RANGE"), true);
        getMenuFont(FontManager::SIZE_1)->drawText(shifted_x, y, tmp, true);
        y += 6;
    }

    if (pSelectedWeap_->usesAmmo()) {
        snprintf(tmp, sizeof(tmp), ":%d", pSelectedWeap_->ammoCost());
        getMenuFont(FontManager::SIZE_1)->drawText(x, y,
            getMessage("SELECT_WPN_SHOT"), true);
        getMenuFont(FontManager::SIZE_1)->drawText(shifted_x, y, tmp, true);
        y += 6;
    }

    if (pSelectedWInstance_ != nullptr && g_gameCtrl.weaponManager().isAvailable(pSelectedWeap_)) {
        if (pSelectedWInstance_->needsReloading()) {
            int rldCost = pSelectedWeap_->calculateReloadingCost(pSelectedWInstance_->ammoRemaining());

            snprintf(tmp, sizeof(tmp), ":%d", rldCost);
            getMenuFont(FontManager::SIZE_1)->drawText(x, y,
                getMessage("SELECT_WPN_RELOAD"), true);
            getMenuFont(FontManager::SIZE_1)->drawText(shifted_x, y, tmp, true);
            y += 6;
        }
    }
}

void SelectMenu::drawSelectedModInfos(int x, int y)
{
    // Draw a border around cancel button
    g_System.drawRect({251, 134}, 62, 1, menu_manager_->kMenuColorDarkGreen);
    g_System.drawRect({251, 146}, 62, 1, menu_manager_->kMenuColorDarkGreen);
    g_System.drawRect({251, 159}, 62, 1, menu_manager_->kMenuColorDarkGreen);

    getMenuFont(FontManager::SIZE_1)->drawText(x, y, pSelectedMod_->getName(), true);
    char tmp[100];
    snprintf(tmp, sizeof(tmp), "COST   :%d", pSelectedMod_->cost());
    getMenuFont(FontManager::SIZE_1)->drawText(252, y + 7, tmp, true);
    getMenuFont(FontManager::SIZE_1)->drawTextWrapped(252, y + 14, pSelectedMod_->desc(), 61, true);
}

bool SelectMenu::handleBeforeShow() {
    // Update the time
    updateClock();

    if (g_gameCtrl.agents().squadMember(cur_agent_)) {
        // The original stores only "SPECIAL AGENT" and appends the name.
        std::string lbl = getMessage("SELECT_SUBTITLE");
        lbl += " ";
        lbl += g_gameCtrl.agents().squadMember(cur_agent_)->getName();
        getStatic(txtAgentId_)->setText(lbl.c_str());
    } else {
        getStatic(txtAgentId_)->setText("");
    }

    for (uint8_t iAgnt=0; iAgnt<fs_knl::AgentManager::MAX_AGENT; iAgnt++) {
        fs_knl::Agent *pAgentFromCryo = g_gameCtrl.agents().agent(iAgnt);
        pTeamLBox_->setSquadLine(
                        g_gameCtrl.agents().getSquadSlotForAgent(pAgentFromCryo),
                        static_cast<int>(iAgnt));
    }
    showItemList();

    updateAcceptEnabled();
    menu_manager_->resetSinceMouseDown();

    dashOffset_ = 0;

    return true;
}

void SelectMenu::handleRender() {
    g_LogoMgr.draw({9, 7}, g_Session.getLogo(), g_Session.getLogoColour(), true);

    // write team member icons and health
    fs_knl::Agent *t1 = g_gameCtrl.agents().squadMember(fs_knl::Squad::kSlot1);
    fs_knl::Agent *t2 = g_gameCtrl.agents().squadMember(fs_knl::Squad::kSlot2);
    fs_knl::Agent *t3 = g_gameCtrl.agents().squadMember(fs_knl::Squad::kSlot3);
    fs_knl::Agent *t4 = g_gameCtrl.agents().squadMember(fs_knl::Squad::kSlot4);
    if (t1) {
        if (t1->isActive()) {
            menuSprites().drawSprite(fs_eng::Sprite::MSPR_SELECT_1, 10, 42, false);
            g_System.drawFillRect({34, 44}, 3, 18, menu_manager_->kMenuColorWhite);
        } else {
            g_System.drawFillRect({34, 44}, 3, 18, menu_manager_->kMenuColorGrey);
        }
    }
    if (t2) {
        if (t2->isActive()) {
            menuSprites().drawSprite(fs_eng::Sprite::MSPR_SELECT_2, 41, 42, false);
            g_System.drawFillRect({66, 44}, 3, 18, menu_manager_->kMenuColorWhite);
        } else {
            g_System.drawFillRect({66, 44}, 3, 18, menu_manager_->kMenuColorGrey);
        }
    }
    if (t3) {
        if (t3->isActive()) {
            menuSprites().drawSprite(fs_eng::Sprite::MSPR_SELECT_3, 10, 81, false);
            g_System.drawFillRect({34, 83}, 3, 18, menu_manager_->kMenuColorWhite);
        } else {
            g_System.drawFillRect({34, 83}, 3, 18, menu_manager_->kMenuColorGrey);
        }
    }
    if (t4) {
        if (t4->isActive()) {
            menuSprites().drawSprite(fs_eng::Sprite::MSPR_SELECT_4, 41, 81, false);
            g_System.drawFillRect({66, 83}, 3, 18, menu_manager_->kMenuColorWhite);
        } else {
            g_System.drawFillRect({66, 83}, 3, 18, menu_manager_->kMenuColorGrey);
        }
    }
    if (sel_all_) {
        menuSprites().drawSprite(77, 10, 76, false);
    }

    // Draw the selector around the selected agent
    switch (cur_agent_) {
        case 0:
            drawAgentSelector({10, 42});
            break;
        case 1:
            drawAgentSelector({41, 42});
            break;
        case 2:
            drawAgentSelector({10, 81});
            break;
        case 3:
            drawAgentSelector({41, 81});
            break;
    }

   if (pSelectedWeap_) {
        drawSelectedWeaponInfos(252, 97);
    } else if (pSelectedMod_) {
        drawSelectedModInfos(252, 54);
    }

    drawAgent();
}

void SelectMenu::handleLeave() {
    // resetting menu, all other variables are reset in handleShow
    // with showItemList()
    tab_ = TAB_EQUIPS;
    cur_agent_ = 0;
    sel_all_ = false;
    weapon_dragged_ = nullptr;
}

/*!
 * Invert the active/inactive status of an agent in the squad.
 * Cannot inactivate an agent if he's the last active agent.
 */
void SelectMenu::toggleAgent(size_t n)
{
    int nactive = 0;
    // count the number of active agents
    for (size_t i = 0; i < fs_knl::Squad::kMaxSlot; i++)
        if (g_gameCtrl.agents().isSquadSlotActive(i))
            nactive++;
    fs_knl::Agent *a = g_gameCtrl.agents().squadMember(n);
    if (a) {
        // prevent from inactiving the last active agent
        if (a->isActive() && nactive == 1)
            return;
        a->setActive(!a->isActive());
    }
}

/*!
 * Update the accept button : enable if there is one agent active.
 */
void SelectMenu::updateAcceptEnabled() {
    // Player cannot start mission if no agent has been activated
    bool found = false;
    for (size_t i=0; i<fs_knl::Squad::kMaxSlot; i++) {
        if (g_gameCtrl.agents().isSquadSlotActive(i)) {
            found = true;
            break;
        }
    }
    getOption(acceptButId_)->setWidgetEnabled(found);
}

void SelectMenu::handleMouseMotion(Point2D point, [[maybe_unused]] uint32_t state)
{
    if (weapon_dragged_) {
        weapon_pos_ = point;
    }
}

void SelectMenu::handleMouseUp(Point2D point, int button)
{
    if (button == 3) {  // End of drag & drop weapon instance
        fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(cur_agent_);
        if (selected == nullptr)
            weapon_dragged_ = nullptr;
        if (weapon_dragged_) {
            size_t target;
            bool hasClickedOnTarget = false;
            if (point.x >= 10 && point.x <= 70) {
                if (point.y >= 42 && point.y <= 75) {
                    hasClickedOnTarget = true;
                    if (point.x >= 41) {
                        target = 1;
                    } else {
                        target = 0;
                    }
                }
                if (point.y >= 81 && point.y <= 114) {
                    hasClickedOnTarget = true;
                    if (point.x >= 41) {
                        target = 3;
                    } else {
                        target = 2;
                    }
                }
            }
            fs_knl::Agent *reciever = hasClickedOnTarget ?
                                        g_gameCtrl.agents().squadMember(target) : nullptr;
            if (hasClickedOnTarget && target != cur_agent_ && reciever
                && reciever->numWeapons() < 8)
            {
                selected->removeWeapon(weapon_dragged_);
                reciever->addWeapon(weapon_dragged_);

                pSelectedWeap_ = nullptr;
                pSelectedWInstance_ = nullptr;
                showItemList();
            } else {
                selected->removeWeapon(weapon_dragged_);
                selected->addWeapon(weapon_dragged_);
                showItemList();
            }
            weapon_dragged_ = nullptr;
        }
    }
}

bool SelectMenu::handleMouseDown(Point2D point, int button)
{
    if (point.x >= 10 && point.x <= 70) {
        if (point.y >= 42 && point.y <= 75) {
            if (point.x >= 41) {
                handleClickOnAgentSelector(fs_knl::Squad::kSlot2, button);
            } else {
                handleClickOnAgentSelector(fs_knl::Squad::kSlot1, button);
            }
        }
        if (point.y > 75 && point.y < 81) {
            sel_all_ = !sel_all_;
        }
        if (point.y >= 81 && point.y <= 114) {
            if (point.x >= 41) {
                handleClickOnAgentSelector(fs_knl::Squad::kSlot4, button);
            } else {
                handleClickOnAgentSelector(fs_knl::Squad::kSlot3, button);
            }
        }
    }

    // Checks if the user clicked on item in the current agent inventory
    fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(cur_agent_);
    if (selected) {
        if (point.x >= 183 && point.x < 183 + 4 * 16
            && point.y >= 154 && point.y < 154 + 2 * 16)
        {
            auto newId = static_cast<size_t>((point.x - 183) / 16 + (point.y - 154) / 16 * 4);
            if (newId < selected->numWeapons())
            {
                // The user has actually selected a weapon from the inventory :
                // 1/ selects the EQUIPS toggle button
                tab_ = TAB_EQUIPS;
                pSelectedMod_ = nullptr;
                selectToggleAction(equipButId_);
                // 2/ computes the id of the selected weapon and selects it
                newId++;

                fs_knl::WeaponInstance *wi = selected->weapon(newId - 1);
                if (button == 3) {
                    weapon_dragged_ = wi;
                    weapon_pos_ = point;
                }

                if (wi != pSelectedWInstance_) { // Do something only if a different weapon is selected
                    pSelectedWInstance_ = wi;
                    pSelectedWeap_ = wi->getClass();
                    // 3/ see if reload button should be displayed,
                    // if weapon is not researched it will not be reloadable
                    bool displayReload = wi->needsReloading()
                        && g_gameCtrl.weaponManager().isAvailable(pSelectedWeap_);
                    getOption(reloadButId_)->setVisible(displayReload);

                    // 4/ hides the purchase button for the sell button
                    getOption(purchaseButId_)->setVisible(false);
                    getOption(cancelButId_)->setVisible(true);
                    getOption(sellButId_)->setVisible(true);
                    pTeamLBox_->setVisible(false);
                    pModsLBox_->setVisible(false);
                    pWeaponsLBox_->setVisible(false);
                }
            }
        }
    }

    return false;
}

/**
 * Handles when the player clicks on a agent selector.
 */
void SelectMenu::handleClickOnAgentSelector(const size_t agent_no, int button) {
    if (button == 3) {
        toggleAgent(agent_no);
    } else if (cur_agent_ != agent_no) {
        updateSelectedWeapon();
        cur_agent_ = agent_no;
        if (g_gameCtrl.agents().squadMember(agent_no)) {
            std::string lbl = getMessage("SELECT_SUBTITLE");
            lbl += " ";
            lbl += g_gameCtrl.agents().squadMember(agent_no)->getName();
            getStatic(txtAgentId_)->setText(lbl.c_str());
        } else {
            getStatic(txtAgentId_)->setText("");
        }
    }
}

/*!
 * Hides the list of Mods or Weapon and shows the purchase and cancel buttons
 * that appear on the detail panel.
 */
void SelectMenu::showModWeaponPanel() {
    getOption(purchaseButId_)->setVisible(true);
    getOption(cancelButId_)->setVisible(true);
    if (tab_ == TAB_MODS) {
        pModsLBox_->setVisible(false);
    } else {
        pWeaponsLBox_->setVisible(false);
    }
}

void SelectMenu::showItemList() {
    pSelectedMod_ = nullptr;
    pSelectedWeap_ = nullptr;
    pSelectedWInstance_ = nullptr;
    getOption(cancelButId_)->setVisible(false);
    getOption(reloadButId_)->setVisible(false);
    getOption(purchaseButId_)->setVisible(false);
    getOption(sellButId_)->setVisible(false);

    if (tab_ == TAB_MODS) {
        pModsLBox_->setVisible(true);
        pWeaponsLBox_->setVisible(false);
        pTeamLBox_->setVisible(false);
    } else if (tab_ == TAB_EQUIPS) {
        pModsLBox_->setVisible(false);
        pWeaponsLBox_->setVisible(true);
        pTeamLBox_->setVisible(false);
    } else {
        pModsLBox_->setVisible(false);
        pWeaponsLBox_->setVisible(false);
        pTeamLBox_->setVisible(true);
    }
}

void SelectMenu::handleAction(const ActionDesc &action)
{
    if (action.id == teamButId_) {
        tab_ = TAB_TEAM;
        showItemList();
    } else if (action.id == modsButId_) {
        tab_ = TAB_MODS;
        showItemList();
    } else if (action.id == equipButId_) {
        tab_ = TAB_EQUIPS;
        showItemList();
    } else if (action.id == pTeamLBox_->getId()) {
        // get the selected agent from the team listbox
        auto pPair = static_cast<std::pair<int, void *> *> (action.ctx);
        auto pNewAgent = static_cast<fs_knl::Agent *> (pPair->second);

        bool found = false;
        // check if selected agent is already part of the mission squad
        for (size_t j = 0; j < fs_knl::Squad::kMaxSlot; j++) {
            if (g_gameCtrl.agents().squadMember(j) == pNewAgent) {
                found = true;
                break;
            }
        }

        // Agent was not part of the squad
        if (!found) {
            // adds him to the squad
            g_gameCtrl.agents().setSquadMember(cur_agent_, pNewAgent);
            // Update current agent name
            std::string lbl = getMessage("SELECT_SUBTITLE");
            lbl += " ";
            lbl += pNewAgent->getName();
            getStatic(txtAgentId_)->setText(lbl.c_str());
            pTeamLBox_->setSquadLine(cur_agent_, pPair->first);
            updateAcceptEnabled();
        }

    } else if (action.id == pModsLBox_->getId()) {
        auto pPair = static_cast<std::pair<int, void *> *> (action.ctx);
        pSelectedMod_ = static_cast<fs_knl::Mod *> (pPair->second);
        showModWeaponPanel();
    } else if (action.id == pWeaponsLBox_->getId()) {
        auto pPair = static_cast<std::pair<int, void *> *> (action.ctx);
        pSelectedWeap_ = static_cast<fs_knl::Weapon *> (pPair->second);
        showModWeaponPanel();
    } else if (action.id == cancelButId_) {
        showItemList();
    } else if (action.id == reloadButId_) {
        int rldCost = pSelectedWeap_->calculateReloadingCost(pSelectedWInstance_->ammoRemaining());

        if (g_Session.canAfford(rldCost)) {
            g_Session.decreaseMoney(rldCost);
            pSelectedWInstance_->reload();
            getOption(reloadButId_)->setVisible(false);
            getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
        }
    } else if (action.id == purchaseButId_) {
        // Buying weapon
        if (pSelectedWeap_) {
            if (sel_all_) {
                for (size_t n = 0; n < fs_knl::Squad::kMaxSlot; n++) {
                    fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(n);
                    if (selected && selected->numWeapons() < 8
                        && g_Session.canAfford(pSelectedWeap_->cost())) {
                        g_Session.decreaseMoney(pSelectedWeap_->cost());
                        selected->addWeapon(fs_knl::WeaponInstance::createInstance(pSelectedWeap_));
                        getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
                    }
                }
            } else {
                fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(cur_agent_);
                if (selected && selected->numWeapons() < 8
                    && g_Session.canAfford(pSelectedWeap_->cost())) {
                    g_Session.decreaseMoney(pSelectedWeap_->cost());
                    selected->addWeapon(fs_knl::WeaponInstance::createInstance(pSelectedWeap_));
                    getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
                }
            }
        } else if (pSelectedMod_) {
            if (sel_all_) {
                for (size_t n = 0; n < fs_knl::Squad::kMaxSlot; n++) {
                    fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(n);
                    if (selected && selected->canHaveMod(pSelectedMod_)
                        && g_Session.canAfford(pSelectedMod_->cost())) {
                        selected->addMod(pSelectedMod_);
                        g_Session.decreaseMoney(pSelectedMod_->cost());
                        getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
                    }
                }
            } else {
                fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(cur_agent_);
                if (selected && selected->canHaveMod(pSelectedMod_)
                    && g_Session.canAfford(pSelectedMod_->cost())) {
                    selected->addMod(pSelectedMod_);
                    g_Session.decreaseMoney(pSelectedMod_->cost());
                    getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
                }
            }
            showItemList();
        }

    } else if (action.id == sellButId_ && pSelectedWInstance_ != nullptr) {
        fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(cur_agent_);
        selected->removeWeapon(pSelectedWInstance_);
        g_Session.increaseMoney(pSelectedWInstance_->getClass()->cost());
        getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
        delete pSelectedWInstance_;
        showItemList();
    }
}

void SelectMenu::updateSelectedWeapon() {
    if (pSelectedWInstance_ != nullptr) {

        fs_knl::Agent *selected = g_gameCtrl.agents().squadMember(cur_agent_);
        if (selected == nullptr) {
            tab_ = TAB_EQUIPS;
            showItemList();
            return;
        }

        // if weapon is researched it can be bought
        if (g_gameCtrl.weaponManager().isAvailable(pSelectedWInstance_->getClass())) {
            getOption(sellButId_)->setVisible(false);
            getOption(purchaseButId_)->setVisible(true);
            if (pSelectedWInstance_->needsReloading()) {
                getOption(reloadButId_)->setVisible(false);
            }
            getOption(cancelButId_)->setVisible(true);
            pSelectedWInstance_ = nullptr;
        } else {
            tab_ = TAB_EQUIPS;
            showItemList();
        }
    }
}
