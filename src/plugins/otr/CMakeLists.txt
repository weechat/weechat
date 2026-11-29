# SPDX-FileCopyrightText: 2026 Nils Görs <weechatter@arcor.de>
# SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Library libotr, built statically into the plugin
# (see libotr/README.weechat.md).
add_library(otrl STATIC
  libotr/auth.c libotr/auth.h
  libotr/b64.c libotr/b64.h
  libotr/context.c libotr/context.h
  libotr/context_priv.c libotr/context_priv.h
  libotr/dh.c libotr/dh.h
  libotr/instag.c libotr/instag.h
  libotr/mem.c libotr/mem.h
  libotr/message.c libotr/message.h
  libotr/privkey.c libotr/privkey.h libotr/privkey-t.h
  libotr/proto.c libotr/proto.h
  libotr/serial.h
  libotr/sm.c libotr/sm.h
  libotr/tlv.c libotr/tlv.h
  libotr/userstate.c libotr/userstate.h
  libotr/version.h
)
set_target_properties(otrl PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(otrl ${LIBGCRYPT_LDFLAGS})

add_library(otr MODULE
  otr.c otr.h
  otr-bar-item.c otr-bar-item.h
  otr-buffer.c otr-buffer.h
  otr-callback.c otr-callback.h
  otr-command.c otr-command.h
  otr-completion.c otr-completion.h
  otr-config.c otr-config.h
  otr-context.c otr-context.h
  otr-echo.c otr-echo.h
  otr-irc.c otr-irc.h
  otr-key.c otr-key.h
  otr-log.c otr-log.h
  otr-message.c otr-message.h
  otr-modifier.c otr-modifier.h
  otr-policy.c otr-policy.h
  otr-theme.c otr-theme.h
  otr-upgrade.c otr-upgrade.h
  otr-util.c otr-util.h
)
set_target_properties(otr PROPERTIES PREFIX "")

# Keep the plugin (with libotr) in memory after /plugin unload: libotr registers
# handlers in libgcrypt (the plugin also does it at runtime with dlopen, this
# linker option is not available on all platforms, for example macOS).
include(CheckLinkerFlag)
check_linker_flag(C "-Wl,-z,nodelete" HAVE_LINKER_FLAG_Z_NODELETE)
if(HAVE_LINKER_FLAG_Z_NODELETE)
  target_link_options(otr PRIVATE "-Wl,-z,nodelete")
endif()

include_directories(${LIBGCRYPT_INCLUDE_DIRS})
target_link_libraries(otr otrl ${LIBGCRYPT_LDFLAGS} ${CMAKE_DL_LIBS} coverage_config)

install(TARGETS otr LIBRARY DESTINATION ${WEECHAT_LIBDIR}/plugins)
