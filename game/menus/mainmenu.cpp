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

#include "mainmenu.h"

#include <stdio.h>
#include <assert.h>

#include "fs-engine/system/system.h"
#include "core/gamecontroller.h"
#include "menus/gamemenuid.h"

using fs_eng::FontManager;

MainMenu::MainMenu(fs_eng::MenuManager * m):Menu(m, fs_game_menus::kMenuIdMain, fs_game_menus::kMenuIdMain, true)
{
    isCachable_ = false;
    cursorOnShow_ = kMenuCursor;
    addStatic(0, 40, fs_eng::kScreenWidth, "#MAIN_TITLE", FontManager::SIZE_4, false);

    confButId_ = addOption(208, 130, 300, 25, "#MAIN_CONF", FontManager::SIZE_3, fs_game_menus::kMenuIdConf, true, false);
    beginButId_ = addOption(208, 164, 300, 25, "#MAIN_BEGIN", FontManager::SIZE_3, fs_game_menus::kMenuIdMap, true, false);
    loadSaveButId_ = addOption(208, 198, 300, 25, "#MAIN_LOAD_SAVE", FontManager::SIZE_3, fs_game_menus::kMenuIdLdSave, true, false);
    resetButId_ = addOption(208, 232, 300, 25, "#MAIN_RESET", FontManager::SIZE_3, fs_game_menus::kMenuIdMain, true, false);
    quitButId_ = addOption(208, 266, 300, 25, "#MAIN_QUIT", FontManager::SIZE_3, kMenuIdNoMenu, true, false);
}

void MainMenu::handleAction(const ActionDesc &action)
{
    if (action.id == resetButId_)
        g_gameCtrl.reset();
    if (action.id == quitButId_)
        menu_manager_->gotoMenu(kMenuIdLogout);
}

/*!
 * The main menu options are drawn with an F-key shortcut (F1..F5). Activate
 * the matching option when one of those keys is pressed.
 */
bool MainMenu::handleUnMappedKey(fs_eng::FS_Key key)
{
    int optId = -1;
    switch (key.keyCode) {
        case fs_eng::kKeyCode_F1: optId = confButId_; break;
        case fs_eng::kKeyCode_F2: optId = beginButId_; break;
        case fs_eng::kKeyCode_F3: optId = loadSaveButId_; break;
        case fs_eng::kKeyCode_F4: optId = resetButId_; break;
        case fs_eng::kKeyCode_F5: optId = quitButId_; break;
        default: return false;
    }

    fs_eng::Option *pOption = getOption(optId);
    if (pOption != nullptr && pOption->isVisible() && pOption->isWidgetEnabled()) {
        pOption->executeAction();
    }
    return true;
}
