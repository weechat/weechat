/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fifo configuration */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fifo/fifo.h"
}

TEST_GROUP(FifoConfig)
{
    char *test_filename = NULL;

    void setup ()
    {
        test_filename = string_eval_path_home (
            "${weechat_runtime_dir}/test_fifo", NULL, NULL, NULL);
        CHECK(test_filename);
        unlink (test_filename);
    }

    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /unset fifo.file.enabled");
        run_cmd_quiet ("/mute /unset fifo.file.path");
        unlink (test_filename);
        free (test_filename);
        test_filename = NULL;
    }
};

/*
 * Test functions:
 *   fifo_config_change_file_path
 */

TEST(FifoConfig, ChangeFilePath)
{
    struct stat st;
    char *old_filename;

    CHECK(fifo_filename);
    old_filename = strdup (fifo_filename);
    CHECK(old_filename);

    record_start ();

    /* New path: pipe is moved (quiet). */
    run_cmd_quiet ("/set fifo.file.path \"${weechat_runtime_dir}/test_fifo\"");
    STRCMP_EQUAL(test_filename, fifo_filename);
    CHECK(fifo_fd >= 0);
    LONGS_EQUAL(0, stat (test_filename, &st));
    CHECK(S_ISFIFO(st.st_mode));
    LONGS_EQUAL(-1, access (old_filename, F_OK));
    POINTERS_EQUAL(NULL, record_search ("core.weechat", "",
                                        "fifo: pipe closed", NULL));

    /* Path is a regular file: error. */
    run_cmd_quiet ("/mute /unset fifo.file.path");
    STRCMP_EQUAL(old_filename, fifo_filename);
    fclose (fopen (test_filename, "w"));
    record_stop ();
    record_start ();
    run_cmd_quiet ("/set fifo.file.path \"${weechat_runtime_dir}/test_fifo\"");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^fifo: unable to create pipe for remote control \\(.*test_fifo\\): "
        "error [0-9]+ .*$");
    LONGS_EQUAL(-1, fifo_fd);
    LONGS_EQUAL(0, stat (test_filename, &st));
    CHECK(S_ISREG(st.st_mode));

    /* Pipe disabled: path changed, no pipe. */
    run_cmd_quiet ("/mute /unset fifo.file.path");
    CHECK(fifo_fd >= 0);
    unlink (test_filename);
    run_cmd_quiet ("/mute /set fifo.file.enabled off");
    run_cmd_quiet ("/mute /set fifo.file.path "
                   "\"${weechat_runtime_dir}/test_fifo\"");
    LONGS_EQUAL(-1, fifo_fd);
    LONGS_EQUAL(-1, access (test_filename, F_OK));

    free (old_filename);
}

/*
 * Test functions:
 *   fifo_config_change_file_enabled
 */

TEST(FifoConfig, ChangeFileEnabled)
{
    run_cmd_quiet ("/mute /set fifo.file.enabled off");
    LONGS_EQUAL(-1, fifo_fd);
    POINTERS_EQUAL(NULL, fifo_filename);

    run_cmd_quiet ("/mute /set fifo.file.enabled on");
    CHECK(fifo_fd >= 0);
    CHECK(fifo_filename);
}
