/*
 * SPDX-FileCopyrightText: 2021-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test trigger configuration functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/weechat.h"
#include "src/core/core-config-file.h"
#include "src/core/core-dir.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/trigger/trigger.h"
#include "src/plugins/trigger/trigger-config.h"

extern void trigger_config_create_option_temp (struct t_trigger *temp_trigger,
                                               int index_option,
                                               const char *value);
extern void trigger_config_use_temp_triggers (void);
extern int config_file_write_internal (struct t_config_file *config_file,
                                       int default_options);
extern int trigger_config_trigger_read_cb (const void *pointer, void *data,
                                           struct t_config_file *config_file,
                                           struct t_config_section *section,
                                           const char *option_name,
                                           const char *value);
}

#define WEE_CHECK_MODIFIER(__result, __modifier, __string)              \
    WEE_TEST_STR(                                                       \
        __result,                                                       \
        hook_modifier_exec (NULL, __modifier, NULL, __string));

#define WEE_CHECK_MODIFIER_INPUT(__result, __string)                    \
    WEE_CHECK_MODIFIER(__result, "input_text_display", __string)

#define WEE_CHECK_MODIFIER_MSG_AUTH(__result, __string)                 \
    WEE_CHECK_MODIFIER(__result, "irc_message_auth", __string)


TEST_GROUP(TriggerConfig)
{
    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /trigger del test_*");
        run_cmd_quiet ("/mute /unset trigger.look.enabled");
    }

    /* Create a trigger (enabled). */
    struct t_trigger *new_trigger (const char *name, const char *hook,
                                   const char *arguments)
    {
        struct t_trigger *ptr_trigger;

        ptr_trigger = trigger_new (name, "on", hook, arguments, "", "", "",
                                   "", "");
        CHECK(ptr_trigger);
        return ptr_trigger;
    }
};

/*
 * Test variables:
 *   trigger_config_default_list
 */

TEST(TriggerConfig, DefaultList)
{
    int i, j;

    for (i = 0; trigger_config_default_list[i][0]; i++)
    {
        /* All options are defined. */
        for (j = 1; j < 1 + TRIGGER_NUM_OPTIONS; j++)
        {
            CHECK(trigger_config_default_list[i][j]);
        }
        CHECK(trigger_search_hook_type (
                  trigger_config_default_list[i][TRIGGER_OPTION_HOOK + 1]) >= 0);
        CHECK(!trigger_config_default_list[i][TRIGGER_OPTION_RETURN_CODE + 1][0]
              || (trigger_search_return_code (
                      trigger_config_default_list[i][TRIGGER_OPTION_RETURN_CODE + 1]) >= 0));
        CHECK(!trigger_config_default_list[i][TRIGGER_OPTION_POST_ACTION + 1][0]
              || (trigger_search_post_action (
                      trigger_config_default_list[i][TRIGGER_OPTION_POST_ACTION + 1]) >= 0));
    }
    LONGS_EQUAL(5, i);
}

/*
 * Tests default trigger "beep".
 */

TEST(TriggerConfig, DefaultTriggerBeep)
{
    /* TODO: write tests */
}

/*
 * Tests default trigger "cmd_pass".
 */

