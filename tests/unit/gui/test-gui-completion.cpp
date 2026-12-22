/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test completion functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/weechat.h"
#include "src/core/core-arraylist.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-completion.h"
#include "src/plugins/plugin.h"

extern void gui_completion_find_context (struct t_gui_completion *completion,
                                         const char *data, int pos);
extern int gui_completion_common_prefix_size (struct t_arraylist *list,
                                              const char *utf_char);
extern void gui_completion_partial_build_list (
    struct t_gui_completion *completion, int common_prefix_size);
extern struct t_gui_completion_word *gui_completion_partial_list_add (
    struct t_gui_completion *completion, const char *word, int count);
extern void gui_completion_free_data (struct t_gui_completion *completion);
}

#define WEE_CHECK_CONTEXT(__context, __arg_index, __base_word,          \
                          __position_replace, __args, __data, __pos)    \
    completion = gui_completion_new (NULL, gui_buffers);                \
    CHECK(completion);                                                  \
    gui_completion_find_context (completion, __data, __pos);            \
    LONGS_EQUAL(__context, completion->context);                        \
    LONGS_EQUAL(__arg_index, completion->base_command_arg_index);       \
    STRCMP_EQUAL(__base_word, completion->base_word);                   \
    LONGS_EQUAL(__position_replace, completion->position_replace);      \
    STRCMP_EQUAL(__args, completion->args);                             \
    gui_completion_free (completion);

#define WEE_CHECK_SEARCH(__word_found, __data, __pos)                   \
    completion = gui_completion_new (NULL, gui_buffers);                \
    CHECK(completion);                                                  \
    gui_completion_search (completion, __data, __pos, 1);               \
    STRCMP_EQUAL(__word_found, completion->word_found);                 \
    gui_completion_free (completion);

TEST_GROUP(GuiCompletion)
{
};

/*
 * Test functions:
 *   gui_completion_valid
 */

TEST(GuiCompletion, Valid)
{
    struct t_gui_completion *completion;
    int dummy;

    LONGS_EQUAL(0, gui_completion_valid (NULL));
    LONGS_EQUAL(0, gui_completion_valid ((struct t_gui_completion *)0x1));

    /* Stack address: it can never be a completion (allocated on heap). */
    LONGS_EQUAL(0, gui_completion_valid ((struct t_gui_completion *)&dummy));

    /* Completion of core buffer. */
    LONGS_EQUAL(1, gui_completion_valid (gui_buffers->completion));

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    LONGS_EQUAL(1, gui_completion_valid (completion));
    gui_completion_free (completion);
    LONGS_EQUAL(0, gui_completion_valid (completion));
}

/*
 * Test functions:
 *   gui_completion_new
 *   gui_completion_free
 */

TEST(GuiCompletion, NewFree)
{
    struct t_gui_completion *completion;

    POINTERS_EQUAL(NULL, gui_completion_new (NULL, NULL));

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    POINTERS_EQUAL(NULL, completion->plugin);
    POINTERS_EQUAL(gui_buffers, completion->buffer);
    LONGS_EQUAL(1, hashtable_has_key (gui_completion_pointers, completion));
    LONGS_EQUAL(1, hashtable_has_key (gui_completion_pointers,
                                      gui_buffers->completion));

    gui_completion_free (completion);
    LONGS_EQUAL(0, hashtable_has_key (gui_completion_pointers, completion));
    LONGS_EQUAL(1, hashtable_has_key (gui_completion_pointers,
                                      gui_buffers->completion));

    /* Test free of NULL completion. */
    gui_completion_free (NULL);
}

/*
 * Test functions with an invalid completion:
 *   gui_completion_free
 *   gui_completion_list_add
 *   gui_completion_search
 *   gui_completion_get_string
 *   gui_completion_set
 */

