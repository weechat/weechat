/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test exec functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/plugin.h"
#include "src/plugins/exec/exec.h"
#include "src/plugins/exec/exec-config.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-server.h"

extern int exec_timer_delete_cb (const void *pointer, void *data,
                                 int remaining_calls);
extern char *exec_decode_color (struct t_exec_cmd *exec_cmd,
                                struct t_gui_buffer *buffer,
                                const char *string);
extern void exec_display_line (struct t_exec_cmd *exec_cmd,
                               struct t_gui_buffer *buffer,
                               int out, const char *line);
extern void exec_concat_output (struct t_exec_cmd *exec_cmd,
                                struct t_gui_buffer *buffer,
                                int out, const char *text);
extern void exec_end_command (struct t_exec_cmd *exec_cmd, int return_code);
extern int exec_debug_dump_cb (const void *pointer, void *data,
                               const char *signal, const char *type_data,
                               void *signal_data);
}

#define TEST_EXEC_ANSI_RED "\x1B[31mred\x1B[0m text"

char test_exec_input[1024];
int test_exec_input_count = 0;
struct t_hashtable *test_exec_hsignal = NULL;

TEST_GROUP(Exec)
{
    struct t_gui_buffer *buffer, *buffer_free;
    struct t_exec_cmd *exec_cmd;

    /*
     * Callback for input on the test buffer: save the input.
     */

    static int
    input_cb (const void *pointer, void *data, struct t_gui_buffer *buffer,
              const char *input_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) buffer;

        test_exec_input_count++;
        snprintf (test_exec_input, sizeof (test_exec_input), "%s",
                  input_data);

        return WEECHAT_RC_OK;
    }

    /*
     * Callback for the hsignal sent at the end of a command: save the
     * hashtable.
     */

    static int
    hsignal_cb (const void *pointer, void *data, const char *signal,
                struct t_hashtable *hashtable)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;

        hashtable_free (test_exec_hsignal);
        test_exec_hsignal = hashtable_dup (hashtable);

        return WEECHAT_RC_OK;
    }

    /*
     * Return the message of the last line of a buffer.
     */

    const char *
    last_message (struct t_gui_buffer *ptr_buffer)
    {
        return (ptr_buffer->own_lines->last_line) ?
            ptr_buffer->own_lines->last_line->data->message : NULL;
    }

    void setup ()
    {
        /* Do not purge commands (no timer). */
        config_file_option_set (exec_config_command_purge_delay, "-1", 1);

        buffer = gui_buffer_new (NULL, "test_exec", &input_cb, NULL, NULL,
                                 NULL, NULL, NULL);
        CHECK(buffer);
        buffer_free = gui_buffer_new (NULL, "test_exec_free", NULL, NULL,
                                      NULL, NULL, NULL, NULL);
        CHECK(buffer_free);
        gui_buffer_set (buffer_free, "type", "free");

        exec_cmd = exec_add ();
        CHECK(exec_cmd);
        exec_cmd->command = strdup ("test_command");
        exec_cmd->buffer_full_name = strdup ("core.test_exec");
        exec_cmd->color = EXEC_COLOR_STRIP;

        test_exec_input[0] = '\0';
        test_exec_input_count = 0;
        test_exec_hsignal = NULL;

        record_start ();
    }

    void teardown ()
    {
        record_stop ();
        exec_free_all ();
        gui_buffer_close (buffer_free);
        gui_buffer_close (buffer);
        hashtable_free (test_exec_hsignal);
        test_exec_hsignal = NULL;
        config_file_option_reset (exec_config_command_purge_delay, 1);
    }
};

/*
 * Test functions:
 *   exec_search_color
 */

TEST(Exec, SearchColor)
{
    LONGS_EQUAL(-1, exec_search_color (NULL));
    LONGS_EQUAL(-1, exec_search_color (""));
    LONGS_EQUAL(-1, exec_search_color ("xxx"));
    LONGS_EQUAL(-1, exec_search_color ("ANSI"));

    LONGS_EQUAL(EXEC_COLOR_ANSI, exec_search_color ("ansi"));
    LONGS_EQUAL(EXEC_COLOR_AUTO, exec_search_color ("auto"));
    LONGS_EQUAL(EXEC_COLOR_IRC, exec_search_color ("irc"));
    LONGS_EQUAL(EXEC_COLOR_WEECHAT, exec_search_color ("weechat"));
    LONGS_EQUAL(EXEC_COLOR_STRIP, exec_search_color ("strip"));
}