TEST(TriggerConfig, DefaultTriggerCmdPass)
{
    char *str;

    /*
     * /msg nickserv id <nick> <password>
     * /msg nickserv id <password>
     */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv id",
                             "/msg nickserv id");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv id ************",
                             "/msg nickserv id alice secret");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv id ******",
                             "/msg nickserv id secret");

    /*
     * /m nickserv id <nick> <password>
     * /m nickserv id <password>
     */
    WEE_CHECK_MODIFIER_INPUT("/m nickserv id",
                             "/m nickserv id");
    WEE_CHECK_MODIFIER_INPUT("/m nickserv id ************",
                             "/m nickserv id alice secret");
    WEE_CHECK_MODIFIER_INPUT("/m nickserv id ******",
                             "/m nickserv id secret");

    /*
     * /quote nickserv id <nick> <password>
     * /quote nickserv id <password>
     */
    WEE_CHECK_MODIFIER_INPUT("/quote nickserv id",
                             "/quote nickserv id");
    WEE_CHECK_MODIFIER_INPUT("/quote nickserv id ************",
                             "/quote nickserv id alice secret");
    WEE_CHECK_MODIFIER_INPUT("/quote nickserv id ******",
                             "/quote nickserv id secret");

    /*
     * /msg -server xxx nickserv id <nick> <password>
     * /msg -server xxx nickserv id <password>
     */
    WEE_CHECK_MODIFIER_INPUT("/msg -server libera nickserv id",
                             "/msg -server libera nickserv id");
    WEE_CHECK_MODIFIER_INPUT("/msg -server libera nickserv id ************",
                             "/msg -server libera nickserv id alice secret");
    WEE_CHECK_MODIFIER_INPUT("/msg -server libera nickserv id ******",
                             "/msg -server libera nickserv id secret");

    /*
     * /m -server xxx nickserv id <nick> <password>
     * /m -server xxx nickserv id <password>
     */
    WEE_CHECK_MODIFIER_INPUT("/m -server libera nickserv id",
                             "/m -server libera nickserv id");
    WEE_CHECK_MODIFIER_INPUT("/m -server libera nickserv id ************",
                             "/m -server libera nickserv id alice secret");
    WEE_CHECK_MODIFIER_INPUT("/m -server libera nickserv id ******",
                             "/m -server libera nickserv id secret");

    /*
     * /quote -server xxx nickserv id <nick> <password>
     * /quote -server xxx nickserv id <password>
     */
    WEE_CHECK_MODIFIER_INPUT("/quote -server libera nickserv id",
                             "/quote -server libera nickserv id");
    WEE_CHECK_MODIFIER_INPUT("/quote -server libera nickserv id ************",
                             "/quote -server libera nickserv id alice secret");
    WEE_CHECK_MODIFIER_INPUT("/quote -server libera nickserv id ******",
                             "/quote -server libera nickserv id secret");

    /*
     * /msg nickserv identify <nick> <password>
     * /msg nickserv identify <password>
     */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv identify",
                             "/msg nickserv identify");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv identify ************",
                             "/msg nickserv identify alice secret");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv identify ******",
                             "/msg nickserv identify secret");

    /* /msg nickserv set password <password> */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv set password",
                             "/msg nickserv set password");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv set password ******",
                             "/msg nickserv set password secret");

    /* /msg nickserv ghost <nick> <password> */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv ghost alice",
                             "/msg nickserv ghost alice");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv ghost alice ******",
                             "/msg nickserv ghost alice secret");

    /* /msg nickserv release <nick> <password> */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv release alice",
                             "/msg nickserv release alice");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv release alice ******",
                             "/msg nickserv release alice secret");

    /* /msg nickserv regain <nick> <password> */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv regain alice",
                             "/msg nickserv regain alice");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv regain alice ******",
                             "/msg nickserv regain alice secret");

    /* /msg nickserv recover <nick> <password> */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv recover alice",
                             "/msg nickserv recover alice");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv recover alice ******",
                             "/msg nickserv recover alice secret");

    /* /msg nickserv setpass <nick> <key> <password> */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv setpass alice",
                             "/msg nickserv setpass alice");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv setpass alice **********",
                             "/msg nickserv setpass alice key secret");

    /* /oper <nick> <password> */
    WEE_CHECK_MODIFIER_INPUT("/oper alice",
                             "/oper alice");
    WEE_CHECK_MODIFIER_INPUT("/oper alice ******",
                             "/oper alice secret");

    /* /quote pass <password> */
    WEE_CHECK_MODIFIER_INPUT("/quote pass",
                             "/quote pass");
    WEE_CHECK_MODIFIER_INPUT("/quote pass ******",
                             "/quote pass secret");

    /* /secure passphrase <passphrase> */
    WEE_CHECK_MODIFIER_INPUT("/secure passphrase",
                             "/secure passphrase");
    WEE_CHECK_MODIFIER_INPUT("/secure passphrase **********************",
                             "/secure passphrase this is the passphrase");

    /* /secure decrypt <passphrase> */
    WEE_CHECK_MODIFIER_INPUT("/secure decrypt",
                             "/secure decrypt");
    WEE_CHECK_MODIFIER_INPUT("/secure decrypt **********************",
                             "/secure decrypt this is the passphrase");

    /* /secure set <name> <value> */
    WEE_CHECK_MODIFIER_INPUT("/secure set name",
                             "/secure set name");
    WEE_CHECK_MODIFIER_INPUT("/secure set name ******",
                             "/secure set name secret");

    /* Modifier "history_add" */
    WEE_CHECK_MODIFIER("/msg nickserv identify ************",
                       "history_add",
                       "/msg nickserv identify alice secret");

    /* Modifier "irc_command_auth" */
    WEE_CHECK_MODIFIER("/msg nickserv identify ************",
                       "irc_command_auth",
                       "/msg nickserv identify alice secret");
}

