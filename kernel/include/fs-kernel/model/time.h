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

/*!
 * The original "NC" (New Calendar) day clock, faithful to `process_day`
 * (0x18810).
 *
 *  * The original stores one frame counter per player slot (`data_5e4a0`),
 *    incremented once per main-loop frame, plus the day `data_5e4a4` (1..365)
 *    and the year `data_5e4a6`. The hour is derived: `data_5e4a0 / (budget/24)`.
 *  * `process_day` is called with a frames-per-day budget that depends on the
 *    running loop:
 *      - the mission loop (`ASM_syndicate` 0x101e0) passes `0x3f0 = 1008`,
 *        i.e. **42 frames/hour**;
 *      - the strategic menus (`mission_briefing`, `equip_team`,
 *        `map_selection`, `ResearchAndDevelop`) pass `0xfc0 = 4032`, i.e.
 *        **168 frames/hour** — the world clock runs 4x slower there. That is
 *        exactly the divisor used by `ShowGameTime` (0x18f30): `data_5e4a0 /
 *        0xa8 = 168`, clamped 24 -> 23.
 *  * The day fires when the counter reaches `budget - 1` (0x3ef / 0xfbf), one
 *    frame before a clean `budget`.
 *  * `debrief` (0x18ff0) multiplies the counter by 4 when returning from a
 *    mission to the menus so the displayed hour stays continuous.
 */
class GameTime {
public:
    /*! Number of hours in a day in the game.*/
    static constexpr int kNbHourInDay = 24;
    //! Number of days in a year
    static constexpr int kNbDaysInYear = 365;

    /*!
     * Port deviation from the original `set_default_player` (0x23880), which
     * starts a new campaign at hour 0 (`data_5e4a0 = 0`). The port opens at
     * 21:00 on day 1 of year 85 NC, later the same evening as the events shown
     * in the intro (whose dateline is `:1/85 NC`, `18:20 HRS`).
     */
    static constexpr uint32_t kStartHour = 21;

    /*!
     * Duration in milliseconds of one original main-loop frame (the fixed
     * simulation step). The original throttles the loop to `72 / game_speed`
     * frames per second; at the default `game_speed = 7` a frame lasts
     * `7 / 72 s`. This is the same fixed step as `Mission::kSimulationTickMs`
     * (pinned by a `static_assert` in `time.cpp`).
     */
    static constexpr uint32_t kFrameDurationMs = 1000 * 7 / 72;

    //! Mission loop `process_day` budget: `0x3f0` = 1008 frames/day.
    static constexpr int kMissionFramesPerHour = 42;
    static constexpr int kMissionFramesPerDay = kNbHourInDay * kMissionFramesPerHour;
    //! Strategic menu `process_day` budget: `0xfc0` = 4032 frames/day.
    static constexpr int kMenuFramesPerHour = 168;
    static constexpr int kMenuFramesPerDay = kNbHourInDay * kMenuFramesPerHour;

    //! The original rolls the day at `budget - 1` (`0x3ef` / `0xfbf`).
    static constexpr int kMissionDayRollover = kMissionFramesPerDay - 1;
    static constexpr int kMenuDayRollover = kMenuFramesPerDay - 1;

    /*!
     * Length of a game hour in milliseconds in the mission loop
     * (`kMissionFramesPerHour` frames).
     */
    static constexpr uint32_t kDefaultHourDurationInMs = kMissionFramesPerHour * kFrameDurationMs;
    //! Length of a game hour in the strategic menus (`ShowGameTime`, 0xa8 frames).
    static constexpr uint32_t kMenuHourDurationInMs = kMenuFramesPerHour * kFrameDurationMs;

    GameTime();

    //! Reset the time to the new-campaign default (hour 21, day 1, year 85).
    void reset();
    //! Force the time with given values
    //! \param day Must be between 1 and kNbDaysInYear
    //! \param hour Must be less than 24
    void setTime(uint32_t year, uint32_t day, uint32_t hour);

    uint32_t currentHour() { return frameCounter_ / static_cast<uint32_t>(framesPerHour()); }
    uint32_t currentDay() { return currentDay_; }
    uint32_t currentYear() { return currentYear_; }

    //! adds the given elapsed milliseconds to the current time
    //! \return the number of whole game hours elapsed
    uint32_t updateTime(uint32_t elapsed);

    //! Return the fixed-width representation of the time in the given string.
    //! Port deviation from the original `"%02d:%d:%dNC"`: the format is
    //! `"HH:MM DDD YYNC"` (minutes fixed at 00, day zero-padded to 3 digits)
    //! so the string width is stable until the year reaches 100.
    void getTimeAsStr(std::string &timeStr);

    /*!
     * Original `cheats_speedup` ("WATCH THE CLOCK", set by `cheat` 0x23f10):
     * `process_day` then advances `budget / 0x60` frames per loop instead of
     * one (10x in a mission, 42x in a menu) until the day fires.
     */
    void cheatAccelerateTime() { speedup_ = true; }

    /*!
     * Selects the `process_day` budget of the running loop. The original
     * switches between the mission (`0x3f0`) and the strategic menus
     * (`0xfc0`) and converts the frame counter by 4 (`debrief` 0x18ff0) so
     * the displayed hour is continuous.
     */
    void setMenuClock(bool menu);
    bool isMenuClock() const { return framesPerDay_ == kMenuFramesPerDay; }
    //! Frames per game hour for the current loop (42 mission, 168 menu).
    int framesPerHour() const { return framesPerDay_ / kNbHourInDay; }

    //! Raw frame counter (`data_5e4a0`) within the current day.
    uint32_t frameCounter() const { return frameCounter_; }
    //! Restores the raw frame counter from a save (menu scale).
    void setFrameCounter(uint32_t ticks);

    //! Returns the number of days and hours from the given amount of time
    void getDayHourFromPeriod(uint32_t elapsed, uint32_t & days, uint32_t & hours);

    //! Return the difference in number of days with the given previous time
    uint32_t diffInDays(const GameTime &previousTime);

protected:
    /*! Frame counter within the day (`data_5e4a0`). */
    uint32_t frameCounter_;
    /*! Stores the current day (`data_5e4a4`). */
    uint32_t currentDay_;
    /*! Stores the current year (`data_5e4a6`). */
    uint32_t currentYear_;
    /*! Frames per day of the current loop: 1008 mission / 4032 menu. */
    int framesPerDay_;
    /*! Milliseconds not yet counted as a whole frame. */
    uint32_t timeElapsed_;
    /*! True when the original `cheats_speedup` is active. */
    bool speedup_;
};

} // end of namespace

#endif // KERNEL_MODEL_TIME_H
