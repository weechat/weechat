/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test bar functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/gui/gui-bar.h"

extern struct t_gui_bar *gui_bar_search_with_option_name (const char *option_name);
}

TEST_GROUP(GuiBar)
{
};

/*
 * Test functions:
 *   gui_bar_valid
 */

TEST(GuiBar, Valid)
{
    int dummy;

    LONGS_EQUAL(0, gui_bar_valid (NULL));
    LONGS_EQUAL(0, gui_bar_valid ((struct t_gui_bar *)0x1));

    LONGS_EQUAL(1, gui_bar_valid (gui_bars));

    /* Stack address: it can never be a bar (allocated on heap). */
    LONGS_EQUAL(0, gui_bar_valid ((struct t_gui_bar *)&dummy));
}

/*
 * Test functions:
 *   gui_bar_search_default_bar
 */

TEST(GuiBar, SearchDefaultBar)
{
    int i;

    LONGS_EQUAL(-1, gui_bar_search_default_bar (NULL));
    LONGS_EQUAL(-1, gui_bar_search_default_bar (""));
    LONGS_EQUAL(-1, gui_bar_search_default_bar ("zzz"));

    for (i = 0; i < GUI_BAR_NUM_DEFAULT_BARS; i++)
    {
        LONGS_EQUAL(i, gui_bar_search_default_bar (gui_bar_default_name[i]));
    }
}

/*
 * Test functions:
 *   gui_bar_search_option
 */

TEST(GuiBar, SearchOption)
{
    int i;

    LONGS_EQUAL(-1, gui_bar_search_option (NULL));
    LONGS_EQUAL(-1, gui_bar_search_option (""));
    LONGS_EQUAL(-1, gui_bar_search_option ("zzz"));

    for (i = 0; i < GUI_BAR_NUM_OPTIONS; i++)
    {
        LONGS_EQUAL(i, gui_bar_search_option (gui_bar_option_string[i]));
    }
}

/*
 * Test functions:
 *   gui_bar_search_type
 */

TEST(GuiBar, SearchType)
{
    int i;

    LONGS_EQUAL(-1, gui_bar_search_type (NULL));
    LONGS_EQUAL(-1, gui_bar_search_type (""));
    LONGS_EQUAL(-1, gui_bar_search_type ("zzz"));

    for (i = 0; i < GUI_BAR_NUM_TYPES; i++)
    {
        LONGS_EQUAL(i, gui_bar_search_type (gui_bar_type_string[i]));
    }
}

/*
 * Test functions:
 *   gui_bar_search_position
 */

TEST(GuiBar, SearchPosition)
{
    int i;

    LONGS_EQUAL(-1, gui_bar_search_position (NULL));
    LONGS_EQUAL(-1, gui_bar_search_position (""));
    LONGS_EQUAL(-1, gui_bar_search_position ("zzz"));

    for (i = 0; i < GUI_BAR_NUM_POSITIONS; i++)
    {
        LONGS_EQUAL(i, gui_bar_search_position (gui_bar_position_string[i]));
    }
}

/*
 * Test functions:
 *   gui_bar_check_size_add
 */

