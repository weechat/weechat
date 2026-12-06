/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test alias completion functions */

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

extern int alias_completion_alias_cb (const void *pointer, void *data,
                                      const char *completion_item,
                                      struct t_gui_buffer *buffer,
                                      struct t_gui_completion *completion);
extern int alias_completion_alias_value_cb (const void *pointer, void *data,
                                            const char *completion_item,
                                            struct t_gui_buffer *buffer,
                                            struct t_gui_completion *completion);
}

/*
 * Check all words of a completion callback (separated by "|"), with the
 * command arguments and the word to complete.
 */
#define WEE_CHECK_COMPLETION(__words, __callback, __args, __base_word)  \
    str = run_completion (&alias_completion_##__callback##_cb,          \
                          __args, __base_word);                         \
    STRCMP_EQUAL(__words, str);                                         \
    free (str);

typedef int (t_test_completion_cb) (const void *pointer, void *data,
                                    const char *completion_item,
                                    struct t_gui_buffer *buffer,
                                    struct t_gui_completion *completion);

TEST_GROUP(AliasCompletion)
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
        run_cmd_quiet ("/mute /alias add test_2 /print two");
        run_cmd_quiet ("/mute /alias add test_1 /print one");
    }

    void teardown ()
    {
        run_cmd_quiet ("/mute /unset -mask alias.cmd.test_*");
    }
};

/*
 * Test functions:
 *   alias_completion_alias_cb
 */

TEST(AliasCompletion, Alias)
{
    char *str;

    str = run_completion (&alias_completion_alias_cb, NULL, NULL);
    CHECK(strstr (str, "|wii|"));
    CHECK(strstr (str, "|test_1|test_2|"));
    free (str);

    WEE_CHECK_COMPLETION("test_1|test_2", alias, NULL, "test");
}

/*
 * Test functions:
 *   alias_completion_alias_value_cb
 */

TEST(AliasCompletion, AliasValue)
{
    char *str;

    WEE_CHECK_COMPLETION("", alias_value, NULL, NULL);
    WEE_CHECK_COMPLETION("", alias_value, "", NULL);
    WEE_CHECK_COMPLETION("", alias_value, "add", NULL);
    WEE_CHECK_COMPLETION("", alias_value, "add xxx", NULL);
    WEE_CHECK_COMPLETION("/print one", alias_value, "add test_1", NULL);
    WEE_CHECK_COMPLETION("/print two", alias_value,
                         "addcompletion %(nicks) test_2", NULL);
    WEE_CHECK_COMPLETION("/print one", alias_value, "test_1", NULL);
}
