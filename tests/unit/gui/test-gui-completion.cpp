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

extern int gui_completion_common_prefix_size (struct t_arraylist *list,
                                              const char *utf_char);
extern void gui_completion_partial_build_list (
    struct t_gui_completion *completion, int common_prefix_size);
extern struct t_gui_completion_word *gui_completion_partial_list_add (
    struct t_gui_completion *completion, const char *word, int count);
extern void gui_completion_free_data (struct t_gui_completion *completion);
}

TEST_GROUP(GuiCompletion)
{
};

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

    /* word (not a nick) */
    gui_completion_list_add (completion, "a\x80\x80\x80", 0,
                             WEECHAT_LIST_POS_END);
    LONGS_EQUAL(1, arraylist_size (completion->list));
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->list, 0);
    STRCMP_EQUAL("a???", ptr_word->word);

    /* nick at beginning of input: nick completer is added */
    gui_completion_list_add (completion, "b\xc3", 1, WEECHAT_LIST_POS_END);
    LONGS_EQUAL(2, arraylist_size (completion->list));
    ptr_word = (struct t_gui_completion_word *)arraylist_get (
        completion->list, 1);
    snprintf (expected, sizeof (expected), "b?%s",
              CONFIG_STRING(config_completion_nick_completer));
    STRCMP_EQUAL(expected, ptr_word->word);

    gui_completion_free (completion);

    /*
     * word is compared to base word after invalid UTF-8 chars are replaced:
     * "\xc1\x81" is an invalid (overlong) encoding of "A"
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

    /* size is a number of chars: "k" and Kelvin sign have different sizes */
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

    /* common prefix "xka": "k" and Kelvin sign have different sizes */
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

    /* common prefix "x", then prefix "\u212aa" (2 chars, 4 bytes) */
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
