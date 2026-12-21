# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
#
# climat-mcp: the forecast, for an AI assistant that speaks the Model Context
# Protocol. docs/mcp.md says what it offers and how to connect it.
#
# Two parts. `climatmcp` is the protocol and the tools, as a library, so that
# tests/tst_mcp.cpp can hold a conversation with it without starting a process.
# `climat-mcp` is that library plus a command line, a network and stdin.
#
# Both link libclimat and Qt Core only, for the reason cli/CMakeLists.txt gives.

configure_file(mcpconfig.h.in mcpconfig.h @ONLY)

add_library(climatmcp STATIC
    server.h
    server.cpp
    weathertools.h
    weathertools.cpp
)

target_include_directories(climatmcp PUBLIC
    ${CMAKE_SOURCE_DIR}
)

target_link_libraries(climatmcp PUBLIC
    libclimat
    Qt6::Core
)

set_target_properties(climatmcp PROPERTIES AUTOMOC ON)

qt_add_executable(climat-mcp
    main.cpp
)

target_include_directories(climat-mcp PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_SOURCE_DIR}
)

target_link_libraries(climat-mcp PRIVATE
    climatmcp
    libclimat
    Qt6::Core
)

climat_guard_target(climatmcp)
climat_forbid_gui(climatmcp)
climat_guard_target(climat-mcp)
climat_forbid_gui(climat-mcp)

include(GNUInstallDirs)

install(TARGETS climat-mcp
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
