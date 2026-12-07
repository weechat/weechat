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
}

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
        relay_remote_free_all ();
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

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
}
