/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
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

#ifndef LIMITER_H
#define LIMITER_H

#include <cmath>

namespace fs_eng {

/*!
 * A simple zero-look-ahead peak limiter for a float PCM buffer.
 *
 * The original Syndicate plays its digital samples monophonically (AIL starts
 * a single VOC at a time), so it never sums voices. The port mixes up to 16
 * full-scale samples at once, and the sum hard-clips. This limiter keeps the
 * master mix within `ceiling`: the gain drops instantly when a sample would
 * overshoot (so no sample is ever clipped) and eases back towards unity with
 * the per-sample `release` coefficient.
 *
 * `envelope` is the limiter gain state (1.0 = no reduction) and must be
 * preserved between calls, one per output stream.
 *
 * \param samples Interleaved float samples, modified in place.
 * \param count Number of samples (frames * channels).
 * \param ceiling Maximum absolute output level (0..1).
 * \param release Per-sample release coefficient (small, e.g. 2e-4).
 * \param envelope In/out gain state.
 */
inline void applyPeakLimiter(float *samples, int count, float ceiling,
        float release, float &envelope) {
    for (int i = 0; i < count; ++i) {
        const float x = samples[i];
        const float magnitude = std::fabs(x);
        if (magnitude > ceiling) {
            envelope = ceiling / magnitude;
        } else {
            envelope += (1.0f - envelope) * release;
        }
        samples[i] = x * envelope;
    }
}

}

#endif  // LIMITER_H
