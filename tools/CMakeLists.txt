#
# Aonbharr - The File Server and Edge
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#

# The daemon: the composition root.
add_executable(aonbharrd aonbharrd.cpp)
target_link_libraries(aonbharrd PRIVATE aonbharr lugh::client aonbharr_warnings)
install(TARGETS aonbharrd RUNTIME DESTINATION ${CMAKE_INSTALL_SBINDIR})
