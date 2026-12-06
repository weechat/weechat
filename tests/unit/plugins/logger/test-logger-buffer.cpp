/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of WeeChat, the extensible chat client.
 *
 * WeeChat is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * WeeChat is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with WeeChat.  If not, see <http://www.gnu.org/licenses/>.
 */

/* Test logger buffer functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-process.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/logger/logger.h"
#include "src/plugins/logger/logger-buffer.h"
#include "src/plugins/logger/logger-config.h"

extern int hook_process_timer_cb (const void *pointer, void *data,
                                  int remaining_calls);
}

#define TEST_BUFFER_NAME "test_logger"

TEST_GROUP(LoggerBuffer)
{
    struct t_gui_buffer *buffer = NULL;
    struct t_logger_buffer *ptr_logger_buffer = NULL;
    char *log_filename = NULL;

    /*
     * builds the name of a log file with a suffix (for example ".1" or
     * ".2.gz")
     *
     * note: result must be freed after use
     */

    char *filename (const char *suffix)
    {
        char *str;

        str = NULL;
        string_asprintf (&str, "%s%s", log_filename, suffix);
        CHECK(str);
        return str;
    }

    /*
     * writes a file with the given content
     */

    void write_file (const char *suffix, const char *content)
    {
        char *path;
        FILE *file;

        path = filename (suffix);
        file = fopen (path, "w");
        CHECK(file);
        fputs (content, file);
        fclose (file);
        free (path);
    }

    /*
     * reads a file
     *
     * note: result must be freed after use
     */

    char *read_file (const char *suffix)
    {
        char *path, *content;
        FILE *file;
        long size;

        path = filename (suffix);
        file = fopen (path, "rb");
        free (path);
        if (!file)
            return NULL;
        fseek (file, 0, SEEK_END);
        size = ftell (file);
        fseek (file, 0, SEEK_SET);
        content = (char *)malloc (size + 1);
        CHECK(content);
        LONGS_EQUAL(size, (long)fread (content, 1, size, file));
        content[size] = '\0';
        fclose (file);
        return content;
    }

    /*
     * checks if a file exists
     */

    int file_exists (const char *suffix)
    {
        char *path;
        int rc;

        path = filename (suffix);
        rc = (access (path, F_OK) == 0);
        free (path);
        return rc;
    }

    /*
     * removes all log files of the test buffer
     */

    void remove_all_files ()
    {
        const char *suffixes[] = {
            "", ".1", ".2", ".3", ".1.gz", ".2.gz", ".3.gz", NULL,
        };
        char *path;
        int i;

        for (i = 0; suffixes[i]; i++)
        {
            path = filename (suffixes[i]);
            unlink (path);
            free (path);
        }
    }

    /*
     * writes a line in log file and flushes it (rotates the log file if
     * needed)
     */

    void write_line (const char *line)
    {
        logger_buffer_write_line (ptr_logger_buffer, "%s", line);
        logger_buffer_flush ();
    }

    void setup ()
    {
        buffer = gui_buffer_new_user (TEST_BUFFER_NAME,
                                      GUI_BUFFER_TYPE_FORMATTED);
        CHECK(buffer);

        /* logging is started when the buffer is opened */
        ptr_logger_buffer = logger_buffer_search_buffer (buffer);
        CHECK(ptr_logger_buffer);

        log_filename = logger_get_filename (buffer);
        CHECK(log_filename);
        remove_all_files ();
    }

    void teardown ()
    {
        gui_buffer_close (buffer);
        buffer = NULL;
        ptr_logger_buffer = NULL;
        remove_all_files ();
        free (log_filename);
        log_filename = NULL;
        config_file_option_reset (logger_config_file_rotation_size_max, 1);
        config_file_option_reset (
            logger_config_file_rotation_compression_type, 1);
    }
};

/*
 * Test functions:
 *   logger_buffer_rotate (with compression)
 *   logger_buffer_compress_cb
 *   logger_buffer_compress_file
 */

TEST(LoggerBuffer, RotateCompress)
{
    struct t_hook *ptr_hook;
    char line[512], *content;
    siginfo_t info;
    int rc;

    memset (line, 'a', sizeof (line) - 1);
    line[sizeof (line) - 1] = '\0';

    write_file (".1.gz", "compressed file 1\n");
    write_file (".2", "file 2\n");

    config_file_option_set (logger_config_file_rotation_size_max, "1k", 1);
    config_file_option_set (logger_config_file_rotation_compression_type,
                            "gzip", 1);

    write_line (line);
    write_line (line);

    /* rotation: compressed and non-compressed files renamed */
    POINTERS_EQUAL(NULL, ptr_logger_buffer->log_file);
    LONGS_EQUAL(1, ptr_logger_buffer->compressing);
    content = read_file (".3");
    STRCMP_EQUAL("file 2\n", content);
    free (content);
    content = read_file (".2.gz");
    STRCMP_EQUAL("compressed file 1\n", content);
    free (content);
    CHECK(file_exists (".1"));
    CHECK(!file_exists (".1.gz"));

    /* compression in a child process */
    ptr_hook = last_weechat_hook[HOOK_TYPE_PROCESS];
    CHECK(ptr_hook);
    STRCMP_EQUAL("func:compress", HOOK_PROCESS(ptr_hook, command));
    POINTERS_EQUAL(ptr_logger_buffer, ptr_hook->callback_pointer);
    fflush (stdout);
    fflush (stderr);
    hook_process_exec ();
    CHECK(HOOK_PROCESS(ptr_hook, child_pid) > 0);
    do
    {
        memset (&info, 0, sizeof (info));
        rc = waitid (P_PID, HOOK_PROCESS(ptr_hook, child_pid), &info,
                     WEXITED | WNOWAIT);
    } while ((rc < 0) && (errno == EINTR));
    LONGS_EQUAL(0, rc);
    LONGS_EQUAL(CLD_EXITED, info.si_code);
    LONGS_EQUAL(0, info.si_status);

    /* end of process: callback called and hook removed */
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (ptr_hook, NULL, 1));
    LONGS_EQUAL(0, ptr_logger_buffer->compressing);

    /* rotated file is compressed with gzip */
    CHECK(!file_exists (".1"));
    content = read_file (".1.gz");
    CHECK(content);
    BYTES_EQUAL(0x1f, (unsigned char)content[0]);
    BYTES_EQUAL(0x8b, (unsigned char)content[1]);
    free (content);
}
