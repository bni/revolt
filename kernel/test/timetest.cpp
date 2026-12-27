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

    SECTION( "Should initialize with right value") {
        REQUIRE( cut.currentHour() == 0 );
        REQUIRE( cut.currentDay() == 1 );
        REQUIRE( cut.currentYear() == 85 );
    }

    SECTION( "Should get the good string format of time") {
        std::string timeAsString;

        cut.getTimeAsStr(timeAsString);
        REQUIRE( timeAsString.compare("00:1:85NC") == 0 );
    }

    SECTION( "Should update time with default hour duration") {
        // One hour is 4074 ms (42 original frames at the fixed tick).
        REQUIRE( cut.updateTime(2000) == 0 );
        REQUIRE( cut.currentHour() == 0 );

        // 2000 + 3000 = 5000 ms -> one hour, 926 ms carried.
        REQUIRE( cut.updateTime(3000) == 1 );
        REQUIRE( cut.currentHour() == 1 );

        // 926 + 3148 = 4074 ms -> another hour, nothing carried.
        REQUIRE( cut.updateTime(3148) == 1 );
        REQUIRE( cut.currentHour() == 2 );
        REQUIRE( cut.currentDay() == 1 );
        REQUIRE( cut.currentYear() == 85 );
    }

    SECTION( "Should update time with accelerated hour duration") {
        cut.cheatAccelerateTime();
        REQUIRE( cut.updateTime(8808000) == 8808 );
        REQUIRE( cut.currentHour() == 0 );
        REQUIRE( cut.currentDay() == 3 );
        REQUIRE( cut.currentYear() == 86 );

        cut.reset();
        REQUIRE( cut.currentDay() == 1 );
        REQUIRE( cut.currentHour() == 0 );
        REQUIRE( cut.currentYear() == 85 );
    }

    SECTION( "Should return the number of days and hours for elapsed") {
        uint32_t days, hours;
        // 77 hours = 3 days + 5 hours, expressed in original frames.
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
    }
}

/*!
 * The day clock must follow the original `process_day` (0x18810): it is called
 * once per main-loop frame with the 0x3f0 = 1008 frames-per-day budget, the
 * hour is 1008 / 24 = 42 frames, and one frame is the fixed simulation tick.
 */
TEST_CASE( "GameTime day clock follows process_day", "[kernel][gametime]" ) {
    fs_knl::GameTime cut;
    const uint32_t tick = fs_knl::GameTime::kFrameDurationMs;

    REQUIRE( fs_knl::GameTime::kFramesPerHour == 42 );
    REQUIRE( fs_knl::GameTime::kFramesPerDay == 1008 );
    REQUIRE( fs_knl::GameTime::kDefaultHourDurationInMs == 42 * tick );
    // One frame is the fixed mission simulation tick.
    REQUIRE( tick == fs_knl::Mission::kSimulationTickMs );

    // An hour is exactly `kFramesPerHour` frames.
    REQUIRE( cut.updateTime(42 * tick) == 1 );
    REQUIRE( cut.currentHour() == 1 );
    REQUIRE( cut.currentDay() == 1 );

    // A day is `kFramesPerDay` frames: 24 hours later the day rolls over.
    REQUIRE( cut.updateTime(1008 * tick) == 24 );
    REQUIRE( cut.currentHour() == 1 );
    REQUIRE( cut.currentDay() == 2 );
    REQUIRE( cut.currentYear() == 85 );
}