/*
 * Test functions:
 *   exec_search_by_id
 *   exec_add
 *   exec_free
 *   exec_free_all
 */

TEST(Exec, AddSearchFree)
{
    struct t_exec_cmd *exec_cmd2, *exec_cmd3;

    POINTERS_EQUAL(exec_cmd, exec_cmds);
    POINTERS_EQUAL(exec_cmd, last_exec_cmd);
    LONGS_EQUAL(1, exec_cmds_count);
    LONGS_EQUAL(0, exec_cmd->number);
    LONGS_EQUAL(-1, exec_cmd->return_code);
    CHECK(exec_cmd->start_time > 0);

    exec_cmd2 = exec_add ();
    CHECK(exec_cmd2);
    exec_cmd2->name = strdup ("test");
    exec_cmd3 = exec_add ();
    CHECK(exec_cmd3);
    LONGS_EQUAL(1, exec_cmd2->number);
    LONGS_EQUAL(2, exec_cmd3->number);
    LONGS_EQUAL(3, exec_cmds_count);
    POINTERS_EQUAL(exec_cmd3, last_exec_cmd);

    POINTERS_EQUAL(NULL, exec_search_by_id (NULL));
    POINTERS_EQUAL(NULL, exec_search_by_id (""));
    POINTERS_EQUAL(NULL, exec_search_by_id ("3"));
    POINTERS_EQUAL(NULL, exec_search_by_id ("-1"));
    POINTERS_EQUAL(NULL, exec_search_by_id ("xxx"));
    POINTERS_EQUAL(exec_cmd, exec_search_by_id ("0"));
    POINTERS_EQUAL(exec_cmd2, exec_search_by_id ("1"));
    POINTERS_EQUAL(exec_cmd2, exec_search_by_id ("test"));
    POINTERS_EQUAL(exec_cmd3, exec_search_by_id ("2"));

    /* Free command in the middle of the list. */
    exec_free (NULL);
    exec_free (exec_cmd2);
    LONGS_EQUAL(2, exec_cmds_count);
    POINTERS_EQUAL(exec_cmd3, exec_cmd->next_cmd);
    POINTERS_EQUAL(exec_cmd, exec_cmd3->prev_cmd);
    POINTERS_EQUAL(NULL, exec_search_by_id ("test"));

    /* Free last command. */
    exec_free (exec_cmd3);
    LONGS_EQUAL(1, exec_cmds_count);
    POINTERS_EQUAL(exec_cmd, last_exec_cmd);
    POINTERS_EQUAL(NULL, exec_cmd->next_cmd);

    exec_free_all ();
    POINTERS_EQUAL(NULL, exec_cmds);
    POINTERS_EQUAL(NULL, last_exec_cmd);
    LONGS_EQUAL(0, exec_cmds_count);
    exec_cmd = NULL;
}

/*
 * Test functions:
 *   exec_timer_delete_cb
 */

TEST(Exec, TimerDeleteCb)
{
    struct t_exec_cmd exec_cmd_fake;

    LONGS_EQUAL(WEECHAT_RC_OK, exec_timer_delete_cb (NULL, NULL, 0));

    /* Command not in list: nothing is freed. */
    LONGS_EQUAL(WEECHAT_RC_OK, exec_timer_delete_cb (&exec_cmd_fake, NULL, 0));
    LONGS_EQUAL(1, exec_cmds_count);

    LONGS_EQUAL(WEECHAT_RC_OK, exec_timer_delete_cb (exec_cmd, NULL, 0));
    LONGS_EQUAL(0, exec_cmds_count);
    POINTERS_EQUAL(NULL, exec_cmds);
    exec_cmd = NULL;
}

/*
 * Test functions:
 *   exec_decode_color
 */

