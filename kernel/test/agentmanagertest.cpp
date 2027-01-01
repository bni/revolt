/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2027  Björn Nilsson <bnilsson@me.com>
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
#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

#include "fs-utils/misc/random.h"
#include "fs-kernel/mgr/agentmanager.h"
#include "fs-kernel/model/agent.h"

TEST_CASE( "AgentManager", "[kernel][agentmanager]" ) {
    fs_utl::Random::seed(0);

    // The original GetTeamMemberName (0x23540) draws a random name and skips
    // names already used by the team, so every recruited agent must end up
    // with a distinct name.
    SECTION( "names are unique within the team" ) {
        fs_knl::AgentManager cut;
        std::set<std::string> names;

        for (int i = 0; i < fs_knl::AgentManager::MAX_AGENT; i++) {
            fs_knl::Agent *pAgent = cut.createAgent(false);
            REQUIRE( pAgent != nullptr );
            REQUIRE( names.insert(std::string(pAgent->getName())).second );
        }

        // The team is full: no more agent can be recruited.
        REQUIRE( cut.createAgent(false) == nullptr );
        cut.destroy();
    }

    // With the RNG at its startup seed (0), the original set_default_player
    // (0x23880) produces this exact first squad (names and genders). Locking it
    // in guards the GetTeamMemberName port and the unsigned `random(3)` gender.
    SECTION( "first squad matches the original seed-0 sequence" ) {
        fs_knl::AgentManager cut;
        struct Expected { const char *name; bool male; } expected[] = {
            {"BUSH", false}, {"HICKS", true},     {"DAWSON", true},  {"JONES", false},
            {"MORRIS", true}, {"SNELLING", false}, {"MUMFORD", true}, {"TAYLOR", true},
        };

        for (const Expected &e : expected) {
            fs_knl::Agent *pAgent = cut.createAgent(false);
            REQUIRE( pAgent != nullptr );
            REQUIRE( std::string(pAgent->getName()) == e.name );
            REQUIRE( pAgent->isMale() == e.male );
        }

        cut.destroy();
    }

    // The COOPER TEAM cheat forces female recruits.
    SECTION( "onlyWomen produces only female agents" ) {
        fs_knl::AgentManager cut;

        for (int i = 0; i < fs_knl::AgentManager::MAX_AGENT; i++) {
            fs_knl::Agent *pAgent = cut.createAgent(true);
            REQUIRE( pAgent != nullptr );
            REQUIRE_FALSE( pAgent->isMale() );
        }

        cut.destroy();
    }
}
