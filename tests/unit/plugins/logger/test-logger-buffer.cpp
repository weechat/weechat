/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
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
#include <sys/stat.h>
#include <sys/wait.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-process.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/logger/logger.h"
#include "src/plugins/logger/logger-buffer.h"
#include "src/plugins/logger/logger-config.h"

extern int hook_process_check_end (struct t_hook *hook_process);
extern int logger_buffer_compress_cb (const void *pointer, void *data,
                                      const char *command, int return_code,
                                      const char *out, const char *err);
}

#define TEST_BUFFER_NAME "test_logger"

TEST_GROUP(LoggerBuffer)
{
    struct t_gui_buffer *buffer = NULL;
    struct t_logger_buffer *ptr_logger_buffer = NULL;
    char *log_filename = NULL;

    /*
     * Build the name of a log file with a suffix (for example ".1" or
     * ".2.gz").
     *
     * Note: result must be freed after use.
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
     * Write a file with the given content.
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
     * Read a file.
     *
     * Note: result must be freed after use.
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
     * Check if a file exists.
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
     * Remove a file (if it exists).
     */

    void remove_file (const char *suffix)
    {
        char *path;

        path = filename (suffix);
        unlink (path);
        free (path);
    }

    /*
     * Remove all log files of the test buffer.
     */

    void remove_all_files ()
    {
        const char *suffixes[] = {
            "", ".1", ".2", ".3", ".4", ".1.gz", ".2.gz", ".3.gz", NULL,
        };
        int i;

        for (i = 0; suffixes[i]; i++)
        {
            remove_file (suffixes[i]);
        }
    }

    /*
     * Write a line in log file and flush it (rotate the log file if needed).
     */

    void write_line (const char *line)
    {
        logger_buffer_write_line (ptr_logger_buffer, "%s", line);
        logger_buffer_flush ();
    }

    void setup ()
    {
        /* Write info lines "Beginning of log" and "End of log". */
        config_file_option_set (logger_config_file_info_lines, "on", 1);

        buffer = gui_buffer_new_user (TEST_BUFFER_NAME,
                                      GUI_BUFFER_TYPE_FORMATTED);
        CHECK(buffer);

        /* Logging is started when the buffer is opened. */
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
        config_file_option_reset (logger_config_file_auto_log, 1);
        config_file_option_reset (logger_config_file_info_lines, 1);
        config_file_option_reset (logger_config_file_mask, 1);
        config_file_option_reset (logger_config_file_rotation_size_max, 1);
        config_file_option_reset (
            logger_config_file_rotation_compression_type, 1);
    }
};

/*
 * Test functions:
 *   logger_buffer_valid
 */

TEST(LoggerBuffer, Valid)
{
    LONGS_EQUAL(0, logger_buffer_valid (NULL));
    LONGS_EQUAL(0, logger_buffer_valid ((struct t_logger_buffer *)0x1));
    LONGS_EQUAL(1, logger_buffer_valid (ptr_logger_buffer));
}

/*
 * Test functions:
 *   logger_buffer_add
 *   logger_buffer_search_buffer
 *   logger_buffer_search_log_filename
 *   logger_buffer_set_log_filename
 *   logger_buffer_free
 */

