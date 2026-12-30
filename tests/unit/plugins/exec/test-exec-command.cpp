/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test exec commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/plugin.h"
#include "src/plugins/exec/exec.h"
#include "src/plugins/exec/exec-command.h"
#include "src/plugins/exec/exec-config.h"

extern struct t_exec_cmd *exec_command_search_running_id (const char *id);
extern int exec_command_parse_options (struct t_exec_cmd_options *cmd_options,
                                       int argc, char **argv, int start_arg,
                                       int set_command_index);
extern int exec_command_run (struct t_gui_buffer *buffer,
                             int argc, char **argv, char **argv_eol,
                             int start_arg);
}

#define WEE_PARSE(__rc, __args, __set_command_index)                    \
    LONGS_EQUAL(__rc, parse_options (__args, __set_command_index));

TEST_GROUP(ExecCommand)
{
    struct t_exec_cmd_options cmd_options;
    char **argv_options;
    struct t_gui_buffer *buffer_free;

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

    /*
     * Add a command, running if "running" is 1 (a signal hook is used as
     * process hook), finished otherwise.
     */

    struct t_exec_cmd *
    add_command (const char *command, const char *name, int running)
    {
        struct t_exec_cmd *ptr_exec_cmd;

        ptr_exec_cmd = exec_add ();
        if (!ptr_exec_cmd)
            return NULL;
        ptr_exec_cmd->command = strdup (command);
        if (name)
            ptr_exec_cmd->name = strdup (name);
        if (running)
        {
            ptr_exec_cmd->hook = hook_signal (NULL, "test_exec_command",
                                              &signal_cb, NULL, NULL);
            ptr_exec_cmd->pid = 123;
        }
        else
        {
            ptr_exec_cmd->end_time = ptr_exec_cmd->start_time;
        }
        return ptr_exec_cmd;
    }

    /*
     * Initialize command options with default values.
     */

    void
    init_options ()
    {
        memset (&cmd_options, 0, sizeof (cmd_options));
        cmd_options.command_index = -1;
        cmd_options.switch_to_buffer = 1;
        cmd_options.line_numbers = -1;
        cmd_options.flush = 1;
        cmd_options.color = EXEC_COLOR_AUTO;
        cmd_options.display_rc = 1;
    }

    /*
     * Free command options.
     */

    void
    free_options ()
    {
        free (cmd_options.pipe_command);
        cmd_options.pipe_command = NULL;
        free (cmd_options.hsignal);
        cmd_options.hsignal = NULL;
    }

    /*
     * Parse options in a string (arguments separated by spaces).
     *
     * Arguments are kept until next call (options can point to them).
     */

    int
    parse_options (const char *args, int set_command_index)
    {
        int argc;

        string_free_split (argv_options);
        argv_options = string_split (args, " ", NULL, 0, 0, &argc);
        return exec_command_parse_options (&cmd_options, argc, argv_options,
                                           0, set_command_index);
    }

    /*
     * Run an exec command with arguments.
     */

    int
    command_run (struct t_gui_buffer *buffer, const char *args)
    {
        char **argv, **argv_eol;
        int argc, rc;

        argv = string_split (args, " ", NULL, 0, 0, &argc);
        argv_eol = string_split (args, " ", NULL,
                                 WEECHAT_STRING_SPLIT_KEEP_EOL, 0, NULL);
        rc = exec_command_run (buffer, argc, argv, argv_eol, 0);
        string_free_split (argv);
        string_free_split (argv_eol);
        return rc;
    }

    void setup ()
    {
        /* Do not purge commands (no timer). */
        config_file_option_set (exec_config_command_purge_delay, "-1", 1);

        buffer_free = gui_buffer_new (NULL, "test_exec_free", NULL, NULL,
                                      NULL, NULL, NULL, NULL);
        CHECK(buffer_free);
        gui_buffer_set (buffer_free, "type", "free");

        init_options ();
        argv_options = NULL;

        record_start ();
    }

    void teardown ()
    {
        record_stop ();
        free_options ();
        string_free_split (argv_options);
        argv_options = NULL;
        exec_free_all ();
        gui_buffer_close (buffer_free);
        config_file_option_reset (exec_config_command_purge_delay, 1);
    }
};

