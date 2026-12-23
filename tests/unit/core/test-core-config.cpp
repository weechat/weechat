/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test WeeChat configuration (weechat.conf) */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/weechat.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-string.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-item-custom.h"
#include "src/gui/gui-filter.h"
#include "src/gui/gui-layout.h"
#include "src/plugins/weechat-plugin.h"

extern int config_weechat_bar_read_cb (const void *pointer, void *data,
                                       struct t_config_file *config_file,
                                       struct t_config_section *section,
                                       const char *option_name,
                                       const char *value);
extern int config_weechat_custom_bar_item_read_cb (const void *pointer,
                                                   void *data,
                                                   struct t_config_file *config_file,
                                                   struct t_config_section *section,
                                                   const char *option_name,
                                                   const char *value);
extern int config_weechat_layout_read_cb (const void *pointer, void *data,
                                          struct t_config_file *config_file,
                                          struct t_config_section *section,
                                          const char *option_name,
                                          const char *value);
extern int config_weechat_filter_read_cb (const void *pointer, void *data,
                                          struct t_config_file *config_file,
                                          struct t_config_section *section,
                                          const char *option_name,
                                          const char *value);
extern struct t_hashtable *config_weechat_update_cb (const void *pointer,
                                                     void *data,
                                                     struct t_config_file *config_file,
                                                     int version_read,
                                                     struct t_hashtable *data_read);
}

#define READ_BAR(__option, __value)                                     \
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,                \
                config_weechat_bar_read_cb (                            \
                    NULL, NULL, weechat_config_file,                    \
                    weechat_config_section_bar, __option, __value));

#define READ_ITEM(__option, __value)                                    \
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,                \
                config_weechat_custom_bar_item_read_cb (                \
                    NULL, NULL, weechat_config_file,                    \
                    weechat_config_section_custom_bar_item,             \
                    __option, __value));

#define READ_LAYOUT(__option, __value)                                  \
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,                \
                config_weechat_layout_read_cb (                         \
                    NULL, NULL, weechat_config_file,                    \
                    weechat_config_section_layout, __option, __value));

#define READ_FILTER(__option, __value)                                  \
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,                \
                config_weechat_filter_read_cb (                         \
                    NULL, NULL, weechat_config_file,                    \
                    weechat_config_section_filter, __option, __value));

#define WEE_UPDATE(__version, __section, __option, __value)       \
    hashtable_set (data_read, "config", "weechat");                 \
    hashtable_set (data_read, "section", __section);                \
    hashtable_set (data_read, "option", __option);                  \
    hashtable_set (data_read, "value", __value);                    \
    ptr_data = config_weechat_update_cb (NULL, NULL, NULL,          \
                                         __version, data_read);

#define WEE_CHECK_UPDATE(__option, __value)                             \
    POINTERS_EQUAL(data_read, ptr_data);                                \
    STRCMP_EQUAL(__option,                                              \
                 (const char *)hashtable_get (data_read, "option"));    \
    STRCMP_EQUAL(__value,                                               \
                 (const char *)hashtable_get (data_read, "value"));

TEST_GROUP(CoreConfig)
{
    struct t_gui_layout *old_layout_current;

    void setup ()
    {
        old_layout_current = gui_layout_current;
    }

    void teardown ()
    {
        gui_layout_remove (gui_layout_search ("test"));
        gui_layout_remove (gui_layout_search ("test.dots"));
        gui_layout_current = old_layout_current;
        gui_filter_free (gui_filter_search_by_name ("test"));
        gui_filter_free (gui_filter_search_by_name ("test2"));
        gui_bar_free (gui_bar_search ("test"));
        gui_bar_free (gui_bar_search ("test.dots"));
        gui_bar_item_custom_free (gui_bar_item_custom_search ("test"));
        record_stop ();
    }
};

/*
 * Test functions:
 *   config_weechat_bar_read_cb
 */