TEST(Exec, DecodeColor)
{
    struct t_irc_server *server;
    char *str, *str_weechat, *str_irc;

    POINTERS_EQUAL(NULL, exec_decode_color (exec_cmd, NULL, NULL));

    /* Colors kept as-is. */
    exec_cmd->color = EXEC_COLOR_ANSI;
    WEE_TEST_STR(TEST_EXEC_ANSI_RED,
                 exec_decode_color (exec_cmd, NULL, TEST_EXEC_ANSI_RED));

    /* Colors removed. */
    exec_cmd->color = EXEC_COLOR_STRIP;
    WEE_TEST_STR("red text",
                 exec_decode_color (exec_cmd, NULL, TEST_EXEC_ANSI_RED));

    /* Colors converted to WeeChat or IRC colors. */
    str_weechat = hook_modifier_exec (NULL, "color_decode_ansi", "1",
                                      TEST_EXEC_ANSI_RED);
    str_irc = hook_modifier_exec (NULL, "irc_color_decode_ansi", "1",
                                  TEST_EXEC_ANSI_RED);
    CHECK(str_weechat);
    CHECK(str_irc);
    CHECK(strcmp (str_weechat, str_irc) != 0);
    str = gui_color_decode (str_weechat, NULL);
    STRCMP_EQUAL("red text", str);
    free (str);
    STRCMP_EQUAL("\x03" "05red\x0F text", str_irc);

    exec_cmd->color = EXEC_COLOR_WEECHAT;
    WEE_TEST_STR(str_weechat,
                 exec_decode_color (exec_cmd, NULL, TEST_EXEC_ANSI_RED));
    exec_cmd->color = EXEC_COLOR_IRC;
    WEE_TEST_STR(str_irc,
                 exec_decode_color (exec_cmd, NULL, TEST_EXEC_ANSI_RED));

    /* IRC colors, buffer given to the IRC plugin. */
    WEE_TEST_STR(str_irc,
                 exec_decode_color (exec_cmd, buffer, TEST_EXEC_ANSI_RED));

    /* IRC colors, with the option "ansi_colors" of the server of the buffer. */
    server = irc_server_alloc ("test_exec_colors");
    CHECK(server);
    irc_server_create_buffer (server);
    CHECK(server->buffer);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANSI_COLORS],
                            "basic", 1);
    WEE_TEST_STR("A\x03" "08B",
                 exec_decode_color (exec_cmd, server->buffer,
                                    "A\x1B[38;5;208mB"));
    WEE_TEST_STR("A\x03" "53B",
                 exec_decode_color (exec_cmd, buffer,
                                    "A\x1B[38;5;208mB"));
    WEE_TEST_STR("A\x03" "53B",
                 exec_decode_color (exec_cmd, NULL,
                                    "A\x1B[38;5;208mB"));
    gui_buffer_close (server->buffer);
    irc_server_free (server);
    exec_cmd->color = EXEC_COLOR_STRIP;
    WEE_TEST_STR("red text",
                 exec_decode_color (exec_cmd, buffer, TEST_EXEC_ANSI_RED));

    /* Auto: IRC colors if output is sent to buffer or piped. */
    exec_cmd->color = EXEC_COLOR_AUTO;
    WEE_TEST_STR(str_weechat,
                 exec_decode_color (exec_cmd, NULL, TEST_EXEC_ANSI_RED));
    exec_cmd->output_to_buffer = 1;
    WEE_TEST_STR(str_irc,
                 exec_decode_color (exec_cmd, NULL, TEST_EXEC_ANSI_RED));
    WEE_TEST_STR(str_irc,
                 exec_decode_color (exec_cmd, buffer, TEST_EXEC_ANSI_RED));
    exec_cmd->output_to_buffer = 0;
    exec_cmd->pipe_command = strdup ("/print");
    WEE_TEST_STR(str_irc,
                 exec_decode_color (exec_cmd, NULL, TEST_EXEC_ANSI_RED));

    free (str_weechat);
    free (str_irc);
}

/*
 * Test functions:
 *   exec_display_line
 */

