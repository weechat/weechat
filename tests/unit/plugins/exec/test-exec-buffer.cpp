/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test exec buffer functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-input.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-window.h"
#include "src/plugins/plugin.h"
#include "src/plugins/exec/exec.h"
#include "src/plugins/exec/exec-buffer.h"
#include "src/plugins/exec/exec-config.h"

extern int exec_buffer_input_cb (const void *pointer, void *data,
                                 struct t_gui_buffer *buffer,
                                 const char *input_data);
extern int exec_buffer_close_cb (const void *pointer, void *data,
                                 struct t_gui_buffer *buffer);
}

TEST_GROUP(ExecBuffer)
{
    /*
     * Callback for a signal, used as hook of running commands.
     */

    static int
    signal_cb (const void *pointer, void *data, const char *signal,
               const char *type_data, void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;
        (void) signal_data;

        return WEECHAT_RC_OK;
    }

    void setup ()
    {
        /* Do not purge commands (no timer). */
        config_file_option_set (exec_config_command_purge_delay, "-1", 1);
    }

    void teardown ()
    {
        exec_free_all ();
        config_file_option_reset (exec_config_command_purge_delay, 1);
    }
};

/*
 * Test functions:
 *   exec_buffer_new
 */

TEST(ExecBuffer, New)
{
    struct t_gui_buffer *ptr_buffer, *ptr_buffer2;

    /* New buffer with formatted content, no switch. */
    ptr_buffer = exec_buffer_new ("test", 0, 0, 0);
    CHECK(ptr_buffer);
    STRCMP_EQUAL("exec.test", ptr_buffer->full_name);
    POINTERS_EQUAL(weechat_exec_plugin, ptr_buffer->plugin);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, ptr_buffer->type);
    STRCMP_EQUAL("Executed commands", ptr_buffer->title);
    STRCMP_EQUAL("exec",
                 (const char *)hashtable_get (ptr_buffer->local_variables,
                                              "type"));
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (ptr_buffer->local_variables,
                                              "no_log"));
    LONGS_EQUAL(0, ptr_buffer->time_for_each_line);
    LONGS_EQUAL(0, ptr_buffer->input_get_unknown_commands);
    POINTERS_EQUAL(&exec_buffer_input_cb, ptr_buffer->input_callback);
    POINTERS_EQUAL(&exec_buffer_close_cb, ptr_buffer->close_callback);
    CHECK(gui_current_window->buffer != ptr_buffer);

    /* Existing buffer: lines kept (no clear). */
    gui_chat_printf (ptr_buffer, "line");
    LONGS_EQUAL(1, ptr_buffer->own_lines->lines_count);
    POINTERS_EQUAL(ptr_buffer, exec_buffer_new ("test", 0, 0, 0));
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, ptr_buffer->type);
    LONGS_EQUAL(1, ptr_buffer->own_lines->lines_count);

    /* Existing buffer: switch to free content, clear, switch to buffer. */
    POINTERS_EQUAL(ptr_buffer, exec_buffer_new ("test", 1, 1, 1));
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, ptr_buffer->type);
    LONGS_EQUAL(0, ptr_buffer->own_lines->lines_count);
    POINTERS_EQUAL(ptr_buffer, gui_current_window->buffer);

    /* Existing buffer: switch back to formatted content. */
    POINTERS_EQUAL(ptr_buffer, exec_buffer_new ("test", 0, 0, 0));
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, ptr_buffer->type);

    /* New buffer with free content. */
    ptr_buffer2 = exec_buffer_new ("test2", 1, 0, 0);
    CHECK(ptr_buffer2);
    CHECK(ptr_buffer2 != ptr_buffer);
    STRCMP_EQUAL("exec.test2", ptr_buffer2->full_name);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, ptr_buffer2->type);
    POINTERS_EQUAL(ptr_buffer, gui_current_window->buffer);

    gui_buffer_close (ptr_buffer2);
    gui_buffer_close (ptr_buffer);
}

/*
 * Test functions:
 *   exec_buffer_input_cb
 */

