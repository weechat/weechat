/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fifo functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fifo/fifo.h"

extern struct t_hook *fifo_fd_hook;
extern char *fifo_unterminated;

extern void fifo_exec (const char *text);
extern int fifo_fd_cb (const void *pointer, void *data, int fd);
}

#define WEE_CHECK_MSG(__message)                                        \
    RECORD_CHECK_MSG("core.weechat", "", __message, NULL);

#define WEE_CHECK_MSG_ERROR(__message)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=", __message, NULL);

TEST_GROUP(Fifo)
{
    int fd_write = -1;

    /* Write text in the FIFO pipe and read it with the fd callback. */
    void
    send_fifo (const char *text)
    {
        LONGS_EQUAL(strlen (text), write (fd_write, text, strlen (text)));
        LONGS_EQUAL(WEECHAT_RC_OK, fifo_fd_cb (NULL, NULL, fifo_fd));
    }

    void setup ()
    {
        CHECK(fifo_fd >= 0);
        CHECK(fifo_filename);
        fd_write = open (fifo_filename, O_WRONLY | O_NONBLOCK);
        CHECK(fd_write >= 0);
    }

    void teardown ()
    {
        record_stop ();
        if (fd_write >= 0)
            close (fd_write);
        fd_write = -1;
        free (fifo_unterminated);
        fifo_unterminated = NULL;
    }
};

/*
 * Test functions:
 *   fifo_create
 *   fifo_remove
 */

TEST(Fifo, CreateRemove)
{
    struct stat st;
    char *filename;

    POINTERS_EQUAL(0, stat (fifo_filename, &st));
    CHECK(S_ISFIFO(st.st_mode));
    CHECK(fifo_fd_hook);

    close (fd_write);
    fd_write = -1;

    filename = strdup (fifo_filename);
    CHECK(filename);

    record_start ();

    /* Remove pipe. */
    fifo_unterminated = strdup ("test");
    fifo_remove ();
    WEE_CHECK_MSG("fifo: pipe closed");
    LONGS_EQUAL(-1, fifo_fd);
    POINTERS_EQUAL(NULL, fifo_fd_hook);
    POINTERS_EQUAL(NULL, fifo_filename);
    POINTERS_EQUAL(NULL, fifo_unterminated);
    LONGS_EQUAL(-1, stat (filename, &st));

    /* Remove pipe again: nothing done. */
    record_stop ();
    record_start ();
    fifo_remove ();
    RECORD_CHECK_NO_MSG();

    /* Create pipe. */
    fifo_create ();
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^fifo: pipe opened \\(file: .*\\)$");
    record_stop ();
    CHECK(fifo_fd >= 0);
    CHECK(fifo_fd_hook);
    STRCMP_EQUAL(filename, fifo_filename);
    POINTERS_EQUAL(0, stat (fifo_filename, &st));
    CHECK(S_ISFIFO(st.st_mode));

    /* Create pipe again (quiet): existing pipe is replaced. */
    record_start ();
    fifo_quiet = 1;
    fifo_remove ();
    fifo_create ();
    fifo_quiet = 0;
    RECORD_CHECK_NO_MSG();
    CHECK(fifo_fd >= 0);

    free (filename);
}

/*
 * Test functions:
 *   fifo_exec
 */

TEST(Fifo, Exec)
{
    record_start ();

    /* Invalid text, buffer not found. */
    fifo_exec ("");
    WEE_CHECK_MSG_ERROR("fifo: invalid text received in pipe");
    fifo_exec ("/print test");
    WEE_CHECK_MSG_ERROR("fifo: invalid text received in pipe");
    fifo_exec ("core.xxx */print test");
    WEE_CHECK_MSG_ERROR("fifo: buffer \"core.xxx\" not found");

    /* Command on current buffer. */
    fifo_exec ("*/print fifo_exec_1");
    WEE_CHECK_MSG("fifo_exec_1");

    /* Command on a buffer. */
    fifo_exec ("core.weechat */print fifo_exec_2");
    WEE_CHECK_MSG("fifo_exec_2");

    /* Escaped chars. */
    fifo_exec ("\\/print fifo_exec_\\x33");
    WEE_CHECK_MSG("fifo_exec_3");
    fifo_exec ("core.weechat \\/print fifo_exec_\\x34");
    WEE_CHECK_MSG("fifo_exec_4");
}

/*
 * Test functions:
 *   fifo_fd_cb
 */

TEST(Fifo, FdCb)
{
    int old_fd;

    record_start ();

    /* Nothing to read. */
    LONGS_EQUAL(WEECHAT_RC_OK, fifo_fd_cb (NULL, NULL, fifo_fd));
    RECORD_CHECK_NO_MSG();

    /* One line. */
    send_fifo ("*/print fifo_1\n");
    WEE_CHECK_MSG("fifo_1");

    /* Multiple lines, with "\n" or "\r\n". */
    send_fifo ("*/print fifo_2\r\n*/print fifo_3\r\n");
    WEE_CHECK_MSG("fifo_2");
    WEE_CHECK_MSG("fifo_3");
    send_fifo ("*/print fifo_4\n*/print fifo_5\n");
    WEE_CHECK_MSG("fifo_4");
    WEE_CHECK_MSG("fifo_5");
    send_fifo ("*/print fifo_mix_1\n*/print fifo_mix_2\r\n");
    WEE_CHECK_MSG("fifo_mix_1");
    WEE_CHECK_MSG("fifo_mix_2");

    /* Empty lines are ignored. */
    record_stop ();
    record_start ();
    send_fifo ("\n*/print fifo_empty_1\n\n\r\n*/print fifo_empty_2\n\n");
    WEE_CHECK_MSG("fifo_empty_1");
    WEE_CHECK_MSG("fifo_empty_2");
    LONGS_EQUAL(2, record_count_messages ());

    /* Unterminated line. */
    record_stop ();
    record_start ();
    send_fifo ("*/print fi");
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("*/print fi", fifo_unterminated);
    send_fifo ("fo_6\r");
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("*/print fifo_6\r", fifo_unterminated);
    send_fifo ("\n*/print fifo_7\n");
    WEE_CHECK_MSG("fifo_6");
    WEE_CHECK_MSG("fifo_7");
    POINTERS_EQUAL(NULL, fifo_unterminated);

    /* Error reading pipe: pipe is closed. */
    record_stop ();
    record_start ();
    old_fd = fifo_fd;
    fifo_fd = -1;
    LONGS_EQUAL(WEECHAT_RC_OK, fifo_fd_cb (NULL, NULL, -1));
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^fifo: error reading pipe \\([0-9]+ .*\\), closing it$");
    POINTERS_EQUAL(NULL, fifo_fd_hook);
    POINTERS_EQUAL(NULL, fifo_filename);
    close (old_fd);
    fifo_quiet = 1;
    fifo_create ();
    fifo_quiet = 0;
    CHECK(fifo_fd >= 0);
}