/*
 * Test functions:
 *   exec_command_list
 */

TEST(ExecCommand, List)
{
    struct t_exec_cmd *ptr_exec_cmd;
    char str_start[64], str_end[64], str_msg[512];
    time_t start_time, end_time;

    run_cmd_quiet ("/exec");
    RECORD_CHECK_MSG("core.weechat", "", "No command is running", NULL);

    /* Running command, with a name. */
    ptr_exec_cmd = add_command ("sleep 1000", "test", 1);
    CHECK(ptr_exec_cmd);
    ptr_exec_cmd->start_time = time (NULL) - 125;

    /* Finished commands: elapsed time in seconds, minutes and hours. */
    start_time = 1000000000;
    ptr_exec_cmd = add_command ("ls", NULL, 0);
    CHECK(ptr_exec_cmd);
    ptr_exec_cmd->start_time = start_time;
    ptr_exec_cmd->end_time = start_time + 42;
    ptr_exec_cmd = add_command ("make", NULL, 0);
    CHECK(ptr_exec_cmd);
    ptr_exec_cmd->start_time = start_time;
    ptr_exec_cmd->end_time = start_time + 3599;
    ptr_exec_cmd = add_command ("sleep 2000", NULL, 0);
    CHECK(ptr_exec_cmd);
    ptr_exec_cmd->start_time = start_time;
    ptr_exec_cmd->end_time = start_time + 7325;

    record_start ();
    run_cmd_quiet ("/exec -list");
    RECORD_CHECK_MSG("core.weechat", "", "Commands:", NULL);
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  >> 0 \\(test\\): \"sleep 1000\" \\(pid: 123, "
        "started 2m0[56] ago\\)$");
    strftime (str_start, sizeof (str_start), "%Y-%m-%d %H:%M:%S",
              localtime (&start_time));
    end_time = start_time + 42;
    strftime (str_end, sizeof (str_end), "%Y-%m-%d %H:%M:%S",
              localtime (&end_time));
    snprintf (str_msg, sizeof (str_msg),
              "  [] 1: \"ls\" (%s -> %s, 42s)", str_start, str_end);
    RECORD_CHECK_MSG("core.weechat", "", str_msg, NULL);
    end_time = start_time + 3599;
    strftime (str_end, sizeof (str_end), "%Y-%m-%d %H:%M:%S",
              localtime (&end_time));
    snprintf (str_msg, sizeof (str_msg),
              "  [] 2: \"make\" (%s -> %s, 59m59)", str_start, str_end);
    RECORD_CHECK_MSG("core.weechat", "", str_msg, NULL);
    end_time = start_time + 7325;
    strftime (str_end, sizeof (str_end), "%Y-%m-%d %H:%M:%S",
              localtime (&end_time));
    snprintf (str_msg, sizeof (str_msg),
              "  [] 3: \"sleep 2000\" (%s -> %s, 2h02)", str_start, str_end);
    RECORD_CHECK_MSG("core.weechat", "", str_msg, NULL);
}

/*
 * Test functions:
 *   exec_command_search_running_id
 */

TEST(ExecCommand, SearchRunningId)
{
    struct t_exec_cmd *ptr_exec_cmd1, *ptr_exec_cmd2;

    ptr_exec_cmd1 = add_command ("sleep 1000", "running", 1);
    CHECK(ptr_exec_cmd1);
    ptr_exec_cmd2 = add_command ("ls", "finished", 0);
    CHECK(ptr_exec_cmd2);

    POINTERS_EQUAL(NULL, exec_command_search_running_id (NULL));
    RECORD_CHECK_NO_MSG();

    POINTERS_EQUAL(NULL, exec_command_search_running_id ("xxx"));
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "exec: command id \"xxx\" not found", NULL);

    POINTERS_EQUAL(NULL, exec_command_search_running_id ("finished"));
    POINTERS_EQUAL(NULL, exec_command_search_running_id ("1"));
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "exec: command with id \"1\" is not running anymore",
                     NULL);

    POINTERS_EQUAL(ptr_exec_cmd1, exec_command_search_running_id ("running"));
    POINTERS_EQUAL(ptr_exec_cmd1, exec_command_search_running_id ("0"));
}