TEST(ExecBuffer, InputCb)
{
    struct t_gui_buffer *ptr_buffer;

    ptr_buffer = exec_buffer_new ("test", 0, 0, 0);
    CHECK(ptr_buffer);

    /* No arguments: nothing is done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_buffer_input_cb (NULL, NULL, ptr_buffer, ""));
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_buffer_input_cb (NULL, NULL, ptr_buffer, "   "));
    LONGS_EQUAL(0, exec_cmds_count);

    /* Command executed: error (no command). */
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_buffer_input_cb (NULL, NULL, ptr_buffer, " -bg  "));
    LONGS_EQUAL(0, exec_cmds_count);

    /* Command not allowed: not executed. */
    input_data (ptr_buffer, "/exec -bg true", "*,!exec", 0, 0);
    LONGS_EQUAL(0, exec_cmds_count);
    input_data (ptr_buffer, "-bg true", "*,!exec", 0, 0);
    LONGS_EQUAL(0, exec_cmds_count);

    /* Command allowed: executed. */
    input_data (ptr_buffer, "-bg true", "exec", 0, 0);
    LONGS_EQUAL(1, exec_cmds_count);
    STRCMP_EQUAL("true", exec_cmds->command);
    exec_free_all ();
    LONGS_EQUAL(0, exec_cmds_count);

    /* Close buffer. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_buffer_input_cb (NULL, NULL, ptr_buffer, "q"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name ("exec.test"));
}

/*
 * Test functions:
 *   exec_buffer_close_cb
 */

TEST(ExecBuffer, CloseCb)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_exec_cmd *ptr_exec_cmd1, *ptr_exec_cmd2, *ptr_exec_cmd3;

    ptr_buffer = exec_buffer_new ("test", 0, 0, 0);
    CHECK(ptr_buffer);

    /* Running command on the buffer (signal hook used as process hook). */
    ptr_exec_cmd1 = exec_add ();
    CHECK(ptr_exec_cmd1);
    ptr_exec_cmd1->buffer_full_name = strdup ("exec.test");
    ptr_exec_cmd1->hook = hook_signal (NULL, "test_exec_buffer",
                                       &signal_cb, NULL, NULL);

    /* Running command on another buffer. */
    ptr_exec_cmd2 = exec_add ();
    CHECK(ptr_exec_cmd2);
    ptr_exec_cmd2->buffer_full_name = strdup ("core.weechat");
    ptr_exec_cmd2->hook = hook_signal (NULL, "test_exec_buffer",
                                       &signal_cb, NULL, NULL);

    /* Finished command, without buffer. */
    ptr_exec_cmd3 = exec_add ();
    CHECK(ptr_exec_cmd3);

    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_buffer_close_cb (NULL, NULL, ptr_buffer));
    LONGS_EQUAL(3, exec_cmds_count);

    gui_buffer_close (ptr_buffer);
    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name ("exec.test"));
}

/*
 * Test functions:
 *   exec_buffer_set_callbacks
 */

TEST(ExecBuffer, SetCallbacks)
{
    struct t_gui_buffer *ptr_buffer, *ptr_buffer_core;

    ptr_buffer = exec_buffer_new ("test", 0, 0, 0);
    CHECK(ptr_buffer);
    ptr_buffer_core = gui_buffer_search_main ();
    CHECK(ptr_buffer_core);

    /* Callbacks lost (as after /upgrade). */
    gui_buffer_set_pointer (ptr_buffer, "input_callback", NULL);
    gui_buffer_set_pointer (ptr_buffer, "close_callback", NULL);
    POINTERS_EQUAL(NULL, ptr_buffer->input_callback);
    POINTERS_EQUAL(NULL, ptr_buffer->close_callback);

    exec_buffer_set_callbacks ();
    POINTERS_EQUAL(&exec_buffer_input_cb, ptr_buffer->input_callback);
    POINTERS_EQUAL(&exec_buffer_close_cb, ptr_buffer->close_callback);

    /* Buffers of other plugins are unchanged. */
    POINTERS_EQUAL(NULL, ptr_buffer_core->close_callback);
    CHECK(ptr_buffer_core->input_callback != &exec_buffer_input_cb);

    gui_buffer_close (ptr_buffer);
}
