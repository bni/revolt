#
#  Revolt - a remaster of the classic Bullfrog game "Syndicate".
#
#   Copyright (C) 2023-2025  Benoit Blancard <benblan@users.sourceforge.net>
#
#   This program is free software: you can redistribute it and/or
#  modify it under the terms of the GNU General Public License as 
#  published by the Free Software Foundation, either version 3 of the
#  License, or (at your option) any later version.
#
#   This program is distributed in the hope that it will be useful,
#  but WITHOUT ANY WARRANTY; without even the implied warranty of 
#  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
#  See the GNU General Public License for more details.
#
#   You should have received a copy of the GNU General Public License
#  along with this program. If not, see <https://www.gnu.org/licenses/>. 
# 

# Note that headers are optional, and do not affect add_library, but they will not
# show up in IDEs unless they are listed in add_library.

# ------------------------------------------------------------------
# Stage all runtime data into a single build-tree directory. Revolt's
# own data (lang/, ref/) and the selected original Syndicate data set
# are staged side by side. Every platform deploys from this directory so
# the resulting layout is identical everywhere:
#
#   ${FS_DATA_STAGE}/lang
#   ${FS_DATA_STAGE}/ref
#   ${FS_DATA_STAGE}/<original data files>  <- selected original data
# ------------------------------------------------------------------
add_custom_target(revolt-data ALL
    COMMAND ${CMAKE_COMMAND}
            "-DFS_DATA_STAGE=${FS_DATA_STAGE}"
            "-DFS_SOURCE_DATA_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DFS_ORIGINAL_DATA_PATH=${FS_ORIGINAL_DATA_PATH}"
            "-DFS_ORIGINAL_DATA_AVAILABLE=${FS_ORIGINAL_DATA_AVAILABLE}"
            "-DFS_DEPLOY_ORIGINAL_DATA=${FS_DEPLOY_ORIGINAL_DATA}"
            -P "${CMAKE_SOURCE_DIR}/cmake/stage_data.cmake"
    COMMENT "Staging Revolt data (original data set: ${FS_ORIGINAL_DATA})"
    VERBATIM)

if (NOT FS_ORIGINAL_DATA_AVAILABLE AND FS_DEPLOY_ORIGINAL_DATA)
    message(WARNING
        "No original data found at '${FS_ORIGINAL_DATA_PATH}'. "
        "Building without original data; place the files there and reconfigure.")
endif ()

# Install data directory. Revolt's own data (lang/, ref/) is always installed
# because the game cannot run without it; the original Syndicate data is only
# installed when FS_DEPLOY_ORIGINAL_DATA is enabled.
if (NOT APPLE)
    if (WIN32)
        set(FS_DATA_INSTALL_DIR "data")
    else ()
        set(FS_DATA_INSTALL_DIR "${FS_DATA_DIR}")
    endif ()

    if (FS_DEPLOY_ORIGINAL_DATA)
        install (DIRECTORY "${FS_DATA_STAGE}/" DESTINATION "${FS_DATA_INSTALL_DIR}")
    else ()
        install (DIRECTORY "${FS_DATA_STAGE}/lang" DESTINATION "${FS_DATA_INSTALL_DIR}")
        install (DIRECTORY "${FS_DATA_STAGE}/ref" DESTINATION "${FS_DATA_INSTALL_DIR}")
    endif ()
endif ()
