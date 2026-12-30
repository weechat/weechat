/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test hook line functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/weechat.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-line.h"
#include "src/plugins/plugin.h"
}

/* Hooks, removed after each test. */
struct t_hook *test_line_hook1 = NULL;
struct t_hook *test_line_hook2 = NULL;
struct t_hook *test_line_hook_modifier = NULL;

/* Number of calls to the callbacks. */
int test_line_count1 = 0;
int test_line_count2 = 0;
int test_line_count_modifier = 0;

/* Buffer to close in the first line callback (if not NULL). */
struct t_gui_buffer *test_line_close_buffer = NULL;

/* Key and value returned by the first line callback (if key is not NULL). */
const char *test_line_key = NULL;
const char *test_line_value = NULL;

/* Buffer received by the modifier callback. */
struct t_gui_buffer *test_line_modifier_buffer = NULL;

/* Buffer to close in the modifier callback (if not NULL). */
struct t_gui_buffer *test_line_modifier_close_buffer = NULL;

TEST_GROUP(HookLine)
{
    void setup ()
    {
        test_line_count1 = 0;
        test_line_count2 = 0;
        test_line_count_modifier = 0;
        test_line_close_buffer = NULL;
        test_line_key = NULL;
        test_line_value = NULL;
        test_line_modifier_buffer = NULL;
        test_line_modifier_close_buffer = NULL;
    }

    void teardown ()
    {
        unhook (test_line_hook1);
        test_line_hook1 = NULL;
        unhook (test_line_hook2);
        test_line_hook2 = NULL;
        unhook (test_line_hook_modifier);
        test_line_hook_modifier = NULL;

        /* close buffers still opened if the test fails */
        gui_buffer_close (gui_buffer_search_by_full_name ("core.test_line"));
        gui_buffer_close (gui_buffer_search_by_full_name ("core.test_other"));
    }
};

/*
 * First line callback: close a buffer and return a hashtable (if set).
 */

struct t_hashtable *
test_line_1_cb (const void *pointer, void *data, struct t_hashtable *line)
{
    struct t_hashtable *hashtable;

    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) line;

    test_line_count1++;

    if (test_line_close_buffer)
    {
        gui_buffer_close (test_line_close_buffer);
        test_line_close_buffer = NULL;
    }

    if (!test_line_key)
        return NULL;

    hashtable = hashtable_new (8,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    if (hashtable)
        hashtable_set (hashtable, test_line_key, test_line_value);

    return hashtable;
}

/*
 * Second line callback: count calls.
 */

struct t_hashtable *
test_line_2_cb (const void *pointer, void *data, struct t_hashtable *line)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) line;

    test_line_count2++;

    return NULL;
}

/*
 * Callback for modifier "weechat_print": save the buffer received, close a
 * buffer (if set) and return a message with two lines.
 */

char *
test_line_modifier_cb (const void *pointer, void *data,
                       const char *modifier, const char *modifier_data,
                       const char *string)
{
    unsigned long value;

    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) modifier;
    (void) string;

    test_line_count_modifier++;

    if (sscanf (modifier_data, "0x%lx;", &value) == 1)
        test_line_modifier_buffer = (struct t_gui_buffer *)value;

    if (test_line_modifier_close_buffer)
    {
        gui_buffer_close (test_line_modifier_close_buffer);
        test_line_modifier_close_buffer = NULL;
    }

    return strdup (" \tline1\nline2");
}

/*
 * Test functions:
 *   hook_line_get_description
 */

TEST(HookLine, GetDescription)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_line
 */

TEST(HookLine, Line)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_line_exec
 */

