/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fset info and infolists */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-infolist.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fset/fset.h"
#include "src/plugins/fset/fset-buffer.h"
#include "src/plugins/fset/fset-option.h"

extern struct t_hashtable *fset_option_timer_options_changed;
extern struct t_hook *fset_option_timer_hook;
}

/* Options of the test config file, sorted by name. */
#define TEST_FSET_NUM_OPTIONS 5
#define TEST_FSET_LINE_INT 3

TEST_GROUP(FsetInfo)
{
    struct t_config_file *config = NULL;
    struct t_config_section *section = NULL;

    /* Create an option in the test config file. */
    void
    new_option (const char *name, const char *type, const char *string_values,
                int min, int max, const char *default_value)
    {
        CHECK(config_file_new_option (
                  config, section, name, type, "test option", string_values,
                  min, max, default_value, NULL, 0,
                  NULL, NULL, NULL,
                  NULL, NULL, NULL,
                  NULL, NULL, NULL));
    }

    /*
     * Remove the timer used to refresh the fset buffer and the options
     * changed.
     */
    void
    remove_timer ()
    {
        if (fset_option_timer_hook)
        {
            unhook (fset_option_timer_hook);
            fset_option_timer_hook = NULL;
        }
        hashtable_remove_all (fset_option_timer_options_changed);
    }

    /*
     * Get infolist "fset_option" and return the names of options,
     * separated by "|", NULL if the infolist is not returned.
     *
     * Note: result must be freed after use.
     */
    char *
    infolist_names (void *pointer, const char *arguments)
    {
        struct t_infolist *infolist;
        char **names;

        infolist = hook_infolist_get (NULL, "fset_option", pointer,
                                      arguments);
        if (!infolist)
            return NULL;
        names = string_dyn_alloc (256);
        CHECK(names);
        while (infolist_next (infolist))
        {
            if ((*names)[0])
                string_dyn_concat (names, "|", -1);
            string_dyn_concat (names, infolist_string (infolist, "name"), -1);
        }
        infolist_free (infolist);
        return string_dyn_free (names, 0);
    }

    void setup ()
    {
        config = config_file_new (NULL, "test_fset", NULL, NULL, NULL);
        CHECK(config);
        section = config_file_new_section (
            config, "sect", 0, 0,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        CHECK(section);
        new_option ("bool", "boolean", NULL, 0, 0, "off");
        new_option ("int", "integer", NULL, 0, 100, "10");
        new_option ("str", "string", NULL, 0, 0, "value");
        new_option ("col", "color", NULL, 0, 0, "blue");
        new_option ("enum", "enum", "v1|v2|v3", 0, 0, "v2");
    }

    void teardown ()
    {
        if (fset_buffer)
            gui_buffer_close (fset_buffer);
        remove_timer ();
        arraylist_clear (fset_options);
        fset_option_count_marked = 0;
        fset_option_set_filter (NULL);
        fset_option_set_max_length_fields_all ();
        fset_buffer_selected_line = 0;
        config_file_free (config);
        config = NULL;
    }
};

/*
 * Test functions:
 *   fset_info_infolist_fset_option_cb
 */

TEST(FsetInfo, InfolistFsetOption)
{
    char *str;

    /* No options. */
    str = infolist_names (NULL, NULL);
    STRCMP_EQUAL("", str);
    free (str);

    run_cmd_quiet ("/fset f:test_fset");
    CHECK(fset_buffer);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));

    /* Invalid pointer. */
    POINTERS_EQUAL(NULL, infolist_names (config, NULL));

    /* One option. */
    str = infolist_names (arraylist_get (fset_options, TEST_FSET_LINE_INT),
                          NULL);
    STRCMP_EQUAL("test_fset.sect.int", str);
    free (str);

    /* All options. */
    str = infolist_names (NULL, NULL);
    STRCMP_EQUAL("test_fset.sect.bool|test_fset.sect.col|"
                 "test_fset.sect.enum|test_fset.sect.int|"
                 "test_fset.sect.str",
                 str);
    free (str);
    str = infolist_names (NULL, "");
    STRCMP_EQUAL("test_fset.sect.bool|test_fset.sect.col|"
                 "test_fset.sect.enum|test_fset.sect.int|"
                 "test_fset.sect.str",
                 str);
    free (str);

    /* Options matching a mask. */
    str = infolist_names (NULL, "*.sect.*n*");
    STRCMP_EQUAL("test_fset.sect.enum|test_fset.sect.int", str);
    free (str);
    str = infolist_names (NULL, "xxx*");
    STRCMP_EQUAL("", str);
    free (str);
}
