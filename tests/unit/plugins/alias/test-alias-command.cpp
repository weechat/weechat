/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test alias commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/alias/alias.h"
#include "src/plugins/alias/alias-config.h"

extern struct t_alias *last_alias;
}

#define WEE_CHECK_MSG(__message)                                        \
    RECORD_CHECK_MSG("core.weechat", "", __message, NULL);

#define WEE_CHECK_MSG_ERROR(__message)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=", __message, NULL);

#define WEE_CHECK_CMD_ERROR(__command)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=",                             \
                     "Error with command \"" __command "\" "            \
                     "(help on command: /help alias)",                  \
                     NULL);

#define WEE_CHECK_CMD_MIN_ARGS(__command)                               \
    RECORD_CHECK_MSG("core.weechat", "=!=",                             \
                     "Too few arguments for command \"" __command "\" " \
                     "(help on command: /help alias)",                  \
                     NULL);

TEST_GROUP(AliasCommand)
{
    /* Return the value of an option in section "cmd", NULL if not found. */
    const char *
    option_cmd (const char *name)
    {
        struct t_config_option *ptr_option;

        ptr_option = config_file_search_option (alias_config_file,
                                                alias_config_section_cmd,
                                                name);
        return (ptr_option) ? CONFIG_STRING(ptr_option) : NULL;
    }

    /*
     * Return the value of an option in section "completion", NULL if not
     * found.
     */
    const char *
    option_completion (const char *name)
    {
        struct t_config_option *ptr_option;

        ptr_option = config_file_search_option (
            alias_config_file, alias_config_section_completion, name);
        return (ptr_option) ? CONFIG_STRING(ptr_option) : NULL;
    }

    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /unset -mask alias.completion.test_*");
        run_cmd_quiet ("/mute /unset -mask alias.cmd.test_*");
    }
};

/*
 * Test functions:
 *   alias_command_cb (list)
 */

TEST(AliasCommand, List)
{
    struct t_alias *old_alias_list, *old_last_alias;

    run_cmd_quiet ("/alias add test_1 /print one");
    run_cmd_quiet ("/alias addcompletion %(buffers_names) test_2 /print two");

    record_start ();

    /* All aliases. */
    run_cmd ("/alias");
    WEE_CHECK_MSG("All aliases:");
    WEE_CHECK_MSG("  wii => whois $1 $1");
    WEE_CHECK_MSG("  test_1 => /print one");
    record_stop ();
    record_start ();
    run_cmd ("/alias list");
    WEE_CHECK_MSG("All aliases:");
    WEE_CHECK_MSG("  test_1 => /print one");
    record_stop ();

    /* Aliases with a name. */
    record_start ();
    run_cmd ("/alias list test_");
    WEE_CHECK_MSG("Aliases with \"test_\":");
    WEE_CHECK_MSG("  test_1 => /print one");
    WEE_CHECK_MSG("  test_2 => /print two  (completion: %(buffers_names))");
    POINTERS_EQUAL(NULL, record_search ("core.weechat", "",
                                        "  wii => whois $1 $1", NULL));
    record_stop ();
    record_start ();
    run_cmd ("/alias list /test_1");
    WEE_CHECK_MSG("Aliases with \"test_1\":");
    WEE_CHECK_MSG("  test_1 => /print one");
    POINTERS_EQUAL(NULL, record_search ("core.weechat", "",
                                        "  test_2 => /print two  "
                                        "(completion: %(buffers_names))",
                                        NULL));
    record_stop ();

    /* No alias found. */
    record_start ();
    run_cmd ("/alias list xxx");
    WEE_CHECK_MSG("No alias found matching \"xxx\"");
    record_stop ();

    /* No alias defined. */
    old_alias_list = alias_list;
    old_last_alias = last_alias;
    alias_list = NULL;
    last_alias = NULL;
    record_start ();
    run_cmd ("/alias list");
    WEE_CHECK_MSG("No alias defined");
    record_stop ();
    alias_list = old_alias_list;
    last_alias = old_last_alias;
}

