/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test xfer buffer functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/xfer/xfer.h"
#include "src/plugins/xfer/xfer-buffer.h"
#include "src/plugins/xfer/xfer-config.h"

extern struct t_xfer *xfer_alloc (void);
extern void xfer_free_all (void);
}

/*
 * Check content of line "y" with a mask; as "*" is a wildcard in mask, the
 * marker of selected line "*** " is checked separately.
 */
#define WEE_CHECK_LINE_Y(__y, __mask)                                   \
    str = get_line_y (__y);                                             \
    CHECK(str);                                                         \
    if (!string_match (str, __mask, 1)                                  \
        || ((strncmp (__mask, "*** ", 4) == 0)                          \
            && (strncmp (str, "*** ", 4) != 0)))                        \
    {                                                                   \
        FAIL(str);                                                      \
    }                                                                   \
    free (str);

TEST_GROUP(XferBuffer)
{
    void setup ()
    {
        /* Tests require an empty list of xfers. */
        POINTERS_EQUAL(NULL, xfer_list);
    }

    void teardown ()
    {
        xfer_free_all ();
        if (xfer_buffer)
            gui_buffer_close (xfer_buffer);
        xfer_buffer_selected_line = 0;
        config_file_option_reset (xfer_config_look_progress_bar_size, 1);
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
            ptr_xfer->filename = strdup (filename);
        ptr_xfer->size = size;
        ptr_xfer->pos = pos;
        return ptr_xfer;
    }

    /*
     * Get content of line "y" in xfer buffer, without colors.
     *
     * Note: result must be freed after use.
     */

    char *get_line_y (int y)
    {
        struct t_gui_line *ptr_line;

        if (!xfer_buffer)
            return NULL;
        for (ptr_line = xfer_buffer->own_lines->first_line; ptr_line;
             ptr_line = ptr_line->next_line)
        {
            if (ptr_line->data->y == y)
                return gui_color_decode (ptr_line->data->message, NULL);
        }
        return NULL;
    }
};

/*
 * Test functions:
 *   xfer_buffer_open
 *   xfer_buffer_close_cb
 */

TEST(XferBuffer, OpenClose)
{
    struct t_gui_buffer *ptr_buffer;

    POINTERS_EQUAL(NULL, xfer_buffer);
    xfer_buffer_open ();
    CHECK(xfer_buffer);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, xfer_buffer->type);
    STRCMP_EQUAL("Xfer list", xfer_buffer->title);
    STRCMP_EQUAL("xfer",
                 (const char *)hashtable_get (xfer_buffer->local_variables,
                                              "type"));

    /* Already opened: same buffer. */
    ptr_buffer = xfer_buffer;
    xfer_buffer_open ();
    POINTERS_EQUAL(ptr_buffer, xfer_buffer);

    gui_buffer_close (xfer_buffer);
    POINTERS_EQUAL(NULL, xfer_buffer);
}

/*
 * Test functions:
 *   xfer_buffer_refresh
 */

