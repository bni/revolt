/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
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
#include "researchmenu.h"

#include <stdio.h>
#include <assert.h>

#include "menus/gamemenuid.h"
#include "fs-engine/menus/menumanager.h"
#include "fs-engine/system/system.h"
#include "core/gamesession.h"
#include "core/gamecontroller.h"

using fs_eng::FontManager;

ResearchMenu::ResearchMenu(fs_eng::MenuManager * m):
        Menu(m, fs_game_menus::kMenuIdResearch, fs_game_menus::kMenuIdSelect, true) {
    cursorOnShow_ = kMenuCursor;
    
    tab_ = TAB_EQUIPS;
    pSelectedWeapon_ = nullptr;
    pSelectedMod_ = nullptr;
    pSelectedRes_ = nullptr;
    pResForGraph_ = nullptr;

    addStatic(0, 18, fs_eng::kMenuWidth, "#RES_TITLE", FontManager::SIZE_4, false);          //Title
    txtTimeId_ = addStatic(250, 4, "", FontManager::SIZE_2, true);     // Time
    moneyTxtId_ = addStatic(250, 43, 64, "0", FontManager::SIZE_2, true);     // Money

    modsButId_ = addToggleAction(8, 145, 64, 12, "#MENU_MODS_BUT", FontManager::SIZE_2, tab_ == TAB_MODS);
    equipButId_ = addToggleAction(8, 159, 64, 12,  "#MENU_EQUIP_BUT", FontManager::SIZE_2, tab_ == TAB_EQUIPS);
    addOption(8, 173, 64, 12,  "#MENU_ACC_BUT", FontManager::SIZE_2, fs_game_menus::kMenuIdSelect);
    addOption(250, 173,  64, 12, "#MENU_MAIN_BUT", FontManager::SIZE_2, fs_game_menus::kMenuIdMain);

    pFieldEquipLBox_ = addListBox(10, 42,  61, 60, tab_ == TAB_EQUIPS);
    pFieldEquipLBox_->setModel(g_Session.researchManager().getAvailableWeaponsSearch());
    pFieldModsLBox_ = addListBox(10, 42,  61, 60, tab_ == TAB_MODS);
    pFieldModsLBox_->setModel(g_Session.researchManager().getAvailableModsSearch());

    pEquipsLBox_ = addListBox(252, 55,  61, 115, tab_ == TAB_EQUIPS);
    pEquipsLBox_->setModel(g_gameCtrl.weaponManager().getAvailableWeapons());
    pModsLBox_ = addListBox(252, 55,  61, 115, tab_ == TAB_MODS);
    pModsLBox_->setModel(g_gameCtrl.mods().getAvalaibleMods());

    // Close Mods/Equips details button
    cancelDescId_ = addOption(250, 160,  63, 11,  "#MENU_CANCEL_BUT", FontManager::SIZE_2, kMenuIdNoMenu, false);
    // Start research button
    researchId_ = addOption(8, 79, 64, 12,  "#RES_RES_BUT", FontManager::SIZE_2, kMenuIdNoMenu, false);
    // Close search details button
    cancelSearchId_ = addOption(8, 92, 64, 12,  "#MENU_CANCEL_BUT", FontManager::SIZE_2, kMenuIdNoMenu, false);

    fieldTxtId_ = addStatic(10, 43, "", FontManager::SIZE_1, true);    // Search name
    fundMinLblId_ = addStatic(10, 52, "#RES_MIN_FUND_LBL", FontManager::SIZE_1, false);    // Funding Minimun label
    getStatic(fundMinLblId_)->setVisible(false);
    fundMinTxtId_ = addStatic(10, 58, "", FontManager::SIZE_1, true);    // Funding Minimun
    fundMaxLblId_ = addStatic(10, 65, "#RES_MAX_FUND_LBL", FontManager::SIZE_1, false);    // Funding max label
    getStatic(fundMaxLblId_)->setVisible(false);
    fundMaxTxtId_ = addStatic(10, 71, "", FontManager::SIZE_1, true);    // Search maximum

    incrFundId_ = addOption(8, 105, 64, 12,  "#RES_INC_FUND_BUT", FontManager::SIZE_2, kMenuIdNoMenu, false);
    decrFundId_ = addOption(8, 130, 64, 12,  "#RES_DEC_FUND_BUT", FontManager::SIZE_2, kMenuIdNoMenu, false);
    fundCurrLblId_ = addStatic(8, 121, 64, "", FontManager::SIZE_2, true);    // Current Funding label
    searchTitleLblId_ = addStatic(79, 43, "", FontManager::SIZE_2, true);    // Current search title

    // Register for the ResearchEndEvent
    handleResearchEnd_ = EventManager::listen<fs_knl::ResearchEndEvent>(this, &ResearchMenu::onResearchEndEvent);
}