TEST(GuiCompletion, InvalidCompletion)
{
    struct t_gui_completion *completion, completion_not_in_list;

    /* Completion not in list: it must not be used. */
    memset (&completion_not_in_list, 0, sizeof (completion_not_in_list));
    completion_not_in_list.base_word = (char *)"test";
    gui_completion_list_add (&completion_not_in_list, "test", 0, "end");
    LONGS_EQUAL(0,
                gui_completion_search (&completion_not_in_list, "/help", 5, 1));
    STRCMP_EQUAL(NULL,
                 gui_completion_get_string (&completion_not_in_list,
                                            "base_word"));
    gui_completion_set (&completion_not_in_list, "add_space", "1");
    LONGS_EQUAL(0, completion_not_in_list.add_space);
    gui_completion_free (&completion_not_in_list);

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_set (completion, "add_space", "0");
    LONGS_EQUAL(0, completion->add_space);
    gui_completion_set (completion, "add_space", "1");
    LONGS_EQUAL(1, completion->add_space);
    gui_completion_free (completion);

    /* Completion freed: it must not be used. */
    gui_completion_list_add (completion, "test", 0, "end");
    LONGS_EQUAL(0, gui_completion_search (completion, "/help", 5, 1));
    STRCMP_EQUAL(NULL, gui_completion_get_string (completion, "base_word"));
    gui_completion_set (completion, "add_space", "0");
    gui_completion_free (completion);
}

/*
 * Test functions:
 *   gui_completion_list_add (invalid UTF-8 chars)
 */

TEST(GuiCompletion, ListAddInvalidUtf8)
{
    struct t_gui_completion *completion;
    struct t_gui_completion_word *ptr_word;
    char expected[256];

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);

    /* Word (not a nick). */
    gui_completion_list_add (completion, "a\x80\x80\x80", 0,
                             WEECHAT_LIST_POS_END);
    LONGS_EQUAL(1, arraylist_size (completion->list));
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->list, 0);
    STRCMP_EQUAL("a???", ptr_word->word);

    /* Nick at beginning of input: nick completer is added. */
    gui_completion_list_add (completion, "b\xc3", 1, WEECHAT_LIST_POS_END);
    LONGS_EQUAL(2, arraylist_size (completion->list));
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->list, 1);
    snprintf (expected, sizeof (expected), "b?%s",
              CONFIG_STRING(config_completion_nick_completer));
    STRCMP_EQUAL(expected, ptr_word->word);

    gui_completion_free (completion);

    /*
     * Word is compared to base word after invalid UTF-8 chars are replaced:
     * "\xc1\x81" is an invalid (overlong) encoding of "A".
     */
    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    completion->base_word = strdup ("A");
    gui_completion_list_add (completion, "\xc1\x81" "bc", 0,
                             WEECHAT_LIST_POS_END);
    LONGS_EQUAL(0, arraylist_size (completion->list));
    gui_completion_list_add (completion, "A\x80", 0, WEECHAT_LIST_POS_END);
    LONGS_EQUAL(1, arraylist_size (completion->list));
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->list, 0);
    STRCMP_EQUAL("A?", ptr_word->word);
    gui_completion_free (completion);
}

/*
 * Test functions:
 *   gui_completion_common_prefix_size
 */

TEST(GuiCompletion, CommonPrefixSize)
{
    struct t_gui_completion *completion;

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_list_add (completion, "abc", 0, WEECHAT_LIST_POS_END);
    LONGS_EQUAL(3, gui_completion_common_prefix_size (completion->list, NULL));
    gui_completion_free (completion);

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_list_add (completion, "FlashCode", 0, WEECHAT_LIST_POS_END);
    gui_completion_list_add (completion, "flashy", 0, WEECHAT_LIST_POS_END);
    gui_completion_list_add (completion, "flashouille", 0,
                             WEECHAT_LIST_POS_END);
    LONGS_EQUAL(5, gui_completion_common_prefix_size (completion->list, NULL));
    LONGS_EQUAL(5, gui_completion_common_prefix_size (completion->list, "f"));
    LONGS_EQUAL(9, gui_completion_common_prefix_size (completion->list, "x"));
    gui_completion_free (completion);

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_list_add (completion, "ab", 0, WEECHAT_LIST_POS_END);
    gui_completion_list_add (completion, "abc", 0, WEECHAT_LIST_POS_END);
    LONGS_EQUAL(2, gui_completion_common_prefix_size (completion->list, NULL));
    gui_completion_free (completion);

    /* Size is a number of chars: "k" and Kelvin sign have different sizes. */
    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_list_add (completion, "xkaa", 0, WEECHAT_LIST_POS_END);
    gui_completion_list_add (completion, "x\u212aab", 0, WEECHAT_LIST_POS_END);
    LONGS_EQUAL(3, gui_completion_common_prefix_size (completion->list, NULL));
    gui_completion_free (completion);

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_list_add (completion, "x\u212aab", 0, WEECHAT_LIST_POS_END);
    gui_completion_list_add (completion, "xkaa", 0, WEECHAT_LIST_POS_END);
    LONGS_EQUAL(3, gui_completion_common_prefix_size (completion->list, NULL));
    gui_completion_free (completion);
}

