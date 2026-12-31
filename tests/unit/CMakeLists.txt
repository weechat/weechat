# SPDX-FileCopyrightText: 2014-2026 Sébastien Helleu <flashcode@flashtux.org>
#
# SPDX-License-Identifier: GPL-3.0-or-later

enable_language(CXX)

remove_definitions(-DHAVE_CONFIG_H)

find_package(CppUTest REQUIRED)
include_directories(
  ${CPPUTEST_INCLUDE_DIRS}
  ${PROJECT_BINARY_DIR}
  ${PROJECT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}
)

if(BUILD_PLUGIN_SCRIPT)
  add_definitions(-DHAVE_SCRIPT)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_PYTHON)
  add_definitions(-DHAVE_PYTHON)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_PERL)
  add_definitions(-DHAVE_PERL)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_RUBY)
  add_definitions(-DHAVE_RUBY)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_LUA)
  add_definitions(-DHAVE_LUA)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_TCL)
  add_definitions(-DHAVE_TCL)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_GUILE)
  add_definitions(-DHAVE_GUILE)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_JAVASCRIPT)
  add_definitions(-DHAVE_JAVASCRIPT)
endif()
if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_PHP)
  add_definitions(-DHAVE_PHP)
endif()
if(BUILD_PLUGIN_SPELL)
  if(USE_ENCHANT)
    pkg_check_modules(ENCHANT REQUIRED enchant-2)
    include_directories(${ENCHANT_INCLUDE_DIRS})
    add_definitions(-DHAVE_ENCHANT)
  else()
    find_package(Aspell REQUIRED)
    include_directories(${ASPELL_INCLUDE_PATH})
  endif()
endif()

# Unit tests (core)
set(LIB_WEECHAT_UNIT_TESTS_CORE_SRC
  core/test-core-args.cpp
  core/test-core-arraylist.cpp
  core/test-core-backtrace.cpp
  core/test-core-calc.cpp
  core/test-core-command.cpp
  core/test-core-completion.cpp
  core/test-core-config.cpp
  core/test-core-config-file.cpp
  core/test-core-crypto.cpp
  core/test-core-dir.cpp
  core/test-core-eval.cpp
  core/test-core-hashtable.cpp
  core/test-core-hdata.cpp
  core/test-core-hook.cpp
  core/test-core-infolist.cpp
  core/test-core-input.cpp
  core/test-core-list.cpp
  core/test-core-network.cpp
  core/test-core-proxy.cpp
  core/test-core-secure.cpp
  core/test-core-secure-buffer.cpp
  core/test-core-secure-config.cpp
  core/test-core-signal.cpp
  core/test-core-string.cpp
  core/test-core-theme.cpp
  core/test-core-upgrade.cpp
  core/test-core-upgrade-file.cpp
  core/test-core-url.cpp
  core/test-core-utf8.cpp
  core/test-core-util.cpp
  core/test-core-sys.cpp
  core/hook/test-hook-command.cpp
  core/hook/test-hook-command-run.cpp
  core/hook/test-hook-completion.cpp
  core/hook/test-hook-config.cpp
  core/hook/test-hook-connect.cpp
  core/hook/test-hook-fd.cpp
  core/hook/test-hook-focus.cpp
  core/hook/test-hook-hdata.cpp
  core/hook/test-hook-hsignal.cpp
  core/hook/test-hook-info.cpp
  core/hook/test-hook-info-hashtable.cpp
  core/hook/test-hook-infolist.cpp
  core/hook/test-hook-line.cpp
  core/hook/test-hook-modifier.cpp
  core/hook/test-hook-print.cpp
  core/hook/test-hook-process.cpp
  core/hook/test-hook-signal.cpp
  core/hook/test-hook-timer.cpp
  core/hook/test-hook-url.cpp
  gui/test-gui-bar.cpp
  gui/test-gui-bar-item.cpp
  gui/test-gui-bar-item-custom.cpp
  gui/test-gui-bar-window.cpp
  gui/test-gui-buffer.cpp
  gui/test-gui-chat.cpp
  gui/test-gui-color.cpp
  gui/test-gui-completion.cpp
  gui/test-gui-filter.cpp
  gui/test-gui-cursor.cpp
  gui/test-gui-focus.cpp
  gui/test-gui-history.cpp
  gui/test-gui-hotlist.cpp
  gui/test-gui-input.cpp
  gui/test-gui-key.cpp
  gui/test-gui-layout.cpp
  gui/test-gui-line.cpp
  gui/test-gui-nick.cpp
  gui/test-gui-nicklist.cpp
  gui/test-gui-window.cpp
  gui/curses/test-gui-curses-bar-window.cpp
  gui/curses/test-gui-curses-chat.cpp
  gui/curses/test-gui-curses-key.cpp
  gui/curses/test-gui-curses-mouse.cpp
  gui/curses/test-gui-curses-term.cpp
  gui/curses/test-gui-curses-window.cpp
  scripts/test-scripts.cpp
)
add_library(weechat_unit_tests_core STATIC ${LIB_WEECHAT_UNIT_TESTS_CORE_SRC})

