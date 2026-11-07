/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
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
#include "src/core/core-debug.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-bar-item.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-completion.h"
#include "src/gui/gui-filter.h"
#include "src/gui/gui-history.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-key.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-mouse.h"
#include "src/gui/gui-nicklist.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"

#define WEE_DECLARE_ITEM_CB(__name)                                     \
    extern char *gui_bar_item_##__name##_cb (                           \
        const void *pointer, void *data,                                \
        struct t_gui_bar_item *item,                                    \
        struct t_gui_window *window,                                    \
        struct t_gui_buffer *buffer,                                    \
        struct t_hashtable *extra_info);

WEE_DECLARE_ITEM_CB(input_paste)
WEE_DECLARE_ITEM_CB(input_prompt)
WEE_DECLARE_ITEM_CB(input_search)
WEE_DECLARE_ITEM_CB(input_text)
WEE_DECLARE_ITEM_CB(buffer_count)
WEE_DECLARE_ITEM_CB(buffer_last_number)
WEE_DECLARE_ITEM_CB(buffer_plugin)
WEE_DECLARE_ITEM_CB(buffer_number)
WEE_DECLARE_ITEM_CB(buffer_short_name)
WEE_DECLARE_ITEM_CB(buffer_modes)
WEE_DECLARE_ITEM_CB(buffer_filter)
WEE_DECLARE_ITEM_CB(buffer_nicklist_count)
WEE_DECLARE_ITEM_CB(buffer_nicklist_count_groups)
WEE_DECLARE_ITEM_CB(buffer_nicklist_count_all)
WEE_DECLARE_ITEM_CB(buffer_zoom)
WEE_DECLARE_ITEM_CB(scroll)
WEE_DECLARE_ITEM_CB(hotlist)
WEE_DECLARE_ITEM_CB(completion)
WEE_DECLARE_ITEM_CB(buffer_title)
WEE_DECLARE_ITEM_CB(window_number)
WEE_DECLARE_ITEM_CB(mouse_status)
WEE_DECLARE_ITEM_CB(away)
WEE_DECLARE_ITEM_CB(spacer)
extern struct t_gui_bar_item *gui_bar_item_search_with_plugin (
    struct t_weechat_plugin *plugin, int exact_plugin, const char *item_name);
extern struct t_hashtable *gui_bar_item_focus_buffer_nicklist_cb (
    const void *pointer, void *data, struct t_hashtable *info);
extern struct t_gui_completion_word *gui_completion_partial_list_add (
    struct t_gui_completion *completion, const char *word, int count);
extern void gui_completion_free_data (struct t_gui_completion *completion);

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
extern char *gui_bar_item_time_cb (const void *pointer, void *data,
                                   struct t_gui_bar_item *item,
                                   struct t_gui_window *window,
                                   struct t_gui_buffer *buffer,
                                   struct t_hashtable *extra_info);
}

/* Call a bar item callback and check its result without colors. */
#define WEE_CHECK_ITEM(__expected, __name, __window, __buffer)          \
    str = gui_bar_item_##__name##_cb (NULL, NULL, NULL,                 \
                                      __window, __buffer, NULL);        \
    CHECK(str);                                                         \
    str_decoded = gui_color_decode (str, NULL);                         \
    STRCMP_EQUAL(__expected, str_decoded);                              \
    free (str_decoded);                                                 \
    free (str);

/* Call a bar item callback and check that it returns NULL. */
#define WEE_CHECK_ITEM_NULL(__name, __window, __buffer)                 \
    str = gui_bar_item_##__name##_cb (NULL, NULL, NULL,                 \
                                      __window, __buffer, NULL);        \
    POINTERS_EQUAL(NULL, str);

#define WEE_GET_VARS(__item_name)                                       \
    gui_bar_item_get_vars (__item_name, &buffer, &prefix, &name,        \
                           &suffix);

#define WEE_FREE_VARS                                                   \
    free (buffer);                                                      \
    free (prefix);                                                      \
    free (name);                                                        \
    free (suffix);

TEST_GROUP(GuiBarItem)
{
    void teardown ()
    {
        struct t_gui_buffer *ptr_buffer;
        struct t_gui_bar *ptr_bar;

        /* Free test buffer and bar (if a test failed before freeing them). */
        ptr_buffer = gui_buffer_search_by_full_name ("core.test_bi");
        if (ptr_buffer)
            gui_buffer_close (ptr_buffer);
        ptr_bar = gui_bar_search ("test_bi");
        if (ptr_bar)
            gui_bar_free (ptr_bar);
    }
};

const char *test_bar_item_value = NULL;

/*
 * Test callback building a bar item: return value of
 * "test_bar_item_value".
 */

char *
test_bar_item_value_cb (const void *pointer, void *data,
                        struct t_gui_bar_item *item,
                        struct t_gui_window *window,
                        struct t_gui_buffer *buffer,
                        struct t_hashtable *extra_info)
{
    (void) pointer;
    (void) data;
    (void) item;
    (void) window;
    (void) buffer;
    (void) extra_info;

    return (test_bar_item_value) ? strdup (test_bar_item_value) : NULL;
}

/*
 * Test functions:
 *   gui_bar_item_valid
 */

