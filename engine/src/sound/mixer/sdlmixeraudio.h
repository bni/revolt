/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2023-2025  Benoit Blancard <benblan@users.sourceforge.net>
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

#ifndef FS_SDLMIXER_AUDIO_H
#define FS_SDLMIXER_AUDIO_H

#include <array>

#include <SDL3_mixer/SDL_mixer.h>

#include "fs-engine/sound/audio.h"

namespace fs_eng {

/*! \brief Implementation of the Audio interface based on SDL3_mixer.
 *
 * The original AIL digital playback is monophonic: `ASM_BFSonundUnk1`
 * (0x388f0) starts a single VOC at a time with `AIL_play_VOC_file` +
 * `AIL_start_digital_playback`, so samples are never summed. The engine's
 * channel API is kept, but every sound shares the one digital voice: a new
 * request preempts the current one.
 */
class SdlMixerAudio : public Audio {
public:
    //! The maximum volume. SDL3_mixer uses float gains between 0 and 1.
    static constexpr int kMaxVolume { 128 };
    //! Number of samples that can play at once. One, like the original VOC
    //! driver (monophonic).
    static constexpr int kChannelCount { 1 };

    SdlMixerAudio();

    ~SdlMixerAudio();

    //! Initialize the audio underneath implementation
    bool init(EFrequency frequency = FRQ_DEFAULT,
                     EFormat format = FMT_DEFAULT,
                     EChannel channels = CHN_DEFAULT,
                     int chunksize = 1024) override;

    //! Returns true if the audio system has been initialized with success
    bool isInitialized() override { return initialized_; }
    //! Terminates the audio system
    bool quit() override;

    //! Returns the maximum volume possible
    int getMaxVolume() override;

    //! Sets the music volume to the given level
    void setMusicVolume(int volume) override;
    //! Returns the music volume
    int getMusicVolume() override;

    //! Sets the sound volume on the given channel to the given level
    void setSoundVolume(int volume, int channel) override;
    //! Returns the sound volume of the given channel
    int getSoundVolume(int channel) override;
    //! @copydoc Audio::stopSound()
    void stopSound(int channel) override;

    //! @copydoc Audio::createSound()
    std::unique_ptr<Sound> createSound() override;

    //! @copydoc Audio::openFile()
    bool openFile(std::string path) override;
    //! @copydoc Audio::playMusic()
    void playMusic(int songNb, bool loop) override;
    //! @copydoc Audio::stopMusic()
    void stopMusic() override;
    //! @copydoc Audio::pauseMusic()
    void pauseMusic() override;
    //! @copydoc Audio::resumeMusic()
    void resumeMusic() override;

    //! Loads an audio sample from a memory buffer. The returned audio must be
    //! destroyed with MIX_DestroyAudio().
    MIX_Audio *loadAudio(uint8_t *soundData, uint32_t size);

    //! Plays the given audio on the single digital voice. A new request
    //! preempts whatever is currently playing (monophonic, like the original).
    void playAudio(MIX_Audio *pAudio, int channel, int loops, int volume);

private:
    //! Converts a 0..kMaxVolume volume into a 0..1 gain
    static float toGain(int volume);
    //! Applies the sample volume and the master volume to the given channel
    void applyChannelGain(int channel);


    /*! True if the audio system has been initialized with success.*/
    bool initialized_;
    /*! The SDL3_mixer mixer, which plays on the default audio device.*/
    MIX_Mixer *pMixer_;
    /*! The single digital voice shared by all samples (monophonic).*/
    std::array<MIX_Track *, kChannelCount> tracks_;
    /*! Volume of the sample currently played on the voice.*/
    std::array<int, kChannelCount> channelVolumes_;
    /*! Master volume for all the samples.*/
    int soundVolume_;
    /*! Volume for the music (played by the ADLMIDI player).*/
    int musicVolume_;
};

}

#endif //FS_SDLMIXER_AUDIO_H
