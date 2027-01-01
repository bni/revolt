/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2026  Benoit Blancard <benblan@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "fs-engine/sound/limiter.h"

using fs_eng::applyPeakLimiter;

/*!
 * The limiter prevents the summed polyphonic SFX from hard-clipping (the
 * original is monophonic). It must never let a sample exceed the ceiling and
 * must ease back to unity after a peak.
 */
TEST_CASE( "Peak limiter keeps the master mix within the ceiling",
        "[engine][sound][limiter]" ) {
    const float ceiling = 0.95f;
    const float release = 0.0002f;

    SECTION( "a sample above the ceiling is limited exactly to it" ) {
        float envelope = 1.0f;
        float buffer[4] = { 2.0f, -3.0f, 0.5f, -0.5f };

        applyPeakLimiter(buffer, 4, ceiling, release, envelope);

        REQUIRE( buffer[0] == Catch::Approx(ceiling) );
        REQUIRE( buffer[1] == Catch::Approx(-ceiling) );
        REQUIRE( std::fabs(buffer[0]) <= ceiling + 1e-6f );
        REQUIRE( std::fabs(buffer[1]) <= ceiling + 1e-6f );
    }

    SECTION( "a mix below the ceiling is left untouched" ) {
        float envelope = 1.0f;
        float buffer[2] = { 0.3f, -0.7f };

        applyPeakLimiter(buffer, 2, ceiling, release, envelope);

        REQUIRE( buffer[0] == 0.3f );
        REQUIRE( buffer[1] == -0.7f );
        REQUIRE( envelope == 1.0f );
    }

    SECTION( "the envelope recovers after an overshoot" ) {
        float envelope = 1.0f;
        float loud[1] = { 2.0f };
        applyPeakLimiter(loud, 1, ceiling, release, envelope);
        REQUIRE( envelope < 0.5f );

        // Feed a quiet signal for ~1 second of samples: the gain must recover.
        for (int i = 0; i < 44100; ++i) {
            float quiet[1] = { 0.1f };
            applyPeakLimiter(quiet, 1, ceiling, release, envelope);
            REQUIRE( std::fabs(quiet[0]) <= 0.1f + 1e-6f );
        }
        REQUIRE( envelope > 0.99f );
    }

    SECTION( "a full-scale sum of voices never exceeds the ceiling" ) {
        // Sixteen full-scale voices at the port's 0.78 master gain sum to
        // ~12.5 before limiting: every output sample must stay in range.
        float envelope = 1.0f;
        float buffer[16];
        for (float &sample : buffer) {
            sample = 12.5f;
        }

        applyPeakLimiter(buffer, 16, ceiling, release, envelope);

        for (float sample : buffer) {
            REQUIRE( std::fabs(sample) <= ceiling + 1e-6f );
        }
    }
}
