/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test hook command functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#ifndef HAVE_CONFIG_H
#define HAVE_CONFIG_H
#endif
#include <stdlib.h>
#include "src/core/weechat.h"
#include "src/core/core-hook.h"
#include "src/core/hook/hook-command.h"
#include "src/gui/gui-color.h"
#include "src/plugins/plugin.h"

extern char *hook_command_remove_raw_markers (const char *string);
}

TEST_GROUP(HookCommand)
{
};

/*
 * Callback for test commands (does nothing).
 */

int
test_hook_command_cb (const void *pointer, void *data,
                      struct t_gui_buffer *buffer,
                      int argc, char **argv, char **argv_eol)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;
    (void) argc;
    (void) argv;
    (void) argv_eol;

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   hook_command_get_description
 */

TEST(HookCommand, GetDescription)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_search
 */

TEST(HookCommand, Search)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_build_completion
 */

TEST(HookCommand, BuildCompletion)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_remove_raw_markers
 */

TEST(HookCommand, RemoveRawMarkers)
{
    char *str;

    WEE_TEST_STR(NULL, hook_command_remove_raw_markers (NULL));
    WEE_TEST_STR("", hook_command_remove_raw_markers (""));

    WEE_TEST_STR("test", hook_command_remove_raw_markers ("test"));
    WEE_TEST_STR("[test] raw[x", hook_command_remove_raw_markers ("[test] raw[x"));

    WEE_TEST_STR("", hook_command_remove_raw_markers ("raw[]"));
    WEE_TEST_STR("x", hook_command_remove_raw_markers ("raw[x]"));
    WEE_TEST_STR("x test", hook_command_remove_raw_markers ("raw[x] test"));
    WEE_TEST_STR("[test] ", hook_command_remove_raw_markers ("[test] raw[]"));
    WEE_TEST_STR("[test] x", hook_command_remove_raw_markers ("[test] raw[x]"));
    WEE_TEST_STR("[test] x y", hook_command_remove_raw_markers ("[test] raw[x] raw[y]"));
}

/*
 * Test functions:
 *   hook_command_arraylist_arg_desc_free
 *   hook_command_format_args_description
 */

TEST(HookCommand, FormatArgsDescription)
{
    char *str;

    WEE_TEST_STR(NULL, hook_command_format_args_description (NULL));
    WEE_TEST_STR("", hook_command_format_args_description (""));

    WEE_TEST_STR("test format args desc",
                 hook_command_format_args_description (
                     "test format args desc"));
    WEE_TEST_STR("raw[list]: list all bars",
                 hook_command_format_args_description (
                     "raw[list]: list all bars"));

    WEE_TEST_STR("        list: list all bars\n"
                 "sub-command2: some other sub-command",
                 hook_command_format_args_description (
                     WEECHAT_HOOK_COMMAND_STR_FORMATTED "\n"
                     "raw[list]: list all bars\n"
                     "raw[sub-command2]: some other sub-command"));

    WEE_TEST_STR("    list: list all things\n"
                 "listfull: list all things (verbose)\n"
                 "    name: name of the thing\n"
                 "    type: the type:\n"
                 "          type1: first type\n"
                 "          type2: second type\n"
                 "\n"
                 "This is another line: test.",
                 hook_command_format_args_description (
                     WEECHAT_HOOK_COMMAND_STR_FORMATTED "\n"
                     "raw[list]: list all things\n"
                     "raw[listfull]: list all things (verbose)\n"
                     "name: name of the thing\n"
                     "type: the type:\n"
                     "> raw[type1]: first type\n"
                     "> raw[type2]: second type\n"
                     "\n"
                     "This is another line: test."));
}

/*
 * Test functions:
 *   hook_command_format_help
 */

TEST(HookCommand, FormatHelp)
{
    struct t_hook *ptr_hook;
    char *str_help, *str;

    POINTERS_EQUAL(NULL, hook_command_format_help (NULL));

    /* Command without args, description and args description */
    ptr_hook = hook_command (NULL, "test_format_help", NULL, NULL, NULL,
                             NULL, &test_hook_command_cb, NULL, NULL);
    CHECK(ptr_hook);
    str_help = hook_command_format_help (ptr_hook);
    CHECK(str_help);
    WEE_TEST_STR("[core]  /test_format_help  ",
                 gui_color_decode (str_help, NULL));
    free (str_help);
    unhook (ptr_hook);

    /* Command with args and description, without args description */
    ptr_hook = hook_command (
        NULL, "test_format_help",
        "description of command",
        "arg1 <name> || -all",
        NULL,
        NULL, &test_hook_command_cb, NULL, NULL);
    CHECK(ptr_hook);
    str_help = hook_command_format_help (ptr_hook);
    CHECK(str_help);
    WEE_TEST_STR("[core]  /test_format_help  arg1 <name>\n"
                 "                           -all\n"
                 "\n"
                 "description of command",
                 gui_color_decode (str_help, NULL));
    free (str_help);
    unhook (ptr_hook);

    /* Command with args, description and args description */
    ptr_hook = hook_command (
        NULL, "test_format_help",
        "description of command",
        "arg1 <name>   ||   arg2 [<number>] || -all",
        "name: the name\n"
        "number: the number",
        NULL, &test_hook_command_cb, NULL, NULL);
    CHECK(ptr_hook);
    str_help = hook_command_format_help (ptr_hook);
    CHECK(str_help);
    WEE_TEST_STR("[core]  /test_format_help  arg1 <name>\n"
                 "                           arg2 [<number>]\n"
                 "                           -all\n"
                 "\n"
                 "description of command\n"
                 "\n"
                 "name: the name\n"
                 "number: the number",
                 gui_color_decode (str_help, NULL));
    free (str_help);
    unhook (ptr_hook);

    /* Command with subplugin (for example a script) */
    ptr_hook = hook_command (NULL, "test_format_help", NULL,
                             "arg1 || arg2", NULL,
                             NULL, &test_hook_command_cb, NULL, NULL);
    CHECK(ptr_hook);
    hook_set (ptr_hook, "subplugin", "myscript");
    str_help = hook_command_format_help (ptr_hook);
    CHECK(str_help);
    WEE_TEST_STR("[core/myscript]  /test_format_help  arg1\n"
                 "                                    arg2",
                 gui_color_decode (str_help, NULL));
    free (str_help);
    unhook (ptr_hook);
}

/*
 * Test functions:
 *   hook_command
 */

TEST(HookCommand, Command)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_exec
 */

TEST(HookCommand, CommandExec)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_similar_get_relevance
 */

TEST(HookCommand, CommandSimilarGetRelevance)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_similar_cmp_cb
 */

TEST(HookCommand, CommandSimilarCmpCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_similar_free_cb
 */

TEST(HookCommand, CommandSimilarFreeCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_build_list_similar_commands
 */

TEST(HookCommand, CommandBuildListSimilarCommands)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_display_error_unknown
 */

TEST(HookCommand, CommandDisplayErrorUnknown)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_free_data
 */

TEST(HookCommand, CommandFreeData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_add_to_infolist
 */

TEST(HookCommand, CommandAddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_print_log
 */

TEST(HookCommand, CommandPrintLog)
{
    /* TODO: write tests */
}
