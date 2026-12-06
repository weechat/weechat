/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test buflist commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/gui/gui-bar.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/buflist/buflist.h"
#include "src/plugins/buflist/buflist-config.h"
}

TEST_GROUP(BuflistCommand)
{
    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /unset buflist.look.enabled");
    }
};

/*
 * Test functions:
 *   buflist_command_buflist
 */

TEST(BuflistCommand, Buflist)
{
    struct t_gui_bar *ptr_bar;

    LONGS_EQUAL(1, CONFIG_BOOLEAN(buflist_config_look_enabled));

    record_start ();

    /* No argument: nothing done. */
    run_cmd ("/buflist");
    RECORD_CHECK_NO_MSG();

    /* Disable, enable, toggle. */
    run_cmd ("/buflist disable");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(buflist_config_look_enabled));
    run_cmd ("/buflist enable");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(buflist_config_look_enabled));
    run_cmd ("/buflist toggle");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(buflist_config_look_enabled));
    run_cmd ("/buflist toggle");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(buflist_config_look_enabled));
    RECORD_CHECK_NO_MSG();

    /* Refresh all bar items, or some bar items. */
    run_cmd ("/buflist refresh");
    run_cmd ("/buflist refresh buflist buflist2 xxx");
    RECORD_CHECK_NO_MSG();

    /* Add bar (already existing: unchanged). */
    ptr_bar = gui_bar_search (BUFLIST_BAR_NAME);
    CHECK(ptr_bar);
    run_cmd ("/buflist bar");
    POINTERS_EQUAL(ptr_bar, gui_bar_search (BUFLIST_BAR_NAME));

    /* Invalid argument. */
    run_cmd ("/buflist xxx");
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Error with command \"/buflist xxx\" "
                     "(help on command: /help buflist)",
                     NULL);
}
