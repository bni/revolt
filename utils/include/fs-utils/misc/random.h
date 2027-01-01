/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2027  Björn Nilsson <bnilsson@me.com>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as
 *  published by the Free Software Foundation, either version 3 of
 *  the License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef FS_UTILS_MISC_RANDOM_H
#define FS_UTILS_MISC_RANDOM_H

#include <cstdint>

namespace fs_utl {

/*!
 * Faithful reimplementation of the original Syndicate random number
 * generator.
 *
 * The original is a 16-bit linear congruential generator:
 *
 *     seed = seed * 0x24A1 + 0x24DF      (mod 2^16)
 *     random(bound) = seed % bound        // unsigned remainder in [0, bound)
 *
 * The state is loaded into a zero-extended register before the original's
 * `idiv` (`xor edx,edx; mov dx,cx; mov eax,edx; sar edx,0x1f; idiv ebx`), so
 * the dividend is always positive and the remainder is never negative.
 *
 * All gameplay randomness should go through this class so that a run is
 * deterministic and matches the original sequence given the same seed
 * (loaded from the level file in the original).
 */
class Random {
public:
    Random() = delete;

    //! Set the generator state.
    static void seed(uint16_t s) { seed_ = s; }
    //! Return the current generator state.
    static uint16_t seed() { return seed_; }

    //! Advance the generator and return the raw 16-bit state.
    static uint16_t nextRaw() {
        seed_ = static_cast<uint16_t>(seed_ * 0x24A1u + 0x24DFu);
        return seed_;
    }

    /*!
     * Original `random(bound)`: returns the unsigned remainder of the 16-bit
     * state, i.e. a value in [0, bound). `bound` must be non-zero.
     */
    static uint32_t nextU(uint32_t bound);

    //! Convenience: unsigned value in [min, max] (inclusive).
    static int range(int min, int max);

private:
    //! Current state.
    static uint16_t seed_;
};

}  // namespace fs_utl

#endif  // FS_UTILS_MISC_RANDOM_H
