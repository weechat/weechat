/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test trigger completion functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-completion.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/trigger/trigger.h"

#define TRIGGER_COMPLETION_CB(__name)                                   \
    extern int trigger_completion_##__name##_cb (                       \
        const void *pointer, void *data,                                \
        const char *completion_item,                                    \
        struct t_gui_buffer *buffer,                                    \
        struct t_gui_completion *completion)

TRIGGER_COMPLETION_CB(triggers);
TRIGGER_COMPLETION_CB(triggers_default);
TRIGGER_COMPLETION_CB(triggers_disabled);
TRIGGER_COMPLETION_CB(triggers_enabled);
TRIGGER_COMPLETION_CB(options);
TRIGGER_COMPLETION_CB(option_value);
TRIGGER_COMPLETION_CB(hooks);
TRIGGER_COMPLETION_CB(hooks_filter);
TRIGGER_COMPLETION_CB(hook_arguments);
TRIGGER_COMPLETION_CB(hook_conditions);
TRIGGER_COMPLETION_CB(hook_regex);
TRIGGER_COMPLETION_CB(hook_command);
TRIGGER_COMPLETION_CB(hook_rc);
TRIGGER_COMPLETION_CB(post_action);
TRIGGER_COMPLETION_CB(add_arguments);
}

/*
 * Check all words of a completion callback (separated by "|"), with the
 * command arguments and the word to complete.
 */
#define WEE_CHECK_COMPLETION(__words, __callback, __args, __base_word)  \
    str = run_completion (&trigger_completion_##__callback##_cb,        \
                          __args, __base_word);                         \
    STRCMP_EQUAL(__words, str);                                         \
    free (str);

typedef int (t_test_completion_cb) (const void *pointer, void *data,
                                    const char *completion_item,
                                    struct t_gui_buffer *buffer,
                                    struct t_gui_completion *completion);

TEST_GROUP(TriggerCompletion)
{
    /*
     * Run a completion callback and return all words of the completion
     * list, separated by "|".
     *
     * Note: result must be freed after use.
     */

    char *run_completion (t_test_completion_cb *callback, const char *args,
                          const char *base_word)
    {
        struct t_gui_completion *completion;
        char **words;
        int i, size;

        completion = gui_completion_new (NULL, gui_buffers);
        CHECK(completion);
        completion->base_word_pos = 1;
        completion->args = (args) ? strdup (args) : NULL;
        completion->base_word = (base_word) ? strdup (base_word) : NULL;
        LONGS_EQUAL(WEECHAT_RC_OK,
                    (*callback) (NULL, NULL, NULL, gui_buffers, completion));
        words = string_dyn_alloc (256);
        CHECK(words);
        size = arraylist_size (completion->list);
        for (i = 0; i < size; i++)
        {
            if (i > 0)
                string_dyn_concat (words, "|", -1);
            string_dyn_concat (
                words,
                ((struct t_gui_completion_word *)arraylist_get (
                    completion->list, i))->word,
                -1);
        }
        gui_completion_free (completion);
        return string_dyn_free (words, 0);
    }

    void setup ()
    {
        CHECK(trigger_new ("test_1", "on", "signal", "test", "${cond}",
                           "/a/b/", "/print test", "ok_eat", "none"));
        CHECK(trigger_new ("test_2", "off", "modifier", "test", "", "", "",
                           "", ""));
    }

    void teardown ()
    {
        run_cmd_quiet ("/mute /trigger del test_*");
    }
};

/*
 * Test functions:
 *   trigger_completion_triggers_cb
 *   trigger_completion_triggers_default_cb
 *   trigger_completion_triggers_disabled_cb
 *   trigger_completion_triggers_enabled_cb
 */

