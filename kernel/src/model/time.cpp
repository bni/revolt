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

#include "fs-kernel/model/time.h"
#include "fs-kernel/model/mission.h"

#include <format>

namespace fs_knl {

// The day clock advances one frame per fixed simulation step; keep the two in
// sync so the mission hour is exactly `kMissionFramesPerHour` mission ticks.
static_assert(GameTime::kFrameDurationMs == Mission::kSimulationTickMs,
              "GameTime frame duration must equal Mission::kSimulationTickMs");

GameTime::GameTime() : framesPerDay_(kMissionFramesPerDay), speedup_(false) {
    reset();
}

/*!
 * \param year
 * \param day  Must be between 1 and kNbDaysInYear
 * \param hour Must be less than 24
 */
void GameTime::setTime(uint32_t year, uint32_t day, uint32_t hour) {
    if (hour >= kNbHourInDay || day > kNbDaysInYear || day == 0) {
        return;
    }
    currentYear_ = year;
    currentDay_ = day;
    frameCounter_ = hour * static_cast<uint32_t>(framesPerHour());
    timeElapsed_ = 0;
}

void GameTime::reset() {
    // Port deviation: start at 21:00 on day 1, year 85 NC (the original
    // `set_default_player` 0x23880 uses hour 0). `framesPerHour()` is used so
    // the hour is 21 whatever the current budget (mission or menu).
    frameCounter_ = kStartHour * static_cast<uint32_t>(framesPerHour());
    currentDay_ = 1;
    currentYear_ = 85;
    timeElapsed_ = 0;
}

/*!
 * Update the current time (hours, day, year) and return the number of whole
 * hours that elapsed.
 *
 * Mirrors `process_day` (0x18810): the raw frame counter advances once per
 * fixed step (or `budget / 0x60` with `cheats_speedup`), the hour is
 * `counter / (budget / 24)`, and the day fires when the counter reaches
 * `budget - 1`, rolling the day `data_5e4a4` at 365 into the year.
 *
 * \param elapsed Elapsed milliseconds since the last call
 * \return Number of whole game hours elapsed
 */
uint32_t GameTime::updateTime(uint32_t elapsed) {
    timeElapsed_ += elapsed;
    uint32_t frames = timeElapsed_ / kFrameDurationMs;
    timeElapsed_ %= kFrameDurationMs;
    if (frames == 0) {
        return 0;
    }

    if (speedup_) {
        // Original `cheats_speedup` branch of `process_day`: the counter is
        // advanced by `budget / 0x60` instead of one, on every frame.
        frames *= static_cast<uint32_t>(framesPerDay_ / 0x60);
    }

    const uint32_t hourDiv = static_cast<uint32_t>(framesPerHour());
    const uint32_t hourBefore = frameCounter_ / hourDiv;

    // The original subtracts `budget - 1` whenever the counter reaches it,
    // i.e. it counts modulo `budget - 1`.
    const uint32_t rollover = static_cast<uint32_t>(framesPerDay_ - 1);
    const uint32_t total = frameCounter_ + frames;
    const uint32_t days = total / rollover;
    frameCounter_ = total % rollover;

    if (days > 0) {
        const uint32_t dayIndex = (currentDay_ - 1) + days;
        currentYear_ += dayIndex / kNbDaysInYear;
        currentDay_ = dayIndex % kNbDaysInYear + 1;
    }

    return days * kNbHourInDay + frameCounter_ / hourDiv - hourBefore;
}

void GameTime::setMenuClock(bool menu) {
    const int newFramesPerDay = menu ? kMenuFramesPerDay : kMissionFramesPerDay;
    if (newFramesPerDay == framesPerDay_) {
        return;
    }

    // Original `debrief` (0x18ff0) multiplies `data_5e4a0` by 4 when returning
    // from the mission loop to the menus, keeping the displayed hour
    // continuous. The reverse conversion does the same on the way in.
    if (newFramesPerDay > framesPerDay_) {
        frameCounter_ *= static_cast<uint32_t>(newFramesPerDay / framesPerDay_);
    } else {
        frameCounter_ /= static_cast<uint32_t>(framesPerDay_ / newFramesPerDay);
    }
    framesPerDay_ = newFramesPerDay;
}

void GameTime::setFrameCounter(uint32_t ticks) {
    // Valid counter values run 0 .. budget-2 (the day fires at budget-1).
    const uint32_t maxTicks = static_cast<uint32_t>(framesPerDay_ - 2);
    frameCounter_ = (ticks > maxTicks) ? maxTicks : ticks;
}

void GameTime::getTimeAsStr(std::string &timeStr) {
    // Port deviation from the original `"%02d:%d:%dNC"` (`ShowGameTime`,
    // 0x18f30). A fixed-width layout keeps the right-aligned clock from
    // jittering as the day or year gains digits. The date comes first and the
    // clock time last; the clock only counts whole hours, so the minutes field
    // is a fixed `00`. The width stays constant until the year reaches 100.
    timeStr = std::format("{:03d} {}NC {:02d}:00", currentDay_, currentYear_, currentHour());
}

/*!
 * Returns the number of hours and days for the given period
 * in millisecond.
 * \param elapsed
 * \param days
 * \param hours
 */
void GameTime::getDayHourFromPeriod(uint32_t elapsed, uint32_t & days, uint32_t & hours) {
    // A mission period is counted on the mission loop clock (42 frames/hour),
    // matching `debrief`'s `data_60b06 / 1008` day computation.
    uint32_t hour_elapsed = elapsed / kDefaultHourDurationInMs;

    days = hour_elapsed / kNbHourInDay;
    hours = hour_elapsed % kNbHourInDay;
}

/*!
 * Return the difference in number of days.
 * @param previousTime 
 * @return 0 if times are the same or if previous time is smaller
 */
uint32_t GameTime::diffInDays(const GameTime &previousTime) {
    if (currentYear_ < previousTime.currentYear_) {
        return 0;
    }
    if (currentYear_ == previousTime.currentYear_ && currentDay_ <= previousTime.currentDay_) {
        return 0;
    }

    return (currentYear_ - previousTime.currentYear_) * kNbDaysInYear +
           (currentDay_ - previousTime.currentDay_);
}

} // end of namespace