/*
 * Test functions:
 *   exec_command_parse_options
 */

TEST(ExecCommand, ParseOptions)
{
    /* No options. */
    WEE_PARSE(1, "", 0);
    LONGS_EQUAL(-1, cmd_options.command_index);

    /* Command. */
    WEE_PARSE(0, "ls -l", 0);
    WEE_PARSE(1, "ls -l", 1);
    LONGS_EQUAL(0, cmd_options.command_index);
    WEE_PARSE(1, "-sh -bg ls -l", 1);
    LONGS_EQUAL(2, cmd_options.command_index);

    /* Boolean options. */
    init_options ();
    WEE_PARSE(1, "-sh -bg -stdin -cl -nosw -ln -noflush -norc -oerr", 0);
    LONGS_EQUAL(1, cmd_options.use_shell);
    LONGS_EQUAL(1, cmd_options.detached);
    LONGS_EQUAL(1, cmd_options.pipe_stdin);
    LONGS_EQUAL(1, cmd_options.new_buffer_clear);
    LONGS_EQUAL(0, cmd_options.switch_to_buffer);
    LONGS_EQUAL(1, cmd_options.line_numbers);
    LONGS_EQUAL(0, cmd_options.flush);
    LONGS_EQUAL(0, cmd_options.display_rc);
    LONGS_EQUAL(1, cmd_options.output_to_buffer_stderr);
    WEE_PARSE(1, "-nosh -nobg -nostdin -nocl -sw -noln -flush -rc", 0);
    LONGS_EQUAL(0, cmd_options.use_shell);
    LONGS_EQUAL(0, cmd_options.detached);
    LONGS_EQUAL(0, cmd_options.pipe_stdin);
    LONGS_EQUAL(0, cmd_options.new_buffer_clear);
    LONGS_EQUAL(1, cmd_options.switch_to_buffer);
    LONGS_EQUAL(0, cmd_options.line_numbers);
    LONGS_EQUAL(1, cmd_options.flush);
    LONGS_EQUAL(1, cmd_options.display_rc);

    /* Output: -o, -oc, -n, -nf, -l. */
    WEE_PARSE(1, "-o", 0);
    LONGS_EQUAL(1, cmd_options.output_to_buffer);
    LONGS_EQUAL(0, cmd_options.output_to_buffer_exec_cmd);
    LONGS_EQUAL(0, cmd_options.new_buffer);
    WEE_PARSE(1, "-oc", 0);
    LONGS_EQUAL(1, cmd_options.output_to_buffer);
    LONGS_EQUAL(1, cmd_options.output_to_buffer_exec_cmd);
    LONGS_EQUAL(0, cmd_options.new_buffer);
    WEE_PARSE(1, "-n", 0);
    LONGS_EQUAL(0, cmd_options.output_to_buffer);
    LONGS_EQUAL(0, cmd_options.output_to_buffer_exec_cmd);
    LONGS_EQUAL(1, cmd_options.new_buffer);
    WEE_PARSE(1, "-oc -nf", 0);
    LONGS_EQUAL(0, cmd_options.output_to_buffer);
    LONGS_EQUAL(0, cmd_options.output_to_buffer_exec_cmd);
    LONGS_EQUAL(2, cmd_options.new_buffer);
    WEE_PARSE(1, "-oc -l", 0);
    LONGS_EQUAL(0, cmd_options.output_to_buffer);
    LONGS_EQUAL(0, cmd_options.output_to_buffer_exec_cmd);
    LONGS_EQUAL(0, cmd_options.new_buffer);

    /* Option -buffer. */
    init_options ();
    WEE_PARSE(0, "-buffer", 0);
    WEE_PARSE(1, "-buffer core.weechat", 0);
    STRCMP_EQUAL("core.weechat", cmd_options.ptr_buffer_name);
    POINTERS_EQUAL(gui_buffers, cmd_options.ptr_buffer);
    LONGS_EQUAL(0, cmd_options.new_buffer);
    WEE_PARSE(1, "-buffer test_exec_unknown", 0);
    POINTERS_EQUAL(NULL, cmd_options.ptr_buffer);
    LONGS_EQUAL(1, cmd_options.new_buffer);
    /* Buffer with free content is not allowed. */
    WEE_PARSE(0, "-buffer core.test_exec_free", 0);

    /* Option -color. */
    WEE_PARSE(0, "-color", 0);
    WEE_PARSE(0, "-color xxx", 0);
    WEE_PARSE(1, "-color strip", 0);
    LONGS_EQUAL(EXEC_COLOR_STRIP, cmd_options.color);
    WEE_PARSE(1, "-color ansi", 0);
    LONGS_EQUAL(EXEC_COLOR_ANSI, cmd_options.color);

    /* Option -timeout. */
    WEE_PARSE(0, "-timeout", 0);
    WEE_PARSE(0, "-timeout abc", 0);
    WEE_PARSE(1, "-timeout 30", 0);
    LONGS_EQUAL(30, cmd_options.timeout);

    /* Option -name. */
    WEE_PARSE(0, "-name", 0);
    WEE_PARSE(1, "-name test ls", 1);
    LONGS_EQUAL(2, cmd_options.command_index);
    STRCMP_EQUAL("test", cmd_options.ptr_command_name);

    /* Option -hsignal. */
    WEE_PARSE(0, "-hsignal", 0);
    WEE_PARSE(1, "-hsignal test1 -hsignal test2", 0);
    STRCMP_EQUAL("test2", cmd_options.hsignal);

    /* Option -pipe. */
    WEE_PARSE(0, "-pipe", 0);
    WEE_PARSE(1, "-pipe /print", 0);
    STRCMP_EQUAL("/print", cmd_options.pipe_command);
    WEE_PARSE(1, "-pipe \"/print\"", 0);
    STRCMP_EQUAL("/print", cmd_options.pipe_command);
    WEE_PARSE(1, "-pipe \"/print  -buffer test [$line]\" ls", 1);
    STRCMP_EQUAL("/print  -buffer test [$line]", cmd_options.pipe_command);
    LONGS_EQUAL(6, cmd_options.command_index);
    /* Missing ending double quote. */
    WEE_PARSE(0, "-pipe \"/print test", 0);
    POINTERS_EQUAL(NULL, cmd_options.pipe_command);
}

