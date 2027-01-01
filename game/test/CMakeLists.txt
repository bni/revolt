#
#  Revolt - a remaster of the classic Bullfrog game "Syndicate".
#
#   Copyright (C) 2024-2026  Benoit Blancard <benblan@users.sourceforge.net>
#
#   This program is free software: you can redistribute it and/or
#  modify it under the terms of the GNU General Public License as
#  published by the Free Software Foundation, either version 3 of the
#  License, or (at your option) any later version.
#
#   This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of 
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#  GNU General Public License for more details.
#
#   You should have received a copy of the GNU General Public License
#  along with this program. If not, see <https://www.gnu.org/licenses/>. 
# 

# The minimap coordinate helpers are header-only and depend on no library, so
# the game test binary only needs Catch2 and the inherited `game` include dir.
add_executable(test-game
    minimapcoordinatetest.cpp)

target_link_libraries(test-game PRIVATE Catch2::Catch2WithMain)

add_test(test-game test-game)
