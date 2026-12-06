/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test alias configuration */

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
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/alias/alias.h"
#include "src/plugins/alias/alias-config.h"

extern struct t_hashtable *alias_config_update_cb (
    const void *pointer, void *data,
    struct t_config_file *config_file,
    int version_read,
    struct t_hashtable *data_read);
}

TEST_GROUP(AliasConfig)
{
    /* Return the option in section "cmd", NULL if not found. */
    struct t_config_option *
    option_cmd (const char *name)
    {
        return config_file_search_option (alias_config_file,
                                          alias_config_section_cmd,
                                          name);
    }

    /* Return the option in section "completion", NULL if not found. */
    struct t_config_option *
    option_completion (const char *name)
    {
        return config_file_search_option (alias_config_file,
                                          alias_config_section_completion,
                                          name);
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
 *   alias_config_cmd_new_option
 *   alias_config_cmd_create_option_cb
 *   alias_config_cmd_change_cb
 *   alias_config_cmd_delete_cb
 */

TEST(AliasConfig, Cmd)
{
    struct t_alias *ptr_alias;

    /* Create option: alias is created. */
    run_cmd_quiet ("/set alias.cmd.test_1 \"/print one\"");
    CHECK(option_cmd ("test_1"));
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    STRCMP_EQUAL("/print one", ptr_alias->command);
    POINTERS_EQUAL(NULL, ptr_alias->completion);

    /* Create option with an empty value: no alias. */
    run_cmd_quiet ("/set alias.cmd.test_2 \"\"");
    CHECK(option_cmd ("test_2"));
    POINTERS_EQUAL(NULL, alias_search ("test_2"));

    /* Create option with an invalid name: error. */
    record_start ();
    run_cmd ("/set alias.cmd.test/3 \"/print three\"");
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "alias: error creating alias \"test/3\" => "
                     "\"/print three\"",
                     NULL);
    record_stop ();
    POINTERS_EQUAL(NULL, alias_search ("test/3"));
    run_cmd_quiet ("/mute /unset alias.cmd.test/3");

    /* Change option: alias is updated. */
    run_cmd_quiet ("/set alias.cmd.test_1 \"/print two\"");
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    STRCMP_EQUAL("/print two", ptr_alias->command);

    /* Change option, keep completion. */
    run_cmd_quiet ("/set alias.completion.test_1 \"%(nicks)\"");
    run_cmd_quiet ("/set alias.cmd.test_1 \"/print three\"");
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    STRCMP_EQUAL("/print three", ptr_alias->command);
    STRCMP_EQUAL("%(nicks)", ptr_alias->completion);

    /* Change option to an empty value: alias is removed. */
    run_cmd_quiet ("/set alias.cmd.test_1 \"\"");
    CHECK(option_cmd ("test_1"));
    POINTERS_EQUAL(NULL, alias_search ("test_1"));

    /* Change option: alias is created again. */
    run_cmd_quiet ("/set alias.cmd.test_1 \"/print four\"");
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    STRCMP_EQUAL("/print four", ptr_alias->command);
    STRCMP_EQUAL("%(nicks)", ptr_alias->completion);

    /* Delete option: alias and completion are deleted. */
    run_cmd_quiet ("/unset alias.cmd.test_1");
    POINTERS_EQUAL(NULL, option_cmd ("test_1"));
    POINTERS_EQUAL(NULL, option_completion ("test_1"));
    POINTERS_EQUAL(NULL, alias_search ("test_1"));
}

/*
 * Test functions:
 *   alias_config_completion_new_option
 *   alias_config_completion_create_option_cb
 *   alias_config_completion_change_cb
 *   alias_config_completion_delete_cb
 */

TEST(AliasConfig, Completion)
{
    struct t_alias *ptr_alias;

    /* Alias not found: error. */
    record_start ();
    run_cmd ("/set alias.completion.test_1 \"%(nicks)\"");
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "alias: error creating completion for alias "
                     "\"test_1\": alias not found",
                     NULL);
    record_stop ();
    POINTERS_EQUAL(NULL, option_completion ("test_1"));

    run_cmd_quiet ("/alias add test_1 /print one");
    ptr_alias = alias_search ("test_1");
    CHECK(ptr_alias);
    POINTERS_EQUAL(NULL, ptr_alias->completion);

    /* Create option: completion is set in alias. */
    run_cmd_quiet ("/set alias.completion.test_1 \"%(nicks)\"");
    CHECK(option_completion ("test_1"));
    STRCMP_EQUAL("%(nicks)", ptr_alias->completion);

    /* Change option: completion is updated. */
    run_cmd_quiet ("/set alias.completion.test_1 \"%(buffers_names)\"");
    STRCMP_EQUAL("%(buffers_names)", ptr_alias->completion);

    /* Delete option: completion is removed from alias. */
    run_cmd_quiet ("/unset alias.completion.test_1");
    POINTERS_EQUAL(NULL, option_completion ("test_1"));
    POINTERS_EQUAL(ptr_alias, alias_search ("test_1"));
    POINTERS_EQUAL(NULL, ptr_alias->completion);
}