/*
 * Test functions:
 *   alias_command_add
 *   alias_command_cb (add, addreplace)
 */

TEST(AliasCommand, Add)
{
    struct t_alias *ptr_alias;

    record_start ();

    /* Missing arguments. */
    run_cmd ("/alias add");
    WEE_CHECK_CMD_MIN_ARGS("/alias add");
    run_cmd ("/alias add test_1");
    WEE_CHECK_CMD_MIN_ARGS("/alias add");

    /* Invalid name. */
    run_cmd ("/alias add test/1 /print one");
    WEE_CHECK_MSG_ERROR("alias: invalid alias name: \"test/1\"");
    WEE_CHECK_MSG_ERROR("alias: error creating alias \"test/1\" => "
                        "\"/print one\"");
    POINTERS_EQUAL(NULL, alias_search ("test/1"));
    POINTERS_EQUAL(NULL, option_cmd ("test/1"));

    /* Add alias (command char is ignored in name). */
    run_cmd ("/alias add /test_1 /print one;/print two");
    WEE_CHECK_MSG("Alias created: \"test_1\" => \"/print one;/print two\"");
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    STRCMP_EQUAL("/print one;/print two", ptr_alias->command);
    POINTERS_EQUAL(NULL, ptr_alias->completion);
    STRCMP_EQUAL("/print one;/print two", option_cmd ("test_1"));
    POINTERS_EQUAL(NULL, option_completion ("test_1"));

    /* Run alias. */
    run_cmd ("/test_1");
    WEE_CHECK_MSG("one");
    WEE_CHECK_MSG("two");

    /* Alias already existing. */
    run_cmd ("/alias add test_1 /print three");
    WEE_CHECK_MSG_ERROR("Alias \"test_1\" already exists");
    STRCMP_EQUAL("/print one;/print two", alias_search ("test_1")->command);

    /* Replace alias (spaces are kept in command). */
    run_cmd ("/alias addreplace test_1 /print  three");
    WEE_CHECK_MSG("Alias updated: \"test_1\" => \"/print  three\"");
    STRCMP_EQUAL("/print  three", alias_search ("test_1")->command);
    STRCMP_EQUAL("/print  three", option_cmd ("test_1"));

    /* Replace alias with a completion: completion is removed. */
    run_cmd ("/alias addcompletion %(buffers_names) test_2 /print two");
    STRCMP_EQUAL("%(buffers_names)", option_completion ("test_2"));
    run_cmd ("/alias addreplace test_2 /print two");
    WEE_CHECK_MSG("Alias updated: \"test_2\" => \"/print two\"");
    POINTERS_EQUAL(NULL, alias_search ("test_2")->completion);
    POINTERS_EQUAL(NULL, option_completion ("test_2"));

    /* Add alias not existing with "addreplace". */
    run_cmd ("/alias addreplace test_3 /print three");
    WEE_CHECK_MSG("Alias created: \"test_3\" => \"/print three\"");
    CHECK(alias_search ("test_3"));
}

/*
 * Test functions:
 *   alias_command_add
 *   alias_command_cb (addcompletion, addreplacecompletion)
 */