ResearchMenu::~ResearchMenu() {
    EventManager::remove_listener(handleResearchEnd_);
}

/*!
 * Shows either the mods list box or equips list box.
 */
void ResearchMenu::showDetailsList() {
    getOption(cancelDescId_)->setVisible(false);
    pSelectedWeapon_ = nullptr;
    pSelectedMod_ = nullptr;

    if (tab_ == TAB_MODS) {
        pModsLBox_->setVisible(true);
        pEquipsLBox_->setVisible(false);
    } else {
        pEquipsLBox_->setVisible(true);
        pModsLBox_->setVisible(false);
    }
}

/*!
 * Hides the mods list box or equips list box.
 */
void ResearchMenu::hideDetailsList() {
    pEquipsLBox_->setVisible(false);
    pModsLBox_->setVisible(false);
}

/*!
 * Shows either the search field list box for Equips or Mods.
 */
void ResearchMenu::showFieldList() {

    if (tab_ == TAB_EQUIPS) {
        pFieldEquipLBox_->setVisible(true);
        pFieldModsLBox_->setVisible(false);
    } else {
        pFieldEquipLBox_->setVisible(false);
        pFieldModsLBox_->setVisible(true);
    }

    pSelectedRes_ = nullptr;
    getOption(researchId_)->setVisible(false);
    getOption(cancelSearchId_)->setVisible(false);
    getStatic(fieldTxtId_)->setVisible(false);

    getStatic(fundMinTxtId_)->setVisible(false);
    getStatic(fundMaxTxtId_)->setVisible(false);
    getStatic(fundMinLblId_)->setVisible(false);
    getStatic(fundMaxLblId_)->setVisible(false);
    if (!pResForGraph_) {
        getOption(incrFundId_)->setVisible(false);
        getOption(decrFundId_)->setVisible(false);

        getStatic(fundCurrLblId_)->setVisible(false);
    }
}

/*!
 * Hides the search field list box for Equips and Mods.
 */
void ResearchMenu::hideFieldList() {
    pFieldEquipLBox_->setVisible(false);
    pFieldModsLBox_->setVisible(false);
}

/*!
 * Displays max and min fundings for selected research.
 */
void ResearchMenu::showResInfo() {
    if (pSelectedRes_) {
        fs_eng::MenuText * pTxt = getStatic(fundMinTxtId_);
        pTxt->setVisible(true);
        pTxt->setTextFormated("%d", pSelectedRes_->getMinFunding());

        pTxt = getStatic(fundMaxTxtId_);
        pTxt->setVisible(true);
        pTxt->setTextFormated("%d", pSelectedRes_->getMaxFunding());

        pTxt = getStatic(fieldTxtId_);
        pTxt->setVisible(true);
        pTxt->setText(pSelectedRes_->getName().c_str());

        getStatic(fundMinLblId_)->setVisible(true);
        getStatic(fundMaxLblId_)->setVisible(true);

        if (pSelectedRes_->getStatus() == fs_knl::Research::STARTED) {
            showResGraph(pSelectedRes_);
        } else {
            // Show start research button only if selected research
            // has not started yet
            getOption(researchId_)->setVisible(true);
        }
        // Show cancel button
        getOption(cancelSearchId_)->setVisible(true);
    }
}

void ResearchMenu::showResGraph(fs_knl::Research *pRes) {
    pResForGraph_ = pRes;
    getOption(researchId_)->setVisible(false);
    getOption(incrFundId_)->setVisible(true);
    getOption(decrFundId_)->setVisible(true);
    fs_eng::MenuText *pTxt = getStatic(fundCurrLblId_);
    pTxt->setVisible(true);
    pTxt->setTextFormated("%d", pResForGraph_->getCurrFunding());
    // The original stores only "RESEARCHING" and appends the research name.
    getStatic(searchTitleLblId_)->setText((getMessage("RES_GRAP_TITLE") + " : " + pResForGraph_->getName()).c_str());
}

