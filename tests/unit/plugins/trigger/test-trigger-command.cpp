/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test trigger command functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-input.h"
#include "src/core/core-string.h"
#include "src/core/core-utf8.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/trigger/trigger.h"
#include "src/plugins/trigger/trigger-buffer.h"
#include "src/plugins/trigger/trigger-command.h"
#include "src/plugins/trigger/trigger-config.h"

extern char **trigger_buffer_filters;
extern char *trigger_command_escape_argument (const char *argument);
}

#define WEE_CHECK_ESCAPE_ARGUMENT(__result, __argument)                 \
    WEE_TEST_STR(__result, trigger_command_escape_argument (__argument));

#define WEE_CHECK_ESCAPE_ARGUMENT_SPLIT(__argument)                     \
    escaped = trigger_command_escape_argument (__argument);             \
    CHECK(escaped);                                                     \
    snprintf (command, sizeof (command), "\"%s\"", escaped);            \
    free (escaped);                                                     \
    argv = string_split_shell (command, &argc);                         \
    LONGS_EQUAL(1, argc);                                               \
    CHECK(argv);                                                        \
    STRCMP_EQUAL(__argument, argv[0]);                                  \
    string_free_split (argv);

#define WEE_CHECK_MSG_TRIGGER(__message)                                \
    RECORD_CHECK_MSG("core.weechat", "", __message, "no_trigger");

#define WEE_CHECK_MSG_ERROR(__message)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=", __message, "no_trigger");

#define WEE_CHECK_MSG_CMD_ERROR(__message)                              \
    RECORD_CHECK_MSG("core.weechat", "=!=", __message, NULL);

TEST_GROUP(TriggerCommand)
{
    struct t_gui_buffer *buffer = NULL;
    char *buffer_input = NULL;

    /* Save the text sent to the test buffer. */
    static int buffer_input_cb (const void *pointer, void *data,
                                struct t_gui_buffer *buffer,
                                const char *input_data)
    {
        char **ptr_input;

        (void) data;
        (void) buffer;

        ptr_input = (char **)pointer;
        free (*ptr_input);
        *ptr_input = strdup (input_data);
        return WEECHAT_RC_OK;
    }

    void setup ()
    {
        buffer = gui_buffer_new (NULL, "test_trigger",
                                 &buffer_input_cb, &buffer_input, NULL,
                                 NULL, NULL, NULL);
        CHECK(buffer);
        record_start ();
    }

    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /trigger del test_*");
        run_cmd_quiet ("/mute /unset trigger.look.enabled");
        gui_buffer_close (buffer);
        buffer = NULL;
        free (buffer_input);
        buffer_input = NULL;
    }

    /* Run a trigger command in the test buffer. */
    void cmd (const char *command)
    {
        input_data (buffer, command, NULL, 0, 0);
    }
};

/*
 * Test functions:
 *   trigger_command_escape_argument
 */

TEST(TriggerCommand, EscapeArgument)
{
    char *str, *escaped, command[1024], **argv;
    int argc;

    WEE_CHECK_ESCAPE_ARGUMENT(NULL, NULL);
    WEE_CHECK_ESCAPE_ARGUMENT("", "");
    WEE_CHECK_ESCAPE_ARGUMENT("test", "test");
    WEE_CHECK_ESCAPE_ARGUMENT("\\\"test\\\"", "\"test\"");
    WEE_CHECK_ESCAPE_ARGUMENT("\\\\", "\\");
    WEE_CHECK_ESCAPE_ARGUMENT("\\\\n", "\\n");
    WEE_CHECK_ESCAPE_ARGUMENT("\\\\\\\"", "\\\"");
    WEE_CHECK_ESCAPE_ARGUMENT("/\\\\\\\\\\\\\\\\/\\\\\\\\\\\\\\\\/tg_argv_eol1",
                              "/\\\\\\\\/\\\\\\\\/tg_argv_eol1");

    /* escaped argument must be split back to the original argument */
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("test");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("\"test\"");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("\\");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("\\n");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("\\\"");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("ab\\\\\\c");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("/\\\\\\\\/\\\\\\\\/tg_argv_eol1");
    WEE_CHECK_ESCAPE_ARGUMENT_SPLIT("${tg_message} \"test\" \\\" \\\\\"");
}

