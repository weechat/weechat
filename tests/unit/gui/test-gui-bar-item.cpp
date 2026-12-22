/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of WeeChat, the extensible chat client.
 *
 * WeeChat is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * WeeChat is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with WeeChat.  If not, see <https://www.gnu.org/licenses/>.
 */

/* Test bar item functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-item.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-completion.h"
#include "src/gui/gui-nicklist.h"

extern char *gui_bar_item_buffer_name_cb (const void *pointer, void *data,
                                          struct t_gui_bar_item *item,
                                          struct t_gui_window *window,
                                          struct t_gui_buffer *buffer,
                                          struct t_hashtable *extra_info);
extern char *gui_bar_item_buffer_nicklist_cb (const void *pointer, void *data,
                                              struct t_gui_bar_item *item,
                                              struct t_gui_window *window,
                                              struct t_gui_buffer *buffer,
                                              struct t_hashtable *extra_info);
extern char *gui_bar_item_completion_cb (const void *pointer, void *data,
                                         struct t_gui_bar_item *item,
                                         struct t_gui_window *window,
                                         struct t_gui_buffer *buffer,
                                         struct t_hashtable *extra_info);
extern void gui_completion_free_data (struct t_gui_completion *completion);
}

TEST_GROUP(GuiBarItem)
{
};

/*
 * Test functions:
 *   gui_bar_item_valid
 */

TEST(GuiBarItem, Valid)
{
    LONGS_EQUAL(0, gui_bar_item_valid (NULL));
    LONGS_EQUAL(0, gui_bar_item_valid ((struct t_gui_bar_item *)0x1));

    LONGS_EQUAL(1, gui_bar_item_valid (gui_bar_items));

    LONGS_EQUAL(0, gui_bar_item_valid (gui_bar_items + 1));
}

/*
 * Test functions:
 *   gui_bar_item_search_default
 */

TEST(GuiBarItem, SearchDefault)
{
    LONGS_EQUAL(-1, gui_bar_item_search_default (NULL));
    LONGS_EQUAL(-1, gui_bar_item_search_default (""));
    LONGS_EQUAL(-1, gui_bar_item_search_default ("zzz"));

    CHECK(gui_bar_item_search_default ("scroll") >= 0);
    CHECK(gui_bar_item_search_default ("time") >= 0);
}

/*
 * Test functions:
 *   gui_bar_item_search
 */

TEST(GuiBarItem, Search)
{
    struct t_gui_bar_item *ptr_item;

    POINTERS_EQUAL(NULL, gui_bar_item_search (NULL));
    POINTERS_EQUAL(NULL, gui_bar_item_search (""));
    POINTERS_EQUAL(NULL, gui_bar_item_search ("zzz"));

    ptr_item = gui_bar_item_search ("buffer_name");
    CHECK(ptr_item);
    POINTERS_EQUAL(NULL, ptr_item->plugin);
    STRCMP_EQUAL("buffer_name", ptr_item->name);
    POINTERS_EQUAL(&gui_bar_item_buffer_name_cb, ptr_item->build_callback);
    POINTERS_EQUAL(NULL, ptr_item->build_callback_pointer);
    POINTERS_EQUAL(NULL, ptr_item->build_callback_data);
}

/*
 * Test functions:
 *   gui_bar_item_search_with_plugin
 */

TEST(GuiBarItem, SearchWithPlugin)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_used_in_bar
 */

TEST(GuiBarItem, UsedInBar)
{
    struct t_gui_bar *ptr_bar;

    ptr_bar = gui_bar_search ("status");
    CHECK(ptr_bar);

    LONGS_EQUAL(0, gui_bar_item_used_in_bar (NULL, NULL, 0));
    LONGS_EQUAL(0, gui_bar_item_used_in_bar (NULL, "", 0));
    LONGS_EQUAL(0, gui_bar_item_used_in_bar (ptr_bar, "zzz", 0));
    LONGS_EQUAL(0, gui_bar_item_used_in_bar (ptr_bar, "buffer_", 0));

    LONGS_EQUAL(1, gui_bar_item_used_in_bar (ptr_bar, "buffer_name", 0));
    LONGS_EQUAL(1, gui_bar_item_used_in_bar (ptr_bar, "buffer_", 1));
}

/*
 * Test functions:
 *   gui_bar_item_used_in_at_least_one_bar
 */

TEST(GuiBarItem, UsedInAtLeastOneBar)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_get_vars
 */

TEST(GuiBarItem, GetVars)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_get_value
 */

TEST(GuiBarItem, GetValue)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_count_lines
 */

TEST(GuiBarItem, CountLines)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_new
 */

TEST(GuiBarItem, New)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_update
 */

TEST(GuiBarItem, Update)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_free
 */

TEST(GuiBarItem, Free)
{
    /* test free of NULL bar item */
    gui_bar_item_free (NULL);
}

/*
 * Test functions:
 *   gui_bar_item_free_all
 */