TEST(GuiBarItem, Valid)
{
    int dummy;

    LONGS_EQUAL(0, gui_bar_item_valid (NULL));
    LONGS_EQUAL(0, gui_bar_item_valid ((struct t_gui_bar_item *)0x1));

    LONGS_EQUAL(1, gui_bar_item_valid (gui_bar_items));

    /* Stack address: it can never be a bar item (allocated on heap). */
    LONGS_EQUAL(0, gui_bar_item_valid ((struct t_gui_bar_item *)&dummy));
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
    struct t_gui_bar_item *item, *ptr_item;

    POINTERS_EQUAL(NULL, gui_bar_item_search_with_plugin (NULL, 0, NULL));
    POINTERS_EQUAL(NULL, gui_bar_item_search_with_plugin (NULL, 0, ""));
    POINTERS_EQUAL(NULL, gui_bar_item_search_with_plugin (NULL, 0, "zzz"));

    /* Core item. */
    ptr_item = gui_bar_item_search_with_plugin (NULL, 1, "time");
    CHECK(ptr_item);
    STRCMP_EQUAL("time", ptr_item->name);

    /* Item of a plugin: found only if plugin is not exact. */
    ptr_item = gui_bar_item_search ("buflist");
    CHECK(ptr_item);
    CHECK(ptr_item->plugin);
    POINTERS_EQUAL(NULL,
                   gui_bar_item_search_with_plugin (NULL, 1, "buflist"));
    POINTERS_EQUAL(ptr_item,
                   gui_bar_item_search_with_plugin (NULL, 0, "buflist"));
    POINTERS_EQUAL(ptr_item,
                   gui_bar_item_search_with_plugin (ptr_item->plugin, 1,
                                                    "buflist"));

    /* Same name in core and plugin: the core item is preferred. */
    item = gui_bar_item_new (NULL, "buflist", &test_bar_item_value_cb,
                             NULL, NULL);
    CHECK(item);
    POINTERS_EQUAL(item,
                   gui_bar_item_search_with_plugin (NULL, 0, "buflist"));
    POINTERS_EQUAL(ptr_item,
                   gui_bar_item_search_with_plugin (ptr_item->plugin, 0,
                                                    "buflist"));
    gui_bar_item_free (item);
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
    struct t_gui_bar *bar;

    LONGS_EQUAL(0, gui_bar_item_used_in_at_least_one_bar (NULL, 0, 0));
    LONGS_EQUAL(0, gui_bar_item_used_in_at_least_one_bar ("zzz", 0, 0));
    LONGS_EQUAL(1, gui_bar_item_used_in_at_least_one_bar ("buffer_name", 0, 0));
    LONGS_EQUAL(0, gui_bar_item_used_in_at_least_one_bar ("buffer_", 0, 0));
    LONGS_EQUAL(1, gui_bar_item_used_in_at_least_one_bar ("buffer_", 1, 0));

    /* Item used only in a hidden bar. */
    bar = gui_bar_new ("test_bi", "on", "0", "window", "", "top",
                       "horizontal", "horizontal", "1", "0",
                       "default", "default", "default", "default", "off",
                       "test_bi_hidden");
    CHECK(bar);
    LONGS_EQUAL(1, gui_bar_item_used_in_at_least_one_bar ("test_bi_hidden",
                                                          0, 0));
    LONGS_EQUAL(0, gui_bar_item_used_in_at_least_one_bar ("test_bi_hidden",
                                                          0, 1));
    gui_bar_free (bar);
}

/*
 * Test functions:
 *   gui_bar_item_get_vars
 */

TEST(GuiBarItem, GetVars)
{
    char *buffer, *prefix, *name, *suffix;

    WEE_GET_VARS(NULL);
    POINTERS_EQUAL(NULL, buffer);
    POINTERS_EQUAL(NULL, prefix);
    POINTERS_EQUAL(NULL, name);
    POINTERS_EQUAL(NULL, suffix);

    WEE_GET_VARS("");
    POINTERS_EQUAL(NULL, buffer);
    STRCMP_EQUAL("", prefix);
    POINTERS_EQUAL(NULL, name);
    POINTERS_EQUAL(NULL, suffix);
    WEE_FREE_VARS;

    WEE_GET_VARS("buffer_name");
    POINTERS_EQUAL(NULL, buffer);
    POINTERS_EQUAL(NULL, prefix);
    STRCMP_EQUAL("buffer_name", name);
    POINTERS_EQUAL(NULL, suffix);
    WEE_FREE_VARS;

    WEE_GET_VARS("[time]");
    POINTERS_EQUAL(NULL, buffer);
    STRCMP_EQUAL("[", prefix);
    STRCMP_EQUAL("time", name);
    STRCMP_EQUAL("]", suffix);
    WEE_FREE_VARS;

    WEE_GET_VARS("<<a-b_c>> ");
    STRCMP_EQUAL("<<", prefix);
    STRCMP_EQUAL("a-b_c", name);
    STRCMP_EQUAL(">> ", suffix);
    WEE_FREE_VARS;

    /* Name ends at first invalid char. */
    WEE_GET_VARS("a.b");
    POINTERS_EQUAL(NULL, prefix);
    STRCMP_EQUAL("a", name);
    STRCMP_EQUAL(".b", suffix);
    WEE_FREE_VARS;

    /* No name. */
    WEE_GET_VARS("()");
    STRCMP_EQUAL("()", prefix);
    POINTERS_EQUAL(NULL, name);
    POINTERS_EQUAL(NULL, suffix);
    WEE_FREE_VARS;

    /* Buffer. */
    WEE_GET_VARS("@irc.libera.#weechat:(buffer_nicklist)");
    STRCMP_EQUAL("irc.libera.#weechat", buffer);
    STRCMP_EQUAL("(", prefix);
    STRCMP_EQUAL("buffer_nicklist", name);
    STRCMP_EQUAL(")", suffix);
    WEE_FREE_VARS;

    /* Empty buffer name: not a buffer. */
    WEE_GET_VARS("@:time");
    POINTERS_EQUAL(NULL, buffer);
    STRCMP_EQUAL("@:", prefix);
    STRCMP_EQUAL("time", name);
    POINTERS_EQUAL(NULL, suffix);
    WEE_FREE_VARS;
}

/*
 * Test functions:
 *   gui_bar_item_get_value
 */

