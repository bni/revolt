/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2011  Joey Parrish  <joey.parrish@gmail.com>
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
#ifndef KERNEL_MODEL_TIME_H
#define KERNEL_MODEL_TIME_H

#include <cstdint>
#include <string>

namespace fs_knl {

class GameTime {
public:
    /*! Number of hours in a day in the game.*/
    static constexpr int kNbHourInDay = 24;
    //! Number of days in a year
    static constexpr int kNbDaysInYear = 365;
    /*!
     * Original `process_day` (0x18810) day clock. `process_day` is called once
     * per main-loop frame with argument `0x3f0 = 1008` (the frames-per-day
     * budget); it advances the frame counter `data_5e4a0` by one. The hour is
     * `counter / 42` (`1008 / 24`), the day `data_5e4a4` rolls over at
     * `0x16d = 365` and increments the year `data_5e4a6`.
     */
    static constexpr int kFramesPerHour = 42;
    //! Frames in a game day: the original `process_day` argument `0x3f0`.
    static constexpr int kFramesPerDay = kNbHourInDay * kFramesPerHour;
    /*!
     * Duration in milliseconds of one original main-loop frame (the fixed
     * simulation step). The original throttles the loop to `72 / game_speed`
     * frames per second; at the default `game_speed = 7` a frame lasts
     * `7 / 72 s`. This is the same fixed step as `Mission::kSimulationTickMs`
     * (pinned by a `static_assert` in `time.cpp`).
     */
    static constexpr uint32_t kFrameDurationMs = 1000 * 7 / 72;
    /*!
     * Length of a game hour in milliseconds. The original advances one frame
     * per main-loop iteration, so an hour is exactly `kFramesPerHour` frames.
     */
    static constexpr uint32_t kDefaultHourDurationInMs = kFramesPerHour * kFrameDurationMs;

    GameTime();

    //! Reset the time to default values
    void reset();
    //! Force the time with given values
    void setTime(uint32_t year, uint32_t day, uint32_t hour);

    uint32_t currentHour() { return currentHour_; }
    uint32_t currentDay() { return currentDay_; }
    uint32_t currentYear() { return currentYear_; }

    //! adds the given elapsed milliseconds to the current time
    uint32_t updateTime(uint32_t elapsed);

    //! Return the representation of the time in the given string
    void getTimeAsStr(std::string &timeStr);

    //! Set the duration of hours in milliseconds to be faster
    void cheatAccelerateTime() { hourDurationInMs_ = 1000; }

    //! Returns the number of days and hours from the given amount of time
    void getDayHourFromPeriod(uint32_t elapsed, uint32_t & days, uint32_t & hours);

    //! Return the difference in number of days with the given previous time
    uint32_t diffInDays(const GameTime &previousTime);

protected:
    /*! Stores the current hour. */
    uint32_t currentHour_;
    /*! Stores the current day. */
    uint32_t currentDay_;
    /*! Stores the current year. */
    uint32_t currentYear_;
    /*! How long does an hour in millisecond. */
    uint32_t hourDurationInMs_;
    /*! Time in millisecond since the last time update.*/
    uint32_t timeElapsed_;
};

} // end of namespace

#endif // KERNEL_MODEL_TIME_H