/*
 * Test functions:
 *   exec_command_run
 */

TEST(ExecCommand, Run)
{
    struct t_exec_cmd *ptr_exec_cmd;
    struct t_gui_buffer *ptr_buffer;
    struct t_hashtable *ptr_options;
    int old_debug;

    /* Invalid default options. */
    config_file_option_set (exec_config_command_default_options,
                            "-color xxx", 1);
    LONGS_EQUAL(WEECHAT_RC_ERROR, command_run (gui_buffers, "ls"));
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "exec: invalid options in option "
                     "exec.command.default_options",
                     NULL);
    config_file_option_reset (exec_config_command_default_options, 1);

    /* Invalid options, missing command, incompatible options. */
    LONGS_EQUAL(WEECHAT_RC_ERROR, command_run (gui_buffers, "-color xxx ls"));
    LONGS_EQUAL(WEECHAT_RC_ERROR, command_run (gui_buffers, "-bg"));
    LONGS_EQUAL(WEECHAT_RC_ERROR, command_run (gui_buffers, "-bg -o ls"));
    LONGS_EQUAL(WEECHAT_RC_ERROR, command_run (gui_buffers, "-bg -n ls"));
    LONGS_EQUAL(WEECHAT_RC_ERROR,
                command_run (gui_buffers, "-buffer core.test_exec_free ls"));
    LONGS_EQUAL(WEECHAT_RC_ERROR,
                command_run (gui_buffers, "-pipe /print -color xxx ls"));
    LONGS_EQUAL(WEECHAT_RC_ERROR,
                command_run (gui_buffers, "-pipe /print -bg ls"));
    LONGS_EQUAL(WEECHAT_RC_ERROR,
                command_run (gui_buffers, "-pipe /print -hsignal test"));
    LONGS_EQUAL(0, exec_cmds_count);

    /* Output in a new buffer, with automatic name. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_run (gui_buffers,
                             "-n -name test -cl -nosw -noflush -color strip "
                             "-norc -stdin -timeout 10 true"));
    LONGS_EQUAL(1, exec_cmds_count);
    ptr_exec_cmd = exec_cmds;
    STRCMP_EQUAL("test", ptr_exec_cmd->name);
    STRCMP_EQUAL("true", ptr_exec_cmd->command);
    CHECK(ptr_exec_cmd->hook);
    ptr_options = HOOK_PROCESS(ptr_exec_cmd->hook, options);
    CHECK(ptr_exec_cmd->pid > 0);
    LONGS_EQUAL(0, ptr_exec_cmd->detached);
    STRCMP_EQUAL("exec.exec.test", ptr_exec_cmd->buffer_full_name);
    LONGS_EQUAL(0, ptr_exec_cmd->output_to_buffer);
    LONGS_EQUAL(1, ptr_exec_cmd->line_numbers);
    LONGS_EQUAL(EXEC_COLOR_STRIP, ptr_exec_cmd->color);
    LONGS_EQUAL(0, ptr_exec_cmd->display_rc);
    ptr_buffer = gui_buffer_search_by_full_name ("exec.exec.test");
    CHECK(ptr_buffer);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, ptr_buffer->type);
    LONGS_EQUAL(10000, HOOK_PROCESS(ptr_exec_cmd->hook, timeout));
    STRCMP_EQUAL("1", (const char *)hashtable_get (ptr_options, "stdin"));
    POINTERS_EQUAL(NULL,
                   hashtable_get (ptr_options, "buffer_flush"));

    /*
     * Output sent to a buffer of exec plugin: output displayed (not sent),
     * with default shell, debug message.
     */
    config_file_option_set (exec_config_command_shell, "", 1);
    old_debug = weechat_exec_plugin->debug;
    weechat_exec_plugin->debug = 1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_run (gui_buffers,
                             "-sh -oc -buffer exec.exec.test true ok"));
    weechat_exec_plugin->debug = old_debug;
    config_file_option_reset (exec_config_command_shell, 1);
    RECORD_CHECK_MSG("core.weechat", "",
                     "exec: executing command: \"sh -c 'true ok'\"", NULL);
    LONGS_EQUAL(2, exec_cmds_count);
    ptr_exec_cmd = last_exec_cmd;
    POINTERS_EQUAL(NULL, ptr_exec_cmd->name);
    STRCMP_EQUAL("true ok", ptr_exec_cmd->command);
    CHECK(ptr_exec_cmd->hook);
    ptr_options = HOOK_PROCESS(ptr_exec_cmd->hook, options);
    STRCMP_EQUAL("exec.exec.test", ptr_exec_cmd->buffer_full_name);
    LONGS_EQUAL(0, ptr_exec_cmd->output_to_buffer);
    LONGS_EQUAL(0, ptr_exec_cmd->output_to_buffer_exec_cmd);
    LONGS_EQUAL(1, ptr_exec_cmd->line_numbers);
    STRCMP_EQUAL("sh", HOOK_PROCESS(ptr_exec_cmd->hook, command));
    STRCMP_EQUAL("-c", (const char *)hashtable_get (ptr_options, "arg1"));
    STRCMP_EQUAL("true ok",
                 (const char *)hashtable_get (ptr_options, "arg2"));
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (ptr_options, "buffer_flush"));

    exec_free_all ();
    gui_buffer_close (ptr_buffer);
}