/*
 * Tests default trigger "cmd_pass_register".
 */

TEST(TriggerConfig, DefaultTriggerCmdPassRegister)
{
    char *str;

    /* /msg nickserv register <password> <email> */
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv register",
                             "/msg nickserv register");
    WEE_CHECK_MODIFIER_INPUT("/msg nickserv register ****** test@example.com",
                             "/msg nickserv register secret test@example.com");

    /* /m nickserv register <password> <email> */
    WEE_CHECK_MODIFIER_INPUT("/m nickserv register",
                             "/m nickserv register");
    WEE_CHECK_MODIFIER_INPUT("/m nickserv register ****** test@example.com",
                             "/m nickserv register secret test@example.com");

    /* /quote nickserv register <password> <email> */
    WEE_CHECK_MODIFIER_INPUT("/quote nickserv register",
                             "/quote nickserv register");
    WEE_CHECK_MODIFIER_INPUT("/quote nickserv register ****** test@example.com",
                             "/quote nickserv register secret test@example.com");

    /* /msg -server ccc nickserv register <password> <email> */
    WEE_CHECK_MODIFIER_INPUT("/quote -server libera nickserv register",
                             "/quote -server libera nickserv register");
    WEE_CHECK_MODIFIER_INPUT("/quote -server libera nickserv register ****** test@example.com",
                             "/quote -server libera nickserv register secret test@example.com");

    /* /m -server ccc nickserv register <password> <email> */
    WEE_CHECK_MODIFIER_INPUT("/m -server libera nickserv register",
                             "/m -server libera nickserv register");
    WEE_CHECK_MODIFIER_INPUT("/m -server libera nickserv register ****** test@example.com",
                             "/m -server libera nickserv register secret test@example.com");

    /* /quote -server ccc nickserv register <password> <email> */
    WEE_CHECK_MODIFIER_INPUT("/quote -server libera nickserv register",
                             "/quote -server libera nickserv register");
    WEE_CHECK_MODIFIER_INPUT("/quote -server libera nickserv register ****** test@example.com",
                             "/quote -server libera nickserv register secret test@example.com");

    /* Modifier "history_add" */
    WEE_CHECK_MODIFIER("/msg nickserv register ****** test@example.com",
                       "history_add",
                       "/msg nickserv register secret test@example.com");

    /* Modifier "irc_command_auth" */
    WEE_CHECK_MODIFIER("/msg nickserv register ****** test@example.com",
                       "irc_command_auth",
                       "/msg nickserv register secret test@example.com");

}

/*
 * Tests default trigger "msg_auth".
 */

TEST(TriggerConfig, DefaultTriggerMsgAuth)
{
    char *str;

    /* id <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("id", "id");
    WEE_CHECK_MODIFIER_MSG_AUTH("id ******", "id secret");

    /* identify <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("identify", "identify");
    WEE_CHECK_MODIFIER_MSG_AUTH("identify ******", "identify secret");

    /* set password <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("set password", "set password");
    WEE_CHECK_MODIFIER_MSG_AUTH("set password ******", "set password secret");

    /* register <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("register", "register");
    WEE_CHECK_MODIFIER_MSG_AUTH("register ******", "register secret");

    /* ghost <nick> <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("ghost alice", "ghost alice");
    WEE_CHECK_MODIFIER_MSG_AUTH("ghost alice ******", "ghost alice secret");

    /* release <nick> <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("release alice", "release alice");
    WEE_CHECK_MODIFIER_MSG_AUTH("release alice ******", "release alice secret");

    /* regain <nick> <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("regain alice", "regain alice");
    WEE_CHECK_MODIFIER_MSG_AUTH("regain alice ******", "regain alice secret");

    /* recover <nick> <password> */
    WEE_CHECK_MODIFIER_MSG_AUTH("recover alice", "recover alice");
    WEE_CHECK_MODIFIER_MSG_AUTH("recover alice ******", "recover alice secret");
}