TEST(HookLine, Exec)
{
    struct t_gui_buffer *buffer;

    test_line_hook1 = hook_line (NULL, "*", "core.test_line*", NULL,
                                 &test_line_1_cb, NULL, NULL);
    CHECK(test_line_hook1);
    test_line_hook2 = hook_line (NULL, "*", "core.test_line*", NULL,
                                 &test_line_2_cb, NULL, NULL);
    CHECK(test_line_hook2);

    buffer = gui_buffer_new_user ("test_line", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    /* line not changed */
    gui_chat_printf (buffer, "test");
    LONGS_EQUAL(1, test_line_count1);
    LONGS_EQUAL(1, test_line_count2);
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    STRCMP_EQUAL("test", buffer->own_lines->last_line->data->message);

    /* message changed */
    test_line_key = "message";
    test_line_value = "new message";
    gui_chat_printf (buffer, "test");
    LONGS_EQUAL(2, test_line_count1);
    LONGS_EQUAL(2, test_line_count2);
    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    STRCMP_EQUAL("new message", buffer->own_lines->last_line->data->message);

    /* line dropped: the second callback is not called */
    test_line_key = "buffer_name";
    test_line_value = "";
    gui_chat_printf (buffer, "test");
    LONGS_EQUAL(3, test_line_count1);
    LONGS_EQUAL(2, test_line_count2);
    LONGS_EQUAL(2, buffer->own_lines->lines_count);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   hook_line_exec (buffer closed by callback)
 */

TEST(HookLine, ExecCloseBuffer)
{
    struct t_gui_buffer *buffer;
    int i;

    test_line_hook1 = hook_line (NULL, "*", "core.test_line*", NULL,
                                 &test_line_1_cb, NULL, NULL);
    CHECK(test_line_hook1);
    test_line_hook2 = hook_line (NULL, "*", "core.test_line*", NULL,
                                 &test_line_2_cb, NULL, NULL);
    CHECK(test_line_hook2);

    for (i = 0; i < 2; i++)
    {
        /* callback returns NULL (i == 0) or a hashtable (i == 1) */
        test_line_key = (i == 0) ? NULL : "message";
        test_line_value = "new message";

        /* formatted buffer, one line */
        buffer = gui_buffer_new_user ("test_line", GUI_BUFFER_TYPE_FORMATTED);
        CHECK(buffer);
        test_line_close_buffer = buffer;
        test_line_count1 = 0;
        gui_chat_printf (buffer, "test");
        LONGS_EQUAL(1, test_line_count1);
        LONGS_EQUAL(0, test_line_count2);
        LONGS_EQUAL(0, gui_buffer_valid (buffer));

        /* formatted buffer, two lines: the second line is not displayed */
        buffer = gui_buffer_new_user ("test_line", GUI_BUFFER_TYPE_FORMATTED);
        CHECK(buffer);
        test_line_close_buffer = buffer;
        test_line_count1 = 0;
        gui_chat_printf (buffer, "line1\nline2");
        LONGS_EQUAL(1, test_line_count1);
        LONGS_EQUAL(0, test_line_count2);
        LONGS_EQUAL(0, gui_buffer_valid (buffer));

        /* buffer with free content */
        buffer = gui_buffer_new_user ("test_line", GUI_BUFFER_TYPE_FREE);
        CHECK(buffer);
        test_line_close_buffer = buffer;
        test_line_count1 = 0;
        gui_chat_printf_y (buffer, 0, "test");
        LONGS_EQUAL(1, test_line_count1);
        LONGS_EQUAL(0, test_line_count2);
        LONGS_EQUAL(0, gui_buffer_valid (buffer));
    }
}

/*
 * Test functions:
 *   hook_line_exec (buffer of line changed by callback)
 */

TEST(HookLine, ExecChangeBuffer)
{
    struct t_gui_buffer *buffer, *buffer2;

    test_line_hook1 = hook_line (NULL, "*", "core.test_line", NULL,
                                 &test_line_1_cb, NULL, NULL);
    CHECK(test_line_hook1);
    test_line_hook_modifier = hook_modifier (NULL, "weechat_print",
                                             &test_line_modifier_cb,
                                             NULL, NULL);
    CHECK(test_line_hook_modifier);

    buffer = gui_buffer_new_user ("test_line", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    buffer2 = gui_buffer_new_user ("test_other", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer2);

    /*
     * line moved to the other buffer: this buffer is sent to the modifier,
     * and its property "input_multiline" is used to split the message
     */
    test_line_key = "buffer_name";
    test_line_value = "core.test_other";
    gui_chat_printf (buffer, "test");
    LONGS_EQUAL(1, test_line_count1);
    LONGS_EQUAL(1, test_line_count_modifier);
    POINTERS_EQUAL(buffer2, test_line_modifier_buffer);
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    LONGS_EQUAL(1, buffer2->own_lines->lines_count);
    STRCMP_EQUAL("line1", buffer2->own_lines->last_line->data->message);

    gui_buffer_set (buffer2, "input_multiline", "1");
    gui_chat_printf (buffer, "test");
    LONGS_EQUAL(2, test_line_count_modifier);
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    LONGS_EQUAL(2, buffer2->own_lines->lines_count);
    STRCMP_EQUAL("line1\nline2", buffer2->own_lines->last_line->data->message);

    /* initial buffer closed by the modifier: the line is still displayed */
    test_line_modifier_close_buffer = buffer;
    gui_chat_printf (buffer, "test");
    LONGS_EQUAL(3, test_line_count_modifier);
    LONGS_EQUAL(0, gui_buffer_valid (buffer));
    LONGS_EQUAL(3, buffer2->own_lines->lines_count);

    /* new buffer closed by the modifier: the line is dropped */
    buffer = gui_buffer_new_user ("test_line", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    test_line_modifier_close_buffer = buffer2;
    gui_chat_printf (buffer, "test");
    LONGS_EQUAL(4, test_line_count_modifier);
    LONGS_EQUAL(0, gui_buffer_valid (buffer2));
    LONGS_EQUAL(0, buffer->own_lines->lines_count);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   hook_line_free_data
 */

TEST(HookLine, FreeData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_line_hdata_hook_line_cb
 */

TEST(HookLine, HdataHookLineCb)
{
    struct t_hook *hook;
    struct t_hdata *hdata;
    char ***tags_array;

    hdata = hook_hdata_get (NULL, "hook_line");
    CHECK(hdata);

    hook = hook_line (NULL, "*", "*", "tag1,tag2+tag3",
                      &test_line_1_cb, NULL, NULL);
    CHECK(hook);
    tags_array = HOOK_LINE(hook, tags_array);
    CHECK(tags_array);

    /* each item in the array is an array of strings: this is a pointer */
    LONGS_EQUAL(WEECHAT_HDATA_POINTER,
                hdata_get_var_type (hdata, "tags_array"));
    LONGS_EQUAL(2, hdata_get_var_array_size (hdata, hook->hook_data,
                                             "tags_array"));
    POINTERS_EQUAL(tags_array[0],
                   hdata_pointer (hdata, hook->hook_data, "0|tags_array"));
    POINTERS_EQUAL(tags_array[1],
                   hdata_pointer (hdata, hook->hook_data, "1|tags_array"));
    POINTERS_EQUAL(NULL,
                   hdata_pointer (hdata, hook->hook_data, "2|tags_array"));

    unhook (hook);
}

/*
 * Test functions:
 *   hook_line_add_to_infolist
 */

TEST(HookLine, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_line_print_log
 */

TEST(HookLine, PrintLog)
{
    /* TODO: write tests */
}
