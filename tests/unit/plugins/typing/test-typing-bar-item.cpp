/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test typing bar items */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "src/core/core-hashtable.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/typing/typing-status.h"

extern char *typing_bar_item_typing (const void *pointer, void *data,
                                     struct t_gui_bar_item *item,
                                     struct t_gui_window *window,
                                     struct t_gui_buffer *buffer,
                                     struct t_hashtable *extra_info);
}

#define WEE_CHECK_BAR_ITEM(__content)                                   \
    str = typing_bar_item_typing (NULL, NULL, NULL, gui_windows,        \
                                  buffer, NULL);                        \
    STRCMP_EQUAL(__content, str);                                       \
    free (str);

TEST_GROUP(TypingBarItem)
{
    struct t_gui_buffer *buffer = NULL;

    void setup ()
    {
        buffer = gui_buffer_new (NULL, "test",
                                 NULL, NULL, NULL,
                                 NULL, NULL, NULL);
        CHECK(buffer);
    }

    void teardown ()
    {
        hashtable_remove (typing_status_nicks, buffer);
        gui_buffer_close (buffer);
        buffer = NULL;
        run_cmd_quiet ("/mute /unset -mask typing.look.*");
    }
};

/*
 * Test functions:
 *   typing_bar_item_nicks_map_cb
 *   typing_bar_item_typing
 */

TEST(TypingBarItem, Typing)
{
    struct t_typing_status *ptr_typing_status;
    char *str;

    CHECK(typing_status_nick_add (buffer, "alice",
                                  TYPING_STATUS_STATE_TYPING, time (NULL)));

    /* Typing disabled for nicks. */
    WEE_CHECK_BAR_ITEM(NULL);

    run_cmd_quiet ("/mute /set typing.look.enabled_nicks on");

    /* No nicks in buffer. */
    str = typing_bar_item_typing (NULL, NULL, NULL, gui_windows,
                                  gui_buffers, NULL);
    POINTERS_EQUAL(NULL, str);
    typing_status_nick_remove (buffer, "alice");
    WEE_CHECK_BAR_ITEM(NULL);

    /* One nick typing, then paused. */
    ptr_typing_status = typing_status_nick_add (
        buffer, "alice", TYPING_STATUS_STATE_TYPING, time (NULL));
    CHECK(ptr_typing_status);
    WEE_CHECK_BAR_ITEM("Typing: alice");
    ptr_typing_status->state = TYPING_STATUS_STATE_PAUSED;
    WEE_CHECK_BAR_ITEM("Typing: (alice)");

    /* Nick with another state: not displayed. */
    ptr_typing_status = typing_status_nick_add (
        buffer, "bob", TYPING_STATUS_STATE_CLEARED, time (NULL));
    CHECK(ptr_typing_status);
    WEE_CHECK_BAR_ITEM("Typing: (alice)");

    /* Two nicks. */
    ptr_typing_status->state = TYPING_STATUS_STATE_TYPING;
    str = typing_bar_item_typing (NULL, NULL, NULL, gui_windows, buffer,
                                  NULL);
    CHECK(str);
    CHECK((strcmp (str, "Typing: (alice), bob") == 0)
          || (strcmp (str, "Typing: bob, (alice)") == 0));
    free (str);

    /* Custom text, empty text (default text is used). */
    typing_status_nick_remove (buffer, "bob");
    run_cmd_quiet ("/mute /set typing.look.item_text \"Writing: \"");
    WEE_CHECK_BAR_ITEM("Writing: (alice)");
    run_cmd_quiet ("/mute /set typing.look.item_text \"\"");
    WEE_CHECK_BAR_ITEM("Typing: (alice)");

    /* Max length. */
    run_cmd_quiet ("/mute /set typing.look.item_max_length 10");
    WEE_CHECK_BAR_ITEM("Typing: (…");
}