/*
 * Test functions:
 *   exec_command_exec
 */

TEST(ExecCommand, Exec)
{
    struct t_exec_cmd *ptr_exec_cmd1, *ptr_exec_cmd2, *ptr_exec_cmd3;

    ptr_exec_cmd1 = add_command ("sleep 1000", "running", 1);
    CHECK(ptr_exec_cmd1);
    ptr_exec_cmd2 = add_command ("ls", "finished1", 0);
    CHECK(ptr_exec_cmd2);
    ptr_exec_cmd3 = add_command ("ls", "finished2", 0);
    CHECK(ptr_exec_cmd3);

    /* Missing arguments. */
    run_cmd_quiet ("/exec -in");
    run_cmd_quiet ("/exec -in running");
    run_cmd_quiet ("/exec -inclose");
    run_cmd_quiet ("/exec -signal running");
    run_cmd_quiet ("/exec -kill");
    run_cmd_quiet ("/exec -set running stdin");
    run_cmd_quiet ("/exec -del");
    LONGS_EQUAL(7, record_count_messages ());
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Too few arguments for command \"/exec -in\" "
                     "(help on command: /help exec)",
                     NULL);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Too few arguments for command \"/exec -del\" "
                     "(help on command: /help exec)",
                     NULL);

    /* Commands not found or not running. */
    record_start ();
    run_cmd_quiet ("/exec -in xxx text");
    run_cmd_quiet ("/exec -inclose finished1");
    run_cmd_quiet ("/exec -signal xxx term");
    run_cmd_quiet ("/exec -kill finished1");
    run_cmd_quiet ("/exec -set xxx stdin text");
    LONGS_EQUAL(5, record_count_messages ());
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "exec: command id \"xxx\" not found", NULL);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "exec: command with id \"finished1\" is not running "
                     "anymore",
                     NULL);

    /* Running command (the hook is not a process: hook_set does nothing). */
    record_start ();
    run_cmd_quiet ("/exec -in running text");
    run_cmd_quiet ("/exec -inclose running");
    run_cmd_quiet ("/exec -inclose running text");
    run_cmd_quiet ("/exec -signal running term");
    run_cmd_quiet ("/exec -kill running");
    run_cmd_quiet ("/exec -killall");
    run_cmd_quiet ("/exec -set running stdin text");
    RECORD_CHECK_NO_MSG();
    LONGS_EQUAL(3, exec_cmds_count);

    /* Delete commands. */
    run_cmd_quiet ("/exec -del running finished1 xxx");
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "exec: command with id \"running\" is still running",
                     NULL);
    RECORD_CHECK_MSG("core.weechat", "", "Command \"finished1\" removed",
                     NULL);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "exec: command id \"xxx\" not found", NULL);
    LONGS_EQUAL(2, exec_cmds_count);
    POINTERS_EQUAL(ptr_exec_cmd3, ptr_exec_cmd1->next_cmd);

    run_cmd_quiet ("/exec -del -all");
    RECORD_CHECK_MSG("core.weechat", "", "1 command removed", NULL);
    LONGS_EQUAL(1, exec_cmds_count);
    POINTERS_EQUAL(ptr_exec_cmd1, exec_cmds);

    run_cmd_quiet ("/exec -del -all");
    RECORD_CHECK_MSG("core.weechat", "", "0 commands removed", NULL);
    LONGS_EQUAL(1, exec_cmds_count);

    /* Run a command: error (no command). */
    record_start ();
    run_cmd_quiet ("/exec -bg");
    LONGS_EQUAL(1, exec_cmds_count);
}