/*
 * Test functions:
 *   trigger_command_trigger (enable/disable/toggle all triggers)
 *   trigger_command_display_status
 */

TEST(TriggerCommand, EnableDisableAll)
{
    cmd ("/trigger disable");
    LONGS_EQUAL(0, trigger_enabled);
    WEE_CHECK_MSG_TRIGGER("Triggers disabled");

    cmd ("/trigger enable");
    LONGS_EQUAL(1, trigger_enabled);
    WEE_CHECK_MSG_TRIGGER("Triggers enabled");

    cmd ("/trigger toggle");
    LONGS_EQUAL(0, trigger_enabled);
    cmd ("/trigger toggle");
    LONGS_EQUAL(1, trigger_enabled);

    /* Restart requires a trigger name. */
    cmd ("/trigger restart");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger restart\" "
                            "(help on command: /help trigger)");
}

/*
 * Test functions:
 *   trigger_command_trigger (add/addoff/addreplace)
 */

TEST(TriggerCommand, Add)
{
    struct t_trigger *ptr_trigger;

    /* Missing arguments. */
    cmd ("/trigger add");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger add\" "
                            "(help on command: /help trigger)");
    cmd ("/trigger add test_1");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger add test_1\" "
                            "(help on command: /help trigger)");

    /* Invalid name, hook, regex, return code, post action. */
    cmd ("/trigger add -test signal");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"-test\"");
    cmd ("/trigger add test.1 signal");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"test.1\"");
    cmd ("/trigger add test_1 xxx");
    WEE_CHECK_MSG_ERROR("trigger: invalid hook type: \"xxx\"");
    cmd ("/trigger add test_1 signal \"test\" \"\" \"abc\"");
    WEE_CHECK_MSG_ERROR("trigger: invalid format for regular "
                        "expression: \"abc\"");
    cmd ("/trigger add test_1 signal \"test\" \"\" \"/a(b/c\"");
    WEE_CHECK_MSG_ERROR("trigger: invalid regular expression "
                        "(compilation failed): \"/a(b/c\"");
    cmd ("/trigger add test_1 signal \"test\" \"\" \"\" \"\" \"xxx\"");
    WEE_CHECK_MSG_ERROR("trigger: invalid return code: \"xxx\"");
    cmd ("/trigger add test_1 signal \"test\" \"\" \"\" \"\" \"ok\" \"xxx\"");
    WEE_CHECK_MSG_ERROR("trigger: invalid post action: \"xxx\"");
    POINTERS_EQUAL(NULL, trigger_search ("test_1"));

    /* Add a trigger. */
    cmd ("/trigger add test_1 signal \"test_sig\" \"${tg_signal_data}\" "
         "\"/a/b/\" \"/print test\" \"ok_eat\" \"disable\"");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" created");
    ptr_trigger = trigger_search ("test_1");
    CHECK(ptr_trigger);
    LONGS_EQUAL(1, CONFIG_BOOLEAN(ptr_trigger->options[TRIGGER_OPTION_ENABLED]));
    LONGS_EQUAL(TRIGGER_HOOK_SIGNAL,
                CONFIG_ENUM(ptr_trigger->options[TRIGGER_OPTION_HOOK]));
    STRCMP_EQUAL("test_sig",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS]));
    STRCMP_EQUAL("${tg_signal_data}",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_CONDITIONS]));
    STRCMP_EQUAL("/a/b/",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_REGEX]));
    STRCMP_EQUAL("/print test",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_COMMAND]));
    LONGS_EQUAL(TRIGGER_RC_OK_EAT,
                CONFIG_ENUM(ptr_trigger->options[TRIGGER_OPTION_RETURN_CODE]));
    LONGS_EQUAL(TRIGGER_POST_ACTION_DISABLE,
                CONFIG_ENUM(ptr_trigger->options[TRIGGER_OPTION_POST_ACTION]));

    /* Trigger already existing. */
    cmd ("/trigger add test_1 signal \"test2\"");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_1\" already exists (choose "
                        "another name or use option \"addreplace\" to "
                        "overwrite it)");
    STRCMP_EQUAL("test_sig",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS]));

    /* Replace a running trigger: error. */
    ptr_trigger->hook_running = 1;
    cmd ("/trigger addreplace test_1 signal \"test2\"");
    WEE_CHECK_MSG_ERROR("trigger: action \"addreplace\" cannot be executed "
                        "on trigger \"test_1\" because it is currently "
                        "running");
    ptr_trigger->hook_running = 0;
    POINTERS_EQUAL(ptr_trigger, trigger_search ("test_1"));

    /* Replace the trigger. */
    cmd ("/trigger addreplace test_1 signal \"test2\"");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" created");
    ptr_trigger = trigger_search ("test_1");
    CHECK(ptr_trigger);
    STRCMP_EQUAL("test2",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS]));
    STRCMP_EQUAL("",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_COMMAND]));

    /* Add a disabled trigger. */
    cmd ("/trigger addoff test_2 timer \"60000\"");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_2\" created");
    ptr_trigger = trigger_search ("test_2");
    CHECK(ptr_trigger);
    LONGS_EQUAL(0, CONFIG_BOOLEAN(ptr_trigger->options[TRIGGER_OPTION_ENABLED]));
    LONGS_EQUAL(0, ptr_trigger->hooks_count);
}