TEST(CoreConfig, BarReadCb)
{
    struct t_gui_bar *ptr_bar;

    POINTERS_EQUAL(NULL, gui_temp_bars);

    /* Invalid option names: ignored. */
    READ_BAR(NULL, "on");
    READ_BAR("test", "on");
    POINTERS_EQUAL(NULL, gui_temp_bars);

    /* Temporary bar with some options. */
    READ_BAR("test.type", "window");
    READ_BAR("test.position", "top");
    READ_BAR("test.items", "buffer_name");
    CHECK(gui_temp_bars);
    STRCMP_EQUAL("test", gui_temp_bars->name);
    POINTERS_EQUAL(NULL, gui_temp_bars->next_bar);
    POINTERS_EQUAL(gui_temp_bars, last_gui_temp_bar);
    CHECK(gui_temp_bars->options[GUI_BAR_OPTION_TYPE]);
    CHECK(gui_temp_bars->options[GUI_BAR_OPTION_POSITION]);
    CHECK(gui_temp_bars->options[GUI_BAR_OPTION_ITEMS]);
    POINTERS_EQUAL(NULL, gui_temp_bars->options[GUI_BAR_OPTION_SIZE]);

    /* Unknown option: warning. */
    record_start ();
    READ_BAR("test.unknown", "value");
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Warning: unknown option for section \"bar\": "
                     "test.unknown (value: \"value\")",
                     NULL);

    /* Bar name with dots. */
    READ_BAR("test.dots.type", "window");
    CHECK(gui_temp_bars->next_bar);
    STRCMP_EQUAL("test.dots", gui_temp_bars->next_bar->name);
    CHECK(gui_temp_bars->next_bar->options[GUI_BAR_OPTION_TYPE]);
    POINTERS_EQUAL(gui_temp_bars->next_bar, last_gui_temp_bar);

    /* Use temporary bar: the bar is created, other options are default. */
    gui_bar_use_temp_bars ();
    POINTERS_EQUAL(NULL, gui_temp_bars);
    POINTERS_EQUAL(NULL, last_gui_temp_bar);
    ptr_bar = gui_bar_search ("test");
    CHECK(ptr_bar);
    LONGS_EQUAL(GUI_BAR_TYPE_WINDOW,
                CONFIG_ENUM(ptr_bar->options[GUI_BAR_OPTION_TYPE]));
    LONGS_EQUAL(GUI_BAR_POSITION_TOP,
                CONFIG_ENUM(ptr_bar->options[GUI_BAR_OPTION_POSITION]));
    STRCMP_EQUAL("buffer_name",
                 CONFIG_STRING(ptr_bar->options[GUI_BAR_OPTION_ITEMS]));
    LONGS_EQUAL(0, CONFIG_INTEGER(ptr_bar->options[GUI_BAR_OPTION_SIZE]));
    ptr_bar = gui_bar_search ("test.dots");
    CHECK(ptr_bar);
    LONGS_EQUAL(GUI_BAR_TYPE_WINDOW,
                CONFIG_ENUM(ptr_bar->options[GUI_BAR_OPTION_TYPE]));
}

/*
 * Test functions:
 *   config_weechat_custom_bar_item_read_cb
 */

TEST(CoreConfig, CustomBarItemReadCb)
{
    struct t_gui_bar_item_custom *ptr_item;

    POINTERS_EQUAL(NULL, gui_temp_custom_bar_items);
    POINTERS_EQUAL(NULL, gui_custom_bar_items);

    /* Invalid option names: ignored. */
    READ_ITEM(NULL, "value");
    READ_ITEM("test", "value");
    POINTERS_EQUAL(NULL, gui_temp_custom_bar_items);

    /* Temporary custom bar item. */
    READ_ITEM("test.conditions", "${buffer.number} == 1");
    READ_ITEM("test.content", "abc");
    CHECK(gui_temp_custom_bar_items);
    STRCMP_EQUAL("test", gui_temp_custom_bar_items->name);
    POINTERS_EQUAL(NULL, gui_temp_custom_bar_items->next_item);
    POINTERS_EQUAL(gui_temp_custom_bar_items, last_gui_temp_custom_bar_item);

    /* Unknown option: warning. */
    record_start ();
    READ_ITEM("test.unknown", "value");
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Warning: unknown option for section "
                     "\"custom_bar_item\": test.unknown (value: \"value\")",
                     NULL);

    /* Name of a default bar item: error. */
    record_start ();
    READ_ITEM("time.content", "value");
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Unable to add custom bar item \"time\"",
                     NULL);
    POINTERS_EQUAL(NULL, gui_temp_custom_bar_items->next_item);

    /* Use temporary custom bar items. */
    gui_bar_item_custom_use_temp_items ();
    POINTERS_EQUAL(NULL, gui_temp_custom_bar_items);
    POINTERS_EQUAL(NULL, last_gui_temp_custom_bar_item);
    ptr_item = gui_bar_item_custom_search ("test");
    CHECK(ptr_item);
    POINTERS_EQUAL(ptr_item, gui_custom_bar_items);
    STRCMP_EQUAL(
        "${buffer.number} == 1",
        CONFIG_STRING(ptr_item->options[GUI_BAR_ITEM_CUSTOM_OPTION_CONDITIONS]));
    STRCMP_EQUAL(
        "abc",
        CONFIG_STRING(ptr_item->options[GUI_BAR_ITEM_CUSTOM_OPTION_CONTENT]));
    CHECK(ptr_item->bar_item);
}