TEST(Exec, DisplayLine)
{
    exec_display_line (NULL, buffer, EXEC_STDOUT, "test");
    exec_display_line (exec_cmd, buffer, EXEC_STDOUT, NULL);
    LONGS_EQUAL(0, exec_cmd->output_line_nb);
    LONGS_EQUAL(0, record_count_messages ());

    /* Line displayed on buffer, with tags. */
    exec_display_line (exec_cmd, buffer, EXEC_STDOUT, TEST_EXEC_ANSI_RED);
    LONGS_EQUAL(1, exec_cmd->output_line_nb);
    RECORD_CHECK_MSG("core.test_exec", "", "red text",
                     "exec_stdout,exec_cmd_0");
    exec_cmd->name = strdup ("test");
    exec_display_line (exec_cmd, buffer, EXEC_STDERR, "error");
    RECORD_CHECK_MSG("core.test_exec", "", "error",
                     "exec_stderr,exec_cmd_test");

    /* Line numbers. */
    exec_cmd->line_numbers = 1;
    exec_display_line (exec_cmd, buffer, EXEC_STDOUT, "line");
    RECORD_CHECK_MSG("core.test_exec", "3", "line", NULL);

    /* Buffer with free content. */
    exec_display_line (exec_cmd, buffer_free, EXEC_STDOUT, "line");
    STRCMP_EQUAL("4. line", last_message (buffer_free));
    exec_cmd->line_numbers = 0;
    exec_display_line (exec_cmd, buffer_free, EXEC_STDOUT, "line5");
    STRCMP_EQUAL("line5", last_message (buffer_free));
    LONGS_EQUAL(1, buffer_free->own_lines->last_line->data->y);

    /* Output sent to buffer: buffer is required. */
    exec_cmd->output_line_nb = 0;
    exec_cmd->output_to_buffer = 1;
    exec_display_line (exec_cmd, NULL, EXEC_STDOUT, "test");
    LONGS_EQUAL(0, exec_cmd->output_line_nb);

    /* Output sent to buffer: stderr is not sent by default. */
    exec_display_line (exec_cmd, buffer, EXEC_STDERR, "error");
    LONGS_EQUAL(0, test_exec_input_count);

    /* Output sent to buffer (commands are not executed). */
    exec_display_line (exec_cmd, buffer, EXEC_STDOUT, "/test");
    LONGS_EQUAL(1, test_exec_input_count);
    STRCMP_EQUAL("/test", test_exec_input);

    /* Empty line: a space is sent. */
    exec_display_line (exec_cmd, buffer, EXEC_STDOUT, "");
    LONGS_EQUAL(2, test_exec_input_count);
    STRCMP_EQUAL(" ", test_exec_input);

    /* Output sent to buffer, with stderr and line numbers. */
    exec_cmd->output_to_buffer_stderr = 1;
    exec_cmd->line_numbers = 1;
    exec_display_line (exec_cmd, buffer, EXEC_STDERR, "error");
    LONGS_EQUAL(3, test_exec_input_count);
    STRCMP_EQUAL("3. error", test_exec_input);

    /* Output sent to buffer, commands executed. */
    exec_cmd->output_to_buffer_exec_cmd = 1;
    exec_cmd->line_numbers = 0;
    exec_display_line (exec_cmd, buffer, EXEC_STDOUT,
                       "/print -buffer core.test_exec executed");
    LONGS_EQUAL(3, test_exec_input_count);
    RECORD_CHECK_MSG("core.test_exec", "", "executed", NULL);

    /* Output piped to a command, with "$line" replaced by the line. */
    exec_cmd->output_to_buffer = 0;
    exec_cmd->pipe_command = strdup ("/print -buffer core.test_exec [$line]");
    exec_display_line (exec_cmd, NULL, EXEC_STDOUT, "piped");
    RECORD_CHECK_MSG("core.test_exec", "", "[piped]", NULL);

    /* Output piped to a command, line added at the end. */
    free (exec_cmd->pipe_command);
    exec_cmd->pipe_command = strdup ("/print -buffer core.test_exec piped:");
    exec_display_line (exec_cmd, NULL, EXEC_STDOUT, "line");
    RECORD_CHECK_MSG("core.test_exec", "", "piped: line", NULL);
}

/*
 * Test functions:
 *   exec_concat_output
 */

TEST(Exec, ConcatOutput)
{
    /* Incomplete line: kept in output. */
    exec_concat_output (exec_cmd, buffer, EXEC_STDOUT, "abc");
    LONGS_EQUAL(0, record_count_messages ());
    LONGS_EQUAL(3, exec_cmd->output_size[EXEC_STDOUT]);
    STRCMP_EQUAL("abc", exec_cmd->output[EXEC_STDOUT]);
    exec_concat_output (exec_cmd, buffer, EXEC_STDOUT, "def");
    LONGS_EQUAL(6, exec_cmd->output_size[EXEC_STDOUT]);
    STRCMP_EQUAL("abcdef", exec_cmd->output[EXEC_STDOUT]);

    /* End of line: output and text are displayed. */
    exec_concat_output (exec_cmd, buffer, EXEC_STDOUT, "ghi\nline2\r\nend");
    LONGS_EQUAL(2, record_count_messages ());
    RECORD_CHECK_MSG("core.test_exec", "", "abcdefghi",
                     "exec_stdout,exec_cmd_0");
    RECORD_CHECK_MSG("core.test_exec", "", "line2",
                     "exec_stdout,exec_cmd_0");
    LONGS_EQUAL(3, exec_cmd->output_size[EXEC_STDOUT]);
    STRCMP_EQUAL("end", exec_cmd->output[EXEC_STDOUT]);

    /* Empty lines, stderr. */
    record_start ();
    exec_concat_output (exec_cmd, buffer, EXEC_STDERR, "\n\r\nerr\n");
    LONGS_EQUAL(3, record_count_messages ());
    RECORD_CHECK_MSG("core.test_exec", "", "err",
                     "exec_stderr,exec_cmd_0");
    LONGS_EQUAL(0, exec_cmd->output_size[EXEC_STDERR]);
    POINTERS_EQUAL(NULL, exec_cmd->output[EXEC_STDERR]);
    STRCMP_EQUAL("end", exec_cmd->output[EXEC_STDOUT]);

    /* Output sent as hsignal: lines are not displayed. */
    record_start ();
    exec_cmd->hsignal = strdup ("test_exec");
    exec_concat_output (exec_cmd, buffer, EXEC_STDOUT, "\nline\n");
    LONGS_EQUAL(0, record_count_messages ());
    LONGS_EQUAL(9, exec_cmd->output_size[EXEC_STDOUT]);
    STRCMP_EQUAL("end\nline\n", exec_cmd->output[EXEC_STDOUT]);
}

