/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test history functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include "src/core/core-hook.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-history.h"
#include "src/plugins/plugin.h"
}

struct t_gui_buffer *history_buffer = NULL;

/* hook on signal "input_search" and number of signals received */
struct t_hook *history_hook_signal_search = NULL;
int history_count_signal_search = 0;

TEST_GROUP(GuiHistory)
{
    void setup ()
    {
        history_buffer = gui_buffer_new (NULL, "test_history",
                                         NULL, NULL, NULL,
                                         NULL, NULL, NULL);
    }

    void teardown ()
    {
        /* remove the hook here, so that it is removed if the test fails */
        unhook (history_hook_signal_search);
        history_hook_signal_search = NULL;

        gui_buffer_close (history_buffer);
        history_buffer = NULL;

        gui_history_global_free ();
    }
};

/*
 * Callback for signal "input_search": count signals received.
 */

int
test_history_signal_search_cb (const void *pointer, void *data,
                               const char *signal, const char *type_data,
                               void *signal_data)
{
    /* make C compiler happy */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    if (signal_data == history_buffer)
        history_count_signal_search++;

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_history_buffer_free (with an active search in history)
 */

TEST(GuiHistory, BufferFreeSearch)
{
    history_count_signal_search = 0;
    history_hook_signal_search = hook_signal (
        NULL, "input_search", &test_history_signal_search_cb, NULL, NULL);

    /* entry found in buffer history: search is reset and signal is sent */
    gui_history_buffer_add (history_buffer, "cmd1");
    gui_history_buffer_add (history_buffer, "cmd2");
    history_buffer->text_search_ptr_history = history_buffer->last_history;
    history_buffer->text_search_found = 1;
    gui_history_buffer_free (history_buffer);
    POINTERS_EQUAL(NULL, history_buffer->history);
    POINTERS_EQUAL(NULL, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(0, history_buffer->text_search_found);
    LONGS_EQUAL(1, history_count_signal_search);

    /* buffer is closing: search is reset but signal is not sent */
    gui_history_buffer_add (history_buffer, "cmd1");
    history_buffer->text_search_ptr_history = history_buffer->history;
    history_buffer->text_search_found = 1;
    history_buffer->closing = 1;
    gui_history_buffer_free (history_buffer);
    history_buffer->closing = 0;
    POINTERS_EQUAL(NULL, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(0, history_buffer->text_search_found);
    LONGS_EQUAL(1, history_count_signal_search);

    /* entry found in global history: search is not changed */
    gui_history_buffer_add (history_buffer, "cmd1");
    gui_history_global_add ("cmd1");
    history_buffer->text_search_ptr_history = gui_history;
    history_buffer->text_search_found = 1;
    gui_history_buffer_free (history_buffer);
    POINTERS_EQUAL(NULL, history_buffer->history);
    POINTERS_EQUAL(gui_history, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(1, history_buffer->text_search_found);
    LONGS_EQUAL(1, history_count_signal_search);
    history_buffer->text_search_ptr_history = NULL;
    history_buffer->text_search_found = 0;
}
