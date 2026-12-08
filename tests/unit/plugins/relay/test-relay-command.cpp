/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-remote.h"
#include "src/plugins/relay/relay-server.h"
}

#define TEST_SOCKET1 "%h/test_relay_cmd1.sock"
/* path not evaluated, so that it is detected as already used */
#define TEST_SOCKET2 "./tmp_weechat_test/test_relay_cmd2.sock"

#define WEE_CMD(__command)                                              \
    record_stop ();                                                     \
    record_start ();                                                    \
    run_cmd (__command);

#define WEE_CHECK_MSG(__message)                                        \
    RECORD_CHECK_MSG("core.weechat", "", __message, NULL);

#define WEE_CHECK_MSG_ERROR(__message)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=", __message, NULL);

TEST_GROUP(RelayCommand)
{
    void setup ()
    {
        /* disable auto-open of relay buffer (it would pollute other tests) */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);
    }

    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /relay del unix.weechat");
        run_cmd_quiet ("/mute /relay del unix.irc.libera");
        relay_remote_free_all ();
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

/*
 * Test functions:
 *   relay_command_relay
 */

TEST(RelayCommand, Relay)
{
    struct t_relay_server *ptr_server;
    struct t_config_option *ptr_option;

    WEE_CMD("/relay add unix.weechat " TEST_SOCKET1);
    WEE_CHECK_MSG("relay: relay \"unix.weechat\" (path: " TEST_SOCKET1
                  ") added");
    WEE_CMD("/relay add unix.irc.libera " TEST_SOCKET2);
    WEE_CHECK_MSG("relay: relay \"unix.irc.libera\" (path: " TEST_SOCKET2
                  ") added");

    /* replace relay with an error: relay is kept */
    WEE_CMD("/relay addreplace unix.weechat " TEST_SOCKET2);
    WEE_CHECK_MSG_ERROR("relay: error: path \"" TEST_SOCKET2 "\" is already "
                        "used");
    ptr_server = relay_server_search ("unix.weechat");
    CHECK(ptr_server);
    CHECK(ptr_server->sock >= 0);
    ptr_option = config_file_search_option (relay_config_file,
                                            relay_config_section_path,
                                            "unix.weechat");
    CHECK(ptr_option);
    STRCMP_EQUAL(TEST_SOCKET1, CONFIG_STRING(ptr_option));

    /* delete relays: path is displayed as given (not evaluated) */
    WEE_CMD("/relay del unix.weechat");
    WEE_CHECK_MSG("relay: relay \"unix.weechat\" (path: " TEST_SOCKET1
                  ") removed");
    POINTERS_EQUAL(NULL, relay_server_search ("unix.weechat"));
    WEE_CMD("/relay del unix.irc.libera");
    WEE_CHECK_MSG("relay: relay \"unix.irc.libera\" (path: " TEST_SOCKET2
                  ") removed");
    POINTERS_EQUAL(NULL, relay_server_search ("unix.irc.libera"));
}

/*
 * Test functions:
 *   relay_command_remote
 *   relay_command_display_remote
 */

TEST(RelayCommand, Remote)
{
    WEE_CMD("/remote add test https://localhost:9000");
    WEE_CHECK_MSG("Remote relay \"test\" created");
    WEE_CMD("/remote add other http://example.com:9001 -autoconnect=on "
            "-tls_verify=off");
    WEE_CHECK_MSG("Remote relay \"other\" created");

    WEE_CMD("/remote listfull test");
    WEE_CHECK_MSG("  autoconnect. . . . . : off");
    WEE_CHECK_MSG("  tls_verify . . . . . : on");
    WEE_CMD("/remote listfull other");
    WEE_CHECK_MSG("  autoconnect. . . . . : on");
    WEE_CHECK_MSG("  tls_verify . . . . . : off");

    /* errors */
    WEE_CMD("/remote reconnect xxx");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"xxx\" not found for "
                        "\"remote reconnect\" command");
    WEE_CMD("/remote rename test other");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"other\" already exists for "
                        "\"remote rename\" command");
    WEE_CMD("/remote rename test test-2");
    WEE_CHECK_MSG_ERROR("relay: invalid remote relay name: \"test-2\"");
    CHECK(relay_remote_search ("test"));
    POINTERS_EQUAL(NULL, relay_remote_search ("test-2"));
}