TEST(AliasCommand, AddCompletion)
{
    struct t_alias *ptr_alias;

    record_start ();

    /* Missing arguments. */
    run_cmd ("/alias addcompletion");
    WEE_CHECK_CMD_MIN_ARGS("/alias addcompletion");
    run_cmd ("/alias addcompletion %(buffers_names) test_1");
    WEE_CHECK_CMD_MIN_ARGS("/alias addcompletion");

    /* Add alias with completion. */
    run_cmd ("/alias addcompletion %(buffers_names) /test_1 /print one");
    WEE_CHECK_MSG("Alias created: \"test_1\" => \"/print one\"");
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    STRCMP_EQUAL("/print one", ptr_alias->command);
    STRCMP_EQUAL("%(buffers_names)", ptr_alias->completion);
    STRCMP_EQUAL("/print one", option_cmd ("test_1"));
    STRCMP_EQUAL("%(buffers_names)", option_completion ("test_1"));

    /* Alias already existing. */
    run_cmd ("/alias addcompletion %(nicks) test_1 /print two");
    WEE_CHECK_MSG_ERROR("Alias \"test_1\" already exists");
    STRCMP_EQUAL("%(buffers_names)", alias_search ("test_1")->completion);

    /* Replace alias. */
    run_cmd ("/alias addreplacecompletion %(nicks) test_1 /print two");
    WEE_CHECK_MSG("Alias updated: \"test_1\" => \"/print two\"");
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    STRCMP_EQUAL("/print two", ptr_alias->command);
    STRCMP_EQUAL("%(nicks)", ptr_alias->completion);
    STRCMP_EQUAL("/print two", option_cmd ("test_1"));
    STRCMP_EQUAL("%(nicks)", option_completion ("test_1"));

    /* Add alias not existing with "addreplacecompletion". */
    run_cmd ("/alias addreplacecompletion %(nicks) test_2 /print two");
    WEE_CHECK_MSG("Alias created: \"test_2\" => \"/print two\"");
    STRCMP_EQUAL("%(nicks)", option_completion ("test_2"));
}

/*
 * Test functions:
 *   alias_command_cb (del)
 */

TEST(AliasCommand, Del)
{
    run_cmd_quiet ("/alias add test_1 /print one");
    run_cmd_quiet ("/alias addcompletion %(nicks) test_2 /print two");
    run_cmd_quiet ("/alias add test_3 /print three");
    run_cmd_quiet ("/alias addcompletion %(nicks) test_4 /print four");

    record_start ();

    /* Missing arguments. */
    run_cmd ("/alias del");
    WEE_CHECK_CMD_MIN_ARGS("/alias del");
    record_stop ();
    record_start ();

    /* Alias not found: nothing done. */
    run_cmd ("/alias del xxx");
    RECORD_CHECK_NO_MSG();

    /* Delete aliases by name (command char is ignored). */
    run_cmd ("/alias del /test_1 test_2");
    WEE_CHECK_MSG("Alias \"test_1\" removed");
    WEE_CHECK_MSG("Alias \"test_2\" removed");
    POINTERS_EQUAL(NULL, alias_search ("test_1"));
    POINTERS_EQUAL(NULL, alias_search ("test_2"));
    POINTERS_EQUAL(NULL, option_cmd ("test_1"));
    POINTERS_EQUAL(NULL, option_cmd ("test_2"));
    POINTERS_EQUAL(NULL, option_completion ("test_2"));

    /* Delete aliases with a mask (case sensitive). */
    run_cmd ("/alias del TEST_*");
    CHECK(alias_search ("test_3"));
    CHECK(alias_search ("test_4"));
    run_cmd ("/alias del test_*");
    WEE_CHECK_MSG("Alias \"test_3\" removed");
    WEE_CHECK_MSG("Alias \"test_4\" removed");
    POINTERS_EQUAL(NULL, alias_search ("test_3"));
    POINTERS_EQUAL(NULL, alias_search ("test_4"));
    POINTERS_EQUAL(NULL, option_cmd ("test_3"));
    POINTERS_EQUAL(NULL, option_cmd ("test_4"));
    POINTERS_EQUAL(NULL, option_completion ("test_4"));
}

/*
 * Test functions:
 *   alias_command_cb (rename)
 */