/*
 * Tests default trigger "server_pass".
 */

TEST(TriggerConfig, DefaultTriggerServerPass)
{
    char *str;

    /*
     * /server add <name> -password=xxx
     * /server add <name> -sasl_password=xxx
     */
    WEE_CHECK_MODIFIER_INPUT(
        "/server add libera irc.libera.chat",
        "/server add libera irc.libera.chat");
    WEE_CHECK_MODIFIER_INPUT(
        "/server add libera irc.libera.chat -password=******",
        "/server add libera irc.libera.chat -password=secret");
    WEE_CHECK_MODIFIER_INPUT(
        "/server add libera irc.libera.chat -sasl_password=******",
        "/server add libera irc.libera.chat -sasl_password=secret");

    /*
     * /connect <address> -password=xxx
     * /connect <address> -sasl_password=xxx
     */
    WEE_CHECK_MODIFIER_INPUT(
        "/connect irc.libera.chat",
        "/connect irc.libera.chat");
    WEE_CHECK_MODIFIER_INPUT(
        "/connect irc.libera.chat -password=******",
        "/connect irc.libera.chat -password=secret");
    WEE_CHECK_MODIFIER_INPUT(
        "/connect irc.libera.chat -sasl_password=******",
        "/connect irc.libera.chat -sasl_password=secret");
}

/*
 * Test functions:
 *   trigger_config_change_enabled
 */

TEST(TriggerConfig, ChangeEnabled)
{
    LONGS_EQUAL(1, trigger_enabled);
    config_file_option_set (trigger_config_look_enabled, "off", 1);
    LONGS_EQUAL(0, trigger_enabled);
    config_file_option_set (trigger_config_look_enabled, "on", 1);
    LONGS_EQUAL(1, trigger_enabled);
}

/*
 * Test functions:
 *   trigger_config_change_trigger_enabled
 */

TEST(TriggerConfig, ChangeTriggerEnabled)
{
    struct t_trigger *ptr_trigger;

    ptr_trigger = new_trigger ("test_1", "signal", "test");
    LONGS_EQUAL(1, ptr_trigger->hooks_count);

    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_ENABLED],
                            "off", 1);
    LONGS_EQUAL(0, ptr_trigger->hooks_count);
    POINTERS_EQUAL(NULL, ptr_trigger->hooks);

    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_ENABLED],
                            "on", 1);
    LONGS_EQUAL(1, ptr_trigger->hooks_count);
    CHECK(ptr_trigger->hooks);
}

/*
 * Test functions:
 *   trigger_config_change_trigger_hook
 */

TEST(TriggerConfig, ChangeTriggerHook)
{
    struct t_trigger *ptr_trigger;

    ptr_trigger = new_trigger ("test_1", "signal", "test");
    LONGS_EQUAL(1, ptr_trigger->hooks_count);
    LONGS_EQUAL(HOOK_TYPE_SIGNAL, ptr_trigger->hooks[0]->type);

    /* Hooks are recreated with the new type. */
    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_HOOK],
                            "modifier", 1);
    LONGS_EQUAL(1, ptr_trigger->hooks_count);
    LONGS_EQUAL(HOOK_TYPE_MODIFIER, ptr_trigger->hooks[0]->type);

    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_HOOK],
                            "command_run", 1);
    LONGS_EQUAL(1, ptr_trigger->hooks_count);
    LONGS_EQUAL(HOOK_TYPE_COMMAND_RUN, ptr_trigger->hooks[0]->type);
}

/*
 * Test functions:
 *   trigger_config_change_trigger_arguments
 */