/*
 * Test functions:
 *   trigger_command_trigger (addinput/input/output/recreate)
 *   trigger_command_build_string
 */

TEST(TriggerCommand, Input)
{
    /* Add trigger command in input. */
    cmd ("/trigger addinput xxx");
    WEE_CHECK_MSG_ERROR("trigger: invalid hook type: \"xxx\"");
    STRCMP_EQUAL("", buffer->input_buffer);

    cmd ("/trigger addinput");
    STRCMP_EQUAL("/trigger add name signal \"xxx\" \"${...}\" \"/abc/def\" "
                 "\"/cmd\" \"ok\"",
                 buffer->input_buffer);
    LONGS_EQUAL(13, buffer->input_buffer_pos);

    cmd ("/trigger addinput modifier");
    STRCMP_EQUAL("/trigger add name modifier \"xxx\" \"${...}\" \"/abc/def\" "
                 "\"/cmd\"",
                 buffer->input_buffer);

    /* Missing argument, trigger not found. */
    cmd ("/trigger input");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger input\" "
                            "(help on command: /help trigger)");
    cmd ("/trigger input test_xxx");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_xxx\" not found");

    run_cmd_quiet ("/mute /trigger add test_1 signal \"test\" "
                   "\"${tg_signal_data} == \\\"a\\\\b\\\"\" \"\" "
                   "\"/print test\" \"ok_eat\" \"delete\"");
    run_cmd_quiet ("/mute /trigger add test_2 modifier \"test\" \"\" "
                   "\"/a/b/\" \"\" \"ok_eat\"");
    CHECK(trigger_search ("test_1"));
    CHECK(trigger_search ("test_2"));

    /* Command to create the trigger in input. */
    cmd ("/trigger input test_1");
    STRCMP_EQUAL("/trigger add test_1 signal \"test\" "
                 "\"${tg_signal_data} == \\\"a\\\\b\\\"\" \"\" "
                 "\"/print test\" \"ok_eat\" \"delete\"",
                 buffer->input_buffer);
    LONGS_EQUAL(utf8_strlen (buffer->input_buffer),
                buffer->input_buffer_pos);

    /* No return code for a modifier. */
    cmd ("/trigger input test_2");
    STRCMP_EQUAL("/trigger add test_2 modifier \"test\" \"\" \"/a/b/\" \"\" "
                 "\"\" \"none\"",
                 buffer->input_buffer);

    /* Command to recreate the trigger in input. */
    cmd ("/trigger recreate test_1");
    STRCMP_EQUAL("/trigger addreplace test_1 signal \"test\" "
                 "\"${tg_signal_data} == \\\"a\\\\b\\\"\" \"\" "
                 "\"/print test\" \"ok_eat\" \"delete\"",
                 buffer->input_buffer);

    /* Command to create the trigger sent to the buffer (as text). */
    cmd ("/trigger output test_1");
    STRCMP_EQUAL("//trigger add test_1 signal \"test\" "
                 "\"${tg_signal_data} == \\\"a\\\\b\\\"\" \"\" "
                 "\"/print test\" \"ok_eat\" \"delete\"",
                 buffer_input);

    /* The command recreates the same trigger. */
    run_cmd_quiet ("/mute /trigger del test_1");
    POINTERS_EQUAL(NULL, trigger_search ("test_1"));
    run_cmd_quiet (buffer_input + 1);
    CHECK(trigger_search ("test_1"));
    STRCMP_EQUAL("${tg_signal_data} == \"a\\b\"",
                 CONFIG_STRING(trigger_search ("test_1")->options[TRIGGER_OPTION_CONDITIONS]));
}