TEST(AliasCommand, Rename)
{
    struct t_alias *ptr_alias;

    run_cmd_quiet ("/alias addcompletion %(nicks) test_1 /print one");
    run_cmd_quiet ("/alias add test_2 /print two");

    record_start ();

    /* Missing arguments. */
    run_cmd ("/alias rename");
    WEE_CHECK_CMD_MIN_ARGS("/alias rename");
    run_cmd ("/alias rename test_1");
    WEE_CHECK_CMD_MIN_ARGS("/alias rename");

    /* Alias not found. */
    run_cmd ("/alias rename xxx test_3");
    WEE_CHECK_MSG_ERROR("Alias \"xxx\" not found");

    /* Invalid new name. */
    run_cmd ("/alias rename test_1 test/3");
    WEE_CHECK_MSG_ERROR("alias: invalid alias name: \"test/3\"");
    run_cmd ("/alias rename test_1 //test_3");
    WEE_CHECK_MSG_ERROR("alias: invalid alias name: \"/test_3\"");
    CHECK(alias_search ("test_1"));
    POINTERS_EQUAL(NULL, option_cmd ("test/3"));
    POINTERS_EQUAL(NULL, option_cmd ("/test_3"));

    /* New name already exists. */
    run_cmd ("/alias rename test_1 test_2");
    WEE_CHECK_MSG_ERROR("Alias \"test_2\" already exists");
    CHECK(alias_search ("test_1"));

    /* Rename alias (command char is ignored in names). */
    ptr_alias = alias_search ("test_1");
    run_cmd ("/alias rename /test_1 /test_3");
    WEE_CHECK_MSG("Alias \"test_1\" has been renamed to \"test_3\"");
    POINTERS_EQUAL(NULL, alias_search ("test_1"));
    POINTERS_EQUAL(ptr_alias, alias_search ("test_3"));
    STRCMP_EQUAL("test_3", ptr_alias->name);
    STRCMP_EQUAL("/print one", ptr_alias->command);
    STRCMP_EQUAL("%(nicks)", ptr_alias->completion);
    POINTERS_EQUAL(NULL, option_cmd ("test_1"));
    POINTERS_EQUAL(NULL, option_completion ("test_1"));
    STRCMP_EQUAL("/print one", option_cmd ("test_3"));
    STRCMP_EQUAL("%(nicks)", option_completion ("test_3"));

    /* Run renamed alias. */
    run_cmd ("/test_3");
    WEE_CHECK_MSG("one");
}

/*
 * Test functions:
 *   alias_command_cb (missing)
 */

TEST(AliasCommand, Missing)
{
    struct t_alias *ptr_alias;

    run_cmd_quiet ("/mute /alias del wii msgbuf");
    POINTERS_EQUAL(NULL, alias_search ("wii"));
    POINTERS_EQUAL(NULL, alias_search ("msgbuf"));

    record_start ();

    run_cmd ("/alias missing");
    WEE_CHECK_MSG("Alias created: \"wii\" => \"whois $1 $1\"");
    WEE_CHECK_MSG("Alias created: \"msgbuf\" => "
                  "\"command -buffer $1 * /input send $2-\"");
    ptr_alias = alias_search ("wii");
    CHECK(ptr_alias);
    STRCMP_EQUAL("whois $1 $1", ptr_alias->command);
    POINTERS_EQUAL(NULL, ptr_alias->completion);
    STRCMP_EQUAL("whois $1 $1", option_cmd ("wii"));
    ptr_alias = alias_search ("msgbuf");
    CHECK(ptr_alias);
    STRCMP_EQUAL("%(buffers_plugins_names)", ptr_alias->completion);
    STRCMP_EQUAL("%(buffers_plugins_names)", option_completion ("msgbuf"));
    record_stop ();

    /* No alias missing: nothing done. */
    record_start ();
    run_cmd ("/alias missing");
    RECORD_CHECK_NO_MSG();
}

/*
 * Test functions:
 *   alias_command_cb (invalid argument)
 */

TEST(AliasCommand, Invalid)
{
    record_start ();

    run_cmd ("/alias xxx");
    WEE_CHECK_CMD_ERROR("/alias xxx");
}
