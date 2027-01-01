/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2025  Benoit Blancard <benblan@users.sourceforge.net>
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
#include <catch2/catch_test_macros.hpp>

#include "fs-kernel/model/time.h"
#include "fs-kernel/model/mission.h"

TEST_CASE( "GameTime", "[kernel][gametime]" ) {
    fs_knl::GameTime cut;

    SECTION( "Should initialize with the port start date") {
        // Port deviation: the campaign opens at 21:00 on day 1, 85 NC.
        REQUIRE( cut.currentHour() == 21 );
        REQUIRE( cut.currentDay() == 1 );
        REQUIRE( cut.currentYear() == 85 );
    }

    SECTION( "Should get the good string format of time") {
        std::string timeAsString;

        cut.getTimeAsStr(timeAsString);
        // Port deviation: fixed-width "HH:MM DDD YYNC" (see getTimeAsStr).
        REQUIRE( timeAsString.compare("21:00 001 85NC") == 0 );
    }

    SECTION( "Should update time with default hour duration") {
        // One mission hour is 42 frames of `kFrameDurationMs` (97 ms).
        // The clock starts at 21:00, so the first hours are 21 -> 22 -> 23.
        REQUIRE( cut.updateTime(2000) == 0 );
        REQUIRE( cut.currentHour() == 21 );

        REQUIRE( cut.updateTime(3000) == 1 );
        REQUIRE( cut.currentHour() == 22 );

        REQUIRE( cut.updateTime(3148) == 1 );
        REQUIRE( cut.currentHour() == 23 );
        REQUIRE( cut.currentDay() == 1 );
        REQUIRE( cut.currentYear() == 85 );
    }

    SECTION( "Should return the number of days and hours for elapsed") {
        uint32_t days, hours;
        // 77 hours = 3 days + 5 hours, expressed on the mission clock.
        cut.getDayHourFromPeriod(fs_knl::GameTime::kDefaultHourDurationInMs * 77, days, hours);
        REQUIRE( days == 3 );
        REQUIRE( hours == 5 );
    }

    SECTION( "diffInDays()") {
        fs_knl::GameTime previousTime;
        SECTION( "Should return 0 when same time") {
            REQUIRE( cut.diffInDays(previousTime) == 0 );
        }

        SECTION( "Should return zero when same day and year") {
            cut.setTime(85, 1, 2);
            REQUIRE( cut.diffInDays(previousTime) == 0 );
        }

        SECTION( "Should return zero when other time is smaller") {
            previousTime.setTime(86, 10, 2);
            REQUIRE( cut.diffInDays(previousTime) == 0 );
        }

        SECTION( "Should return non zero when same year") {
            cut.setTime(85, 3, 3);
            REQUIRE( cut.diffInDays(previousTime) == 2 );
        }

        SECTION( "Should return non zero when year are different") {
            cut.setTime(86, 8, 10);
            REQUIRE( cut.diffInDays(previousTime) == 372 );
        }

        SECTION( "Should span several years") {
            cut.setTime(88, 6, 0);
            previousTime.setTime(85, 3, 0);
            REQUIRE( cut.diffInDays(previousTime) == 3 * 365 + 3 );
        }
    }
}

/*!
 * The day clock must follow the original `process_day` (0x18810).
 */
TEST_CASE( "GameTime day clock follows process_day", "[kernel][gametime]" ) {
    fs_knl::GameTime cut;
    const uint32_t tick = fs_knl::GameTime::kFrameDurationMs;

    REQUIRE( fs_knl::GameTime::kMissionFramesPerHour == 42 );
    REQUIRE( fs_knl::GameTime::kMissionFramesPerDay == 1008 );
    REQUIRE( fs_knl::GameTime::kDefaultHourDurationInMs == 42 * tick );
    // One frame is the fixed mission simulation tick.
    REQUIRE( tick == fs_knl::Mission::kSimulationTickMs );

    // An hour is exactly `kMissionFramesPerHour` frames (21:00 -> 22:00).
    REQUIRE( cut.updateTime(42 * tick) == 1 );
    REQUIRE( cut.currentHour() == 22 );
    REQUIRE( cut.currentDay() == 1 );

    // The day fires when the counter reaches `budget - 1` (0x3ef = 1007), one
    // frame before a clean 1008.
    REQUIRE( cut.updateTime(fs_knl::GameTime::kMissionDayRollover * tick) == 24 );
    REQUIRE( cut.currentHour() == 22 );
    REQUIRE( cut.currentDay() == 2 );
    REQUIRE( cut.currentYear() == 85 );
}

