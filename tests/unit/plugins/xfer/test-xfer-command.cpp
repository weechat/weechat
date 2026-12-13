/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test xfer commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/xfer/xfer.h"
#include "src/plugins/xfer/xfer-buffer.h"
#include "src/plugins/xfer/xfer-command.h"
#include "src/plugins/xfer/xfer-config.h"

extern struct t_xfer *xfer_alloc (void);
extern void xfer_free_all (void);
extern int xfer_command_me (const void *pointer, void *data,
                            struct t_gui_buffer *buffer, int argc,
                            char **argv, char **argv_eol);
extern void xfer_command_xfer_list (int full);
}

#define WEE_CMD(__command)                                              \
    record_stop ();                                                     \
    record_start ();                                                    \
    run_cmd (__command);

TEST_GROUP(XferCommand)
{
    int sock[2];

    void setup ()
    {
        /* Tests require an empty list of xfers. */
        POINTERS_EQUAL(NULL, xfer_list);
        sock[0] = -1;
        sock[1] = -1;
        record_start ();
    }

    void teardown ()
    {
        record_stop ();
        xfer_free_all ();
        if (xfer_buffer)
            gui_buffer_close (xfer_buffer);
        xfer_buffer_selected_line = 0;
        if (sock[0] >= 0)
            close (sock[0]);
        if (sock[1] >= 0)
            close (sock[1]);
    }

    /*
     * Create a xfer (added at the beginning of the list).
     */

    struct t_xfer *new_xfer (enum t_xfer_type type, enum t_xfer_status status,
                             const char *remote_nick, const char *filename,
                             unsigned long long size, unsigned long long pos)
    {
        struct t_xfer *ptr_xfer;

        ptr_xfer = xfer_alloc ();
        CHECK(ptr_xfer);
        ptr_xfer->plugin_name = strdup ("irc");
        ptr_xfer->plugin_id = strdup ("libera");
        ptr_xfer->type = type;
        ptr_xfer->protocol = XFER_PROTOCOL_DCC;
        ptr_xfer->status = status;
        ptr_xfer->remote_nick = strdup (remote_nick);
        ptr_xfer->local_nick = strdup ("me");
        if (filename)
        {
            ptr_xfer->filename = strdup (filename);
            ptr_xfer->local_filename = (char *)malloc (strlen (filename) + 6);
            CHECK(ptr_xfer->local_filename);
            snprintf (ptr_xfer->local_filename, strlen (filename) + 6,
                      "/tmp/%s", filename);
        }
        ptr_xfer->remote_address_str = strdup ("1.2.3.4");
        ptr_xfer->port = 1234;
        ptr_xfer->size = size;
        ptr_xfer->pos = pos;
        return ptr_xfer;
    }
};

/*
 * Test functions:
 *   xfer_command_me
 */

TEST(XferCommand, Me)
{
    struct t_gui_buffer *buffer;
    struct t_xfer *ptr_xfer;
    char *argv[3] = { (char *)"/me", (char *)"hello", (char *)"world" };
    char *argv_eol[3] = { (char *)"/me hello world", (char *)"hello world",
                          (char *)"world" };
    char *argv_no_msg[1] = { (char *)"/me" };
    char *argv_eol_no_msg[2] = { (char *)"/me", NULL };
    char data[128], *str;
    ssize_t num_read;

    buffer = gui_buffer_new_user ("test_xfer_me", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    /* No xfer for buffer. */
    LONGS_EQUAL(WEECHAT_RC_ERROR,
                xfer_command_me (NULL, NULL, buffer, 3, argv, argv_eol));
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "xfer: can't find xfer for buffer \"test_xfer_me\"",
                     NULL);

    /* Chat active: CTCP action sent and displayed in buffer. */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
    ptr_xfer = new_xfer (XFER_TYPE_CHAT_SEND, XFER_STATUS_ACTIVE,
                         "alice", NULL, 0, 0);
    ptr_xfer->buffer = buffer;
    ptr_xfer->sock = sock[1];
    sock[1] = -1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_command_me (NULL, NULL, buffer, 3, argv, argv_eol));
    num_read = read (sock[0], data, sizeof (data) - 1);
    LONGS_EQUAL(22, num_read);
    data[num_read] = '\0';
    STRCMP_EQUAL("\001ACTION hello world\001\r\n", data);
    str = gui_color_decode (buffer->own_lines->last_line->data->message,
                            NULL);
    STRCMP_EQUAL("me hello world", str);
    free (str);

    /* No message. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_command_me (NULL, NULL, buffer, 1,
                                 argv_no_msg, argv_eol_no_msg));
    num_read = read (sock[0], data, sizeof (data) - 1);
    LONGS_EQUAL(11, num_read);
    data[num_read] = '\0';
    STRCMP_EQUAL("\001ACTION \001\r\n", data);

    /* Chat ended: nothing sent. */
    ptr_xfer->status = XFER_STATUS_ABORTED;
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_command_me (NULL, NULL, buffer, 3, argv, argv_eol));
    close (ptr_xfer->sock);
    ptr_xfer->sock = -1;
    LONGS_EQUAL(0, read (sock[0], data, sizeof (data) - 1));

    ptr_xfer->buffer = NULL;
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   xfer_command_xfer_list
 *   xfer_command_xfer (list, listfull)
 */

