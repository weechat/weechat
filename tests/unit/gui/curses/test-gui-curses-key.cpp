/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test key functions (Curses interface) */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <string.h>
#include <unistd.h>
#include "src/core/weechat.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-utf8.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-cursor.h"
#include "src/gui/gui-input.h"
#include "src/gui/gui-key.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"

extern void gui_key_flush (int paste);
extern int gui_key_read_cb (const void *pointer, void *data, int fd);
}

#define WEE_KEY_FLUSH(__keys, __paste)                                  \
    test_gui_curses_key_add (__keys);                                   \
    gui_key_flush (__paste);

#define WEE_KEY_READ(__keys)                                            \
    test_gui_curses_key_read (__keys, -1);

/* Number of signals "key_pressed" received. */
int test_gui_curses_key_pressed_count = 0;

/*
 * Add keys (bytes of a string) to the keyboard buffer.
 */

void
test_gui_curses_key_add (const char *keys)
{
    int i;

    for (i = 0; keys[i]; i++)
    {
        gui_key_buffer_add ((unsigned char)keys[i]);
    }
}

/*
 * Write bytes on a pipe used as standard input, then call the callback
 * reading keyboard.
 *
 * If length is -1, the length of string is used; if keys is NULL, the
 * write end of the pipe is closed before reading (end of file).
 */

void
test_gui_curses_key_read (const char *keys, int length)
{
    int fd_pipe[2], old_stdin;

    if (pipe (fd_pipe) != 0)
    {
        FAIL("Unable to create pipe");
        return;
    }
    old_stdin = dup (STDIN_FILENO);
    dup2 (fd_pipe[0], STDIN_FILENO);
    if (keys)
    {
        if (write (fd_pipe[1], keys,
                   (length < 0) ? strlen (keys) : (size_t)length) < 0)
        {
            FAIL("Unable to write on pipe");
        }
    }
    close (fd_pipe[1]);

    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_read_cb (NULL, NULL, STDIN_FILENO));

    dup2 (old_stdin, STDIN_FILENO);
    close (old_stdin);
    close (fd_pipe[0]);
}

/*
 * Callback for signal "key_pressed": count signals received.
 */

int
test_gui_curses_key_pressed_cb (const void *pointer, void *data,
                                const char *signal, const char *type_data,
                                void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    test_gui_curses_key_pressed_count++;

    return WEECHAT_RC_OK;
}

TEST_GROUP(GuiCursesKey)
{
    struct t_gui_buffer *buffer = NULL;
    struct t_gui_buffer *old_buffer = NULL;

    void setup ()
    {
        buffer = gui_buffer_new_user ("test_curses_key",
                                      GUI_BUFFER_TYPE_FORMATTED);
        old_buffer = gui_current_window->buffer;
        gui_window_switch_to_buffer (gui_current_window, buffer, 1);
        gui_key_buffer_reset ();
        gui_key_combo[0] = '\0';
    }

    void teardown ()
    {
        gui_key_buffer_reset ();
        gui_key_combo[0] = '\0';
        gui_key_paste_pending = 0;
        gui_key_paste_complete = 0;
        gui_key_paste_bracketed = 0;
        gui_key_paste_bracketed_timer_remove ();
        gui_window_switch_to_buffer (gui_current_window, old_buffer, 1);
        gui_buffer_close (buffer);
        buffer = NULL;
    }
};

/*
 * Test functions:
 *   gui_key_flush
 */