/*
 * Test functions:
 *   trigger_command_trigger (set/rename/copy)
 *   trigger_command_rename
 */

TEST(TriggerCommand, SetRenameCopy)
{
    struct t_trigger *ptr_trigger;

    run_cmd_quiet ("/mute /trigger add test_1 signal \"test\"");
    run_cmd_quiet ("/mute /trigger add test_2 signal \"test\"");
    ptr_trigger = trigger_search ("test_1");
    CHECK(ptr_trigger);

    /* Set option. */
    cmd ("/trigger set test_1 command");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger set test_1 command\" "
                            "(help on command: /help trigger)");
    cmd ("/trigger set test_xxx command /print test");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_xxx\" not found");
    cmd ("/trigger set test_1 xxx test");
    WEE_CHECK_MSG_ERROR("trigger: trigger option \"xxx\" not found");
    cmd ("/trigger set test_1 command \"/print a b\"");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" updated");
    STRCMP_EQUAL("/print a b",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_COMMAND]));
    cmd ("/trigger set test_1 arguments test1;test2");
    STRCMP_EQUAL("test1;test2",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS]));
    LONGS_EQUAL(1, ptr_trigger->hooks_count);

    /* Rename with "set": invalid or existing name. */
    cmd ("/trigger set test_1 name test.3");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"test.3\"");
    cmd ("/trigger set test_1 name \"test 3\"");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"test 3\"");
    cmd ("/trigger set test_1 name test_2");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_2\" already exists");
    POINTERS_EQUAL(ptr_trigger, trigger_search ("test_1"));

    /* Rename with "set". */
    cmd ("/trigger set test_1 name \"test_3\"");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" renamed to \"test_3\"");
    POINTERS_EQUAL(NULL, trigger_search ("test_1"));
    POINTERS_EQUAL(ptr_trigger, trigger_search ("test_3"));
    STRCMP_EQUAL("/print a b",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_COMMAND]));

    /* Rename. */
    cmd ("/trigger rename test_3");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger rename test_3\" "
                            "(help on command: /help trigger)");
    cmd ("/trigger rename test_xxx test_4");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_xxx\" not found");
    cmd ("/trigger rename test_3 \"test 4\"");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"test 4\"");
    cmd ("/trigger rename test_3 test_4 test_5");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"test_4 test_5\"");
    POINTERS_EQUAL(ptr_trigger, trigger_search ("test_3"));
    cmd ("/trigger rename test_3 test_4");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_3\" renamed to \"test_4\"");
    POINTERS_EQUAL(ptr_trigger, trigger_search ("test_4"));

    /* Set and rename a running trigger: error. */
    ptr_trigger->hook_running = 1;
    cmd ("/trigger set test_4 command /print x");
    WEE_CHECK_MSG_ERROR("trigger: action \"set\" cannot be executed on "
                        "trigger \"test_4\" because it is currently running");
    cmd ("/trigger rename test_4 test_5");
    WEE_CHECK_MSG_ERROR("trigger: action \"rename\" cannot be executed on "
                        "trigger \"test_4\" because it is currently running");
    ptr_trigger->hook_running = 0;
    STRCMP_EQUAL("/print a b",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_COMMAND]));
    POINTERS_EQUAL(ptr_trigger, trigger_search ("test_4"));

    /* Copy. */
    cmd ("/trigger copy test_4");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger copy test_4\" "
                            "(help on command: /help trigger)");
    cmd ("/trigger copy test_xxx test_5");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_xxx\" not found");
    cmd ("/trigger copy test_4 test.5");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"test.5\"");
    cmd ("/trigger copy test_4 test_2");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_2\" already exists");
    cmd ("/trigger copy test_4 \"test 5\"");
    WEE_CHECK_MSG_ERROR("trigger: invalid trigger name: \"test 5\"");
    cmd ("/trigger copy test_4 \"test_5\"");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_4\" copied to \"test_5\"");
    CHECK(trigger_search ("test_4"));
    ptr_trigger = trigger_search ("test_5");
    CHECK(ptr_trigger);
    STRCMP_EQUAL("/print a b",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_COMMAND]));
    STRCMP_EQUAL("test1;test2",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS]));
    LONGS_EQUAL(1, ptr_trigger->hooks_count);
}