/*
 * Test functions:
 *   exec_end_command
 */

TEST(Exec, EndCommand)
{
    struct t_hook *ptr_hook, *ptr_hook_timer;
    struct t_exec_cmd *exec_cmd2;

    /* Last lines displayed, return code displayed. */
    exec_cmd->display_rc = 1;
    exec_cmd->hook = (struct t_hook *)0x1;
    exec_cmd->pid = 123;
    exec_concat_output (exec_cmd, buffer, EXEC_STDOUT, "out");
    exec_concat_output (exec_cmd, buffer, EXEC_STDERR, "err");
    exec_end_command (exec_cmd, 3);
    RECORD_CHECK_MSG("core.test_exec", "", "out",
                     "exec_stdout,exec_cmd_0");
    RECORD_CHECK_MSG("core.test_exec", "", "err",
                     "exec_stderr,exec_cmd_0");
    RECORD_CHECK_MSG("core.test_exec", "",
                     "exec: end of command 0 (\"test_command\"), "
                     "return code: 3",
                     "exec_rc");
    POINTERS_EQUAL(NULL, exec_cmd->hook);
    LONGS_EQUAL(0, exec_cmd->pid);
    CHECK(exec_cmd->end_time > 0);
    LONGS_EQUAL(3, exec_cmd->return_code);
    POINTERS_EQUAL(NULL, exec_cmd->output[EXEC_STDOUT]);
    POINTERS_EQUAL(NULL, exec_cmd->output[EXEC_STDERR]);

    /* Unexpected end. */
    exec_end_command (exec_cmd, -1);
    RECORD_CHECK_MSG("core.test_exec", "",
                     "exec: unexpected end of command 0 (\"test_command\")",
                     "exec_rc");
    LONGS_EQUAL(-1, exec_cmd->return_code);

    /* Buffer with free content. */
    free (exec_cmd->buffer_full_name);
    exec_cmd->buffer_full_name = strdup ("core.test_exec_free");
    exec_end_command (exec_cmd, 0);
    STRCMP_EQUAL("exec: end of command 0 (\"test_command\"), return code: 0",
                 last_message (buffer_free));
    exec_end_command (exec_cmd, -1);
    STRCMP_EQUAL("exec: unexpected end of command 0 (\"test_command\")",
                 last_message (buffer_free));

    /* Return code not displayed if output is sent to buffer. */
    exec_cmd->output_to_buffer = 1;
    exec_end_command (exec_cmd, 1);
    STRCMP_EQUAL("exec: unexpected end of command 0 (\"test_command\")",
                 last_message (buffer_free));
    exec_cmd->output_to_buffer = 0;

    /* Output sent as hsignal. */
    ptr_hook = hook_hsignal (NULL, "test_exec", &hsignal_cb, NULL, NULL);
    CHECK(ptr_hook);
    exec_cmd->name = strdup ("test");
    exec_cmd->hsignal = strdup ("test_exec");
    exec_concat_output (exec_cmd, buffer, EXEC_STDOUT, "line1\nline2");
    exec_concat_output (exec_cmd, buffer, EXEC_STDERR, "error");
    record_start ();
    exec_end_command (exec_cmd, 2);
    LONGS_EQUAL(0, record_count_messages ());
    CHECK(test_exec_hsignal);
    STRCMP_EQUAL("test_command",
                 (const char *)hashtable_get (test_exec_hsignal, "command"));
    STRCMP_EQUAL("0",
                 (const char *)hashtable_get (test_exec_hsignal, "number"));
    STRCMP_EQUAL("test",
                 (const char *)hashtable_get (test_exec_hsignal, "name"));
    STRCMP_EQUAL("line1\nline2",
                 (const char *)hashtable_get (test_exec_hsignal, "out"));
    STRCMP_EQUAL("error",
                 (const char *)hashtable_get (test_exec_hsignal, "err"));
    STRCMP_EQUAL("2", (const char *)hashtable_get (test_exec_hsignal, "rc"));
    unhook (ptr_hook);

    /* Timer scheduled to remove the command. */
    config_file_option_set (exec_config_command_purge_delay, "60", 1);
    exec_cmd2 = exec_add ();
    CHECK(exec_cmd2);
    exec_cmd2->command = strdup ("test_command2");
    exec_end_command (exec_cmd2, 0);
    ptr_hook_timer = NULL;
    for (ptr_hook = weechat_hooks[HOOK_TYPE_TIMER]; ptr_hook;
         ptr_hook = ptr_hook->next_hook)
    {
        if (!ptr_hook->deleted
            && (HOOK_TIMER(ptr_hook, callback) == &exec_timer_delete_cb)
            && (ptr_hook->callback_pointer == exec_cmd2))
        {
            ptr_hook_timer = ptr_hook;
        }
    }
    CHECK(ptr_hook_timer);
    LONGS_EQUAL(60001, HOOK_TIMER(ptr_hook_timer, interval));
    LONGS_EQUAL(1, HOOK_TIMER(ptr_hook_timer, remaining_calls));
    unhook (ptr_hook_timer);
}

