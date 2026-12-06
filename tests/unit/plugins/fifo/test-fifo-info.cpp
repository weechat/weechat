/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fifo info */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/hook/hook-info.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fifo/fifo.h"
}

TEST_GROUP(FifoInfo)
{
    void teardown ()
    {
        run_cmd_quiet ("/mute /unset fifo.file.enabled");
    }
};

/*
 * Test functions:
 *   fifo_info_info_fifo_filename_cb
 */

TEST(FifoInfo, InfoFifoFilename)
{
    char *str;

    CHECK(fifo_filename);
    str = hook_info_get (NULL, "fifo_filename", NULL);
    STRCMP_EQUAL(fifo_filename, str);
    free (str);

    run_cmd_quiet ("/mute /set fifo.file.enabled off");
    POINTERS_EQUAL(NULL, hook_info_get (NULL, "fifo_filename", NULL));
}