TEST(XferCommand, XferList)
{
    struct t_xfer *ptr_xfer;

    /* No xfer. */
    WEE_CMD("/xfer list");
    RECORD_CHECK_MSG("core.weechat", "", "No xfer", NULL);
    WEE_CMD("/xfer listfull");
    RECORD_CHECK_MSG("core.weechat", "", "No xfer", NULL);

    /* xfers displayed in this order (each one is added on top). */
    new_xfer (XFER_TYPE_CHAT_RECV, XFER_STATUS_ACTIVE, "dave", NULL, 0, 0);
    new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_WAITING,
              "carol", "empty.txt", 0, 0);
    ptr_xfer = new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_DONE,
                         "bob", "done.txt", 0, 0);
    ptr_xfer->fast_send = 0;
    ptr_xfer = new_xfer (XFER_TYPE_FILE_RECV_ACTIVE, XFER_STATUS_ACTIVE,
                         "alice", "test.txt", 1000, 250);
    ptr_xfer->fast_send = 1;
    ptr_xfer->blocksize = 65536;

    WEE_CMD("/xfer list");
    RECORD_CHECK_MSG("core.weechat", "", "Xfer list:", NULL);
    RECORD_CHECK_MSG("core.weechat", "",
                     "  1. file_recv_active (dcc), file: \"test.txt\" "
                     "(local: \"/tmp/test.txt\"), received from alice, "
                     "status: active (25 %)",
                     NULL);
    RECORD_CHECK_MSG("core.weechat", "",
                     "  2. file_send_passive (dcc), file: \"done.txt\" "
                     "(local: \"/tmp/done.txt\"), sent to bob, "
                     "status: done (100 %)",
                     NULL);
    RECORD_CHECK_MSG("core.weechat", "",
                     "  3. file_send_passive (dcc), file: \"empty.txt\" "
                     "(local: \"/tmp/empty.txt\"), sent to carol, "
                     "status: waiting (0 %)",
                     NULL);
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  4\\. chat_recv, chat with dave \\(local nick: me\\), "
        "started on .+, status: active$");
    POINTERS_EQUAL(NULL,
                   record_search_msg_regex ("core.weechat", "^     plugin: "));

    WEE_CMD("/xfer listfull");
    RECORD_CHECK_MSG("core.weechat", "",
                     "     plugin: irc (id: libera), size: 1000 "
                     "(position: 250), address: 1.2.3.4 (port 1234)",
                     NULL);
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^     fast_send: yes, blocksize: 65536, started on .+$");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^     fast_send: no, blocksize: [0-9]+, started on .+$");
}

/*
 * Test functions:
 *   xfer_command_xfer (open buffer, up, down)
 */

TEST(XferCommand, XferBuffer)
{
    POINTERS_EQUAL(NULL, xfer_buffer);

    /* Open buffer without xfer. */
    WEE_CMD("/xfer");
    CHECK(xfer_buffer);
    LONGS_EQUAL(0, xfer_buffer_selected_line);
    WEE_CMD("/xfer down");
    LONGS_EQUAL(0, xfer_buffer_selected_line);

    new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_WAITING,
              "alice", "test1.txt", 0, 0);
    new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_WAITING,
              "bob", "test2.txt", 0, 0);

    /* Move down, then up. */
    WEE_CMD("/xfer down");
    LONGS_EQUAL(1, xfer_buffer_selected_line);
    WEE_CMD("/xfer down");
    LONGS_EQUAL(1, xfer_buffer_selected_line);
    WEE_CMD("/xfer up");
    LONGS_EQUAL(0, xfer_buffer_selected_line);
    WEE_CMD("/xfer up");
    LONGS_EQUAL(0, xfer_buffer_selected_line);

    /* Unknown argument: buffer displayed. */
    WEE_CMD("/xfer test");
    CHECK(xfer_buffer);
    LONGS_EQUAL(0, xfer_buffer_selected_line);

    /* Buffer closed and opened again. */
    gui_buffer_close (xfer_buffer);
    POINTERS_EQUAL(NULL, xfer_buffer);
    WEE_CMD("/xfer down");
    CHECK(xfer_buffer);
    LONGS_EQUAL(1, xfer_buffer_selected_line);
}