TEST(XferBuffer, Refresh)
{
    struct t_xfer *xfer_chat, *xfer_send, *xfer_recv;
    gcry_md_hd_t hash_handle;
    char *str;

    /* Buffer not opened: nothing done. */
    xfer_buffer_refresh (NULL);
    POINTERS_EQUAL(NULL, xfer_buffer);

    xfer_buffer_open ();
    CHECK(xfer_buffer);

    /* No xfer: only actions purge and close. */
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [p] Purge finished  "
                     "[q] Close this buffer");
    POINTERS_EQUAL(NULL, get_line_y (2));

    /* xfers displayed in this order (each one is added on top). */
    xfer_chat = new_xfer (XFER_TYPE_CHAT_SEND, XFER_STATUS_ACTIVE,
                          "carol", NULL, 0, 0);
    xfer_send = new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_ACTIVE,
                          "bob", "send.txt", 1000, 500);
    xfer_send->eta = 3725;
    xfer_recv = new_xfer (XFER_TYPE_FILE_RECV_ACTIVE, XFER_STATUS_WAITING,
                          "alice", "recv.txt", 1000, 0);
    xfer_recv->filename_suffix = 1;
    xfer_recv->remote_address_str = strdup ("1.2.3.4");

    /* First xfer selected: file received, waiting. */
    xfer_buffer_refresh (WEECHAT_HOTLIST_MESSAGE);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [a] Accept  [c] Cancel  "
                     "[p] Purge finished  [q] Close this buffer");
    WEE_CHECK_LINE_Y(2, "*** alice                    \"recv.txt\" (.1) "
                     "(irc.libera) (1.2.3.4)");
    WEE_CHECK_LINE_Y(3, "*** -->> waiting             "
                     "[                    ]   0%   0 * / 1000 *  (0 */s)");
    WEE_CHECK_LINE_Y(4, "    bob                      \"send.txt\" "
                     "(irc.libera)");
    WEE_CHECK_LINE_Y(5, "    <<-- active              "
                     "[=========>          ]  50%   500 * / 1000 *  "
                     "(time left: 01:02:05 - 0 */s)");
    WEE_CHECK_LINE_Y(6, "    carol                    xfer chat "
                     "(irc.libera)");
    WEE_CHECK_LINE_Y(7, "    <<-- active              *");
    POINTERS_EQUAL(NULL, get_line_y (8));

    /* Second xfer selected: file sent, ETA unknown, hash status. */
    xfer_buffer_selected_line = 1;
    xfer_send->eta = ULLONG_MAX;
    xfer_send->hash_target = strdup ("12345678");
    xfer_send->hash_handle = &hash_handle;
    xfer_send->hash_status = XFER_HASH_STATUS_IN_PROGRESS;
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [c] Cancel  "
                     "[p] Purge finished  [q] Close this buffer");
    WEE_CHECK_LINE_Y(4, "*** bob                      \"send.txt\" "
                     "(irc.libera) (CRC in progress)");
    WEE_CHECK_LINE_Y(5, "*** <<-- active              "
                     "[=========>          ]  50%   500 * / 1000 *  "
                     "(time left: unknown - 0 */s)");
    xfer_send->hash_handle = NULL;

    /*
     * Position greater than size (capped), received chat, no progress bar;
     * file sent with size 0 and done (100%).
     */
    xfer_recv->pos = 2000;
    xfer_chat->type = XFER_TYPE_CHAT_RECV;
    xfer_send->size = 0;
    xfer_send->pos = 0;
    xfer_send->status = XFER_STATUS_DONE;
    xfer_buffer_selected_line = 2;
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [c] Cancel  "
                     "[p] Purge finished  [q] Close this buffer");
    WEE_CHECK_LINE_Y(3, "    -->> waiting             "
                     "[===================>] 100%   1000 * / 1000 *  "
                     "(0 */s)");
    WEE_CHECK_LINE_Y(5, "    <<-- done                "
                     "[===================>] 100%   0 * / 0 *  (0 */s)");
    WEE_CHECK_LINE_Y(7, "*** -->> active              *");
    /* Hash status displayed if done or hashing, not if failed. */
    xfer_send->hash_handle = &hash_handle;
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(4, "    bob * (irc.libera) (CRC in progress)");
    xfer_send->status = XFER_STATUS_HASHING;
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(4, "    bob * (irc.libera) (CRC in progress)");
    xfer_send->status = XFER_STATUS_FAILED;
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(4, "    bob                      \"send.txt\" "
                     "(irc.libera)");
    xfer_send->hash_handle = NULL;

    /* Size 0 and not done: 0%. */
    WEE_CHECK_LINE_Y(5, "    <<-- failed              "
                     "[                    ]   0%   0 * / 0 *  (0 */s)");

    config_file_option_set (xfer_config_look_progress_bar_size, "0", 1);
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(3, "    -->> waiting             100%   1000 * / "
                     "1000 *  (0 */s)");

    /* Selected xfer ended: action remove. */
    xfer_buffer_selected_line = 1;
    xfer_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [r] Remove  "
                     "[p] Purge finished  [q] Close this buffer");
}

/*
 * Test functions:
 *   xfer_buffer_input_cb
 */

TEST(XferBuffer, InputCb)
{
    struct t_xfer *xfer1, *xfer2, *xfer3;

    xfer_buffer_open ();
    CHECK(xfer_buffer);

    /* xfers in buffer: xfer1 (line 0), xfer2 (line 1). */
    xfer2 = new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_ACTIVE,
                      "bob", "send.txt", 1000, 500);
    xfer1 = new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_WAITING,
                      "alice", "send.txt", 1000, 0);

    /* Unknown action: ignored. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "z"));
    LONGS_EQUAL(2, xfer_count);

    /* Accept a file sent: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "a"));
    LONGS_EQUAL(XFER_STATUS_WAITING, xfer1->status);

    /* Remove a xfer not ended: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "r"));
    LONGS_EQUAL(2, xfer_count);

    /* Cancel second xfer. */
    xfer_buffer_selected_line = 1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "c"));
    LONGS_EQUAL(XFER_STATUS_ABORTED, xfer2->status);

    /* Cancel a xfer already ended: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "c"));
    LONGS_EQUAL(XFER_STATUS_ABORTED, xfer2->status);

    /* Remove xfer ended (selected line moved to last xfer). */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "r"));
    LONGS_EQUAL(1, xfer_count);
    POINTERS_EQUAL(xfer1, xfer_list);
    LONGS_EQUAL(0, xfer_buffer_selected_line);

    /* Accept a file received but not waiting: nothing done. */
    xfer1->type = XFER_TYPE_FILE_RECV_ACTIVE;
    xfer1->status = XFER_STATUS_CONNECTING;
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "a"));
    LONGS_EQUAL(XFER_STATUS_CONNECTING, xfer1->status);

    /* Purge finished xfers: xfer1 removed, xfer3 kept. */
    xfer1->status = XFER_STATUS_DONE;
    xfer3 = new_xfer (XFER_TYPE_FILE_SEND_PASSIVE, XFER_STATUS_ACTIVE,
                      "carol", "send.txt", 1000, 0);
    LONGS_EQUAL(2, xfer_count);
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "p"));
    LONGS_EQUAL(1, xfer_count);
    POINTERS_EQUAL(xfer3, xfer_list);

    /* Purge without finished xfers: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "p"));
    LONGS_EQUAL(1, xfer_count);

    /* Close xfer buffer. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                xfer_buffer_input_cb (NULL, NULL, xfer_buffer, "q"));
    POINTERS_EQUAL(NULL, xfer_buffer);
}