/*
 * Test functions:
 *   config_weechat_layout_read_cb
 */

TEST(CoreConfig, LayoutReadCb)
{
    struct t_gui_layout *ptr_layout;
    struct t_gui_layout_buffer *ptr_layout_buffer;
    struct t_gui_layout_window *ptr_root;

    /* Invalid name or value: ignored. */
    READ_LAYOUT(NULL, "core;weechat;1");
    READ_LAYOUT("test.buffer", NULL);
    READ_LAYOUT("test.buffer", "");
    POINTERS_EQUAL(NULL, gui_layout_search ("test"));

    /* Buffers (invalid values are ignored). */
    READ_LAYOUT("test.buffer", "core;weechat;1");
    READ_LAYOUT("test.buffer", "irc;libera.#weechat;2");
    READ_LAYOUT("test.buffer", "irc;libera.#test");
    READ_LAYOUT("test.buffer", "irc;libera.#test;abc");
    ptr_layout = gui_layout_search ("test");
    CHECK(ptr_layout);
    ptr_layout_buffer = ptr_layout->layout_buffers;
    CHECK(ptr_layout_buffer);
    STRCMP_EQUAL("core", ptr_layout_buffer->plugin_name);
    STRCMP_EQUAL("weechat", ptr_layout_buffer->buffer_name);
    LONGS_EQUAL(1, ptr_layout_buffer->number);
    ptr_layout_buffer = ptr_layout_buffer->next_layout;
    CHECK(ptr_layout_buffer);
    STRCMP_EQUAL("irc", ptr_layout_buffer->plugin_name);
    STRCMP_EQUAL("libera.#weechat", ptr_layout_buffer->buffer_name);
    LONGS_EQUAL(2, ptr_layout_buffer->number);
    POINTERS_EQUAL(NULL, ptr_layout_buffer->next_layout);

    /* Windows (invalid values are ignored). */
    READ_LAYOUT("test.window", "1;0;0;0;-;-");
    READ_LAYOUT("test.window", "2;1;30;1;core;weechat");
    READ_LAYOUT("test.window", "3;1;70;1;irc;libera.#weechat");
    READ_LAYOUT("test.window", "4;1;70;1;irc");
    READ_LAYOUT("test.window", "4;x;70;1;irc;libera.#test");
    ptr_root = ptr_layout->layout_windows;
    CHECK(ptr_root);
    LONGS_EQUAL(1, ptr_root->internal_id);
    POINTERS_EQUAL(NULL, ptr_root->parent_node);
    POINTERS_EQUAL(NULL, ptr_root->plugin_name);
    POINTERS_EQUAL(NULL, ptr_root->buffer_name);
    CHECK(ptr_root->child1);
    LONGS_EQUAL(2, ptr_root->child1->internal_id);
    POINTERS_EQUAL(ptr_root, ptr_root->child1->parent_node);
    LONGS_EQUAL(30, ptr_root->child1->split_pct);
    LONGS_EQUAL(1, ptr_root->child1->split_horiz);
    STRCMP_EQUAL("core", ptr_root->child1->plugin_name);
    STRCMP_EQUAL("weechat", ptr_root->child1->buffer_name);
    CHECK(ptr_root->child2);
    LONGS_EQUAL(3, ptr_root->child2->internal_id);
    STRCMP_EQUAL("irc", ptr_root->child2->plugin_name);
    STRCMP_EQUAL("libera.#weechat", ptr_root->child2->buffer_name);

    /* Second root or third child: ignored. */
    READ_LAYOUT("test.window", "5;0;0;0;-;-");
    READ_LAYOUT("test.window", "6;99;0;0;-;-");
    READ_LAYOUT("test.window", "7;1;50;0;core;weechat");
    POINTERS_EQUAL(ptr_root, ptr_layout->layout_windows);
    LONGS_EQUAL(2, ptr_root->child1->internal_id);
    LONGS_EQUAL(3, ptr_root->child2->internal_id);

    /* Current layout. */
    gui_layout_current = NULL;
    READ_LAYOUT("test.current", "off");
    POINTERS_EQUAL(NULL, gui_layout_current);
    READ_LAYOUT("test.current", "on");
    POINTERS_EQUAL(ptr_layout, gui_layout_current);

    /* Layout name with dots. */
    READ_LAYOUT("test.dots.buffer", "core;weechat;1");
    ptr_layout = gui_layout_search ("test.dots");
    CHECK(ptr_layout);
    CHECK(ptr_layout->layout_buffers);
    STRCMP_EQUAL("weechat", ptr_layout->layout_buffers->buffer_name);

    /* Unknown option: layout is created, nothing else. */
    gui_layout_remove (gui_layout_search ("test"));
    READ_LAYOUT("test.unknown", "value");
    ptr_layout = gui_layout_search ("test");
    CHECK(ptr_layout);
    POINTERS_EQUAL(NULL, ptr_layout->layout_buffers);
    POINTERS_EQUAL(NULL, ptr_layout->layout_windows);

    /* Zoom layout: ignored when not upgrading. */
    READ_LAYOUT("_zoom.buffer", "core;weechat;1");
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
}

