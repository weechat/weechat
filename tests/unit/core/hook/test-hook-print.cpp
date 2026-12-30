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

/* Test hook print functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <time.h>
#include "src/core/weechat.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-line.h"
#include "src/plugins/weechat-plugin.h"
}

/* Number of calls to the print callbacks. */
int test_hook_print_count1 = 0;
int test_hook_print_count2 = 0;

/* Message received by the second print callback. */
char test_hook_print_message2[256];

/*
 * Action done by the first print callback on the buffer of the line:
 *   0: nothing
 *   1: clear the buffer
 *   2: close the buffer
 *   3: change the identifier of the last line of the buffer (same as a line
 *      freed and a new line allocated at the same address)
 */
int test_hook_print_action = 0;

/*
 * First print callback: do an action on the buffer, if set.
 */

int
test_hook_print_cb (const void *pointer, void *data,
                    struct t_gui_buffer *buffer,
                    time_t date, int date_usec,
                    int tags_count, const char **tags,
                    int displayed, int highlight,
                    const char *prefix, const char *message)
{
    (void) pointer;
    (void) data;
    (void) date;
    (void) date_usec;
    (void) tags_count;
    (void) tags;
    (void) displayed;
    (void) highlight;
    (void) prefix;
    (void) message;

    test_hook_print_count1++;

    switch (test_hook_print_action)
    {
        case 1:
            gui_buffer_clear (buffer);
            break;
        case 2:
            gui_buffer_close (buffer);
            break;
        case 3:
            buffer->own_lines->last_line->data->id += 1000000000LL;
            break;
    }

    return WEECHAT_RC_OK;
}

/*
 * Second print callback, called after the first one: save the message.
 */

int
test_hook_print2_cb (const void *pointer, void *data,
                     struct t_gui_buffer *buffer,
                     time_t date, int date_usec,
                     int tags_count, const char **tags,
                     int displayed, int highlight,
                     const char *prefix, const char *message)
{
    (void) pointer;
    (void) data;
    (void) buffer;
    (void) date;
    (void) date_usec;
    (void) tags_count;
    (void) tags;
    (void) displayed;
    (void) highlight;
    (void) prefix;

    test_hook_print_count2++;
    snprintf (test_hook_print_message2, sizeof (test_hook_print_message2),
              "%s", message);

    return WEECHAT_RC_OK;
}

TEST_GROUP(HookPrint)
{
};

/*
 * Test functions:
 *   hook_print_get_description
 */

TEST(HookPrint, GetDescription)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_print
 */

TEST(HookPrint, Print)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_print_exec
 */

TEST(HookPrint, Exec)
{
    struct t_gui_buffer *buffer;
    struct t_hook *hook1, *hook2;

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    hook1 = hook_print (NULL, buffer, NULL, NULL, 0,
                        &test_hook_print_cb, NULL, NULL);
    CHECK(hook1);
    hook2 = hook_print (NULL, buffer, NULL, NULL, 0,
                        &test_hook_print2_cb, NULL, NULL);
    CHECK(hook2);

    /* no action: both callbacks are called */
    test_hook_print_count1 = 0;
    test_hook_print_count2 = 0;
    test_hook_print_message2[0] = '\0';
    test_hook_print_action = 0;
    gui_chat_printf (buffer, "test1");
    LONGS_EQUAL(1, test_hook_print_count1);
    LONGS_EQUAL(1, test_hook_print_count2);
    STRCMP_EQUAL("test1", test_hook_print_message2);
    CHECK(buffer->own_lines->last_line);

    /* buffer cleared by first callback: the line is freed */
    test_hook_print_count1 = 0;
    test_hook_print_count2 = 0;
    test_hook_print_message2[0] = '\0';
    test_hook_print_action = 1;
    gui_chat_printf (buffer, "test2");
    LONGS_EQUAL(1, test_hook_print_count1);
    LONGS_EQUAL(0, test_hook_print_count2);
    STRCMP_EQUAL("", test_hook_print_message2);
    LONGS_EQUAL(1, gui_buffer_valid (buffer));
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);

    /* buffer cleared by first callback, multiple lines */
    test_hook_print_count1 = 0;
    test_hook_print_count2 = 0;
    test_hook_print_message2[0] = '\0';
    test_hook_print_action = 1;
    gui_chat_printf (buffer, "test3\ntest4");
    LONGS_EQUAL(2, test_hook_print_count1);
    LONGS_EQUAL(0, test_hook_print_count2);
    STRCMP_EQUAL("", test_hook_print_message2);
    LONGS_EQUAL(1, gui_buffer_valid (buffer));
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);

    /*
     * identifier of line changed by first callback: the line is not valid
     * any more, the second callback is not called
     */
    test_hook_print_count1 = 0;
    test_hook_print_count2 = 0;
    test_hook_print_message2[0] = '\0';
    test_hook_print_action = 3;
    gui_chat_printf (buffer, "test_id");
    LONGS_EQUAL(1, test_hook_print_count1);
    LONGS_EQUAL(0, test_hook_print_count2);
    STRCMP_EQUAL("", test_hook_print_message2);
    LONGS_EQUAL(1, gui_buffer_valid (buffer));

    /*
     * buffer closed by first callback, multiple lines: the buffer and the
     * line are freed, the next lines are not displayed
     */
    test_hook_print_count1 = 0;
    test_hook_print_count2 = 0;
    test_hook_print_message2[0] = '\0';
    test_hook_print_action = 2;
    gui_chat_printf (buffer, "test5\ntest6");
    LONGS_EQUAL(1, test_hook_print_count1);
    LONGS_EQUAL(0, test_hook_print_count2);
    STRCMP_EQUAL("", test_hook_print_message2);
    LONGS_EQUAL(0, gui_buffer_valid (buffer));

    test_hook_print_action = 0;

    unhook (hook1);
    unhook (hook2);
}

/*
 * Test functions:
 *   hook_print_free_data
 */

TEST(HookPrint, FreeData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_print_hdata_hook_print_cb
 */

TEST(HookPrint, HdataHookPrintCb)
{
    struct t_hook *hook;
    struct t_hdata *hdata;
    char ***tags_array;

    hdata = hook_hdata_get (NULL, "hook_print");
    CHECK(hdata);

    hook = hook_print (NULL, NULL, "tag1,tag2+tag3", NULL, 0,
                       &test_hook_print_cb, NULL, NULL);
    CHECK(hook);
    tags_array = HOOK_PRINT(hook, tags_array);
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
 *   hook_print_add_to_infolist
 */

TEST(HookPrint, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_print_print_log
 */

TEST(HookPrint, PrintLog)
{
    /* TODO: write tests */
}