/*
 * Test functions with completion lists not allocated:
 *   gui_completion_list_add
 *   gui_completion_partial_list_add
 *   gui_completion_stop
 *   gui_completion_free
 */

TEST(GuiCompletion, ListsNull)
{
    struct t_gui_completion *completion;

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_free_data (completion);
    POINTERS_EQUAL(NULL, completion->list);
    POINTERS_EQUAL(NULL, completion->partial_list);

    gui_completion_list_add (completion, "test", 0, WEECHAT_LIST_POS_END);
    POINTERS_EQUAL(NULL, completion->list);
    POINTERS_EQUAL(NULL, gui_completion_partial_list_add (completion,
                                                          "test", 0));
    POINTERS_EQUAL(NULL, completion->partial_list);
    gui_completion_stop (completion);
    LONGS_EQUAL(-1, completion->position);

    gui_completion_free (completion);
}

/*
 * Test functions:
 *   gui_completion_partial_build_list
 */

TEST(GuiCompletion, PartialBuildList)
{
    struct t_gui_completion *completion;
    struct t_gui_completion_word *ptr_word;

    /* Common prefix "xka": "k" and Kelvin sign have different sizes. */
    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_list_add (completion, "xkaa", 0, WEECHAT_LIST_POS_END);
    gui_completion_list_add (completion, "x\u212aab", 0, WEECHAT_LIST_POS_END);
    gui_completion_partial_build_list (completion, 3);
    LONGS_EQUAL(2, arraylist_size (completion->partial_list));
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->partial_list, 0);
    STRCMP_EQUAL("a", ptr_word->word);
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->partial_list, 1);
    STRCMP_EQUAL("b", ptr_word->word);
    gui_completion_free (completion);

    /* Common prefix "x", then prefix "\u212aa" (2 chars, 4 bytes). */
    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);
    gui_completion_list_add (completion, "x\u212aab", 0, WEECHAT_LIST_POS_END);
    gui_completion_list_add (completion, "x\u212aac", 0, WEECHAT_LIST_POS_END);
    gui_completion_partial_build_list (completion, 1);
    LONGS_EQUAL(1, arraylist_size (completion->partial_list));
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->partial_list, 0);
    STRCMP_EQUAL("\u212aa", ptr_word->word);
    gui_completion_free (completion);
}

int
test_completion_command_cb (const void *pointer, void *data,
                            struct t_gui_buffer *buffer,
                            int argc, char **argv, char **argv_eol)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;
    (void) argc;
    (void) argv;
    (void) argv_eol;

    return WEECHAT_RC_OK;
}

int
test_completion_empty_cb (const void *pointer, void *data,
                          const char *completion_item,
                          struct t_gui_buffer *buffer,
                          struct t_gui_completion *completion)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) completion_item;
    (void) buffer;
    (void) completion;

    return WEECHAT_RC_OK;
}

int
test_completion_words_cb (const void *pointer, void *data,
                          const char *completion_item,
                          struct t_gui_buffer *buffer,
                          struct t_gui_completion *completion)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) completion_item;
    (void) buffer;

    gui_completion_list_add (completion, "abc_word", 0, WEECHAT_LIST_POS_SORT);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_completion_search (command argument with custom completion)
 */