TEST(GuiBar, CheckSizeAdd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_get_filling
 */

TEST(GuiBar, GetFilling)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_find_pos
 */

TEST(GuiBar, FindPos)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_insert
 */

TEST(GuiBar, Insert)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_check_conditions
 */

TEST(GuiBar, CheckConditions)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_root_get_size
 */

TEST(GuiBar, RootGetSize)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_search
 */

TEST(GuiBar, Search)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_search_with_option_name
 */

TEST(GuiBar, SearchWithOptionName)
{
    struct t_gui_bar *bar1, *bar2;

    bar1 = gui_bar_new ("test", "0", "0", "window", "", "top",
                        "horizontal", "vertical", "1", "0",
                        "default", "cyan", "default", "default",
                        "off", "time");
    CHECK(bar1);
    bar2 = gui_bar_new ("test.dots", "0", "0", "window", "", "top",
                        "horizontal", "vertical", "1", "0",
                        "default", "cyan", "default", "default",
                        "off", "time");
    CHECK(bar2);

    POINTERS_EQUAL(NULL, gui_bar_search_with_option_name (NULL));
    POINTERS_EQUAL(NULL, gui_bar_search_with_option_name (""));
    POINTERS_EQUAL(NULL, gui_bar_search_with_option_name ("test"));
    POINTERS_EQUAL(NULL, gui_bar_search_with_option_name ("unknown.size"));

    POINTERS_EQUAL(bar1, gui_bar_search_with_option_name ("test.size"));
    POINTERS_EQUAL(bar2, gui_bar_search_with_option_name ("test.dots.size"));

    gui_bar_free (bar1);
    gui_bar_free (bar2);
}

/*
 * Test functions:
 *   gui_bar_content_build_bar_windows
 */

TEST(GuiBar, ContentBuildBarWindows)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_ask_refresh
 */

TEST(GuiBar, AskRefresh)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_refresh
 */

TEST(GuiBar, Refresh)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_draw
 */

TEST(GuiBar, Draw)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_apply_current_size
 */

TEST(GuiBar, ApplyCurrentSize)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_free_items_arrays
 */

TEST(GuiBar, FreeItemsArrays)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_set_items_array
 */

TEST(GuiBar, SetItemsArray)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_check_type
 */

TEST(GuiBar, ConfigCheckType)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_hidden
 */

TEST(GuiBar, ConfigChangeHidden)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_priority
 */

TEST(GuiBar, ConfigChangePriority)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_conditions
 */

TEST(GuiBar, ConfigChangeConditions)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_position
 */

TEST(GuiBar, ConfigChangePosition)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_filling
 */

TEST(GuiBar, ConfigChangeFilling)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_check_size
 */

TEST(GuiBar, ConfigCheckSize)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_size
 */

TEST(GuiBar, ConfigChangeSize)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_size_max
 */

TEST(GuiBar, ConfigChangeSizeMax)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_color
 */

TEST(GuiBar, ConfigChangeColor)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_separator
 */

TEST(GuiBar, ConfigChangeSeparator)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_config_change_items
 */

TEST(GuiBar, ConfigChangeItems)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_set_name
 */

TEST(GuiBar, SetName)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_set
 */

TEST(GuiBar, BarSet)
{
    struct t_gui_bar *bar, bar_not_in_list;

    LONGS_EQUAL(0, gui_bar_set (NULL, NULL, NULL));
    LONGS_EQUAL(0, gui_bar_set (NULL, "priority", "5"));

    /* Bar not in list: it must not be used. */
    memset (&bar_not_in_list, 0, sizeof (bar_not_in_list));
    LONGS_EQUAL(0, gui_bar_set (&bar_not_in_list, "name", "test"));

    bar = gui_bar_new ("test_bar", "0", "0", "window", "", "top",
                       "horizontal", "vertical", "1", "0",
                       "default", "cyan", "default", "default",
                       "off", "time");
    CHECK(bar);
    LONGS_EQUAL(0, gui_bar_set (bar, NULL, "5"));
    LONGS_EQUAL(0, gui_bar_set (bar, "priority", NULL));
    LONGS_EQUAL(1, gui_bar_set (bar, "priority", "5"));
    LONGS_EQUAL(5, CONFIG_INTEGER(bar->options[GUI_BAR_OPTION_PRIORITY]));
    gui_bar_free (bar);

    /* Bar freed: it must not be used. */
    LONGS_EQUAL(0, gui_bar_set (bar, "priority", "10"));
}

/*
 * Test functions:
 *   gui_bar_create_option
 */

TEST(GuiBar, BarCreateOption)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_create_option_temp
 */

TEST(GuiBar, CreateOptionTemp)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_alloc
 */

TEST(GuiBar, Alloc)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_set_default_value
 */

TEST(GuiBar, SetDefaultValue)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_new_with_options
 */

TEST(GuiBar, NewWithOptions)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_new
 */

TEST(GuiBar, New)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_new_default
 */

TEST(GuiBar, NewDefault)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_use_temp_bars
 */

TEST(GuiBar, UseTempBars)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_create_default_input
 */

TEST(GuiBar, CreateDefaultInput)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_create_default_title
 */

TEST(GuiBar, CreateDefaultTitle)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_create_default_status
 */

TEST(GuiBar, CreateDefaultStatus)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_create_default_nicklist
 */

TEST(GuiBar, CreateDefaultNicklist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_create_default
 */

TEST(GuiBar, CreateDefault)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_update
 */

TEST(GuiBar, Update)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_scroll
 */

TEST(GuiBar, Scroll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_free
 */

TEST(GuiBar, Free)
{
    struct t_gui_bar *bar, bar_not_in_list;

    gui_bar_free (NULL);

    /* Bar not in list: it must not be freed. */
    memset (&bar_not_in_list, 0, sizeof (bar_not_in_list));
    gui_bar_free (&bar_not_in_list);

    bar = gui_bar_new ("test_bar", "0", "0", "window", "", "top",
                       "horizontal", "vertical", "1", "0",
                       "default", "cyan", "default", "default",
                       "off", "time");
    CHECK(bar);
    LONGS_EQUAL(1, gui_bar_valid (bar));
    gui_bar_free (bar);
    LONGS_EQUAL(0, gui_bar_valid (bar));

    /* Bar already freed: it must not be freed again. */
    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_free_all
 */

TEST(GuiBar, FreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_free_bar_windows
 */

TEST(GuiBar, FreeBarWindows)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_hdata_bar_cb
 */

TEST(GuiBar, HdataBarCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_add_to_infolist
 */

TEST(GuiBar, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_print_log
 */

TEST(GuiBar, PrintLog)
{
    /* TODO: write tests */
}