/*
 * Test functions:
 *   alias_config_update_cb
 */

TEST(AliasConfig, UpdateCb)
{
    struct t_hashtable *data_read;

    data_read = hashtable_new (32,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    CHECK(data_read);

    /* Config already up-to-date. */
    hashtable_set (data_read, "section", "cmd");
    hashtable_set (data_read, "option", "TEST");
    POINTERS_EQUAL(NULL,
                   alias_config_update_cb (NULL, NULL, alias_config_file,
                                           2, data_read));
    STRCMP_EQUAL("TEST", (const char *)hashtable_get (data_read, "option"));

    record_start ();

    /* Section/option missing, other section, name already in lower case. */
    hashtable_remove_all (data_read);
    POINTERS_EQUAL(NULL,
                   alias_config_update_cb (NULL, NULL, alias_config_file,
                                           1, data_read));
    hashtable_set (data_read, "section", "cmd");
    POINTERS_EQUAL(NULL,
                   alias_config_update_cb (NULL, NULL, alias_config_file,
                                           1, data_read));
    hashtable_set (data_read, "section", "xxx");
    hashtable_set (data_read, "option", "TEST");
    POINTERS_EQUAL(NULL,
                   alias_config_update_cb (NULL, NULL, alias_config_file,
                                           1, data_read));
    hashtable_set (data_read, "section", "cmd");
    hashtable_set (data_read, "option", "test");
    POINTERS_EQUAL(NULL,
                   alias_config_update_cb (NULL, NULL, alias_config_file,
                                           1, data_read));
    RECORD_CHECK_NO_MSG();

    /* Alias converted to lower case. */
    hashtable_set (data_read, "section", "cmd");
    hashtable_set (data_read, "option", "TEST");
    POINTERS_EQUAL(data_read,
                   alias_config_update_cb (NULL, NULL, alias_config_file,
                                           1, data_read));
    STRCMP_EQUAL("test", (const char *)hashtable_get (data_read, "option"));
    RECORD_CHECK_MSG("core.weechat", "",
                     "Alias converted to lower case: \"TEST\" => \"test\"",
                     NULL);
    record_stop ();

    /* Completion converted to lower case (no message). */
    record_start ();
    hashtable_set (data_read, "section", "completion");
    hashtable_set (data_read, "option", "TEST");
    POINTERS_EQUAL(data_read,
                   alias_config_update_cb (NULL, NULL, alias_config_file,
                                           1, data_read));
    STRCMP_EQUAL("test", (const char *)hashtable_get (data_read, "option"));
    RECORD_CHECK_NO_MSG();

    hashtable_free (data_read);
}

/*
 * Test functions:
 *   alias_config_reload
 */

TEST(AliasConfig, Reload)
{
    run_cmd_quiet ("/alias add test_1 /print one");
    CHECK(alias_search ("test_1"));
    CHECK(alias_search ("wii"));

    /* Reload: alias not saved in file is removed. */
    run_cmd_quiet ("/mute /reload alias");
    POINTERS_EQUAL(NULL, alias_search ("test_1"));
    POINTERS_EQUAL(NULL, option_cmd ("test_1"));
    CHECK(alias_search ("wii"));
    CHECK(option_cmd ("wii"));
    CHECK(alias_search ("msgbuf"));
    CHECK(option_completion ("msgbuf"));
}