TEST(LoggerBuffer, AddSearchFree)
{
    struct t_logger_buffer *ptr_logger_buffer2, *ptr_logger_buffer3;

    POINTERS_EQUAL(NULL, logger_buffer_add (NULL, 9));
    POINTERS_EQUAL(NULL, logger_buffer_search_buffer (NULL));
    POINTERS_EQUAL(NULL, logger_buffer_search_log_filename (NULL));
    POINTERS_EQUAL(NULL, logger_buffer_search_log_filename ("unknown"));

    /* No crash with NULL. */
    logger_buffer_free (NULL);

    POINTERS_EQUAL(buffer, ptr_logger_buffer->buffer);
    POINTERS_EQUAL(NULL, ptr_logger_buffer->log_filename);
    POINTERS_EQUAL(NULL, ptr_logger_buffer->log_file);
    LONGS_EQUAL(1, ptr_logger_buffer->log_enabled);
    LONGS_EQUAL(9, ptr_logger_buffer->log_level);
    LONGS_EQUAL(0, ptr_logger_buffer->compressing);

    /* Set log filename. */
    logger_buffer_set_log_filename (ptr_logger_buffer);
    STRCMP_EQUAL(log_filename, ptr_logger_buffer->log_filename);
    POINTERS_EQUAL(ptr_logger_buffer,
                   logger_buffer_search_log_filename (log_filename));

    /* Add two logger buffers at the end of list. */
    ptr_logger_buffer2 = logger_buffer_add (buffer, 5);
    CHECK(ptr_logger_buffer2);
    ptr_logger_buffer3 = logger_buffer_add (buffer, 6);
    CHECK(ptr_logger_buffer3);
    POINTERS_EQUAL(ptr_logger_buffer3, last_logger_buffer);
    POINTERS_EQUAL(ptr_logger_buffer2, ptr_logger_buffer3->prev_buffer);
    LONGS_EQUAL(5, ptr_logger_buffer2->log_level);

    /* Search by buffer returns the first logger buffer. */
    POINTERS_EQUAL(ptr_logger_buffer, logger_buffer_search_buffer (buffer));

    /* Log filename already used by another logger buffer. */
    logger_buffer_set_log_filename (ptr_logger_buffer2);
    POINTERS_EQUAL(NULL, ptr_logger_buffer2->log_filename);

    /* Free logger buffer in the middle of list. */
    logger_buffer_free (ptr_logger_buffer2);
    LONGS_EQUAL(0, logger_buffer_valid (ptr_logger_buffer2));
    POINTERS_EQUAL(ptr_logger_buffer3, last_logger_buffer);
    POINTERS_EQUAL(ptr_logger_buffer, ptr_logger_buffer3->prev_buffer);
    POINTERS_EQUAL(ptr_logger_buffer3, ptr_logger_buffer->next_buffer);

    /* Free last logger buffer. */
    logger_buffer_free (ptr_logger_buffer3);
    LONGS_EQUAL(0, logger_buffer_valid (ptr_logger_buffer3));
    POINTERS_EQUAL(ptr_logger_buffer, last_logger_buffer);
    POINTERS_EQUAL(NULL, ptr_logger_buffer->next_buffer);
    LONGS_EQUAL(1, logger_buffer_valid (ptr_logger_buffer));
}

/*
 * Test functions:
 *   logger_buffer_create_log_file
 *   logger_buffer_write_line
 *   logger_buffer_flush
 */

TEST(LoggerBuffer, WriteLine)
{
    struct t_logger_buffer *ptr_logger_buffer2;
    char *content;

    /* First line: file created, with info line "Beginning of log". */
    write_line ("line 1");
    CHECK(ptr_logger_buffer->log_file);
    CHECK(ptr_logger_buffer->log_file_inode > 0);
    LONGS_EQUAL(0, ptr_logger_buffer->write_start_info_line);
    LONGS_EQUAL(0, ptr_logger_buffer->flush_needed);
    content = read_file ("");
    CHECK(content);
    STRCMP_CONTAINS("\t****  Beginning of log  ****\nline 1\n", content);
    free (content);

    /* Line written in the same file. */
    write_line ("line 2");
    content = read_file ("");
    CHECK(content);
    STRCMP_CONTAINS("****\nline 1\nline 2\n", content);
    free (content);

    /* File deleted: a new file is created (without info line). */
    remove_file ("");
    write_line ("line 3");
    content = read_file ("");
    STRCMP_EQUAL("line 3\n", content);
    free (content);

    /* Log file opened and not changed: OK. */
    LONGS_EQUAL(1, logger_buffer_create_log_file (ptr_logger_buffer));

    /* Log file can not be written: error. */
    ptr_logger_buffer2 = logger_buffer_add (buffer, 9);
    CHECK(ptr_logger_buffer2);
    ptr_logger_buffer2->log_filename = strdup ("/");
    LONGS_EQUAL(0, logger_buffer_create_log_file (ptr_logger_buffer2));
    POINTERS_EQUAL(NULL, ptr_logger_buffer2->log_file);
    logger_buffer_write_line (ptr_logger_buffer2, "%s", "test");
    POINTERS_EQUAL(NULL, ptr_logger_buffer2->log_file);

    /* Log filename already used by another buffer: error. */
    free (ptr_logger_buffer2->log_filename);
    ptr_logger_buffer2->log_filename = NULL;
    LONGS_EQUAL(0, logger_buffer_create_log_file (ptr_logger_buffer2));
    POINTERS_EQUAL(NULL, ptr_logger_buffer2->log_filename);
    logger_buffer_free (ptr_logger_buffer2);

    /* Info lines disabled: no info line in a new file. */
    config_file_option_set (logger_config_file_info_lines, "off", 1);
    logger_buffer_stop (ptr_logger_buffer, 1);
    remove_file ("");
    logger_buffer_start (buffer, 1);
    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    CHECK(ptr_logger_buffer);
    write_line ("line 4");
    content = read_file ("");
    STRCMP_EQUAL("line 4\n", content);
    free (content);
}

/*
 * Test functions:
 *   logger_buffer_stop
 *   logger_buffer_start
 */