TEST(TriggerConfig, ChangeTriggerArguments)
{
    struct t_trigger *ptr_trigger;

    ptr_trigger = new_trigger ("test_1", "modifier", "test");
    LONGS_EQUAL(1, ptr_trigger->hooks_count);

    /* Hooks are recreated with the new arguments. */
    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS],
                            "test1;test2;test3", 1);
    LONGS_EQUAL(3, ptr_trigger->hooks_count);

    /* No arguments: hook not created. */
    record_start ();
    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS],
                            "", 1);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "trigger: unable to create hook for trigger "
                     "\"test_1\" (bad arguments)",
                     "no_trigger");
    record_stop ();
    LONGS_EQUAL(0, ptr_trigger->hooks_count);
}

/*
 * Test functions:
 *   trigger_config_change_trigger_regex
 */

TEST(TriggerConfig, ChangeTriggerRegex)
{
    struct t_trigger *ptr_trigger, *ptr_trigger2;

    ptr_trigger = new_trigger ("test_1", "signal", "test");
    LONGS_EQUAL(0, ptr_trigger->regex_count);
    POINTERS_EQUAL(NULL, ptr_trigger->regex);

    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_REGEX],
                            "/a/b/ /c/d/var", 1);
    LONGS_EQUAL(2, ptr_trigger->regex_count);
    CHECK(ptr_trigger->regex);
    STRCMP_EQUAL("a", ptr_trigger->regex[0].str_regex);
    STRCMP_EQUAL("b", ptr_trigger->regex[0].replace);
    POINTERS_EQUAL(NULL, ptr_trigger->regex[0].variable);
    STRCMP_EQUAL("c", ptr_trigger->regex[1].str_regex);
    STRCMP_EQUAL("d", ptr_trigger->regex[1].replace);
    STRCMP_EQUAL("var", ptr_trigger->regex[1].variable);

    record_start ();

    /* Invalid format. */
    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_REGEX],
                            "abc", 1);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "trigger: invalid format for option \"regex\", see "
                     "/help trigger.trigger.test_1.regex",
                     "no_trigger");
    LONGS_EQUAL(0, ptr_trigger->regex_count);
    POINTERS_EQUAL(NULL, ptr_trigger->regex);

    /* Invalid regular expression. */
    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_REGEX],
                            "/a(b/c/", 1);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "trigger: invalid regular expression in option "
                     "\"regex\", see /help trigger.trigger.test_1.regex",
                     "no_trigger");
    LONGS_EQUAL(0, ptr_trigger->regex_count);
    POINTERS_EQUAL(NULL, ptr_trigger->regex);

    /* Trigger created with an invalid regex. */
    ptr_trigger2 = trigger_new ("test_2", "on", "signal", "test", "", "abc",
                                "", "", "");
    CHECK(ptr_trigger2);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "trigger: invalid regular expression in trigger: "
                     "\"test_2\"",
                     "no_trigger");
    LONGS_EQUAL(0, ptr_trigger2->regex_count);

    record_stop ();

    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_REGEX],
                            "", 1);
    LONGS_EQUAL(0, ptr_trigger->regex_count);
}

/*
 * Test functions:
 *   trigger_config_change_trigger_command
 */

TEST(TriggerConfig, ChangeTriggerCommand)
{
    struct t_trigger *ptr_trigger;

    ptr_trigger = new_trigger ("test_1", "signal", "test");
    LONGS_EQUAL(0, ptr_trigger->commands_count);
    POINTERS_EQUAL(NULL, ptr_trigger->commands);

    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_COMMAND],
                            "/print a;/print b", 1);
    LONGS_EQUAL(2, ptr_trigger->commands_count);
    STRCMP_EQUAL("/print a", ptr_trigger->commands[0]);
    STRCMP_EQUAL("/print b", ptr_trigger->commands[1]);
    POINTERS_EQUAL(NULL, ptr_trigger->commands[2]);

    config_file_option_set (ptr_trigger->options[TRIGGER_OPTION_COMMAND],
                            "", 1);
    LONGS_EQUAL(0, ptr_trigger->commands_count);
    POINTERS_EQUAL(NULL, ptr_trigger->commands);
}

/*
 * Test functions:
 *   trigger_config_create_trigger_option
 */

