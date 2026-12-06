/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fset bar items */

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
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fset/fset.h"
#include "src/plugins/fset/fset-bar-item.h"
#include "src/plugins/fset/fset-buffer.h"
#include "src/plugins/fset/fset-option.h"

extern struct t_hashtable *fset_option_timer_options_changed;
extern struct t_hook *fset_option_timer_hook;

extern char *fset_bar_item_fset_cb (const void *pointer, void *data,
                                    struct t_gui_bar_item *item,
                                    struct t_gui_window *window,
                                    struct t_gui_buffer *buffer,
                                    struct t_hashtable *extra_info);
}

/* Options of the test config file, sorted by name. */
#define TEST_FSET_NUM_OPTIONS 5
#define TEST_FSET_LINE_BOOL 0
#define TEST_FSET_LINE_COL 1
#define TEST_FSET_LINE_ENUM 2
#define TEST_FSET_LINE_INT 3
#define TEST_FSET_LINE_STR 4

#define WEE_CHECK_BAR_ITEM(__line, __content)                           \
    fset_buffer_selected_line = __line;                                 \
    str = bar_item_content ();                                          \
    STRCMP_EQUAL(__content, str);                                       \
    free (str);

TEST_GROUP(FsetBarItem)
{
    struct t_config_file *config = NULL;
    struct t_config_section *section = NULL;

    /* Create an option in the test config file. */
    struct t_config_option *
    new_option (const char *name, const char *type, const char *description,
                const char *string_values, int min, int max,
                const char *default_value, int null_value_allowed)
    {
        struct t_config_option *ptr_option;

        ptr_option = config_file_new_option (
            config, section, name, type, description, string_values,
            min, max, default_value, NULL, null_value_allowed,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        CHECK(ptr_option);
        return ptr_option;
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

    /* Open the fset buffer with the options of the test config file. */
    void
    open_fset (int num_options)
    {
        run_cmd_quiet ("/fset f:test_fset");
        CHECK(fset_buffer);
        LONGS_EQUAL(num_options, arraylist_size (fset_options));
    }

    /*
     * Return the content of bar item "fset", without colors.
     *
     * Note: result must be freed after use.
     */
    char *
    bar_item_content ()
    {
        char *str, *str_decoded;

        str = fset_bar_item_fset_cb (NULL, NULL, NULL, gui_windows, NULL,
                                     NULL);
        if (!str)
            return NULL;
        str_decoded = gui_color_decode (str, NULL);
        free (str);
        return str_decoded;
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
        new_option ("bool", "boolean", "test option", NULL, 0, 0, "off", 0);
        new_option ("int", "integer", "test option", NULL, 0, 100, "10", 0);
        new_option ("str", "string", "test option", NULL, 0, 0, "value", 0);
        new_option ("col", "color", "test option", NULL, 0, 0, "blue", 0);
        new_option ("enum", "enum", "test option", "v1|v2|v3", 0, 0, "v2",
                    0);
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
 *   fset_bar_item_fset_cb
 */

TEST(FsetBarItem, Fset)
{
    char *str;

    /* No fset buffer. */
    WEE_CHECK_BAR_ITEM(TEST_FSET_LINE_BOOL, NULL);

    /* Option with no default value and no description. */
    new_option ("nul", "string", "", NULL, 0, 0, NULL, 1);

    open_fset (TEST_FSET_NUM_OPTIONS + 1);

    /* Invalid selected line. */
    WEE_CHECK_BAR_ITEM(TEST_FSET_NUM_OPTIONS + 1, NULL);

    WEE_CHECK_BAR_ITEM(
        0,
        "test_fset.sect.bool: test option [default: off]");
    WEE_CHECK_BAR_ITEM(
        1,
        "test_fset.sect.col: test option [default: blue]");
    WEE_CHECK_BAR_ITEM(
        2,
        "test_fset.sect.enum: test option "
        "[default: v2, values: v1, v2, v3]");
    WEE_CHECK_BAR_ITEM(
        3,
        "test_fset.sect.int: test option "
        "[default: 10, values: 0 ... 100]");
    WEE_CHECK_BAR_ITEM(
        4,
        "test_fset.sect.nul: (no description) [default: null]");
    WEE_CHECK_BAR_ITEM(
        5,
        "test_fset.sect.str: test option [default: \"value\"]");
}