TEST(LoggerBuffer, StopStart)
{
    char *content;

    /* No crash with NULL. */
    logger_buffer_stop (NULL, 1);
    logger_buffer_start (NULL, 1);

    /* Stop without info line. */
    write_line ("line 1");
    logger_buffer_stop (ptr_logger_buffer, 0);
    POINTERS_EQUAL(NULL, logger_buffer_search_buffer (buffer));
    content = read_file ("");
    CHECK(content);
    STRCMP_CONTAINS("****\nline 1\n", content);
    CHECK(!strstr (content, "End of log"));
    free (content);

    /* Start: write info line "Beginning of log" in existing file. */
    logger_buffer_start (buffer, 1);
    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    CHECK(ptr_logger_buffer);
    LONGS_EQUAL(1, ptr_logger_buffer->write_start_info_line);

    /* Start again: logger buffer is kept. */
    logger_buffer_start (buffer, 0);
    POINTERS_EQUAL(ptr_logger_buffer, logger_buffer_search_buffer (buffer));
    LONGS_EQUAL(0, ptr_logger_buffer->write_start_info_line);
    ptr_logger_buffer->write_start_info_line = 1;

    /* Stop with info line "End of log". */
    write_line ("line 2");
    logger_buffer_stop (ptr_logger_buffer, 1);
    content = read_file ("");
    CHECK(content);
    STRCMP_CONTAINS("\nline 1\n", content);
    STRCMP_CONTAINS("\t****  Beginning of log  ****\nline 2\n", content);
    STRCMP_CONTAINS("\t****  End of log  ****\n", content);
    free (content);

    /* Auto log disabled: logging not started. */
    config_file_option_set (logger_config_file_auto_log, "off", 1);
    logger_buffer_start (buffer, 1);
    POINTERS_EQUAL(NULL, logger_buffer_search_buffer (buffer));

    /* Auto log enabled: logging started. */
    config_file_option_set (logger_config_file_auto_log, "on", 1);
    logger_buffer_start (buffer, 1);
    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    CHECK(ptr_logger_buffer);

    /* Auto log disabled: logging stopped. */
    config_file_option_set (logger_config_file_auto_log, "off", 1);
    logger_buffer_start (buffer, 1);
    POINTERS_EQUAL(NULL, logger_buffer_search_buffer (buffer));
    config_file_option_set (logger_config_file_auto_log, "on", 1);
    logger_buffer_start (buffer, 1);
    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    CHECK(ptr_logger_buffer);
}

/*
 * Test functions:
 *   logger_buffer_adjust_log_filenames
 */

TEST(LoggerBuffer, AdjustLogFilenames)
{
    char *content, *new_filename;

    /* Log filename not changed: logging goes on in same file. */
    write_line ("line 1");
    logger_buffer_adjust_log_filenames ();
    POINTERS_EQUAL(ptr_logger_buffer, logger_buffer_search_buffer (buffer));
    CHECK(ptr_logger_buffer->log_file);

    /* Log filename changed: logging restarted in new file. */
    config_file_option_set (logger_config_file_mask,
                            "$plugin.$name.other.weechatlog", 1);
    new_filename = logger_get_filename (buffer);
    CHECK(new_filename);
    unlink (new_filename);
    logger_buffer_adjust_log_filenames ();
    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    CHECK(ptr_logger_buffer);
    POINTERS_EQUAL(NULL, ptr_logger_buffer->log_filename);
    content = read_file ("");
    CHECK(content);
    STRCMP_CONTAINS("\nline 1\n", content);
    STRCMP_CONTAINS("\t****  End of log  ****\n", content);
    free (content);
    write_line ("line 2");
    STRCMP_EQUAL(new_filename, ptr_logger_buffer->log_filename);
    logger_buffer_stop (ptr_logger_buffer, 0);
    unlink (new_filename);
    free (new_filename);
    config_file_option_reset (logger_config_file_mask, 1);
    logger_buffer_start (buffer, 1);
    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    CHECK(ptr_logger_buffer);
}

/*
 * Test functions:
 *   logger_buffer_rotate
 */