TEST(TriggerConfig, ChangeTriggerOption)
{
    struct t_config_option *ptr_option;
    int i;

    POINTERS_EQUAL(NULL,
                   trigger_config_create_trigger_option (
                       "test_opt", -1, "test"));
    POINTERS_EQUAL(NULL,
                   trigger_config_create_trigger_option (
                       "test_opt", TRIGGER_NUM_OPTIONS, "test"));

    for (i = 0; i < TRIGGER_NUM_OPTIONS; i++)
    {
        ptr_option = trigger_config_create_trigger_option (
            "test_opt", i, trigger_option_default[i]);
        CHECK(ptr_option);
        STRCMP_EQUAL(trigger_option_string[i],
                     strchr (ptr_option->name, '.') + 1);
        POINTERS_EQUAL(trigger_config_section_trigger, ptr_option->section);
        config_file_option_free (ptr_option, 0);
    }
}

/*
 * Test functions:
 *   trigger_config_create_option_temp
 */

TEST(TriggerConfig, CreateOptionTemp)
{
    struct t_trigger *ptr_trigger;

    ptr_trigger = trigger_alloc ("test_temp");
    CHECK(ptr_trigger);

    trigger_config_create_option_temp (ptr_trigger, TRIGGER_OPTION_HOOK,
                                       "timer");
    CHECK(ptr_trigger->options[TRIGGER_OPTION_HOOK]);
    LONGS_EQUAL(TRIGGER_HOOK_TIMER,
                CONFIG_ENUM(ptr_trigger->options[TRIGGER_OPTION_HOOK]));

    config_file_option_free (ptr_trigger->options[TRIGGER_OPTION_HOOK], 0);
    free (ptr_trigger->name);
    free (ptr_trigger);
}

/*
 * Test functions:
 *   trigger_config_use_temp_triggers
 */

TEST(TriggerConfig, UseTempTriggers)
{
    struct t_trigger *ptr_trigger;

    POINTERS_EQUAL(NULL, triggers_temp);

    /* Read options of a trigger (missing options get default values). */
    trigger_config_trigger_read_cb (NULL, NULL, trigger_config_file,
                                    trigger_config_section_trigger,
                                    "test_1.hook", "modifier");
    trigger_config_trigger_read_cb (NULL, NULL, trigger_config_file,
                                    trigger_config_section_trigger,
                                    "test_1.arguments", "test1;test2");
    trigger_config_trigger_read_cb (NULL, NULL, trigger_config_file,
                                    trigger_config_section_trigger,
                                    "test_1.command", "/print test");
    CHECK(triggers_temp);
    POINTERS_EQUAL(NULL, trigger_search ("test_1"));

    trigger_config_use_temp_triggers ();
    POINTERS_EQUAL(NULL, triggers_temp);
    POINTERS_EQUAL(NULL, last_trigger_temp);

    ptr_trigger = trigger_search ("test_1");
    CHECK(ptr_trigger);
    LONGS_EQUAL(1, CONFIG_BOOLEAN(ptr_trigger->options[TRIGGER_OPTION_ENABLED]));
    LONGS_EQUAL(TRIGGER_HOOK_MODIFIER,
                CONFIG_ENUM(ptr_trigger->options[TRIGGER_OPTION_HOOK]));
    STRCMP_EQUAL("test1;test2",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS]));
    STRCMP_EQUAL("",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_REGEX]));
    LONGS_EQUAL(1, ptr_trigger->commands_count);
    LONGS_EQUAL(2, ptr_trigger->hooks_count);
}

/*
 * Test functions:
 *   trigger_config_trigger_read_cb
 */

