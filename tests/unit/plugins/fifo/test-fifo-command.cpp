/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fifo commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fifo/fifo.h"
#include "src/plugins/fifo/fifo-config.h"
}

TEST_GROUP(FifoCommand)
{
    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /unset fifo.file.enabled");
    }
};

/*
 * Test functions:
 *   fifo_command_fifo
 */

TEST(FifoCommand, Fifo)
{
    char str_message[4096], *filename;

    CHECK(fifo_fd >= 0);
    CHECK(fifo_filename);
    filename = strdup (fifo_filename);
    CHECK(filename);

    record_start ();

    /* Display status. */
    run_cmd ("/fifo");
    snprintf (str_message, sizeof (str_message),
              "fifo: pipe is enabled (file: %s)", filename);
    RECORD_CHECK_MSG("core.weechat", "", str_message, NULL);

    /* Disable pipe. */
    run_cmd ("/fifo disable");
    RECORD_CHECK_MSG("core.weechat", "", "fifo: pipe closed", NULL);
    LONGS_EQUAL(0, CONFIG_BOOLEAN(fifo_config_file_enabled));
    LONGS_EQUAL(-1, fifo_fd);
    LONGS_EQUAL(-1, access (filename, F_OK));
    run_cmd ("/fifo");
    RECORD_CHECK_MSG("core.weechat", "", "fifo: pipe is disabled", NULL);

    /* Enable pipe. */
    run_cmd ("/fifo enable");
    snprintf (str_message, sizeof (str_message),
              "fifo: pipe opened (file: %s)", filename);
    RECORD_CHECK_MSG("core.weechat", "", str_message, NULL);
    LONGS_EQUAL(1, CONFIG_BOOLEAN(fifo_config_file_enabled));
    CHECK(fifo_fd >= 0);
    LONGS_EQUAL(0, access (filename, F_OK));

    /* Toggle pipe. */
    run_cmd ("/fifo toggle");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(fifo_config_file_enabled));
    LONGS_EQUAL(-1, fifo_fd);
    run_cmd ("/fifo toggle");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(fifo_config_file_enabled));
    CHECK(fifo_fd >= 0);

    /* Invalid argument. */
    run_cmd ("/fifo xxx");
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Error with command \"/fifo xxx\" "
                     "(help on command: /help fifo)",
                     NULL);

    free (filename);
}