TEST(LoggerBuffer, Rotate)
{
    char line[512], *content;

    memset (line, 'a', sizeof (line) - 1);
    line[sizeof (line) - 1] = '\0';

    write_file (".1", "file 1\n");
    write_file (".2", "file 2\n");

    /* Rotation disabled. */
    config_file_option_set (logger_config_file_rotation_size_max, "0", 1);
    write_line (line);
    write_line (line);
    write_line (line);
    CHECK(ptr_logger_buffer->log_file);
    CHECK(!file_exists (".3"));

    /* Max size not reached. */
    config_file_option_set (logger_config_file_rotation_size_max, "2k", 1);
    LONGS_EQUAL(2000, logger_config_rotation_size_max);
    write_line ("line");
    CHECK(ptr_logger_buffer->log_file);
    CHECK(!file_exists (".3"));

    /* Compression running: no rotation. */
    ptr_logger_buffer->compressing = 1;
    write_line (line);
    CHECK(ptr_logger_buffer->log_file);
    CHECK(!file_exists (".3"));
    ptr_logger_buffer->compressing = 0;

    /* Max size reached: rotation. */
    write_line ("last line");
    POINTERS_EQUAL(NULL, ptr_logger_buffer->log_file);
    LONGS_EQUAL(0, ptr_logger_buffer->log_file_inode);
    LONGS_EQUAL(0, ptr_logger_buffer->compressing);
    CHECK(!file_exists (""));
    CHECK(!file_exists (".4"));
    content = read_file (".3");
    STRCMP_EQUAL("file 2\n", content);
    free (content);
    content = read_file (".2");
    STRCMP_EQUAL("file 1\n", content);
    free (content);
    content = read_file (".1");
    CHECK(content);
    STRCMP_CONTAINS("\nline\n", content);
    STRCMP_CONTAINS("\nlast line\n", content);
    free (content);

    /* New log file created on next line. */
    write_line ("new line");
    content = read_file ("");
    STRCMP_EQUAL("new line\n", content);
    free (content);
}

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

    /* Invalid logger buffer: ignored. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                logger_buffer_compress_cb (NULL, NULL, "func:compress", 0,
                                           NULL, NULL));
    LONGS_EQUAL(WEECHAT_RC_OK,
                logger_buffer_compress_cb ((void *)0x1, NULL, "func:compress",
                                           0, NULL, NULL));

    /* Process still running: still compressing. */
    ptr_logger_buffer->compressing = 1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                logger_buffer_compress_cb (ptr_logger_buffer, NULL,
                                           "func:compress",
                                           WEECHAT_HOOK_PROCESS_RUNNING,
                                           NULL, NULL));
    LONGS_EQUAL(1, ptr_logger_buffer->compressing);
    ptr_logger_buffer->compressing = 0;

    memset (line, 'a', sizeof (line) - 1);
    line[sizeof (line) - 1] = '\0';

    write_file (".1.gz", "compressed file 1\n");
    write_file (".2", "file 2\n");

    config_file_option_set (logger_config_file_rotation_size_max, "1k", 1);
    config_file_option_set (logger_config_file_rotation_compression_type,
                            "gzip", 1);

    write_line (line);
    write_line (line);

    /* Rotation: compressed and non-compressed files renamed. */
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

    /* Compression in a child process. */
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
    LONGS_EQUAL(1, hook_process_check_end (ptr_hook));
    LONGS_EQUAL(0, ptr_logger_buffer->compressing);

    /* Rotated file is compressed with gzip. */
    CHECK(!file_exists (".1"));
    content = read_file (".1.gz");
    CHECK(content);
    BYTES_EQUAL(0x1f, (unsigned char)content[0]);
    BYTES_EQUAL(0x8b, (unsigned char)content[1]);
    free (content);

    /* End of compression: flag "compressing" is reset. */
    ptr_logger_buffer->compressing = 1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                logger_buffer_compress_cb (ptr_logger_buffer, NULL,
                                           "func:compress", 0, NULL, NULL));
    LONGS_EQUAL(0, ptr_logger_buffer->compressing);
}

/*
 * Test functions:
 *   logger_buffer_add_to_infolist
 */

TEST(LoggerBuffer, AddToInfolist)
{
    struct t_infolist *infolist;

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, logger_buffer_add_to_infolist (NULL, NULL));
    LONGS_EQUAL(0, logger_buffer_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, logger_buffer_add_to_infolist (NULL, ptr_logger_buffer));

    write_line ("line 1");
    LONGS_EQUAL(1, logger_buffer_add_to_infolist (infolist,
                                                  ptr_logger_buffer));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer, infolist_pointer (infolist, "buffer"));
    STRCMP_EQUAL(log_filename, infolist_string (infolist, "log_filename"));
    POINTERS_EQUAL(ptr_logger_buffer->log_file,
                   infolist_pointer (infolist, "log_file"));
    LONGS_EQUAL(1, infolist_integer (infolist, "log_enabled"));
    LONGS_EQUAL(9, infolist_integer (infolist, "log_level"));
    LONGS_EQUAL(0, infolist_integer (infolist, "write_start_info_line"));
    LONGS_EQUAL(0, infolist_integer (infolist, "flush_needed"));
    LONGS_EQUAL(0, infolist_integer (infolist, "compressing"));

    infolist_free (infolist);
}