/*
 * Test functions:
 *   exec_process_cb
 */

TEST(Exec, ProcessCb)
{
    int old_debug;

    LONGS_EQUAL(WEECHAT_RC_ERROR,
                exec_process_cb (NULL, NULL, "test_command",
                                 WEECHAT_HOOK_PROCESS_RUNNING, "out", NULL));

    /* Command running: output is displayed (debug message displayed). */
    old_debug = weechat_exec_plugin->debug;
    weechat_exec_plugin->debug = 2;
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_process_cb (exec_cmd, NULL, "test_command",
                                 WEECHAT_HOOK_PROCESS_RUNNING,
                                 "line1\nli", "error\n"));
    weechat_exec_plugin->debug = old_debug;
    RECORD_CHECK_MSG("core.weechat", "",
                     "exec: process_cb: command=\"test_command\", rc=-1, "
                     "out: 8 bytes, err: 6 bytes",
                     NULL);
    RECORD_CHECK_MSG("core.test_exec", "", "line1",
                     "exec_stdout,exec_cmd_0");
    RECORD_CHECK_MSG("core.test_exec", "", "error",
                     "exec_stderr,exec_cmd_0");
    STRCMP_EQUAL("li", exec_cmd->output[EXEC_STDOUT]);
    LONGS_EQUAL(-1, exec_cmd->return_code);

    /* No output. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_process_cb (exec_cmd, NULL, "test_command",
                                 WEECHAT_HOOK_PROCESS_RUNNING, NULL, NULL));
    STRCMP_EQUAL("li", exec_cmd->output[EXEC_STDOUT]);

    /* End of command. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_process_cb (exec_cmd, NULL, "test_command", 0,
                                 "ne2", NULL));
    RECORD_CHECK_MSG("core.test_exec", "", "line2",
                     "exec_stdout,exec_cmd_0");
    LONGS_EQUAL(0, exec_cmd->return_code);
    POINTERS_EQUAL(NULL, exec_cmd->output[EXEC_STDOUT]);

    /* Error in process: unexpected end. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_process_cb (exec_cmd, NULL, "test_command",
                                 WEECHAT_HOOK_PROCESS_ERROR, NULL, NULL));
    LONGS_EQUAL(-1, exec_cmd->return_code);
}

/*
 * Test functions:
 *   exec_print_log
 *   exec_debug_dump_cb
 */

TEST(Exec, DebugDumpCb)
{
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_debug_dump_cb (NULL, NULL, "debug_dump",
                                    WEECHAT_HOOK_SIGNAL_STRING, NULL));
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_debug_dump_cb (NULL, NULL, "debug_dump",
                                    WEECHAT_HOOK_SIGNAL_STRING,
                                    (void *)"exec"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_debug_dump_cb (NULL, NULL, "debug_dump",
                                    WEECHAT_HOOK_SIGNAL_STRING,
                                    (void *)"irc"));
}