TEST(TriggerCompletion, Triggers)
{
    char *str;

    WEE_CHECK_COMPLETION("beep|cmd_pass|cmd_pass_register|msg_auth|"
                         "server_pass|test_1|test_2",
                         triggers, NULL, NULL);
    WEE_CHECK_COMPLETION("beep|cmd_pass|cmd_pass_register|msg_auth|"
                         "server_pass",
                         triggers_default, NULL, NULL);
    WEE_CHECK_COMPLETION("test_2", triggers_disabled, NULL, NULL);
    WEE_CHECK_COMPLETION("beep|cmd_pass|cmd_pass_register|msg_auth|"
                         "server_pass|test_1",
                         triggers_enabled, NULL, NULL);
}

/*
 * Test functions:
 *   trigger_completion_options_cb
 *   trigger_completion_option_value_cb
 */

TEST(TriggerCompletion, Options)
{
    char *str;

    WEE_CHECK_COMPLETION("arguments|command|conditions|enabled|hook|"
                         "post_action|regex|return_code",
                         options, NULL, NULL);

    /* Value of an option: "/trigger set <name> <option> <value>". */
    WEE_CHECK_COMPLETION("", option_value, NULL, NULL);
    WEE_CHECK_COMPLETION("", option_value, "", NULL);
    WEE_CHECK_COMPLETION("", option_value, "set test_1", NULL);
    WEE_CHECK_COMPLETION("", option_value, "set test_xxx command", NULL);
    WEE_CHECK_COMPLETION("", option_value, "set test_1 xxx", NULL);
    WEE_CHECK_COMPLETION("test_1", option_value, "set test_1 name", NULL);
    WEE_CHECK_COMPLETION("test_1", option_value, "set test_1 NAME ", NULL);
    WEE_CHECK_COMPLETION("on", option_value, "set test_1 enabled", NULL);
    WEE_CHECK_COMPLETION("signal", option_value, "set test_1 hook", NULL);
    WEE_CHECK_COMPLETION("${cond}", option_value,
                         "set test_1 conditions", NULL);
    WEE_CHECK_COMPLETION("/print test", option_value,
                         "set test_1 command", NULL);
    WEE_CHECK_COMPLETION("ok_eat", option_value,
                         "set test_1 return_code", NULL);
}

/*
 * Test functions:
 *   trigger_completion_hooks_cb
 *   trigger_completion_hooks_filter_cb
 */

TEST(TriggerCompletion, Hooks)
{
    char *str;

    WEE_CHECK_COMPLETION("signal|hsignal|modifier|line|print|command|"
                         "command_run|timer|config|focus|info|"
                         "info_hashtable",
                         hooks, NULL, NULL);
    WEE_CHECK_COMPLETION("@signal|@hsignal|@modifier|@line|@print|@command|"
                         "@command_run|@timer|@config|@focus|@info|"
                         "@info_hashtable",
                         hooks_filter, NULL, NULL);
}

/*
 * Test functions:
 *   trigger_completion_add_quoted_word
 *   trigger_completion_add_default_for_hook
 *   trigger_completion_hook_arguments_cb
 *   trigger_completion_hook_conditions_cb
 *   trigger_completion_hook_regex_cb
 *   trigger_completion_hook_command_cb
 *   trigger_completion_hook_rc_cb
 *   trigger_completion_post_action_cb
 */