void ResearchMenu::drawSelectedWeaponInfos(int x, int y) {
    char tmp[100];

    getMenuFont(FontManager::SIZE_1)->drawText(x, y, pSelectedWeapon_->getName(), false);
    snprintf(tmp, sizeof(tmp), "COST   :%d", pSelectedWeapon_->cost());
    getMenuFont(FontManager::SIZE_1)->drawText(x, y + 6, tmp, false);
    y += 12;

    if (pSelectedWeapon_->ammoCapacity() >= 0) {
        snprintf(tmp, sizeof(tmp), "AMMO   :%d", pSelectedWeapon_->ammoCapacity());
        getMenuFont(FontManager::SIZE_1)->drawText(x, y, tmp, false);
y += 6;
    }

    if (pSelectedWeapon_->range() >= 0) {
        snprintf(tmp, sizeof(tmp), "RANGE  :%d", pSelectedWeapon_->range());
        getMenuFont(FontManager::SIZE_1)->drawText(x, y, tmp, false);
        y += 6;
    }
}

void ResearchMenu::drawSelectedModInfos(int x, int y)
{
    getMenuFont(FontManager::SIZE_1)->drawText(x, y, pSelectedMod_->getName(), false);
    char tmp[100];
    snprintf(tmp, sizeof(tmp), "COST   :%d", pSelectedMod_->cost());
    getMenuFont(FontManager::SIZE_1)->drawText(252, y + 7, tmp, false);
    getMenuFont(FontManager::SIZE_1)->drawTextWrapped(252, y + 14, pSelectedMod_->desc(), 61, false);
}

bool ResearchMenu::handleTick(uint32_t elapsed)
{
    // Strategic menu: original `process_day` budget 0xfc0 (168 frames/hour).
    if (g_gameCtrl.updateTime(elapsed, true)) {
        updateClock();
    }

    return true;
}

/*!
 * Update the game time display
 */
void ResearchMenu::updateClock() {
    std::string newTime;

    g_Session.currentTime().getTimeAsStr(newTime);
    getStatic(txtTimeId_)->setText(newTime.c_str());

    // update money
    getStatic(moneyTxtId_)->setTextFormated("%d", g_Session.getMoney());
}

bool ResearchMenu::handleBeforeShow() {
    // Update the time
    updateClock();

    // Display current active research
    if (g_Session.researchManager().getActiveSearch()) {
        showResGraph(g_Session.researchManager().getActiveSearch());
    }

    return true;
}

void ResearchMenu::handleRender()
{
    g_LogoMgr.draw({9, 7}, g_Session.getLogo(), g_Session.getLogoColour(), true);

    if (pSelectedWeapon_) {
        g_System.drawRect({251, 159}, 62, 1, getMenuManager()->kMenuColorDarkGreen);

        menuSprites().drawSprite(pSelectedWeapon_->getBigIconId(), 251, 54, false);
        drawSelectedWeaponInfos(252, 98);
    }

    if (pSelectedMod_) {
        g_System.drawRect({251, 159}, 62, 1, getMenuManager()->kMenuColorDarkGreen);

        drawSelectedModInfos(252, 54);
    }

    if (pSelectedRes_) {
        // Draw separator between buttons
        g_System.drawRect({9, 51}, 63, 1, getMenuManager()->kMenuColorDarkGreen);
        g_System.drawRect({9, 79}, 63, 1, getMenuManager()->kMenuColorDarkGreen);
        g_System.drawRect({9, 91}, 63, 1, getMenuManager()->kMenuColorDarkGreen);
    }

    if (pResForGraph_) {
        // The original `ResearchAndDevelop` (0x34ad0) plots the `data_5559d`
        // grid itself in its 640x400 logical space: one vertex per filled
        // cell, x = 204 + cell index, y = 350 - cell/10 (it stops at the first
        // empty cell). The MCGA path halves every coordinate, so the menu
        // space uses x = 102 + cell/2 and y = 175 - cell/20.
        Point2D lastPt {102, 175};
        int filled = 0;
        for (int i = 0; i < fs_knl::Research::kGridCells; i++) {
            int value = pResForGraph_->gridCell(i);
            if (value == 0) {
                break;
            }
            Point2D nextPt {102 + i / 2, 175 - value / 20};

            g_System.drawLine(lastPt, nextPt, getMenuManager()->kMenuColorLightGreen);

            lastPt = nextPt;
            filled++;
        }

        // Projection line (original `jump_350ed`): `remaining / (coeff+1)*10`
        // more cells from the last point, up to logical y = 110 (physical 55).
        int perHour = pResForGraph_->pointsPerHour();
        if (pResForGraph_->getCurrFunding() != 0 && perHour > 0) {
            int remaining = fs_knl::Research::kCompletionPoints - pResForGraph_->getPoints();
            if (remaining < 0) {
                remaining = 0;
            }
            Point2D projectedPt {lastPt.x + remaining / (2 * perHour), 55};
            g_System.drawLine(lastPt, projectedPt, getMenuManager()->kMenuColorDarkGreen);
        }
    }
}