/*
 * Test functions:
 *   trigger_command_trigger (enable/disable/toggle/restart/del)
 *   trigger_command_set_enabled
 *   trigger_command_error_running
 */

TEST(TriggerCommand, EnableDisableDel)
{
    struct t_trigger *ptr_trigger1, *ptr_trigger2;

    run_cmd_quiet ("/mute /trigger add test_1 signal \"test\"");
    run_cmd_quiet ("/mute /trigger addoff test_2 signal \"test\"");
    ptr_trigger1 = trigger_search ("test_1");
    ptr_trigger2 = trigger_search ("test_2");
    CHECK(ptr_trigger1);
    CHECK(ptr_trigger2);

    cmd ("/trigger disable test_1 test_xxx");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" disabled");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(ptr_trigger1->options[TRIGGER_OPTION_ENABLED]));
    LONGS_EQUAL(0, ptr_trigger1->hooks_count);

    cmd ("/trigger enable test_*");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" enabled");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_2\" enabled");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(ptr_trigger1->options[TRIGGER_OPTION_ENABLED]));
    LONGS_EQUAL(1, CONFIG_BOOLEAN(ptr_trigger2->options[TRIGGER_OPTION_ENABLED]));

    cmd ("/trigger toggle test_2");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_2\" disabled");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(ptr_trigger2->options[TRIGGER_OPTION_ENABLED]));

    /* Restart: only an enabled trigger. */
    cmd ("/trigger restart test_1");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" restarted");
    LONGS_EQUAL(1, ptr_trigger1->hooks_count);
    cmd ("/trigger restart test_2");
    WEE_CHECK_MSG_ERROR("trigger: a disabled trigger cannot be restarted");

    /* Running trigger: error. */
    ptr_trigger1->hook_running = 1;
    cmd ("/trigger disable test_1");
    WEE_CHECK_MSG_ERROR("trigger: action \"disable\" cannot be executed on "
                        "trigger \"test_1\" because it is currently running");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(ptr_trigger1->options[TRIGGER_OPTION_ENABLED]));
    cmd ("/trigger del test_1");
    WEE_CHECK_MSG_ERROR("trigger: action \"del\" cannot be executed on "
                        "trigger \"test_1\" because it is currently running");
    POINTERS_EQUAL(ptr_trigger1, trigger_search ("test_1"));
    ptr_trigger1->hook_running = 0;

    /* Delete triggers. */
    cmd ("/trigger del");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger del\" "
                            "(help on command: /help trigger)");
    cmd ("/trigger del test_xxx test_*");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_1\" removed");
    WEE_CHECK_MSG_TRIGGER("Trigger \"test_2\" removed");
    POINTERS_EQUAL(NULL, trigger_search ("test_1"));
    POINTERS_EQUAL(NULL, trigger_search ("test_2"));
}

