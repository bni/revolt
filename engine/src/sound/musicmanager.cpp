/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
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

#include "fs-engine/sound/musicmanager.h"

#include "fs-utils/io/file.h"
#include "fs-utils/log/log.h"
#include "fs-engine/appcontext.h"

namespace fs_eng {

MusicManager::MusicManager()
{
    audio_ = nullptr;
    disabled_ = false;
    currentFile_ = kMusicFileNoFile;
}

MusicManager::~MusicManager()
{
}

bool MusicManager::isAudioInitialized() {
    return audio_ != nullptr && audio_->isInitialized();
}

void MusicManager::initialize(bool disabled, Audio* audio)
{
    LOG(Log::k_FLG_SND, "MusicManager", "initialize", ("Initialize MusicManager..."))
    audio_ = audio;
    disabled_ = disabled;
    if (disabled_) {
        FSINFO(Log::k_FLG_SND, "MusicManager", "initialize", ("Music will be disabled\n"))
    }
    // Apply the configured music volume once the audio device is available.
    // The 0-100 config value is fed straight to the backend, which accepts
    // 0-128; 100 therefore maps to ~78% gain and leaves headroom for clipping.
    if (isAudioInitialized()) {
        audio_->setMusicVolume(g_Ctx.getMusicVolume());
    }

    LOG(Log::k_FLG_SND, "MusicManager", "initialize", ("Music initialized"))
}

/*!
 * Play the given track.
 * @param song 
 * @param loops True to loop indefinetly
 */
void MusicManager::playSong(MusicSong song, bool loopForEver) {
    if (!disabled_) {
        int songNb;

        MusicFile fileToOpen = song == kMusicSongIntro ? kMusicFileIntro : kMusicFileGame;
        const std::string xmiName = song == kMusicSongIntro ? "intro.xmi" : "syngame.xmi";
        // Try lowercase first, then uppercase if that fails.
        std::string fullFilename = fs_utl::File::getOriginalDataFullPath(xmiName, false);
        if (!std::filesystem::exists(fullFilename))
            fullFilename = fs_utl::File::getOriginalDataFullPath(xmiName, true);

        if (currentFile_ != fileToOpen && !audio_->openFile(fullFilename)) {
            FSERR(Log::k_FLG_SND, "MusicManager", "playSong", ("Cannot open file %s\n", fullFilename.c_str()))
            return;
        }
        
        switch (song)
        {
        case kMusicSongIntro:
            songNb = 0;
            break;
        case kMusicSongAssassinate:
            songNb = 0;
            break;
        case kMusicSongDanger:
            songNb = 1;
            break;
        case kMusicSongGameCompleted:
            songNb = 2;
            break;
        case kMusicSongMissionCompleted:
            songNb = 4;
            break;
        case kMusicSongMissionFailed:
            songNb = 3;
            break;
        default:
            songNb = 0;
            break;
        }
        
        audio_->playMusic(songNb, loopForEver);
    }
}

/*!
 * Stop the track that is playing
 */
void MusicManager::stopCurrentSong() {
    audio_->stopMusic();
}

/*!
 * @brief 
 */
void MusicManager::pause() {
    audio_->pauseMusic();
}

/*!
 * @brief 
 */
void MusicManager::resume() {
    audio_->resumeMusic();
}

}