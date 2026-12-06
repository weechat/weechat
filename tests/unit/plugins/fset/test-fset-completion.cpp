/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fset completion functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-completion.h"
#include "src/plugins/weechat-plugin.h"

extern int fset_completion_option_cb (const void *pointer, void *data,
                                      const char *completion_item,
                                      struct t_gui_buffer *buffer,
                                      struct t_gui_completion *completion);
}

TEST_GROUP(FsetCompletion)
{
    struct t_config_file *config = NULL;

    /*
     * Run the completion callback and return all words of the completion
     * list, separated by "|".
     *
     * Note: result must be freed after use.
     */

    char *run_completion (const char *base_word)
    {
        struct t_gui_completion *completion;
        char **words;
        int i, size;

        completion = gui_completion_new (NULL, gui_buffers);
        CHECK(completion);
        completion->base_word = (base_word) ? strdup (base_word) : NULL;
        LONGS_EQUAL(WEECHAT_RC_OK,
                    fset_completion_option_cb (NULL, NULL, NULL,
                                               gui_buffers, completion));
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

    /* Create a section in the test config file. */
    struct t_config_section *
    new_section (const char *name)
    {
        struct t_config_section *ptr_section;

        ptr_section = config_file_new_section (
            config, name, 0, 0,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        CHECK(ptr_section);
        return ptr_section;
    }

    /* Create an option in a section of the test config file. */
    void
    new_option (struct t_config_section *section, const char *name)
    {
        CHECK(config_file_new_option (
                  config, section, name, "boolean", "test option", NULL,
                  0, 0, "off", NULL, 0,
                  NULL, NULL, NULL,
                  NULL, NULL, NULL,
                  NULL, NULL, NULL));
    }

    void setup ()
    {
        struct t_config_section *ptr_section;

        config = config_file_new (NULL, "zzfset", NULL, NULL, NULL);
        CHECK(config);
        new_section ("zzempty");
        ptr_section = new_section ("zzsect");
        new_option (ptr_section, "zzopt_aa_bb");
        new_option (ptr_section, "zzother");
        new_option (ptr_section, "_zzsep__zz2_");
    }

    void teardown ()
    {
        config_file_free (config);
        config = NULL;
    }
};

/*
 * Test functions:
 *   fset_completion_option_cb
 */

TEST(FsetCompletion, Option)
{
    char *str;

    /* All options. */
    str = run_completion (NULL);
    CHECK(strstr (str, "|weechat|"));
    CHECK(strstr (str, "|look|"));
    CHECK(strstr (str, "|buffer_time_format|"));
    CHECK(strstr (str, "|zzopt_aa_bb|"));
    free (str);

    /*
     * Options of the test config file: config and section names (only
     * sections with options), option names and words of option names.
     */
    str = run_completion ("zz");
    STRCMP_EQUAL("zz2|zzfset|zzopt|zzopt_aa_bb|zzother|zzsect|zzsep", str);
    free (str);
}