/*
 * Test functions:
 *   trigger_command_trigger (list/listfull/listdefault/show)
 *   trigger_command_list
 *   trigger_command_list_buffer
 *   trigger_command_list_default
 *   trigger_command_display_trigger
 *   trigger_command_display_trigger_internal
 */

TEST(TriggerCommand, List)
{
    run_cmd_quiet ("/mute /trigger add test_1 signal \"test\" "
                   "\"${tg_signal_data}\" \"/a/b/ /c/d/var\" "
                   "\"/print a;/print b\" \"ok_eat\" \"disable\"");
    run_cmd_quiet ("/mute /trigger addoff test_2 modifier \"test\"");

    /* List of triggers. */
    cmd ("/trigger");
    WEE_CHECK_MSG_TRIGGER("Triggers enabled");
    WEE_CHECK_MSG_TRIGGER("List of triggers:");
    WEE_CHECK_MSG_TRIGGER("  test_1: signal(test) =? ~2 /2 => =1");
    WEE_CHECK_MSG_TRIGGER("  test_2: modifier(test)");
    record_start ();
    cmd ("/trigger list -xxx");
    WEE_CHECK_MSG_TRIGGER("  test_1: signal(test) =? ~2 /2 => =1");

    /* Full list of triggers. */
    record_start ();
    cmd ("/trigger listfull");
    WEE_CHECK_MSG_TRIGGER("  test_1: signal(test)");
    WEE_CHECK_MSG_TRIGGER("          =? \"${tg_signal_data}\"");
    WEE_CHECK_MSG_TRIGGER("          ~1 \"a\" --> \"b\"");
    WEE_CHECK_MSG_TRIGGER("          ~2 \"c\" --> \"d\" (var)");
    WEE_CHECK_MSG_TRIGGER("          /1 \"/print a\"");
    WEE_CHECK_MSG_TRIGGER("          /2 \"/print b\"");
    WEE_CHECK_MSG_TRIGGER("          => ok_eat");
    WEE_CHECK_MSG_TRIGGER("          =1 disable");

    /* Detailed info on a trigger. */
    record_start ();
    cmd ("/trigger show");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger show\" "
                            "(help on command: /help trigger)");
    cmd ("/trigger show test_xxx");
    WEE_CHECK_MSG_ERROR("trigger: trigger \"test_xxx\" not found");
    cmd ("/trigger show test_1");
    WEE_CHECK_MSG_TRIGGER("Trigger:");
    WEE_CHECK_MSG_TRIGGER("  test_1: signal(test)");
    WEE_CHECK_MSG_TRIGGER("          hooks: 1");
    WEE_CHECK_MSG_TRIGGER("          callback: 0");
    WEE_CHECK_MSG_TRIGGER("          commands: 0");

    /* List of default triggers. */
    record_start ();
    cmd ("/trigger listdefault");
    WEE_CHECK_MSG_TRIGGER("List of default triggers:");
    WEE_CHECK_MSG_TRIGGER("  beep: print");
    RECORD_CHECK_MSG_REGEX("core.weechat", "^  cmd_pass: modifier\\(");

    /* List of enabled triggers in input. */
    run_cmd_quiet ("/mute /trigger set beep command /print beep");
    cmd ("/trigger list -i");
    STRCMP_EQUAL("Triggers enabled: beep (print, default, custom), "
                 "cmd_pass (modifier, default), "
                 "cmd_pass_register (modifier, default), "
                 "msg_auth (modifier, default), "
                 "server_pass (modifier, default), "
                 "test_1 (signal)",
                 buffer->input_buffer);
    LONGS_EQUAL(utf8_strlen (buffer->input_buffer),
                buffer->input_buffer_pos);
    cmd ("/trigger list -il");
    STRCMP_EQUAL("Triggers enabled: beep (print, default, custom), "
                 "cmd_pass (modifier, default), "
                 "cmd_pass_register (modifier, default), "
                 "msg_auth (modifier, default), "
                 "server_pass (modifier, default), "
                 "test_1 (signal)",
                 buffer->input_buffer);
    run_cmd_quiet ("/mute /trigger restore beep");

    /* List of enabled triggers sent to the buffer. */
    run_cmd_quiet ("/mute /trigger disable *");
    cmd ("/trigger list -o");
    STRCMP_EQUAL("No triggers enabled", buffer_input);
    run_cmd_quiet ("/mute /trigger enable test_1");
    cmd ("/trigger list -ol");
    STRCMP_EQUAL("Triggers enabled: test_1 (signal)", buffer_input);
    run_cmd_quiet ("/mute /trigger enable beep cmd_* msg_auth server_pass");
}