# Unit tests (plugins)
set(LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
  plugins/test-plugins.cpp
  plugins/test-plugin-api-info.cpp
  plugins/test-plugin-config.cpp
)

if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_PYTHON)
  # Functions of plugin-script.c are in scripting plugins, tests use python.
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/test-plugin-script.cpp
  )
endif()

if(BUILD_PLUGIN_ALIAS)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/alias/test-alias.cpp
    plugins/alias/test-alias-command.cpp
    plugins/alias/test-alias-completion.cpp
    plugins/alias/test-alias-config.cpp
    plugins/alias/test-alias-info.cpp
  )
endif()

if(BUILD_PLUGIN_BUFLIST)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/buflist/test-buflist.cpp
    plugins/buflist/test-buflist-bar-item.cpp
    plugins/buflist/test-buflist-command.cpp
    plugins/buflist/test-buflist-info.cpp
    plugins/buflist/test-buflist-mouse.cpp
  )
endif()

if(BUILD_PLUGIN_CHARSET)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/charset/test-charset.cpp
  )
endif()

if(BUILD_PLUGIN_EXEC)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/exec/test-exec.cpp
    plugins/exec/test-exec-buffer.cpp
    plugins/exec/test-exec-command.cpp
    plugins/exec/test-exec-completion.cpp
  )
endif()

if(BUILD_PLUGIN_FIFO)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/fifo/test-fifo.cpp
    plugins/fifo/test-fifo-command.cpp
    plugins/fifo/test-fifo-config.cpp
    plugins/fifo/test-fifo-info.cpp
  )
endif()

if(BUILD_PLUGIN_FSET)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/fset/test-fset-bar-item.cpp
    plugins/fset/test-fset-buffer.cpp
    plugins/fset/test-fset-command.cpp
    plugins/fset/test-fset-completion.cpp
    plugins/fset/test-fset-info.cpp
    plugins/fset/test-fset-mouse.cpp
    plugins/fset/test-fset-option.cpp
  )
endif()

if(BUILD_PLUGIN_IRC)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/irc/test-irc-bar-item.cpp
    plugins/irc/test-irc-batch.cpp
    plugins/irc/test-irc-buffer.cpp
    plugins/irc/test-irc-channel.cpp
    plugins/irc/test-irc-color.cpp
    plugins/irc/test-irc-command.cpp
    plugins/irc/test-irc-completion.cpp
    plugins/irc/test-irc-config.cpp
    plugins/irc/test-irc-ctcp.cpp
    plugins/irc/test-irc-info.cpp
    plugins/irc/test-irc-ignore.cpp
    plugins/irc/test-irc-input.cpp
    plugins/irc/test-irc-join.cpp
    plugins/irc/test-irc-list.cpp
    plugins/irc/test-irc-message.cpp
    plugins/irc/test-irc-mode.cpp
    plugins/irc/test-irc-modelist.cpp
    plugins/irc/test-irc-msgbuffer.cpp
    plugins/irc/test-irc-nick.cpp
    plugins/irc/test-irc-notify.cpp
    plugins/irc/test-irc-protocol.cpp
    plugins/irc/test-irc-raw.cpp
    plugins/irc/test-irc-redirect.cpp
    plugins/irc/test-irc-sasl.cpp
    plugins/irc/test-irc-server.cpp
    plugins/irc/test-irc-tag.cpp
    plugins/irc/test-irc-typing.cpp
    plugins/irc/test-irc-upgrade.cpp
  )
endif()

if(BUILD_PLUGIN_LOGGER)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/logger/test-logger.cpp
    plugins/logger/test-logger-backlog.cpp
    plugins/logger/test-logger-buffer.cpp
    plugins/logger/test-logger-tail.cpp
  )
endif()

if(BUILD_PLUGIN_OTR)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/otr/test-otr-bar-item.cpp
    plugins/otr/test-otr-buffer.cpp
    plugins/otr/test-otr-callback.cpp
    plugins/otr/test-otr-command.cpp
    plugins/otr/test-otr-config.cpp
    plugins/otr/test-otr-context.cpp
    plugins/otr/test-otr-echo.cpp
    plugins/otr/test-otr-irc.cpp
    plugins/otr/test-otr-key.cpp
    plugins/otr/test-otr-log.cpp
    plugins/otr/test-otr-message.cpp
    plugins/otr/test-otr-modifier.cpp
    plugins/otr/test-otr-policy.cpp
    plugins/otr/test-otr-upgrade.cpp
    plugins/otr/test-otr-util.cpp
  )