TEST(GuiBarItem, GetValue)
{
    struct t_gui_bar *bar;
    struct t_gui_bar_item *item;
    char *str, *str_decoded;
    long long old_debug_long_callbacks;

    POINTERS_EQUAL(NULL, gui_bar_item_get_value (NULL, NULL, 0, 0));

    item = gui_bar_item_new (NULL, "test_bi_item",
                             &test_bar_item_value_cb, NULL, NULL);
    CHECK(item);
    bar = gui_bar_new ("test_bi", "off", "0", "window", "", "top",
                       "horizontal", "horizontal", "1", "0",
                       "default", "default", "default", "default", "off",
                       "[test_bi_item],@zzz:test_bi_item,(),unknown_item");
    CHECK(bar);

    /* Item with prefix/suffix. */
    test_bar_item_value = "abc";
    str = gui_bar_item_get_value (bar, gui_current_window, 0, 0);
    CHECK(str);
    str_decoded = gui_color_decode (str, NULL);
    STRCMP_EQUAL("[abc]", str_decoded);
    free (str_decoded);
    free (str);

    /* Empty item: nothing displayed (not even prefix/suffix). */
    test_bar_item_value = "";
    POINTERS_EQUAL(NULL, gui_bar_item_get_value (bar, gui_current_window, 0, 0));
    test_bar_item_value = NULL;
    POINTERS_EQUAL(NULL, gui_bar_item_get_value (bar, gui_current_window, 0, 0));
    test_bar_item_value = "abc";

    /* Item of a buffer not found. */
    POINTERS_EQUAL(NULL, gui_bar_item_get_value (bar, gui_current_window, 1, 0));

    /* Only prefix (no item name). */
    str = gui_bar_item_get_value (bar, gui_current_window, 2, 0);
    CHECK(str);
    str_decoded = gui_color_decode (str, NULL);
    STRCMP_EQUAL("()", str_decoded);
    free (str_decoded);
    free (str);

    /* Unknown item. */
    POINTERS_EQUAL(NULL, gui_bar_item_get_value (bar, gui_current_window, 3, 0));

    /* Extended colors for bar and delimiters. */
    config_file_option_set (bar->options[GUI_BAR_OPTION_COLOR_FG], "214", 1);
    config_file_option_set (bar->options[GUI_BAR_OPTION_COLOR_DELIM], "*99", 1);
    str = gui_bar_item_get_value (bar, NULL, 0, 0);
    CHECK(str);
    str_decoded = gui_color_decode (str, NULL);
    STRCMP_EQUAL("[abc]", str_decoded);
    free (str_decoded);
    free (str);

    /* Long callback logged. */
    old_debug_long_callbacks = debug_long_callbacks;
    debug_long_callbacks = 1;
    str = gui_bar_item_get_value (bar, gui_current_window, 0, 0);
    CHECK(str);
    free (str);
    debug_long_callbacks = old_debug_long_callbacks;

    gui_bar_free (bar);
    gui_bar_item_free (item);
    test_bar_item_value = NULL;
}

/*
 * Test functions:
 *   gui_bar_item_get_value (RGB colors)
 */

TEST(GuiBarItem, GetValueRgbColors)
{
    struct t_gui_bar *bar;
    char *value;

    bar = gui_bar_search ("status");
    CHECK(bar);
    CHECK(bar->items_prefix[0][0]);

    /* Text and delimiters of bar with RGB colors. */
    config_file_option_set (bar->options[GUI_BAR_OPTION_COLOR_FG], "#ff8800", 1);
    config_file_option_set (bar->options[GUI_BAR_OPTION_COLOR_DELIM],
                            "*#00ff80", 1);
    value = gui_bar_item_get_value (bar, gui_windows, 0, 0);
    CHECK(value);
    CHECK(strstr (value, "\x19" "F@#ff8800"));
    CHECK(strstr (value, "\x19" "F@*#00ff80"));
    free (value);
    config_file_option_reset (bar->options[GUI_BAR_OPTION_COLOR_FG], 1);
    config_file_option_reset (bar->options[GUI_BAR_OPTION_COLOR_DELIM], 1);
}

/*
 * Test functions:
 *   gui_bar_item_count_lines
 */

TEST(GuiBarItem, CountLines)
{
    char str[64];

    LONGS_EQUAL(0, gui_bar_item_count_lines (NULL));
    snprintf (str, sizeof (str), "%s", "");
    LONGS_EQUAL(0, gui_bar_item_count_lines (str));
    snprintf (str, sizeof (str), "%s", "abc");
    LONGS_EQUAL(1, gui_bar_item_count_lines (str));
    snprintf (str, sizeof (str), "%s", "\n");
    LONGS_EQUAL(1, gui_bar_item_count_lines (str));
    snprintf (str, sizeof (str), "%s", "abc\n");
    LONGS_EQUAL(1, gui_bar_item_count_lines (str));
    snprintf (str, sizeof (str), "%s", "abc\ndef");
    LONGS_EQUAL(2, gui_bar_item_count_lines (str));
    snprintf (str, sizeof (str), "%s", "abc\n\ndef\n");
    LONGS_EQUAL(3, gui_bar_item_count_lines (str));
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
 * Test callback building a bar item: return NULL (empty item).
 */

char *
test_bar_item_build_cb (const void *pointer, void *data,
                        struct t_gui_bar_item *item,
                        struct t_gui_window *window,
                        struct t_gui_buffer *buffer,
                        struct t_hashtable *extra_info)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) item;
    (void) window;
    (void) buffer;
    (void) extra_info;

    return NULL;
}

/*
 * Test functions:
 *   gui_bar_item_free
 */