TEST(CoreConfig, LayoutReadCbOldFormat)
{
    struct t_gui_layout *ptr_layout;

    /* Tests require no default layout. */
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_DEFAULT_NAME));

    /* No "." in name (WeeChat <= 0.4.0): default layout, set as current. */
    gui_layout_current = NULL;
    READ_LAYOUT("buffer", "core;weechat;1");
    ptr_layout = gui_layout_search (GUI_LAYOUT_DEFAULT_NAME);
    CHECK(ptr_layout);
    POINTERS_EQUAL(ptr_layout, gui_layout_current);
    CHECK(ptr_layout->layout_buffers);
    STRCMP_EQUAL("core", ptr_layout->layout_buffers->plugin_name);
    STRCMP_EQUAL("weechat", ptr_layout->layout_buffers->buffer_name);
    LONGS_EQUAL(1, ptr_layout->layout_buffers->number);

    gui_layout_remove (ptr_layout);
}

/*
 * Test functions:
 *   config_weechat_filter_read_cb
 */

TEST(CoreConfig, FilterReadCb)
{
    struct t_gui_filter *ptr_filter;

    /* Invalid name or value: ignored. */
    READ_FILTER(NULL, "on;*;irc_join;*");
    READ_FILTER("test", NULL);
    READ_FILTER("test", "");
    READ_FILTER("test", "on;*;irc_join");
    POINTERS_EQUAL(NULL, gui_filter_search_by_name ("test"));

    /* Enabled filter, regex with ";". */
    READ_FILTER("test", "on;irc.libera.#test;irc_join,irc_part;abc;def");
    ptr_filter = gui_filter_search_by_name ("test");
    CHECK(ptr_filter);
    LONGS_EQUAL(1, ptr_filter->enabled);
    STRCMP_EQUAL("irc.libera.#test", ptr_filter->buffer_name);
    STRCMP_EQUAL("irc_join,irc_part", ptr_filter->tags);
    STRCMP_EQUAL("abc;def", ptr_filter->regex);

    /* Same name: error, existing filter is kept. */
    record_start ();
    READ_FILTER("test", "off;*;irc_quit;*");
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Unable to add filter \"test\": a filter with same name "
                     "already exists (choose another name or use option "
                     "\"addreplace\" to overwrite it)",
                     NULL);
    POINTERS_EQUAL(ptr_filter, gui_filter_search_by_name ("test"));
    STRCMP_EQUAL("irc_join,irc_part", ptr_filter->tags);

    /* Disabled filter. */
    READ_FILTER("test2", "off;*;irc_quit;*");
    ptr_filter = gui_filter_search_by_name ("test2");
    CHECK(ptr_filter);
    LONGS_EQUAL(0, ptr_filter->enabled);
    STRCMP_EQUAL("*", ptr_filter->buffer_name);
    STRCMP_EQUAL("irc_quit", ptr_filter->tags);
    STRCMP_EQUAL("*", ptr_filter->regex);
}