endif()

if (BUILD_PLUGIN_RELAY)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/relay/test-relay.cpp
    plugins/relay/test-relay-auth.cpp
    plugins/relay/test-relay-bar-item.cpp
    plugins/relay/test-relay-buffer.cpp
    plugins/relay/test-relay-client.cpp
    plugins/relay/test-relay-command.cpp
    plugins/relay/test-relay-config.cpp
    plugins/relay/test-relay-http.cpp
    plugins/relay/test-relay-json.cpp
    plugins/relay/test-relay-network.cpp
    plugins/relay/test-relay-raw.cpp
    plugins/relay/test-relay-remote.cpp
    plugins/relay/test-relay-server.cpp
    plugins/relay/test-relay-upgrade.cpp
    plugins/relay/test-relay-websocket.cpp
    plugins/relay/api/test-relay-api.cpp
    plugins/relay/api/test-relay-api-msg.cpp
    plugins/relay/api/test-relay-api-protocol.cpp
    plugins/relay/api/remote/test-relay-remote-event.cpp
    plugins/relay/api/remote/test-relay-remote-network.cpp
    plugins/relay/irc/test-relay-irc.cpp
    plugins/relay/weechat/test-relay-weechat-msg.cpp
    plugins/relay/weechat/test-relay-weechat-nicklist.cpp
    plugins/relay/weechat/test-relay-weechat-protocol.cpp
  )
endif()

if(BUILD_PLUGIN_SCRIPT)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/script/test-script-action.cpp
    plugins/script/test-script-buffer.cpp
    plugins/script/test-script-command.cpp
    plugins/script/test-script-info.cpp
    plugins/script/test-script-mouse.cpp
    plugins/script/test-script-repo.cpp
  )
endif()

if(BUILD_PLUGIN_SPELL)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/spell/test-spell.cpp
    plugins/spell/test-spell-config.cpp
  )
endif()

if(BUILD_SCRIPTING_PLUGINS AND BUILD_PLUGIN_TCL)
  find_package(TCL)
  include_directories(${TCL_INCLUDE_PATH})
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/tcl/test-tcl.cpp
  )
endif()

if(BUILD_PLUGIN_TRIGGER)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/trigger/test-trigger.cpp
    plugins/trigger/test-trigger-callback.cpp
    plugins/trigger/test-trigger-command.cpp
    plugins/trigger/test-trigger-completion.cpp
    plugins/trigger/test-trigger-config.cpp
  )
endif()

if(BUILD_PLUGIN_TYPING)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/typing/test-typing.cpp
    plugins/typing/test-typing-bar-item.cpp
    plugins/typing/test-typing-status.cpp
  )
endif()

if(BUILD_PLUGIN_XFER)
  list(APPEND LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC
    plugins/xfer/test-xfer.cpp
    plugins/xfer/test-xfer-buffer.cpp
    plugins/xfer/test-xfer-chat.cpp
    plugins/xfer/test-xfer-command.cpp
    plugins/xfer/test-xfer-dcc.cpp
    plugins/xfer/test-xfer-file.cpp
    plugins/xfer/test-xfer-network.cpp
  )
endif()

add_library(weechat_unit_tests_plugins MODULE ${LIB_WEECHAT_UNIT_TESTS_PLUGINS_SRC})
if(${CMAKE_SYSTEM_NAME} MATCHES "Darwin")
  # Symbols are resolved at runtime, from the tests binary and the plugins
  # loaded with RTLD_GLOBAL.
  target_link_options(weechat_unit_tests_plugins PRIVATE "LINKER:-undefined,dynamic_lookup")
endif()

# Binary to run tests
set(WEECHAT_TESTS_SRC
  tests.cpp tests.h
  tests-record.cpp tests-record.h
)
add_executable(tests ${WEECHAT_TESTS_SRC})
target_link_libraries(tests
  weechat_core
  weechat_plugins
  weechat_gui_common
  weechat_gui_headless
  weechat_ncurses_fake
  weechat_unit_tests_core
  ${EXTRA_LIBS}
  ${CPPUTEST_LINK_LIBRARIES}
  -rdynamic
)

# Test for cmake (ctest)
add_test(NAME unit
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
  COMMAND tests -v
)
set_property(TEST unit PROPERTY
  ENVIRONMENT "WEECHAT_TESTS_ARGS=-p;"
  "WEECHAT_EXTRA_LIBDIR=${PROJECT_BINARY_DIR}/src;"
  "WEECHAT_TESTS_SCRIPTS_DIR=${CMAKE_CURRENT_SOURCE_DIR}/scripts/python;"
  "WEECHAT_TESTS_PLUGINS_LIB=${CMAKE_CURRENT_BINARY_DIR}/libweechat_unit_tests_plugins.so"
)