TEST(GuiBarItem, Free)
{
    struct t_gui_bar_item *item, item_not_in_list;

    /* Test free of NULL bar item. */
    gui_bar_item_free (NULL);

    /* Bar item not in list: it must not be freed. */
    memset (&item_not_in_list, 0, sizeof (item_not_in_list));
    gui_bar_item_free (&item_not_in_list);

    item = gui_bar_item_new (NULL, "test_item",
                             &test_bar_item_build_cb, NULL, NULL);
    CHECK(item);
    LONGS_EQUAL(1, gui_bar_item_valid (item));
    gui_bar_item_free (item);
    LONGS_EQUAL(0, gui_bar_item_valid (item));

    /* Bar item already freed: it must not be freed again. */
    gui_bar_item_free (item);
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
    char *str, *str_decoded;
    int old_paste_pending;

    old_paste_pending = gui_key_paste_pending;

    gui_key_paste_pending = 0;
    WEE_CHECK_ITEM_NULL(input_paste, NULL, NULL);

    gui_key_paste_pending = 1;
    WEE_CHECK_ITEM_NULL(input_paste, (struct t_gui_window *)0x1, NULL);
    str = gui_bar_item_input_paste_cb (NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(str);
    str_decoded = gui_color_decode (str, NULL);
    CHECK(strstr (str_decoded, "Paste "));
    CHECK(strstr (str_decoded, "[ctrl-y] Yes [ctrl-n] No"));
    free (str_decoded);
    free (str);

    gui_key_paste_pending = old_paste_pending;
}

/*
 * Test functions:
 *   gui_bar_item_input_prompt_cb
 */

TEST(GuiBarItem, InputPromptCb)
{
    struct t_gui_buffer *buffer;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(input_prompt, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(input_prompt, NULL, buffer);
    gui_buffer_set (buffer, "input_prompt", "prompt>");
    WEE_CHECK_ITEM("prompt>", input_prompt, NULL, buffer);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_input_search_cb
 */

TEST(GuiBarItem, InputSearchCb)
{
    struct t_gui_buffer *buffer;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(input_search, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(input_search, NULL, buffer);

    /* Search in lines. */
    buffer->text_search = GUI_BUFFER_SEARCH_LINES;
    buffer->text_search_exact = 0;
    buffer->text_search_regex = 0;
    buffer->text_search_found = 1;
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_PREFIX
        | GUI_BUFFER_SEARCH_IN_MESSAGE;
    WEE_CHECK_ITEM("Search lines (~ str,pre|msg)", input_search, NULL, buffer);
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_PREFIX;
    WEE_CHECK_ITEM("Search lines (~ str,pre)", input_search, NULL, buffer);
    buffer->text_search_exact = 1;
    buffer->text_search_regex = 1;
    buffer->text_search_where = GUI_BUFFER_SEARCH_IN_MESSAGE;
    WEE_CHECK_ITEM("Search lines (== regex,msg)", input_search, NULL, buffer);

    /* Text not found: same text (with another color). */
    buffer->text_search_found = 0;
    gui_buffer_set (buffer, "input", "abc");
    WEE_CHECK_ITEM("Search lines (== regex,msg)", input_search, NULL, buffer);
    gui_buffer_set (buffer, "input", "");

    /* Search in history. */
    buffer->text_search = GUI_BUFFER_SEARCH_HISTORY;
    buffer->text_search_exact = 0;
    buffer->text_search_regex = 0;
    buffer->text_search_history = GUI_BUFFER_SEARCH_HISTORY_LOCAL;
    WEE_CHECK_ITEM("Search command (~ str,local)", input_search, NULL, buffer);
    buffer->text_search_history = GUI_BUFFER_SEARCH_HISTORY_GLOBAL;
    WEE_CHECK_ITEM("Search command (~ str,global)", input_search, NULL, buffer);

    buffer->text_search = GUI_BUFFER_SEARCH_DISABLED;
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_input_text_cb
 */

TEST(GuiBarItem, InputTextCb)
{
    struct t_gui_buffer *buffer;
    struct t_gui_history history;
    char *str, expected[256], str_start_input[16], str_cursor[16];
    int old_key_debug;

    snprintf (str_start_input, sizeof (str_start_input), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_START_INPUT_CHAR);
    snprintf (str_cursor, sizeof (str_cursor), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR,
              GUI_COLOR_BAR_MOVE_CURSOR_CHAR);

    POINTERS_EQUAL(NULL,
                   gui_bar_item_input_text_cb (NULL, NULL, NULL, NULL, NULL,
                                               NULL));

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    /* Empty input: cursor only. */
    str = gui_bar_item_input_text_cb (NULL, NULL, NULL, NULL, buffer, NULL);
    snprintf (expected, sizeof (expected), "%s%s", str_start_input, str_cursor);
    STRCMP_EQUAL(expected, str);
    free (str);

    /* Cursor inside input (UTF-8 chars). */
    gui_buffer_set (buffer, "input", "héllo");
    gui_buffer_set (buffer, "input_pos", "2");
    str = gui_bar_item_input_text_cb (NULL, NULL, NULL, NULL, buffer, NULL);
    snprintf (expected, sizeof (expected), "%shé%sllo",
              str_start_input, str_cursor);
    STRCMP_EQUAL(expected, str);
    free (str);

    /* Multiline input: line break at beginning and "\r" for new lines. */
    gui_buffer_set (buffer, "input", "a\nb");
    gui_buffer_set (buffer, "input_pos", "3");
    str = gui_bar_item_input_text_cb (NULL, NULL, NULL, NULL, buffer, NULL);
    snprintf (expected, sizeof (expected), "%s\ra\rb%s",
              str_start_input, str_cursor);
    STRCMP_EQUAL(expected, str);
    free (str);
    config_file_option_set (config_look_input_multiline_lead_linebreak,
                            "off", 1);
    str = gui_bar_item_input_text_cb (NULL, NULL, NULL, NULL, buffer, NULL);
    snprintf (expected, sizeof (expected), "%sa\rb%s",
              str_start_input, str_cursor);
    STRCMP_EQUAL(expected, str);
    free (str);
    config_file_option_reset (config_look_input_multiline_lead_linebreak, 1);

    /* Search in history: text found displayed after input. */
    gui_buffer_set (buffer, "input", "ab");
    gui_buffer_set (buffer, "input_pos", "2");
    memset (&history, 0, sizeof (history));
    history.text = (char *)"/abc";
    buffer->text_search = GUI_BUFFER_SEARCH_HISTORY;
    buffer->text_search_ptr_history = &history;
    str = gui_bar_item_input_text_cb (NULL, NULL, NULL, NULL, buffer, NULL);
    snprintf (expected, sizeof (expected), "%sab%s  => /abc",
              str_start_input, str_cursor);
    STRCMP_EQUAL(expected, str);
    free (str);
    buffer->text_search = GUI_BUFFER_SEARCH_DISABLED;
    buffer->text_search_ptr_history = NULL;

    /* Key debug mode. */
    old_key_debug = gui_key_debug;
    gui_key_debug = 1;
    str = gui_bar_item_input_text_cb (NULL, NULL, NULL, NULL, buffer, NULL);
    CHECK(str);
    CHECK(strncmp (str, "keyboard and mouse debug", 24) == 0);
    free (str);
    gui_key_debug = old_key_debug;

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_time_cb
 */

TEST(GuiBarItem, TimeCb)
{
    char *str;
    int length;

    /* Empty format */
    config_file_option_set (config_look_item_time_format, "", 1);
    POINTERS_EQUAL(NULL, gui_bar_item_time_cb (NULL, NULL, NULL, NULL, NULL,
                                               NULL));

    /* Extra specifiers are supported */
    config_file_option_set (config_look_item_time_format, "%@test%%", 1);
    str = gui_bar_item_time_cb (NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(str);
    length = strlen (str);
    CHECK(length >= 5);
    STRCMP_EQUAL("test%", str + length - 5);
    free (str);

    config_file_option_reset (config_look_item_time_format, 1);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_count_cb
 */

TEST(GuiBarItem, BufferCountCb)
{
    char *str, *str_decoded, expected[64];

    snprintf (expected, sizeof (expected), "%d", gui_buffers_count);
    WEE_CHECK_ITEM(expected, buffer_count, NULL, NULL);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_last_number_cb
 */

TEST(GuiBarItem, BufferLastNumberCb)
{
    char *str, *str_decoded, expected[64];

    snprintf (expected, sizeof (expected), "%d", last_gui_buffer->number);
    WEE_CHECK_ITEM(expected, buffer_last_number, NULL, NULL);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_plugin_cb
 */

TEST(GuiBarItem, BufferPluginCb)
{
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_plugin, NULL, NULL);
    WEE_CHECK_ITEM("core", buffer_plugin, NULL, gui_buffer_search_main ());
}

/*
 * Test functions:
 *   gui_bar_item_buffer_number_cb
 */

TEST(GuiBarItem, BufferNumberCb)
{
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_number, NULL, NULL);
    WEE_CHECK_ITEM("1", buffer_number, NULL, gui_buffer_search_main ());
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
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_short_name, NULL, NULL);
    WEE_CHECK_ITEM("weechat", buffer_short_name, NULL,
                   gui_buffer_search_main ());
}

/*
 * Test functions:
 *   gui_bar_item_buffer_modes_cb
 */

TEST(GuiBarItem, BufferModesCb)
{
    struct t_gui_buffer *buffer;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_modes, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(buffer_modes, NULL, buffer);
    gui_buffer_set (buffer, "modes", "+nt");
    WEE_CHECK_ITEM("+nt", buffer_modes, NULL, buffer);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_filter_cb
 */

TEST(GuiBarItem, BufferFilterCb)
{
    struct t_gui_buffer *buffer;
    struct t_gui_filter *filter;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_filter, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    filter = gui_filter_new (1, "test_bi", "core.test_bi", "*", "hidden");
    CHECK(filter);

    /* No line hidden. */
    gui_chat_printf (buffer, "visible");
    WEE_CHECK_ITEM_NULL(buffer_filter, NULL, buffer);

    /* Line hidden by filter. */
    gui_chat_printf (buffer, "hidden");
    LONGS_EQUAL(1, buffer->lines->lines_hidden);
    WEE_CHECK_ITEM("*", buffer_filter, NULL, buffer);

    /* Filters disabled in buffer. */
    buffer->filter = 0;
    WEE_CHECK_ITEM_NULL(buffer_filter, NULL, buffer);
    buffer->filter = 1;

    gui_filter_free (filter);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_count_cb
 */

TEST(GuiBarItem, BufferNicklistCountCb)
{
    struct t_gui_buffer *buffer;
    struct t_gui_nick_group *group;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_nicklist_count, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(buffer_nicklist_count, NULL, buffer);
    gui_buffer_set (buffer, "nicklist", "1");
    WEE_CHECK_ITEM("0", buffer_nicklist_count, NULL, buffer);
    group = gui_nicklist_add_group (buffer, NULL, "group", "blue", 1);
    CHECK(group);
    CHECK(gui_nicklist_add_nick (buffer, group, "alice", NULL, NULL, NULL, 1));
    CHECK(gui_nicklist_add_nick (buffer, group, "bob", NULL, NULL, NULL, 1));
    CHECK(gui_nicklist_add_nick (buffer, group, "carol", NULL, NULL, NULL, 0));
    WEE_CHECK_ITEM("2", buffer_nicklist_count, NULL, buffer);
    WEE_CHECK_ITEM("1", buffer_nicklist_count_groups, NULL, buffer);
    WEE_CHECK_ITEM("3", buffer_nicklist_count_all, NULL, buffer);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_count_groups_cb
 */

TEST(GuiBarItem, BufferNicklistCountGroupsCb)
{
    struct t_gui_buffer *buffer;
    char *str;

    WEE_CHECK_ITEM_NULL(buffer_nicklist_count_groups, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(buffer_nicklist_count_groups, NULL, buffer);
    gui_buffer_close (buffer);

    /* Other tests in BufferNicklistCountCb. */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_count_all_cb
 */

TEST(GuiBarItem, BufferNicklistCountAllCb)
{
    struct t_gui_buffer *buffer;
    char *str;

    WEE_CHECK_ITEM_NULL(buffer_nicklist_count_all, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(buffer_nicklist_count_all, NULL, buffer);
    gui_buffer_close (buffer);

    /* Other tests in BufferNicklistCountCb. */
}

/*
 * Test functions:
 *   gui_bar_item_buffer_zoom_cb
 */

TEST(GuiBarItem, BufferZoomCb)
{
    struct t_gui_buffer *buffer;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_zoom, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(buffer_zoom, NULL, buffer);
    buffer->active = 2;
    WEE_CHECK_ITEM("!", buffer_zoom, NULL, buffer);
    buffer->active = 1;
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_scroll_cb
 */

TEST(GuiBarItem, ScrollCb)
{
    char *str, *str_decoded;

    gui_current_window->scroll->scrolling = 0;
    WEE_CHECK_ITEM_NULL(scroll, NULL, NULL);
    gui_current_window->scroll->scrolling = 1;
    gui_current_window->scroll->lines_after = 5;
    WEE_CHECK_ITEM("-MORE(5)-", scroll, NULL, NULL);
    WEE_CHECK_ITEM("-MORE(5)-", scroll, gui_current_window, NULL);
    gui_current_window->scroll->scrolling = 0;
    gui_current_window->scroll->lines_after = 0;
}

/*
 * Test functions:
 *   gui_bar_item_hotlist_cb
 */

TEST(GuiBarItem, HotlistCb)
{
    struct t_gui_buffer *buffers[3];
    struct t_gui_hotlist *old_hotlist, *old_last_hotlist;
    char *str, *str_decoded, expected[512], name[32], long_name[201];
    char *long_prefix, *long_separator, *long_suffix, **long_expected;
    int i;

    /* Use an empty hotlist for the test. */
    old_hotlist = gui_hotlist;
    old_last_hotlist = last_gui_hotlist;
    gui_hotlist = NULL;
    last_gui_hotlist = NULL;

    WEE_CHECK_ITEM_NULL(hotlist, NULL, NULL);

    for (i = 0; i < 3; i++)
    {
        snprintf (name, sizeof (name), "test_bi%d", i + 1);
        buffers[i] = gui_buffer_new_user (name, GUI_BUFFER_TYPE_FORMATTED);
        CHECK(buffers[i]);
    }

    /* Buffer 1: 1 low, buffer 2: 3 messages, buffer 3: 2 msg + 1 highlight. */
    gui_hotlist_add (buffers[0], GUI_HOTLIST_LOW, NULL, 0);
    for (i = 0; i < 3; i++)
    {
        gui_hotlist_add (buffers[1], GUI_HOTLIST_MESSAGE, NULL, 0);
    }
    gui_hotlist_add (buffers[2], GUI_HOTLIST_MESSAGE, NULL, 0);
    gui_hotlist_add (buffers[2], GUI_HOTLIST_MESSAGE, NULL, 0);
    gui_hotlist_add (buffers[2], GUI_HOTLIST_HIGHLIGHT, NULL, 0);

    /* Name displayed for highlight only, counts if at least 2 messages. */
    snprintf (expected, sizeof (expected), "H: %d:test_bi3(1,2), %d(3), %d",
              buffers[2]->number, buffers[1]->number, buffers[0]->number);
    WEE_CHECK_ITEM(expected, hotlist, NULL, NULL);

    /* Names truncated, custom separator and suffix, no counts. */
    config_file_option_set (config_look_hotlist_names_level, "15", 1);
    config_file_option_set (config_look_hotlist_names_length, "4", 1);
    config_file_option_set (config_look_hotlist_buffer_separator, " ", 1);
    config_file_option_set (config_look_hotlist_suffix, " ]", 1);
    config_file_option_set (config_look_hotlist_count_max, "0", 1);
    snprintf (expected, sizeof (expected), "H: %d:test %d:test %d:test ]",
              buffers[2]->number, buffers[1]->number, buffers[0]->number);
    WEE_CHECK_ITEM(expected, hotlist, NULL, NULL);

    /* No name displayed, all counts. */
    config_file_option_set (config_look_hotlist_names_count, "0", 1);
    config_file_option_set (config_look_hotlist_count_max, "4", 1);
    config_file_option_set (config_look_hotlist_count_min_msg, "1", 1);
    snprintf (expected, sizeof (expected), "H: %d(1,2) %d(3) %d(1) ]",
              buffers[2]->number, buffers[1]->number, buffers[0]->number);
    WEE_CHECK_ITEM(expected, hotlist, NULL, NULL);

    /* Private messages. */
    gui_hotlist_add (buffers[0], GUI_HOTLIST_PRIVATE, NULL, 0);
    snprintf (expected, sizeof (expected), "H: %d(1,2) %d(1,1) %d(3) ]",
              buffers[2]->number, buffers[0]->number, buffers[1]->number);
    WEE_CHECK_ITEM(expected, hotlist, NULL, NULL);

    config_file_option_reset (config_look_hotlist_names_level, 1);
    config_file_option_reset (config_look_hotlist_names_length, 1);
    config_file_option_reset (config_look_hotlist_buffer_separator, 1);
    config_file_option_reset (config_look_hotlist_suffix, 1);
    config_file_option_reset (config_look_hotlist_names_count, 1);
    config_file_option_reset (config_look_hotlist_count_max, 1);
    config_file_option_reset (config_look_hotlist_count_min_msg, 1);

    /* Long prefix, separator and suffix: no size limit. */
    long_prefix = (char *)malloc (5001);
    CHECK(long_prefix);
    memset (long_prefix, 'p', 5000);
    long_prefix[5000] = '\0';
    long_separator = (char *)malloc (1001);
    CHECK(long_separator);
    memset (long_separator, 's', 1000);
    long_separator[1000] = '\0';
    long_suffix = (char *)malloc (1001);
    CHECK(long_suffix);
    memset (long_suffix, 'x', 1000);
    long_suffix[1000] = '\0';
    config_file_option_set (config_look_hotlist_prefix, long_prefix, 1);
    config_file_option_set (config_look_hotlist_buffer_separator,
                            long_separator, 1);
    config_file_option_set (config_look_hotlist_suffix, long_suffix, 1);
    config_file_option_set (config_look_hotlist_names_count, "0", 1);
    config_file_option_set (config_look_hotlist_count_max, "0", 1);
    long_expected = string_dyn_alloc (8192);
    CHECK(long_expected);
    string_dyn_concat (long_expected, long_prefix, -1);
    snprintf (name, sizeof (name), "%d", buffers[2]->number);
    string_dyn_concat (long_expected, name, -1);
    string_dyn_concat (long_expected, long_separator, -1);
    snprintf (name, sizeof (name), "%d", buffers[0]->number);
    string_dyn_concat (long_expected, name, -1);
    string_dyn_concat (long_expected, long_separator, -1);
    snprintf (name, sizeof (name), "%d", buffers[1]->number);
    string_dyn_concat (long_expected, name, -1);
    string_dyn_concat (long_expected, long_suffix, -1);
    WEE_CHECK_ITEM(*long_expected, hotlist, NULL, NULL);
    string_dyn_free (long_expected, 1);
    free (long_prefix);
    free (long_separator);
    free (long_suffix);
    config_file_option_reset (config_look_hotlist_prefix, 1);
    config_file_option_reset (config_look_hotlist_buffer_separator, 1);
    config_file_option_reset (config_look_hotlist_suffix, 1);
    config_file_option_reset (config_look_hotlist_names_count, 1);
    config_file_option_reset (config_look_hotlist_count_max, 1);

    /* Long buffer name: not truncated. */
    memset (long_name, 'n', sizeof (long_name) - 1);
    long_name[sizeof (long_name) - 1] = '\0';
    gui_buffer_set (buffers[2], "short_name", long_name);
    snprintf (expected, sizeof (expected),
              "H: %d:%s(1,2), %d:test_bi1, %d(3)",
              buffers[2]->number, long_name, buffers[0]->number,
              buffers[1]->number);
    WEE_CHECK_ITEM(expected, hotlist, NULL, NULL);

    for (i = 0; i < 3; i++)
    {
        gui_buffer_close (buffers[i]);
    }
    POINTERS_EQUAL(NULL, gui_hotlist);

    gui_hotlist = old_hotlist;
    last_gui_hotlist = old_last_hotlist;
}

/*
 * Test functions:
 *   gui_bar_item_completion_cb
 */

TEST(GuiBarItem, CompletionCb)
{
    struct t_gui_buffer *buffer;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(completion, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    CHECK(buffer->completion);
    WEE_CHECK_ITEM_NULL(completion, NULL, buffer);

    CHECK(gui_completion_partial_list_add (buffer->completion, "word1", 2));
    WEE_CHECK_ITEM("word1(2)", completion, NULL, buffer);
    CHECK(gui_completion_partial_list_add (buffer->completion, "word2", 0));
    CHECK(gui_completion_partial_list_add (buffer->completion, "word3", 15));
    WEE_CHECK_ITEM("word1(2) word2 word3(15)", completion, NULL, buffer);

    /* Completion lists not allocated. */
    gui_completion_free_data (buffer->completion);
    WEE_CHECK_ITEM_NULL(completion, NULL, buffer);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_title_cb
 */

TEST(GuiBarItem, BufferTitleCb)
{
    struct t_gui_buffer *buffer;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(buffer_title, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(buffer_title, NULL, buffer);
    gui_buffer_set (buffer, "title", "the title");
    WEE_CHECK_ITEM("the title", buffer_title, NULL, buffer);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_buffer_nicklist_cb
 */

TEST(GuiBarItem, BufferNicklistCb)
{
    struct t_gui_buffer *buffer;
    struct t_gui_nick_group *group;
    struct t_gui_nick *nick;
    char *str, *str_decoded, str_expected[256];

    POINTERS_EQUAL(NULL,
                   gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL,
                                                    NULL, NULL));

    buffer = gui_buffer_new (NULL, "test", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer);
    gui_buffer_set (buffer, "nicklist_display_groups", "0");

    group = gui_nicklist_add_group (buffer, NULL, "group", "blue", 1);
    CHECK(group);

    /* No nicks. */
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    CHECK(str);
    STRCMP_EQUAL("", str);
    free (str);

    /* Prefixes with same length. */
    CHECK(gui_nicklist_add_nick (buffer, group, "alice", "green",
                                 "@", "lightgreen", 1));
    CHECK(gui_nicklist_add_nick (buffer, group, "bob", "green",
                                 " ", "lightgreen", 1));
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    str_decoded = gui_color_decode (str, NULL);
    STRCMP_EQUAL("@alice\n bob", str_decoded);
    free (str_decoded);
    free (str);

    /* Nicks aligned on the longest prefix. */
    nick = gui_nicklist_add_nick (buffer, group, "carol", "green",
                                  "@+", "lightgreen", 1);
    CHECK(nick);
    CHECK(gui_nicklist_add_nick (buffer, group, "dan", "green",
                                 NULL, NULL, 1));
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    str_decoded = gui_color_decode (str, NULL);
    STRCMP_EQUAL(" @alice\n  bob\n@+carol\n  dan", str_decoded);
    free (str_decoded);
    /* Padding is displayed without color, before the prefix. */
    snprintf (str_expected, sizeof (str_expected),
              "%s %s@%salice",
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("lightgreen"),
              gui_color_get_custom ("green"));
    CHECK(strstr (str, str_expected));
    free (str);

    /* Nick without color: displayed with the prefix color. */
    CHECK(gui_nicklist_add_nick (buffer, group, "eve", NULL,
                                 "~", "yellow", 1));
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    snprintf (str_expected, sizeof (str_expected),
              "%s %s~eve",
              gui_color_get_custom ("reset"),
              gui_color_get_custom ("yellow"));
    CHECK(strstr (str, str_expected));
    free (str);
    gui_nicklist_remove_nick (buffer,
                              gui_nicklist_search_nick (buffer, NULL, "eve"));

    /* Hidden nick with the longest prefix: ignored for alignment. */
    gui_nicklist_nick_set (buffer, nick, "visible", "0");
    str = gui_bar_item_buffer_nicklist_cb (NULL, NULL, NULL, NULL, buffer,
                                           NULL);
    str_decoded = gui_color_decode (str, NULL);
    STRCMP_EQUAL("@alice\n bob\n dan", str_decoded);
    free (str_decoded);
    free (str);

    gui_buffer_close (buffer);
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

    /* Color option: its color is used. */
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

    /* Options which are not colors: ignored. */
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

    /* Color option with null value: ignored. */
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
    char *str, *str_decoded, expected[64];

    snprintf (expected, sizeof (expected), "%d", gui_current_window->number);
    WEE_CHECK_ITEM(expected, window_number, NULL, NULL);
    WEE_CHECK_ITEM(expected, window_number, gui_current_window, NULL);
}

/*
 * Test functions:
 *   gui_bar_item_mouse_status_cb
 */

TEST(GuiBarItem, MouseStatusCb)
{
    char *str, *str_decoded;
    int old_mouse_enabled;

    old_mouse_enabled = gui_mouse_enabled;

    WEE_CHECK_ITEM_NULL(mouse_status, NULL, NULL);
    gui_mouse_enabled = 0;
    WEE_CHECK_ITEM_NULL(mouse_status, NULL, gui_buffer_search_main ());
    gui_mouse_enabled = 1;
    WEE_CHECK_ITEM("M", mouse_status, NULL, gui_buffer_search_main ());

    gui_mouse_enabled = old_mouse_enabled;
}

/*
 * Test functions:
 *   gui_bar_item_away_cb
 */

TEST(GuiBarItem, AwayCb)
{
    struct t_gui_buffer *buffer;
    char *str, *str_decoded;

    WEE_CHECK_ITEM_NULL(away, NULL, NULL);

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    WEE_CHECK_ITEM_NULL(away, NULL, buffer);
    gui_buffer_set (buffer, "localvar_set_away", "gone fishing");
    WEE_CHECK_ITEM("gone fishing", away, NULL, buffer);
    config_file_option_set (config_look_item_away_message, "off", 1);
    WEE_CHECK_ITEM("away", away, NULL, buffer);
    config_file_option_reset (config_look_item_away_message, 1);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_bar_item_spacer_cb
 */

TEST(GuiBarItem, SpacerCb)
{
    char *str, expected[16];

    snprintf (expected, sizeof (expected), "%c%c%c",
              GUI_COLOR_COLOR_CHAR, GUI_COLOR_BAR_CHAR, GUI_COLOR_BAR_SPACER);
    str = gui_bar_item_spacer_cb (NULL, NULL, NULL, NULL, NULL, NULL);
    STRCMP_EQUAL(expected, str);
    free (str);
}

/*
 * Test functions:
 *   gui_bar_item_focus_buffer_nicklist_cb
 */

TEST(GuiBarItem, FocusBufferNicklistCb)
{
    struct t_gui_buffer *buffer;
    struct t_gui_nick_group *group1, *group2;
    struct t_hashtable *info;
    char str_pointer[64];

    info = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                          WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(info);

    /* Missing or invalid line. */
    POINTERS_EQUAL(NULL,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));
    hashtable_set (info, "_bar_item_line", "abc");
    POINTERS_EQUAL(NULL,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));

    buffer = gui_buffer_new_user ("test_bi", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_buffer_set (buffer, "nicklist", "1");
    group1 = gui_nicklist_add_group (buffer, NULL, "01|group1", "blue", 1);
    CHECK(group1);
    CHECK(gui_nicklist_add_nick (buffer, group1, "alice", NULL, "@", NULL, 1));
    CHECK(gui_nicklist_add_nick (buffer, group1, "bob", NULL, "+", NULL, 0));
    group2 = gui_nicklist_add_group (buffer, NULL, "02|group2", "blue", 1);
    CHECK(group2);
    CHECK(gui_nicklist_add_nick (buffer, group2, "carol", NULL, " ", NULL, 1));

    snprintf (str_pointer, sizeof (str_pointer), "0x%lx",
              (unsigned long)buffer);
    hashtable_set (info, "_buffer", str_pointer);

    /* Groups displayed: group1, alice, group2, carol (bob is hidden). */
    hashtable_set (info, "_bar_item_line", "0");
    POINTERS_EQUAL(info,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));
    STRCMP_EQUAL("group1", (const char *)hashtable_get (info, "group"));
    POINTERS_EQUAL(NULL, hashtable_get (info, "nick"));
    hashtable_remove (info, "group");
    hashtable_set (info, "_bar_item_line", "1");
    POINTERS_EQUAL(info,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));
    STRCMP_EQUAL("alice", (const char *)hashtable_get (info, "nick"));
    STRCMP_EQUAL("@", (const char *)hashtable_get (info, "prefix"));
    hashtable_set (info, "_bar_item_line", "3");
    POINTERS_EQUAL(info,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));
    STRCMP_EQUAL("carol", (const char *)hashtable_get (info, "nick"));
    hashtable_remove (info, "nick");
    hashtable_remove (info, "prefix");
    hashtable_set (info, "_bar_item_line", "4");
    POINTERS_EQUAL(NULL,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));
    POINTERS_EQUAL(NULL, hashtable_get (info, "nick"));
    POINTERS_EQUAL(NULL, hashtable_get (info, "group"));
    hashtable_set (info, "_bar_item_line", "5");
    POINTERS_EQUAL(NULL,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));

    /* Groups not displayed: alice, carol. */
    gui_buffer_set (buffer, "nicklist_display_groups", "0");
    hashtable_set (info, "_bar_item_line", "1");
    POINTERS_EQUAL(info,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));
    STRCMP_EQUAL("carol", (const char *)hashtable_get (info, "nick"));

    /* Buffer of the window. */
    hashtable_remove (info, "_buffer");
    snprintf (str_pointer, sizeof (str_pointer), "0x%lx",
              (unsigned long)gui_current_window);
    hashtable_set (info, "_window", str_pointer);
    hashtable_set (info, "_bar_item_line", "100000");
    POINTERS_EQUAL(NULL,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));

    /* Invalid pointers. */
    hashtable_set (info, "_window", "zzz");
    POINTERS_EQUAL(NULL,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));
    hashtable_remove (info, "_window");
    hashtable_set (info, "_buffer", "zzz");
    POINTERS_EQUAL(NULL,
                   gui_bar_item_focus_buffer_nicklist_cb (NULL, NULL, info));

    hashtable_free (info);
    gui_buffer_close (buffer);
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
