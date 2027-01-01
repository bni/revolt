/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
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

#include "fs-engine/appcontext.h"

#include <algorithm>
#include <locale>
#include <cctype>
#include <format>
#include <fstream>
#include <stdexcept>

#include "fs-utils/io/file.h"
#include "fs-utils/log/log.h"
#include "fs-engine/system/system.h"

namespace fs_eng {

AppContext::AppContext() {
    fullscreen_ = false;
    playIntro_ = true;
    language_ = nullptr;
    sfxVolume_ = 0;
    musicVolume_ = 0;
    scaleFactor_ = 0;
    hudLayout_ = 0;
    hudNames_ = true;
}

AppContext::~AppContext() {
    if (language_) {
        delete language_;
        language_ = nullptr;
    }
}

/*!
 * Reads the user configuration and sets up the data and save folders.
 * @throw InitializationFailedException if any problem during reading config file
 */
void AppContext::readConfiguration() {
    // Resolve the Revolt asset root first: the original data default and the
    // language file are relative to it.
    fs_utl::File::setRevoltDataFolder(std::string());

    readOrCreateUserConf();
}

/** \brief
 * Reads (or creates) the per-user configuration file and applies its values.
 * @throw InitializationFailedException if any problem during reading config file
 */
void AppContext::readOrCreateUserConf() {
    if (!fs_utl::File::getOrCreateUserConfFolder()) {
        throw InitializationFailedException("Failed to create or read the user configuration folder");
    }

    fs::path userConfFullpath;
    bool confExist = fs_utl::File::getUserConfFullPath(userConfFullpath);

    if (confExist) {
        // Load file
        FSINFO(Log::k_FLG_IO, "AppContext", "readOrCreateUserConf", ("Reading user configuration from existing file: %s", userConfFullpath.string().c_str()));
        std::ifstream in( userConfFullpath );

        if( !in ) {
            throw InitializationFailedException("Failed to read user configuration");
        }

        in >> userConf_;
    }

    // Fullscreen is default in this fork
    fullscreen_ = userConf_.read("fullscreen", true);
    playIntro_ = userConf_.read("play_intro", true);
    sfxVolume_ = std::clamp(userConf_.read("sfx_volume", 100), 0, 100);
    musicVolume_ = std::clamp(userConf_.read("music_volume", 100), 0, 100);
    scaleFactor_ = userConf_.read("scale_factor", 0);
    hudLayout_ = userConf_.read("hud_layout", 0);
    hudNames_ = userConf_.read("hud_names", true);
    hudTime_ = userConf_.read("hud_time", true);
    // Language is an ISO 639-1 code (en/fr/it/de/es). It falls back to
    // English; malformed values are handled by readLanguage().
    std::string language = userConf_.read("language", std::string("en"));

    std::string originalDataDir;
    userConf_.readInto(originalDataDir, "original_data_dir", std::string());
    fs_utl::File::setOriginalDataFolder(originalDataDir);

    // Saved games always live in the per-user config folder.
    std::string saveDataDir;
    fs_utl::File::getDefaultSaveFolder(saveDataDir);
    fs_utl::File::upsertSaveDataFolder(saveDataDir);

    userConfPath_ = userConfFullpath;

    if (!confExist) {
        FSINFO(Log::k_FLG_IO, "AppContext", "readOrCreateUserConf", ("Initializing user configuration file in %s\n", userConfFullpath.string().c_str()));
        userConf_.add("original_data_dir", std::string());
        userConf_.add("fullscreen", fullscreen_);
        userConf_.add("play_intro", playIntro_);
        userConf_.add("language", language);
        userConf_.add("cheat_codes", std::string());
        userConf_.add("sfx_volume", sfxVolume_);
        userConf_.add("music_volume", musicVolume_);
        userConf_.add("scale_factor", scaleFactor_);
        userConf_.add("hud_layout", hudLayout_);
        userConf_.add("hud_names", hudNames_);
        userConf_.add("hud_time", hudTime_);

        if (!saveUserConf()) {
            throw InitializationFailedException(std::format("Failed to write user configuration file: {}", userConfFullpath.string()));
        }
    }

    readLanguage(language);
}

bool AppContext::saveUserConf() {
    try {
        std::ofstream file(userConfPath_.c_str(), std::ios::out | std::ios::trunc);
        if (file) {
            file << userConf_;
            file.close();
        } else {
            FSERR(Log::k_FLG_IO, "AppContext", "saveUserConf", ("Cannot write user configuration to file %s", userConfPath_.string().c_str()))
            return false;
        }
        return true;
    } catch (...) {
        FSERR(Log::k_FLG_IO, "AppContext", "saveUserConf", ("Error while writing user configuration to file"))
        return false;
    }
}

/*!
 * Loads the right language file for the given ISO 639-1 code (en/fr/it/de/es).
 * Legacy numeric values (0..5) from older config files are still accepted.
 * An unknown code falls back to English.
 * @param code Language code
 * @throw InitializationFailedException if any problem during reading language file
 */
void AppContext::readLanguage(const std::string& code) {
    // Normalize: drop whitespace and lower-case the code.
    std::string lang;
    for (char c : code) {
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
            lang += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }

    // Accept the legacy numeric form used by older config files.
    if (lang == "0" || lang == "1") {
        lang = "en";
    } else if (lang == "2") {
        lang = "fr";
    } else if (lang == "3") {
        lang = "it";
    } else if (lang == "4") {
        lang = "de";
    } else if (lang == "5") {
        lang = "es";
    }

    if (lang == "fr") {
        curr_language_ = FRENCH;
    } else if (lang == "it") {
        curr_language_ = ITALIAN;
    } else if (lang == "de") {
        curr_language_ = GERMAN;
    } else if (lang == "es") {
        curr_language_ = SPANISH;
    } else {
        if (!lang.empty() && lang != "en") {
            LOG(Log::k_FLG_IO, "AppContext", "readLanguage",
                ("Unknown language code '%s', using English", code.c_str()));
        }
        curr_language_ = ENGLISH;
    }

    std::string filename;
    switch (curr_language_) {
        case FRENCH:
            filename = "lang/french.lng";
            break;
        case ITALIAN:
            filename = "lang/italian.lng";
            break;
        case GERMAN:
            filename = "lang/german.lng";
            break;
        case SPANISH:
            filename = "lang/spanish.lng";
            break;
        default:
            filename = "lang/english.lng";
            break;
    }

    try {
        language_ = new ConfigFile(fs_utl::File::getRevoltDataFullPath(filename));
    } catch (...) {
        language_ = nullptr;
        // A missing translation must not prevent the game from starting: fall
        // back to English rather than aborting (e.g. Spanish on a data set
        // that does not ship it).
        if (curr_language_ != ENGLISH) {
            LOG(Log::k_FLG_IO, "AppContext", "readLanguage", ("Unable to load language file %s, falling back to English", filename.c_str()));
            curr_language_ = ENGLISH;
            try {
                language_ = new ConfigFile(fs_utl::File::getRevoltDataFullPath("lang/english.lng"));
                return;
            } catch (...) {
                language_ = nullptr;
            }
        }
        throw InitializationFailedException(std::format("Unable to load language file : {}", filename));
    }
}

std::string AppContext::getMessage(const std::string & id) {
    std::string msg;
    getMessage(id, msg);
    return msg;
}

void AppContext::getMessage(const std::string & id, std::string & msg) {
    if (!language_ || !language_->readInto(msg, id)) {
        msg = "?";
    }
}

/*!
 * Set the play intro parameter in the config file.
 * \param files
 */
void AppContext::updateIntroFlag() {
    LOG(Log::k_FLG_IO, "AppContext", "updateIntroFlag", ("Setting play_intro to false in %s", userConfPath_.string().c_str()))
    userConf_.add("play_intro", false);
    saveUserConf();
}

/*!
 * Update the scale_factor parameter in the config file and remember it.
 * @param scale forced integer scale factor (>= 0; 0 = auto-calculate)
 */
void AppContext::setScaleFactor(int scale) {
    if (scale < 0) {
        return;
    }
    LOG(Log::k_FLG_IO, "AppContext", "setScaleFactor", ("Updating scale_factor to %d in %s", scale, userConfPath_.string().c_str()))
    scaleFactor_ = scale;
    userConf_.add("scale_factor", scale);
    saveUserConf();
}

/*!
 * Update the hud_layout parameter in the config file and remember it.
 * @param layout 0 = default HUD, 1 = modern HUD, 2 = hidden
 */
void AppContext::setHudLayout(int layout) {
    if (layout < 0) {
        return;
    }
    LOG(Log::k_FLG_IO, "AppContext", "setHudLayout", ("Updating hud_layout to %d in %s", layout, userConfPath_.string().c_str()))
    hudLayout_ = layout;
    userConf_.add("hud_layout", layout);
    saveUserConf();
}

/*!
 * Update the hud_names parameter in the config file and remember it.
 * @param show true to show the agent names in the modern HUD layout
 */
void AppContext::setHudNames(bool show) {
    LOG(Log::k_FLG_IO, "AppContext", "setHudNames", ("Updating hud_names to %d in %s", show ? 1 : 0, userConfPath_.string().c_str()))
    hudNames_ = show;
    userConf_.add("hud_names", show);
    saveUserConf();
}

/*!
 * Update the hud_time parameter in the config file and remember it.
 * @param show true to show the NC date/time clock during a mission
 */
void AppContext::setHudTime(bool show) {
    LOG(Log::k_FLG_IO, "AppContext", "setHudTime", ("Updating hud_time to %d in %s", show ? 1 : 0, userConfPath_.string().c_str()))
    hudTime_ = show;
    userConf_.add("hud_time", show);
    saveUserConf();
}

/*!
 * Remember the folder chosen by the user for the original data files.
 * @param path absolute path to the original data directory
 */
void AppContext::setOriginalDataDir(const std::string &path) {
    LOG(Log::k_FLG_IO, "AppContext", "setOriginalDataDir", ("Setting original_data_dir to %s in %s", path.c_str(), userConfPath_.string().c_str()))
    userConf_.add("original_data_dir", path);
    saveUserConf();
}

}