/*
 * Test functions:
 *   config_weechat_update_cb
 */

TEST(CoreConfig, UpdateCb)
{
    struct t_hashtable *data_read, *ptr_data;
    const char *sections[] = { "key", "key_search", "key_cursor",
                               "key_mouse", NULL };
    const char *hotlist_sort[][2] = {
        { "group_time_asc", "-priority,time,time_usec" },
        { "group_time_desc", "-priority,-time,-time_usec" },
        { "group_number_asc", "-priority,buffer.number" },
        { "group_number_desc", "-priority,-buffer.number" },
        { "number_asc", "buffer.number" },
        { "number_desc", "-buffer.number" },
        { NULL, NULL },
    };
    int i;

    data_read = hashtable_new (32,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    CHECK(data_read);

    /* Config file up-to-date: nothing is changed. */
    WEE_UPDATE(WEECHAT_CONFIG_VERSION, "key", "meta2-1;3D", "/buffer -1");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(WEECHAT_CONFIG_VERSION + 1, "key", "meta2-1;3D", "/buffer -1");
    POINTERS_EQUAL(NULL, ptr_data);

    /* Version 1: legacy keys removed, in all key sections. */
    for (i = 0; sections[i]; i++)
    {
        WEE_UPDATE(1, sections[i], "meta2-200~", "/input paste_start");
        WEE_CHECK_UPDATE("", "/input paste_start");
        WEE_UPDATE(1, sections[i], "meta2-201~", "/input paste_stop");
        WEE_CHECK_UPDATE("", "/input paste_stop");
    }
    WEE_UPDATE(1, "key", "meta2-G", "/window page_down");
    WEE_CHECK_UPDATE("", "/window page_down");
    WEE_UPDATE(1, "key", "meta2-I", "/window page_up");
    WEE_CHECK_UPDATE("", "/window page_up");

    /* Version 1: keys meta2-G and meta2-I bound to another command. */
    WEE_UPDATE(1, "key", "meta2-G", "/test");
    WEE_CHECK_UPDATE("meta-[G", "/test");
    WEE_UPDATE(1, "key", "meta2-I", NULL);
    POINTERS_EQUAL(data_read, ptr_data);
    STRCMP_EQUAL("meta-[I", (const char *)hashtable_get (data_read, "option"));

    /* Version 1: legacy keys converted, in all key sections. */
    for (i = 0; sections[i]; i++)
    {
        WEE_UPDATE(1, sections[i], "meta2-1;3D", "/buffer -1");
        WEE_CHECK_UPDATE("meta-left", "/buffer -1");
    }
    WEE_UPDATE(1, "key", "ctrl-A", "/input move_beginning_of_line");
    WEE_CHECK_UPDATE("ctrl-a", "/input move_beginning_of_line");

    /* Version 1: key with same name in legacy and new format. */
    WEE_UPDATE(1, "key", "ctrl-a", "/input move_beginning_of_line");
    POINTERS_EQUAL(NULL, ptr_data);
    STRCMP_EQUAL("ctrl-a", (const char *)hashtable_get (data_read, "option"));

    /* Version 1: backspace bound to default command or to another one. */
    WEE_UPDATE(1, "key", "ctrl-H", "/input delete_previous_char");
    WEE_CHECK_UPDATE("backspace", "/input delete_previous_char");
    WEE_UPDATE(1, "key", "ctrl-?", "/input delete_previous_char");
    WEE_CHECK_UPDATE("backspace", "/input delete_previous_char");
    WEE_UPDATE(1, "key", "ctrl-H", "/input delete_previous_word");
    WEE_CHECK_UPDATE("ctrl-h", "/input delete_previous_word");
    WEE_UPDATE(1, "key", "ctrl-?", "/test");
    POINTERS_EQUAL(NULL, ptr_data);
    STRCMP_EQUAL("ctrl-?", (const char *)hashtable_get (data_read, "option"));
    WEE_UPDATE(1, "key_search", "ctrl-H", "/test");
    WEE_CHECK_UPDATE("backspace", "/test");

    /* Version 1: command of key "return" is forced to "/input return". */
    WEE_UPDATE(1, "key", "ctrl-M", "/input return");
    WEE_CHECK_UPDATE("return", "/input return");
    WEE_UPDATE(1, "key", "ctrl-M", "/test");
    WEE_CHECK_UPDATE("return", "/input return");
    WEE_UPDATE(1, "key", "ctrl-M", "/input jump_smart");
    WEE_CHECK_UPDATE("return", "/input return");
    WEE_UPDATE(1, "key_search", "ctrl-M", "/test");
    WEE_CHECK_UPDATE("return", "/test");

    /* Version 1: legacy commands converted. */
    WEE_UPDATE(1, "key", "meta-j", "/input jump_smart");
    WEE_CHECK_UPDATE("meta-j", "/buffer jump smart");
    WEE_UPDATE(1, "key", "meta-/", "/input jump_last_buffer_displayed");
    WEE_CHECK_UPDATE("meta-/", "/buffer jump last_displayed");
    WEE_UPDATE(1, "key_mouse", "@chat:button1",
               "/window ${_window_number};/input jump_last_buffer");
    WEE_CHECK_UPDATE("@chat:button1", "/window ${_window_number};/buffer +");
    WEE_UPDATE(1, "key", "meta2-1;5A", "/input zoom_merged_buffer");
    WEE_CHECK_UPDATE("ctrl-up", "/buffer zoom");
    WEE_UPDATE(1, "key", "meta-x", "/input switch_active_buffer_previous");
    WEE_CHECK_UPDATE("meta-x", "/buffer switch -previous");

    /* Version 1: keys in other sections are not changed. */
    WEE_UPDATE(1, "look", "meta2-200~", "/input jump_smart");
    POINTERS_EQUAL(NULL, ptr_data);
    STRCMP_EQUAL("meta2-200~",
                 (const char *)hashtable_get (data_read, "option"));
    STRCMP_EQUAL("/input jump_smart",
                 (const char *)hashtable_get (data_read, "value"));

    /* Version 2: keys are not changed any more. */
    WEE_UPDATE(2, "key", "meta2-1;3D", "/input jump_smart");
    POINTERS_EQUAL(NULL, ptr_data);
    STRCMP_EQUAL("meta2-1;3D",
                 (const char *)hashtable_get (data_read, "option"));
    STRCMP_EQUAL("/input jump_smart",
                 (const char *)hashtable_get (data_read, "value"));

    /* Version 2: hotlist sort converted. */
    for (i = 0; hotlist_sort[i][0]; i++)
    {
        WEE_UPDATE(2, "look", "hotlist_sort", hotlist_sort[i][0]);
        WEE_CHECK_UPDATE("hotlist_sort", hotlist_sort[i][1]);
    }
    WEE_UPDATE(1, "look", "hotlist_sort", "group_time_asc");
    WEE_CHECK_UPDATE("hotlist_sort", "-priority,time,time_usec");

    /* Version 2: hotlist sort already in new format, or other option. */
    WEE_UPDATE(2, "look", "hotlist_sort", "-priority,buffer.number");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(2, "look", "hotlist_sort", NULL);
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(2, "look", "buffer_time_format", "group_time_asc");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(2, "color", "hotlist_sort", "group_time_asc");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "look", "hotlist_sort", "group_time_asc");
    POINTERS_EQUAL(NULL, ptr_data);

    /* Version 3: proxy option "ipv6" converted. */
    WEE_UPDATE(3, "proxy", "myproxy.ipv6", "on");
    WEE_CHECK_UPDATE("myproxy.ipv6", "auto");
    WEE_UPDATE(3, "proxy", "myproxy.ipv6", "off");
    WEE_CHECK_UPDATE("myproxy.ipv6", "disable");
    WEE_UPDATE(1, "proxy", "myproxy.ipv6", "off");
    WEE_CHECK_UPDATE("myproxy.ipv6", "disable");

    /* Version 3: other proxy options or sections are not changed. */
    WEE_UPDATE(3, "proxy", "myproxy.address", "off");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "proxy", "ipv6", "off");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "proxy", "myproxy.ipv6", NULL);
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "network", "myproxy.ipv6", "off");
    POINTERS_EQUAL(NULL, ptr_data);

    /* Missing section or option. */
    hashtable_remove_all (data_read);
    POINTERS_EQUAL(NULL,
                   config_weechat_update_cb (NULL, NULL, NULL, 1, data_read));
    hashtable_set (data_read, "section", "key");
    POINTERS_EQUAL(NULL,
                   config_weechat_update_cb (NULL, NULL, NULL, 1, data_read));

    hashtable_free (data_read);
}