TEST(TriggerCompletion, HookDefaults)
{
    char *str;

    /* Arguments, depending on hook type. */
    WEE_CHECK_COMPLETION("\"\"", hook_arguments, NULL, NULL);
    WEE_CHECK_COMPLETION("\"\"", hook_arguments, "add name", NULL);
    WEE_CHECK_COMPLETION("\"\"", hook_arguments, "add name xxx", NULL);
    WEE_CHECK_COMPLETION("\"xxx\"|\"\"", hook_arguments,
                         "add name signal", NULL);
    /* Empty default arguments: added once (no duplicate words). */
    WEE_CHECK_COMPLETION("\"\"", hook_arguments, "add name line", NULL);
    WEE_CHECK_COMPLETION("\"cmd;desc;args;args_desc;%(buffers_names)\"|\"\"",
                         hook_arguments, "add name command", NULL);
    WEE_CHECK_COMPLETION("\"60000;0;0\"|\"\"", hook_arguments,
                         "add name timer", NULL);

    /* Conditions, regex, command. */
    WEE_CHECK_COMPLETION("\"${...}\"|\"\"", hook_conditions, NULL, NULL);
    WEE_CHECK_COMPLETION("\"/abc/def\"|\"\"", hook_regex, NULL, NULL);
    WEE_CHECK_COMPLETION("\"/cmd\"|\"\"", hook_command, NULL, NULL);

    /* Return codes, depending on hook type. */
    WEE_CHECK_COMPLETION("", hook_rc, NULL, NULL);
    WEE_CHECK_COMPLETION("", hook_rc, "add name", NULL);
    WEE_CHECK_COMPLETION("\"ok\"|\"ok_eat\"|\"error\"", hook_rc,
                         "add name signal", NULL);
    WEE_CHECK_COMPLETION("\"ok\"|\"error\"", hook_rc,
                         "add name print", NULL);
    WEE_CHECK_COMPLETION("\"ok\"", hook_rc, "add name timer", NULL);
    WEE_CHECK_COMPLETION("\"\"", hook_rc, "add name modifier", NULL);

    /* Post actions. */
    WEE_CHECK_COMPLETION("\"none\"|\"disable\"|\"delete\"",
                         post_action, NULL, NULL);
}

/*
 * Test functions:
 *   trigger_completion_add_arguments_cb
 */

TEST(TriggerCompletion, AddArguments)
{
    char *str;

    WEE_CHECK_COMPLETION("", add_arguments, NULL, NULL);
    WEE_CHECK_COMPLETION("", add_arguments, "", NULL);

    /* Name of trigger. */
    WEE_CHECK_COMPLETION("beep|cmd_pass|cmd_pass_register|msg_auth|"
                         "server_pass|test_1|test_2",
                         add_arguments, "add", NULL);
    WEE_CHECK_COMPLETION("test_1|test_2", add_arguments, "add te", "te");

    /* Hook. */
    WEE_CHECK_COMPLETION("signal|hsignal|modifier|line|print|command|"
                         "command_run|timer|config|focus|info|"
                         "info_hashtable",
                         add_arguments, "add name", NULL);

    /* Arguments. */
    WEE_CHECK_COMPLETION("\"60000;0;0\"|\"\"", add_arguments,
                         "add name timer", NULL);
    WEE_CHECK_COMPLETION("\"60000;0;0\"", add_arguments,
                         "add name timer \"6", "\"6");

    /* Conditions, regex, command. */
    WEE_CHECK_COMPLETION("\"${...}\"|\"\"", add_arguments,
                         "add name signal \"test\"", NULL);
    WEE_CHECK_COMPLETION("\"/abc/def\"|\"\"", add_arguments,
                         "add name signal \"test\" \"\"", NULL);
    WEE_CHECK_COMPLETION("\"/cmd\"|\"\"", add_arguments,
                         "add name signal \"test\" \"\" \"/a b/c/\"", NULL);

    /* Return code, post action. */
    WEE_CHECK_COMPLETION("\"ok\"|\"ok_eat\"|\"error\"", add_arguments,
                         "add name signal \"test\" \"\" \"\" \"/print a\"",
                         NULL);
    WEE_CHECK_COMPLETION("\"none\"|\"disable\"|\"delete\"", add_arguments,
                         "add name signal \"test\" \"\" \"\" \"\" \"ok\"",
                         NULL);

    /* Nothing after the post action. */
    WEE_CHECK_COMPLETION("", add_arguments,
                         "add name signal \"test\" \"\" \"\" \"\" \"ok\" "
                         "\"none\"",
                         NULL);
}
