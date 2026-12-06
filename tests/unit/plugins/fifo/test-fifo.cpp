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
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fifo/fifo.h"

extern char *fifo_unterminated;

extern int fifo_fd_cb (const void *pointer, void *data, int fd);
}

#define WEE_CHECK_MSG(__message)                                        \
    RECORD_CHECK_MSG("core.weechat", "", __message, NULL);

TEST_GROUP(Fifo)
{
    int fd_write = -1;

    /* write text in the FIFO pipe and read it with the fd callback */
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
 *   fifo_fd_cb
 */

TEST(Fifo, FdCb)
{
    record_start ();

    /* nothing to read */
    LONGS_EQUAL(WEECHAT_RC_OK, fifo_fd_cb (NULL, NULL, fifo_fd));
    RECORD_CHECK_NO_MSG();

    /* one line */
    send_fifo ("*/print fifo_1\n");
    WEE_CHECK_MSG("fifo_1");

    /* multiple lines, with "\n" or "\r\n" */
    send_fifo ("*/print fifo_2\r\n*/print fifo_3\r\n");
    WEE_CHECK_MSG("fifo_2");
    WEE_CHECK_MSG("fifo_3");
    send_fifo ("*/print fifo_4\n*/print fifo_5\n");
    WEE_CHECK_MSG("fifo_4");
    WEE_CHECK_MSG("fifo_5");
    send_fifo ("*/print fifo_mix_1\n*/print fifo_mix_2\r\n");
    WEE_CHECK_MSG("fifo_mix_1");
    WEE_CHECK_MSG("fifo_mix_2");

    /* empty lines are ignored */
    record_stop ();
    record_start ();
    send_fifo ("\n*/print fifo_empty_1\n\n\r\n*/print fifo_empty_2\n\n");
    WEE_CHECK_MSG("fifo_empty_1");
    WEE_CHECK_MSG("fifo_empty_2");
    LONGS_EQUAL(2, record_count_messages ());

    /* unterminated line */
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
}
