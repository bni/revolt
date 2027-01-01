/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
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

#ifndef CORE_APPCONTEXT_H_
#define CORE_APPCONTEXT_H_

#include <filesystem>

#include "fs-utils/common.h"
#include "fs-utils/misc/singleton.h"
#include "fs-utils/io/configfile.h"
#include "fs-engine/enginecommon.h"

namespace fs_eng {
/*!
 * This class stores application level parameters.
 */
class AppContext : public Singleton < AppContext > {
public:
    AppContext();
    ~AppContext();

    //! Reads the user configuration and sets up data/save folders.
    void readConfiguration();

    bool isFullScreen() { return fullscreen_; }

    bool isPlayIntro() { return playIntro_; }

    //! Returns a raw string value from user.conf, or defaultValue if absent.
    std::string getConfigValue(const std::string &key, const std::string &defaultValue = std::string()) const {
        return userConf_.read(key, defaultValue);
    }

    //! Returns the sound-effects volume level (0-100).
    int getSfxVolume() { return sfxVolume_; }
    //! Returns the music volume level (0-100).
    int getMusicVolume() { return musicVolume_; }
    //! Return the forced scale factor (0 = auto-calculate)
    int getScaleFactor() { return scaleFactor_; }
    //! Change the scale factor used at runtime and persist it to user.conf.
    void setScaleFactor(int scale);

    //! Return the selected in-game HUD layout (0 = default, 1 = modern, 2 = hidden)
    int getHudLayout() { return hudLayout_; }
    //! Change the HUD layout and persist it to user.conf.
    void setHudLayout(int layout);

    //! Return whether the agent names are shown in the modern HUD layout.
    bool isHudNames() { return hudNames_; }
    //! Change the agent-name display and persist it to user.conf.
    void setHudNames(bool show);

    //! Return whether the NC date/time clock is shown during a mission.
    bool isHudTime() { return hudTime_; }
    //! Change the in-mission clock display and persist it to user.conf.
    void setHudTime(bool show);

    //! Sets the intro flag to false in the config file
    void updateIntroFlag();
    //! Persists the original data directory in user.conf.
    void setOriginalDataDir(const std::string &path);

    FS_Lang currLanguage() {return curr_language_; }
    std::string getMessage(const std::string & id);
    void getMessage(const std::string & id, std::string & msg);

private:
    void readLanguage(const std::string& code);
    //! Reads (or creates) the per-user config file and applies its values.
    void readOrCreateUserConf();
    //! Writes the in-memory user configuration back to disk.
    bool saveUserConf();


    /*! True means the game will run in fullscreen. */
    bool fullscreen_;
    /*! True means the intro will be played.*/
    bool playIntro_;
    /*! Language file. */
    ConfigFile  *language_;
    FS_Lang curr_language_;
    //! Sound-effects volume level (0-100), fed directly to the 0-128 backend
    int sfxVolume_;
    //! Music volume level (0-100), fed directly to the 0-128 backend
    int musicVolume_;
    //! Forced integer scale factor for gameplay (0 = auto-calculate from window size)
    int scaleFactor_;
    //! Selected in-game HUD layout (0 = default, 1 = modern, 2 = hidden)
    int hudLayout_;
    //! True when the agent names are shown above the cards in the modern HUD.
    bool hudNames_;
    //! True when the NC date/time clock is shown during a mission.
    bool hudTime_;
    //! In-memory content of the per-user configuration file.
    ConfigFile userConf_;
    //! Full path of the per-user configuration file.
    std::filesystem::path userConfPath_;
};

}

#define g_Ctx   fs_eng::AppContext::singleton()

#endif // CORE_APPCONTEXT_H_