TEST(GuiCompletion, SearchCustomCompletion)
{
    struct t_gui_completion *completion;
    struct t_hook *hook_cmd, *hook_cplt_empty, *hook_cplt_words;

    config_file_option_set (config_completion_default_template,
                            "abc_default", 1);

    hook_cmd = hook_command (NULL, "test_cplt", "", "", "",
                             "%(test_cplt_empty) %(test_cplt_words)",
                             &test_completion_command_cb, NULL, NULL);
    CHECK(hook_cmd);
    hook_cplt_empty = hook_completion (NULL, "test_cplt_empty", "",
                                       &test_completion_empty_cb, NULL, NULL);
    CHECK(hook_cplt_empty);
    hook_cplt_words = hook_completion (NULL, "test_cplt_words", "",
                                       &test_completion_words_cb, NULL, NULL);
    CHECK(hook_cplt_words);

    completion = gui_completion_new (NULL, gui_buffers);
    CHECK(completion);

    /* Custom completion without words: nothing is completed. */
    gui_completion_search (completion, "/test_cplt abc", 14, 1);
    LONGS_EQUAL(1, completion->template_custom_completion);
    STRCMP_EQUAL(NULL, completion->word_found);

    /* Same completion again: still nothing completed. */
    gui_completion_search (completion, "/test_cplt abc", 14, 1);
    STRCMP_EQUAL(NULL, completion->word_found);

    /* Custom completion with words. */
    gui_completion_search (completion, "/test_cplt x abc", 16, 1);
    LONGS_EQUAL(1, completion->template_custom_completion);
    STRCMP_EQUAL("abc_word", completion->word_found);

    /* No template for argument: fallback on default template. */
    gui_completion_search (completion, "/test_cplt x y abc", 18, 1);
    LONGS_EQUAL(0, completion->template_custom_completion);
    STRCMP_EQUAL("abc_default", completion->word_found);

    gui_completion_free (completion);

    unhook (hook_cplt_words);
    unhook (hook_cplt_empty);
    unhook (hook_cmd);

    config_file_option_reset (config_completion_default_template, 1);
}

/*
 * Test functions:
 *   gui_completion_find_context
 */

TEST(GuiCompletion, FindContext)
{
    struct t_gui_completion *completion;

    /* No command (auto completion is disabled with an empty base word). */
    WEE_CHECK_CONTEXT(GUI_COMPLETION_NULL, 0, "", 0, NULL, "", 0);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_AUTO, 0, "hel", 0, NULL, "hel", 3);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_AUTO, 0, "wor", 6, NULL,
                      "hello wor xyz", 9);

    /* Command, cursor at end. */
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND, 0, "hel", 1, NULL, "/hel", 4);

    /* Command, cursor in the word, text after the cursor. */
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND, 0, "he", 1, NULL, "/hel", 3);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND, 0, "he", 1, NULL,
                      "/hel xyz", 3);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND, 0, "hel", 1, NULL,
                      "/hel xyz", 4);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND, 0, "hel", 1, NULL,
                      "/hel  x y z", 4);

    /* Command argument, cursor at end. */
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 1, "", 6, "",
                      "/help ", 6);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 1, "filte", 6, "filte",
                      "/help filte", 11);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 1, "filte", 8, "filte",
                      "/help   filte", 13);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 2, "b", 8, "a b",
                      "/help a b", 9);

    /* Command argument, text after the cursor. */
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 1, "filte", 6,
                      "filte xyz", "/help filte xyz", 11);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 1, "fil", 6,
                      "filte xyz", "/help filte xyz", 9);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 1, "filte", 6,
                      "filte  x y z", "/help filte  x y z", 11);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 2, "b", 8, "a b c",
                      "/help a b c", 9);

    /* Cursor after a space, before text. */
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 1, "", 6, "xyz",
                      "/help xyz", 6);
    WEE_CHECK_CONTEXT(GUI_COMPLETION_COMMAND_ARG, 2, "", 8, "a xyz",
                      "/help a xyz", 8);
}

/*
 * Test functions:
 *   gui_completion_search (text after the cursor)
 */

TEST(GuiCompletion, SearchTextAfterCursor)
{
    struct t_gui_completion *completion;

    /* Command. */
    WEE_CHECK_SEARCH("help", "/hel", 4);
    WEE_CHECK_SEARCH("help", "/hel xyz", 4);
    WEE_CHECK_SEARCH("help", "/he xyz", 3);

    /* Command argument. */
    WEE_CHECK_SEARCH("filter", "/help filte", 11);
    WEE_CHECK_SEARCH("filter", "/help filte xyz", 11);
    WEE_CHECK_SEARCH("filter", "/help filte  x y z", 11);
}