TEST(TriggerConfig, TriggerReadCb)
{
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                trigger_config_trigger_read_cb (
                    NULL, NULL, trigger_config_file,
                    trigger_config_section_trigger, NULL, "test"));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                trigger_config_trigger_read_cb (
                    NULL, NULL, trigger_config_file,
                    trigger_config_section_trigger, "test_1", "test"));
    POINTERS_EQUAL(NULL, triggers_temp);

    /* Unknown option: warning, temporary trigger created. */
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                trigger_config_trigger_read_cb (
                    NULL, NULL, trigger_config_file,
                    trigger_config_section_trigger, "test_1.xxx", "test"));
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Warning: unknown option for section \"trigger\": "
                     "test_1.xxx (value: \"test\")",
                     "no_trigger");
    record_stop ();
    CHECK(triggers_temp);
    STRCMP_EQUAL("test_1", triggers_temp->name);

    /* Options of the same trigger are added to the same temporary trigger. */
    trigger_config_trigger_read_cb (NULL, NULL, trigger_config_file,
                                    trigger_config_section_trigger,
                                    "test_1.enabled", "off");
    trigger_config_trigger_read_cb (NULL, NULL, trigger_config_file,
                                    trigger_config_section_trigger,
                                    "test_2.enabled", "on");
    CHECK(triggers_temp);
    STRCMP_EQUAL("test_1", triggers_temp->name);
    CHECK(triggers_temp->options[TRIGGER_OPTION_ENABLED]);
    CHECK(triggers_temp->next_trigger);
    STRCMP_EQUAL("test_2", triggers_temp->next_trigger->name);
    POINTERS_EQUAL(NULL, triggers_temp->next_trigger->next_trigger);

    /* Create the triggers. */
    trigger_config_use_temp_triggers ();
    CHECK(trigger_search ("test_1"));
    CHECK(trigger_search ("test_2"));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(trigger_search ("test_1")->options[TRIGGER_OPTION_ENABLED]));
}

/*
 * Test functions:
 *   trigger_config_trigger_write_default_cb
 */

TEST(TriggerConfig, TriggerWriteDefaultCb)
{
    char *path, *content;

    /* Write the file with default triggers. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK,
                config_file_write_internal (trigger_config_file, 1));
    string_asprintf (&path, "%s/%s", weechat_config_dir,
                     trigger_config_file->filename);
    CHECK(path);
    content = dir_file_get_content (path);
    free (path);
    CHECK(content);

    /*
     * Quotes only around arguments, conditions, regex and command, default
     * value for empty return code and post action.
     */
    CHECK(strstr (content,
                  "\n[trigger]\n"
                  "beep.enabled = on\n"
                  "beep.hook = print\n"
                  "beep.arguments = \"\"\n"
                  "beep.conditions = \"${tg_displayed} && "));
    CHECK(strstr (content,
                  "beep.regex = \"\"\n"
                  "beep.command = \"/print -beep\"\n"
                  "beep.return_code = ok\n"
                  "beep.post_action = none\n"
                  "cmd_pass.enabled = on\n"
                  "cmd_pass.hook = modifier\n"));
    free (content);

    /* Write the file with current triggers. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, trigger_config_write ());
}

/*
 * Test functions:
 *   trigger_config_reload_cb
 */

TEST(TriggerConfig, ReloadCb)
{
    struct t_trigger *ptr_trigger;
    int count;

    new_trigger ("test_1", "signal", "test");
    count = triggers_count;
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, trigger_config_write ());

    /* Changes not saved are lost after reload. */
    run_cmd_quiet ("/mute /trigger set test_1 arguments test2");
    new_trigger ("test_2", "signal", "test");
    run_cmd_quiet ("/mute /reload trigger");

    LONGS_EQUAL(count, triggers_count);
    ptr_trigger = trigger_search ("test_1");
    CHECK(ptr_trigger);
    STRCMP_EQUAL("test",
                 CONFIG_STRING(ptr_trigger->options[TRIGGER_OPTION_ARGUMENTS]));
    LONGS_EQUAL(1, ptr_trigger->hooks_count);
    POINTERS_EQUAL(NULL, trigger_search ("test_2"));
    CHECK(trigger_search ("beep"));

    /* Save without the test trigger. */
    run_cmd_quiet ("/mute /trigger del test_*");
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, trigger_config_write ());
}

/*
 * Test functions:
 *   trigger_config_init
 */

TEST(TriggerConfig, Init)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   trigger_config_read
 */

TEST(TriggerConfig, Read)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   trigger_config_write
 */

TEST(TriggerConfig, Write)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   trigger_config_free
 */

TEST(TriggerConfig, Free)
{
    /* TODO: write tests */
}