TEST(GuiBarItem, FreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_free_all_plugin
 */

TEST(GuiBarItem, FreeAllPlugin)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_input_paste_cb
 */

TEST(GuiBarItem, InputPasteCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_input_prompt_cb
 */

TEST(GuiBarItem, InputPromptCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_input_search_cb
 */

TEST(GuiBarItem, InputSearchCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_input_text_cb
 */

TEST(GuiBarItem, InputTextCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_time_cb
 */

TEST(GuiBarItem, TimeCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_count_cb
 */

TEST(GuiBarItem, BufferCountCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_last_number_cb
 */

TEST(GuiBarItem, BufferLastNumberCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_plugin_cb
 */

TEST(GuiBarItem, BufferPluginCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_number_cb
 */

TEST(GuiBarItem, BufferNumberCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_name_cb
 */

TEST(GuiBarItem, BufferNameCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_short_name_cb
 */

TEST(GuiBarItem, BufferShortNameCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_modes_cb
 */

TEST(GuiBarItem, BufferModesCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_filter_cb
 */

TEST(GuiBarItem, BufferFilterCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_count_cb
 */

TEST(GuiBarItem, BufferNicklistCountCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_count_groups_cb
 */

TEST(GuiBarItem, BufferNicklistCountGroupsCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_count_all_cb
 */

TEST(GuiBarItem, BufferNicklistCountAllCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_zoom_cb
 */

TEST(GuiBarItem, BufferZoomCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_scroll_cb
 */

TEST(GuiBarItem, ScrollCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_hotlist_cb
 */

TEST(GuiBarItem, HotlistCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_completion_cb
 */

TEST(GuiBarItem, CompletionCb)
{
    struct t_gui_buffer *buffer;

    POINTERS_EQUAL(NULL, gui_bar_item_completion_cb (NULL, NULL, NULL,
                                                     NULL, NULL, NULL));

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    CHECK(buffer->completion);
    POINTERS_EQUAL(NULL, gui_bar_item_completion_cb (NULL, NULL, NULL,
                                                     NULL, buffer, NULL));

    /* completion lists not allocated */
    gui_completion_free_data (buffer->completion);
    POINTERS_EQUAL(NULL, gui_bar_item_completion_cb (NULL, NULL, NULL,
                                                     NULL, buffer, NULL));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_title_cb
 */

TEST(GuiBarItem, BufferTitleCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_cb
 */

TEST(GuiBarItem, BufferNicklistCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_cb (colors from options)
 */

TEST(GuiBarItem, BufferNicklistCbColorOptions)
{
    struct t_gui_buffer *buffer;
    struct t_gui_nick_group *group;
    struct t_gui_nick *nick;
    struct t_config_option *ptr_option;
    char *str, str_expected[256];

    buffer = gui_buffer_new (NULL, "test", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer);
    gui_buffer_set (buffer, "nicklist_display_groups", "1");

    /* color option: its color is used */
    group = gui_nicklist_add_group (buffer, NULL, "group",
                                    "weechat.color.chat_nick", 1);
    CHECK(group);
    nick = gui_nicklist_add_nick (buffer, group, "alice",
                                  "weechat.color.chat_nick",
                                  "@", "weechat.color.chat_nick", 1);
    CHECK(nick);
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    snprintf (str_expected, sizeof (str_expected),
              "%sgroup\n %s@%salice",
              gui_color_get_custom (
                  gui_color_get_name (CONFIG_COLOR(config_color_chat_nick))),
              gui_color_get_custom (
                  gui_color_get_name (CONFIG_COLOR(config_color_chat_nick))),
              gui_color_get_custom (
                  gui_color_get_name (CONFIG_COLOR(config_color_chat_nick))));
    STRCMP_EQUAL(str_expected, str);
    free (str);

    /* options which are not colors: ignored */
    gui_nicklist_group_set (buffer, group, "color",
                            "weechat.look.buffer_time_format");
    gui_nicklist_nick_set (buffer, nick, "color",
                           "weechat.look.buffer_time_format");
    gui_nicklist_nick_set (buffer, nick, "prefix_color",
                           "weechat.history.max_buffer_lines_number");
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    STRCMP_EQUAL("group\n @alice", str);
    free (str);

    /* color option with null value: ignored */
    ptr_option = config_file_new_option (
        weechat_config_file, weechat_config_section_color,
        "test_null_color", "color", "", NULL, 0, 0, NULL, NULL, 1,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL);
    CHECK(ptr_option);
    POINTERS_EQUAL(NULL, ptr_option->value);
    gui_nicklist_group_set (buffer, group, "color",
                            "weechat.color.test_null_color");
    gui_nicklist_nick_set (buffer, nick, "color",
                           "weechat.color.test_null_color");
    gui_nicklist_nick_set (buffer, nick, "prefix_color",
                           "weechat.color.test_null_color");
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    STRCMP_EQUAL("group\n @alice", str);
    free (str);
    config_file_option_free (ptr_option, 0);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_window_number_cb
 */

TEST(GuiBarItem, WindowNumberCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_mouse_status_cb
 */

TEST(GuiBarItem, MouseStatusCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_away_cb
 */

TEST(GuiBarItem, AwayCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_spacer_cb
 */

TEST(GuiBarItem, SpacerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_focus_buffer_nicklist_cb
 */

TEST(GuiBarItem, FocusBufferNicklistCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_timer_cb
 */

TEST(GuiBarItem, TimerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_signal_cb
 */

TEST(GuiBarItem, SignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_hook_signal
 */

TEST(GuiBarItem, HookSignal)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_init
 */

TEST(GuiBarItem, Init)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_end
 */

TEST(GuiBarItem, End)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_hdata_bar_item_cb
 */

TEST(GuiBarItem, HdataBarItemCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_add_to_infolist
 */

TEST(GuiBarItem, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_bar_item_print_log
 */

TEST(GuiBarItem, PrintLog)
{
    /* TODO: write tests */
}