void ResearchMenu::handleLeave() {
    // reset window presentation
    pResForGraph_ = nullptr;
    showFieldList();
    showDetailsList();
    getStatic(searchTitleLblId_)->setText("");
}

void ResearchMenu::handleAction(const ActionDesc &action)
{
    // Field list box : Equips or Mods
    if (action.id == pFieldEquipLBox_->getId() || action.id == pFieldModsLBox_->getId()) {
        // get selected field
        auto pPair = static_cast<std::pair<int, void *> *> (action.ctx);
        pSelectedRes_ = static_cast<fs_knl::Research *> (pPair->second);

        // Hide list
        hideFieldList();
        // Show Research and Cancel buttons
        showResInfo();

    } else if (action.id == pModsLBox_->getId()) {  // Selection of an avalaible mod
        auto pPair = static_cast<std::pair<int, void *> *> (action.ctx);
        pSelectedMod_ = static_cast<fs_knl::Mod *> (pPair->second);
        hideDetailsList();
        getOption(cancelDescId_)->setVisible(true);

    } else if (action.id == pEquipsLBox_->getId()) { // Selection of an avalaible weapon
        auto pPair = static_cast<std::pair<int, void *> *> (action.ctx);
        pSelectedWeapon_ = static_cast<fs_knl::Weapon *> (pPair->second);
        hideDetailsList();
        getOption(cancelDescId_)->setVisible(true);

    } else if (action.id == modsButId_) {
        if (tab_ != TAB_MODS) {
            tab_ = TAB_MODS;
            showFieldList();
            showDetailsList();
        }
    } else if (action.id == equipButId_) {
        if (tab_ != TAB_EQUIPS) {
            tab_ = TAB_EQUIPS;
            showFieldList();
            showDetailsList();
        }
    } else if (action.id == cancelDescId_) {
        showDetailsList();
    } else if (action.id == cancelSearchId_) {
        showFieldList();
    } else if (action.id == researchId_) {
        g_Session.researchManager().start(pSelectedRes_);
        showResGraph(pSelectedRes_);
    } else if (action.id == incrFundId_) {
        if (pResForGraph_->incrFunding()) {
            getStatic(fundCurrLblId_)->setTextFormated("%d", pResForGraph_->getCurrFunding());
        }
    } else if (action.id == decrFundId_) {
        if (pResForGraph_->decrFunding()) {
            getStatic(fundCurrLblId_)->setTextFormated("%d", pResForGraph_->getCurrFunding());
        }
    }
}

/** \brief Handle the ResearchEndEvent
 *
 * \param pEvt ResearchEndEvent*
 * \return void
 *
 */
void ResearchMenu::onResearchEndEvent(fs_knl::ResearchEndEvent *pEvt) {
    // If current graph was for this research, make it disappear
    if (pResForGraph_ && pResForGraph_->getId() == pEvt->pResearch->getId()) {
        pResForGraph_ = nullptr;
        getStatic(fundCurrLblId_)->setVisible(false);
        getStatic(searchTitleLblId_)->setText("");
    }

    // If there was a research info panel opened -> close it
    if (pSelectedRes_ && pSelectedRes_->getId() == pEvt->pResearch->getId()) {
        showFieldList();
    }
}