/*!
 * The strategic menus call `process_day` with `0xfc0 = 4032`: the world clock
 * runs 4x slower and `ShowGameTime` (0x18f30) divides the counter by 0xa8.
 */
TEST_CASE( "GameTime strategic menu clock follows process_day 0xfc0", "[kernel][gametime]" ) {
    fs_knl::GameTime cut;
    const uint32_t tick = fs_knl::GameTime::kFrameDurationMs;

    REQUIRE( fs_knl::GameTime::kMenuFramesPerHour == 168 );
    REQUIRE( fs_knl::GameTime::kMenuFramesPerDay == 4032 );
    REQUIRE( fs_knl::GameTime::kMenuHourDurationInMs == 168 * tick );

    cut.setMenuClock(true);
    REQUIRE( cut.isMenuClock() );

    // An hour is now 168 frames (21:00 -> 22:00).
    REQUIRE( cut.updateTime(168 * tick) == 1 );
    REQUIRE( cut.currentHour() == 22 );
    REQUIRE( cut.currentDay() == 1 );

    // `ShowGameTime`'s divisor: an hour is 0xa8 ticks, so 22:00 is 22 x 0xa8.
    REQUIRE( cut.frameCounter() == 22 * 0xa8 );

    // The menu day fires at 0xfbf = 4031 frames.
    REQUIRE( cut.updateTime(fs_knl::GameTime::kMenuDayRollover * tick) == 24 );
    REQUIRE( cut.currentHour() == 22 );
    REQUIRE( cut.currentDay() == 2 );
}

/*!
 * Switching loops converts the counter by 4 (`debrief` 0x18ff0) so the
 * displayed hour is continuous.
 */
TEST_CASE( "GameTime converts counter between mission and menu clocks", "[kernel][gametime]" ) {
    fs_knl::GameTime cut;
    const uint32_t tick = fs_knl::GameTime::kFrameDurationMs;

    cut.updateTime(2 * 42 * tick);   // 21:00 -> 23:00
    REQUIRE( cut.currentHour() == 23 );
    REQUIRE( cut.frameCounter() == 23 * 42 );

    cut.setMenuClock(true);          // mission -> menu: counter x4
    REQUIRE( cut.currentHour() == 23 );
    REQUIRE( cut.frameCounter() == 23 * 168 );

    cut.setMenuClock(false);         // menu -> mission: counter /4
    REQUIRE( cut.currentHour() == 23 );
    REQUIRE( cut.frameCounter() == 23 * 42 );
}

/*!
 * `cheats_speedup` ("WATCH THE CLOCK", set by `cheat` 0x23f10): `process_day`
 * advances `budget / 0x60` frames per loop instead of one.
 */
TEST_CASE( "GameTime WATCH THE CLOCK speedup", "[kernel][gametime]" ) {
    fs_knl::GameTime cut;
    const uint32_t tick = fs_knl::GameTime::kFrameDurationMs;

    cut.cheatAccelerateTime();

    // Mission: 1008 / 0x60 = 10x. From 21:00, 5 frames x10 = 50 ticks -> 22:00.
    REQUIRE( cut.updateTime(5 * tick) == 1 );
    REQUIRE( cut.currentHour() == 22 );

    // Menu: 4032 / 0x60 = 42x. `reset()` puts us back at 21:00.
    cut.reset();
    cut.setMenuClock(true);
    REQUIRE( cut.updateTime(4 * tick) == 1 );
    REQUIRE( cut.currentHour() == 22 );
}

/*!
 * The save stores the raw frame counter (`players+0x04`) in menu scale.
 */
TEST_CASE( "GameTime restores the saved frame counter", "[kernel][gametime]" ) {
    fs_knl::GameTime cut;
    cut.setMenuClock(true);
    cut.setFrameCounter(3 * 0xa8);   // 3 menu hours
    REQUIRE( cut.currentHour() == 3 );
    REQUIRE( cut.frameCounter() == 3 * 0xa8 );

    // Out-of-range ticks are clamped inside the current day.
    cut.setFrameCounter(0xffffffff);
    REQUIRE( cut.frameCounter() == static_cast<uint32_t>(fs_knl::GameTime::kMenuFramesPerDay - 2) );
}