TEST(GuiCursesKey, Flush)
{
    struct t_hook *ptr_hook;

    /* Empty buffer: nothing done. */
    gui_key_flush (0);
    STRCMP_EQUAL("", buffer->input_buffer);

    /* Paste pending or bracketed paste: keys are kept in buffer. */
    gui_key_paste_pending = 1;
    WEE_KEY_FLUSH("abc", 0);
    STRCMP_EQUAL("", buffer->input_buffer);
    LONGS_EQUAL(3, gui_key_buffer_size);
    gui_key_paste_pending = 0;
    gui_key_paste_bracketed = 1;
    gui_key_flush (0);
    STRCMP_EQUAL("", buffer->input_buffer);
    LONGS_EQUAL(3, gui_key_buffer_size);
    gui_key_paste_bracketed = 0;

    /* Text inserted, with a signal "key_pressed" for each key. */
    ptr_hook = hook_signal (NULL, "key_pressed",
                            &test_gui_curses_key_pressed_cb, NULL, NULL);
    test_gui_curses_key_pressed_count = 0;
    gui_key_flush (0);
    STRCMP_EQUAL("abc", buffer->input_buffer);
    LONGS_EQUAL(3, buffer->input_buffer_pos);
    LONGS_EQUAL(0, gui_key_buffer_size);
    LONGS_EQUAL(3, test_gui_curses_key_pressed_count);
    unhook (ptr_hook);

    /* Ctrl key: execute the command bound (ctrl-a: beginning of line). */
    WEE_KEY_FLUSH("\x01", 0);
    STRCMP_EQUAL("abc", buffer->input_buffer);
    LONGS_EQUAL(0, buffer->input_buffer_pos);

    /* Key 127 (backspace). */
    gui_input_move_end_of_line (buffer);
    WEE_KEY_FLUSH("\x7f", 0);
    STRCMP_EQUAL("ab", buffer->input_buffer);

    /* UTF-8 char received in two parts. */
    gui_input_delete_input (buffer);
    WEE_KEY_FLUSH("\xc3", 0);
    STRCMP_EQUAL("", buffer->input_buffer);
    LONGS_EQUAL(0, gui_key_buffer_size);
    WEE_KEY_FLUSH("\xa9", 0);
    STRCMP_EQUAL("é", buffer->input_buffer);

    /* Invalid UTF-8 char replaced by "?". */
    gui_input_delete_input (buffer);
    WEE_KEY_FLUSH("\xffz", 0);
    STRCMP_EQUAL("?z", buffer->input_buffer);

    /* Paste: "\r" replaced by "\n", control chars inserted. */
    gui_input_delete_input (buffer);
    WEE_KEY_FLUSH("a\rb\x01" "c", 1);
    STRCMP_EQUAL("a\nb\x01" "c", buffer->input_buffer);

    /* Undo after paste: whole pasted text removed at once. */
    gui_input_undo (buffer);
    STRCMP_EQUAL("", buffer->input_buffer);

    /* Cursor mode: text not inserted. */
    gui_cursor_mode = 1;
    WEE_KEY_FLUSH("x", 0);
    STRCMP_EQUAL("", buffer->input_buffer);
    gui_cursor_mode = 0;

    /* Local charset is not UTF-8: chars are converted. */
    local_utf8 = 0;
    WEE_KEY_FLUSH("xy", 0);
    STRCMP_EQUAL("xy", buffer->input_buffer);
    local_utf8 = 1;
    gui_input_delete_input (buffer);

    /* Incremental search in buffer lines. */
    gui_chat_printf (buffer, "test line");
    gui_input_search_text (buffer);
    WEE_KEY_FLUSH("line", 0);
    STRCMP_EQUAL("line", buffer->input_buffer);
    LONGS_EQUAL(1, buffer->text_search_found);
    WEE_KEY_FLUSH("Z", 0);
    LONGS_EQUAL(0, buffer->text_search_found);
    /* Longer text not found: search not done again. */
    config_file_option_set (config_look_search_text_not_found_alert,
                            "off", 1);
    WEE_KEY_FLUSH("Z", 0);
    STRCMP_EQUAL("lineZZ", buffer->input_buffer);
    LONGS_EQUAL(0, buffer->text_search_found);
    config_file_option_reset (config_look_search_text_not_found_alert, 1);
    gui_input_search_stop (buffer);
    gui_input_delete_input (buffer);
}

/*
 * Test functions:
 *   gui_key_read_cb
 */

TEST(GuiCursesKey, ReadCb)
{
    int old_quit;

    /* End of file on standard input (WeeChat already quitting). */
    old_quit = weechat_quit;
    weechat_quit = 1;
    test_gui_curses_key_read (NULL, 0);
    weechat_quit = old_quit;
    STRCMP_EQUAL("", buffer->input_buffer);

    /* Keys typed. */
    WEE_KEY_READ("abc");
    STRCMP_EQUAL("abc", buffer->input_buffer);
    LONGS_EQUAL(0, gui_key_buffer_size);
    gui_input_delete_input (buffer);

    /* Bracketed paste. */
    WEE_KEY_READ("\x1b[200~line1\rline2\x1b[201~");
    STRCMP_EQUAL("line1\nline2", buffer->input_buffer);
    LONGS_EQUAL(0, gui_key_paste_bracketed);
    LONGS_EQUAL(0, gui_key_buffer_size);
    gui_input_delete_input (buffer);

    /* Paste with confirmation, accepted with ctrl-y. */
    config_file_option_set (config_look_paste_max_lines, "1", 1);
    WEE_KEY_READ("line1\rline2\rline3");
    STRCMP_EQUAL("", buffer->input_buffer);
    LONGS_EQUAL(1, gui_key_paste_pending);
    WEE_KEY_READ("x");
    LONGS_EQUAL(1, gui_key_paste_pending);
    WEE_KEY_READ("\x19");
    LONGS_EQUAL(0, gui_key_paste_pending);
    STRCMP_EQUAL("line1\nline2\nline3x", buffer->input_buffer);
    gui_input_delete_input (buffer);

    /* Paste with confirmation, canceled with ctrl-n. */
    WEE_KEY_READ("line1\rline2\rline3");
    LONGS_EQUAL(1, gui_key_paste_pending);
    WEE_KEY_READ("\x0e");
    LONGS_EQUAL(0, gui_key_paste_pending);
    LONGS_EQUAL(0, gui_key_buffer_size);
    STRCMP_EQUAL("", buffer->input_buffer);

    /* Bracketed paste with confirmation: other keys ignored when complete. */
    WEE_KEY_READ("\x1b[200~line1\rline2\x1b[201~");
    LONGS_EQUAL(1, gui_key_paste_pending);
    LONGS_EQUAL(1, gui_key_paste_complete);
    WEE_KEY_READ("x");
    WEE_KEY_READ("\x19");
    LONGS_EQUAL(0, gui_key_paste_pending);
    STRCMP_EQUAL("line1\nline2", buffer->input_buffer);
    gui_input_delete_input (buffer);
    config_file_option_reset (config_look_paste_max_lines, 1);
}