/*
 * Test functions:
 *   trigger_command_trigger (restore/default/monitor)
 */

TEST(TriggerCommand, RestoreDefault)
{
    struct t_trigger *ptr_trigger;
    struct t_gui_buffer *ptr_buffer;

    /* Restore a modified default trigger. */
    cmd ("/trigger restore");
    WEE_CHECK_MSG_CMD_ERROR("Error with command \"/trigger restore\" "
                            "(help on command: /help trigger)");
    run_cmd_quiet ("/mute /trigger set beep command /print beep");
    run_cmd_quiet ("/mute /trigger del cmd_pass");
    POINTERS_EQUAL(NULL, trigger_search ("cmd_pass"));
    cmd ("/trigger restore beep cmd_pass test_xxx");
    WEE_CHECK_MSG_TRIGGER("Trigger \"beep\" restored");
    WEE_CHECK_MSG_TRIGGER("Trigger \"cmd_pass\" restored");
    ptr_trigger = trigger_search ("beep");
    CHECK(ptr_trigger);
    STRCMP_EQUAL(trigger_config_default_list[0][TRIGGER_OPTION_COMMAND + 1],
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_COMMAND]));
    CHECK(trigger_search ("cmd_pass"));

    /* Restore a running trigger: error. */
    ptr_trigger->hook_running = 1;
    cmd ("/trigger restore beep");
    WEE_CHECK_MSG_ERROR("trigger: action \"beep\" cannot be executed on "
                        "trigger \"beep\" because it is currently running");
    POINTERS_EQUAL(ptr_trigger, trigger_search ("beep"));

    /* Restore default triggers: a running trigger is not deleted. */
    run_cmd_quiet ("/mute /trigger add test_1 signal \"test\"");
    cmd ("/trigger default");
    WEE_CHECK_MSG_ERROR("trigger: \"-yes\" argument is required for "
                        "restoring default triggers (security reason)");
    CHECK(trigger_search ("test_1"));
    cmd ("/trigger default -yes");
    WEE_CHECK_MSG_ERROR("trigger: action \"default\" cannot be executed on "
                        "trigger \"beep\" because it is currently running");
    POINTERS_EQUAL(NULL, trigger_search ("test_1"));
    POINTERS_EQUAL(NULL, trigger_search ("cmd_pass"));
    LONGS_EQUAL(1, triggers_count);
    ptr_trigger->hook_running = 0;

    /* No trigger defined. */
    run_cmd_quiet ("/mute /trigger del *");
    LONGS_EQUAL(0, triggers_count);
    cmd ("/trigger list");
    WEE_CHECK_MSG_TRIGGER("No trigger defined");

    /* Restore default triggers. */
    run_cmd_quiet ("/mute /trigger add test_1 signal \"test\"");
    cmd ("/trigger default -yes");
    WEE_CHECK_MSG_TRIGGER("Default triggers restored:");
    POINTERS_EQUAL(NULL, trigger_search ("test_1"));
    LONGS_EQUAL(5, triggers_count);

    /* Monitor buffer. */
    cmd ("/trigger monitor test_*");
    ptr_buffer = gui_buffer_search_by_full_name ("trigger.monitor");
    CHECK(ptr_buffer);
    CHECK(trigger_buffer_filters);
    STRCMP_EQUAL("test_*", trigger_buffer_filters[0]);
    gui_buffer_close (ptr_buffer);
}
