/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test logger backlog functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config.h"
#include "src/core/core-hook.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/plugin.h"
#include "src/plugins/logger/logger-buffer.h"
#include "src/plugins/logger/logger-config.h"

extern void logger_backlog_display_line (struct t_gui_buffer *buffer,
                                         const char *line);
extern int logger_backlog_line_has_date (const char *line);
extern struct t_arraylist *logger_backlog_group_messages (struct t_arraylist *lines);
}

TEST_GROUP(LoggerBacklog)
{
};

/*
 * Test functions:
 *   logger_backlog_display_line
 */

TEST(LoggerBacklog, DisplayLine)
{
    char str_line[1024], string[1024];
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_data;

    ptr_line = gui_buffers->own_lines->last_line;
    logger_backlog_display_line (gui_buffers, NULL);
    POINTERS_EQUAL(ptr_line, gui_buffers->own_lines->last_line);

    /* Empty string */
    logger_backlog_display_line (gui_buffers, "");
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data->date != 1645288340);
    CHECK(ptr_data->id / 1000000LL == ptr_data->date);
    LONGS_EQUAL(3, ptr_data->tags_count);
    STRCMP_EQUAL("no_highlight", ptr_data->tags_array[0]);
    STRCMP_EQUAL("notify_none", ptr_data->tags_array[1]);
    STRCMP_EQUAL("logger_backlog", ptr_data->tags_array[2]);
    STRCMP_EQUAL("", ptr_data->prefix);
    snprintf (string, sizeof (string),
              "%s",
              gui_color_get_custom (
                  gui_color_get_name (
                      CONFIG_COLOR(logger_config_color_backlog_line))));
    STRCMP_EQUAL(string, ptr_data->message);

    /* Invalid date */
    snprintf (str_line, sizeof (str_line),
              "invalid date\tnick\tthe message");
    logger_backlog_display_line (gui_buffers, str_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    CHECK(ptr_data->date != 1645288340);
    CHECK(ptr_data->id / 1000000LL == ptr_data->date);
    LONGS_EQUAL(3, ptr_data->tags_count);
    STRCMP_EQUAL("no_highlight", ptr_data->tags_array[0]);
    STRCMP_EQUAL("notify_none", ptr_data->tags_array[1]);
    STRCMP_EQUAL("logger_backlog", ptr_data->tags_array[2]);
    snprintf (string, sizeof (string),
              "%sinvalid date",
              gui_color_get_custom (
                  gui_color_get_name (
                      CONFIG_COLOR(logger_config_color_backlog_line))));
    STRCMP_EQUAL(string, ptr_data->prefix);
    snprintf (string, sizeof (string),
              "%snick\tthe message",
              gui_color_get_custom (
                  gui_color_get_name (
                      CONFIG_COLOR(logger_config_color_backlog_line))));
    STRCMP_EQUAL(string, ptr_data->message);

    /* Valid line */
    snprintf (str_line, sizeof (str_line),
              "2022-02-19 16:32:20.123456Z\tnick\tthe message");
    logger_backlog_display_line (gui_buffers, str_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    LONGS_EQUAL(1645288340, ptr_data->date);
    CHECK(ptr_data->id > 1645288340000000LL);
    LONGS_EQUAL(3, ptr_data->tags_count);
    STRCMP_EQUAL("no_highlight", ptr_data->tags_array[0]);
    STRCMP_EQUAL("notify_none", ptr_data->tags_array[1]);
    STRCMP_EQUAL("logger_backlog", ptr_data->tags_array[2]);
    snprintf (string, sizeof (string),
              "%snick",
              gui_color_get_custom (
                  gui_color_get_name (
                      CONFIG_COLOR(logger_config_color_backlog_line))));
    STRCMP_EQUAL(string, ptr_data->prefix);
    snprintf (string, sizeof (string),
              "%sthe message",
              gui_color_get_custom (
                  gui_color_get_name (
                      CONFIG_COLOR(logger_config_color_backlog_line))));
    STRCMP_EQUAL(string, ptr_data->message);

    /* Valid line with Tab in message */
    snprintf (str_line, sizeof (str_line),
              "2022-02-19 16:32:21.123456Z\tnick\tthe message\twith tab");
    logger_backlog_display_line (gui_buffers, str_line);
    ptr_data = gui_buffers->own_lines->last_line->data;
    LONGS_EQUAL(1645288341, ptr_data->date);
    CHECK(ptr_data->id > 1645288341000000LL);
    LONGS_EQUAL(3, ptr_data->tags_count);
    STRCMP_EQUAL("no_highlight", ptr_data->tags_array[0]);
    STRCMP_EQUAL("notify_none", ptr_data->tags_array[1]);
    STRCMP_EQUAL("logger_backlog", ptr_data->tags_array[2]);
    snprintf (string, sizeof (string),
              "%snick",
              gui_color_get_custom (
                  gui_color_get_name (
                      CONFIG_COLOR(logger_config_color_backlog_line))));
    STRCMP_EQUAL(string, ptr_data->prefix);
    snprintf (string, sizeof (string),
              "%sthe message\twith tab",
              gui_color_get_custom (
                  gui_color_get_name (
                      CONFIG_COLOR(logger_config_color_backlog_line))));
    STRCMP_EQUAL(string, ptr_data->message);
}

/*
 * Compares two messages in arraylist.
 */

int
test_logger_backlog_msg_cmp_cb (void *data,
                                struct t_arraylist *arraylist,
                                void *pointer1,
                                void *pointer2)
{
    /* Make C compiler happy. */
    (void) data;
    (void) arraylist;

    return strcmp ((const char *)pointer1, (const char *)pointer2);
}

/*
 * Frees a message in arraylist.
 */

void
test_logger_backlog_msg_free_cb (void *data, struct t_arraylist *arraylist,
                                 void *pointer)
{
    /* Make C compiler happy. */
    (void) data;
    (void) arraylist;

    free (pointer);
}

/*
 * Test functions:
 *   logger_backlog_line_has_date
 */

TEST(LoggerBacklog, LineHasDate)
{
    LONGS_EQUAL(0, logger_backlog_line_has_date (NULL));
    LONGS_EQUAL(0, logger_backlog_line_has_date (""));
    LONGS_EQUAL(0, logger_backlog_line_has_date ("test"));
    LONGS_EQUAL(0, logger_backlog_line_has_date ("\t\ttest"));
    LONGS_EQUAL(0, logger_backlog_line_has_date ("\t\t2026-11-15 10:00:00\tnick\ttest"));
    LONGS_EQUAL(0, logger_backlog_line_has_date ("invalid date\tnick\ttest"));
    LONGS_EQUAL(0, logger_backlog_line_has_date ("2026-11-15 10:00:00.123456Z"));

    LONGS_EQUAL(1, logger_backlog_line_has_date ("2026-11-15 10:00:00.123456Z\tnick\ttest"));
    LONGS_EQUAL(1, logger_backlog_line_has_date ("2026-11-15 10:00:00.123456Z\t\t"));
    LONGS_EQUAL(1, logger_backlog_line_has_date ("2026-11-15 10:00:00\tnick\ttest"));
}

/*
 * Test functions:
 *   logger_backlog_msg_cmp_cb
 *   logger_backlog_msg_free_cb
 *   logger_backlog_group_messages
 */

TEST(LoggerBacklog, GroupMessages)
{
    struct t_arraylist *lines, *messages;
    const char *test_lines_1[] = {
        "2023-06-04 21:15:34.123456Z\t\tMessage 1",
        "2023-06-04 21:15:40.123456Z\t\tMessage 2",
        NULL,
    };
    const char *test_lines_2[] = {
        "end of line",
        "2023-06-04 21:15:34.123456Z\t\tFirst line",
        "of multiline message",
        "",
        "end of message",
        "2023-06-04 21:15:37.123456Z\t\tTwo lines with empty line",
        "",
        "2023-06-04 21:15:40.123456Z\t\tMessage on one line",
        NULL,
    };
    const char *test_lines_3[] = {
        "\t\tend of line",
        "2023-06-04 21:15:34.123456Z\t\tFirst line",
        "\t\tof multiline message",
        "\t\t",
        "\t\tend of message",
        "2023-06-04 21:15:37.123456Z\t\tTwo lines with empty line",
        "\t\t",
        "2023-06-04 21:15:40.123456Z\t\tMessage on one line",
        NULL,
    };
    const char *test_lines_4[] = {
        "2023-06-04 21:15:34.123456Z\tnick\tline 1",
        "\t\t2023-06-04 21:15:35.123456Z\tfake\tmessage",
        "\t\t\tline 3 with tab",
        "2023-06-04 21:15:40.123456Z\tnick\tMessage on one line",
        NULL,
    };
    int i;

    POINTERS_EQUAL(NULL, logger_backlog_group_messages (NULL));

    lines = arraylist_new (32, 0, 1,
                           &test_logger_backlog_msg_cmp_cb, NULL,
                           &test_logger_backlog_msg_free_cb, NULL);

    for (i = 0; test_lines_1[i]; i++)
    {
        arraylist_add (lines, strdup (test_lines_1[i]));
    }

    messages = logger_backlog_group_messages (lines);
    CHECK(messages);
    LONGS_EQUAL(2, arraylist_size (messages));
    STRCMP_EQUAL("2023-06-04 21:15:34.123456Z\t\tMessage 1",
                 (const char *)arraylist_get (messages, 0));
    STRCMP_EQUAL("2023-06-04 21:15:40.123456Z\t\tMessage 2",
                 (const char *)arraylist_get (messages, 1));
    arraylist_free (messages);

    arraylist_clear (lines);

    for (i = 0; test_lines_2[i]; i++)
    {
        arraylist_add (lines, strdup (test_lines_2[i]));
    }

    messages = logger_backlog_group_messages (lines);
    CHECK(messages);
    LONGS_EQUAL(4, arraylist_size (messages));
    STRCMP_EQUAL("end of line",
                 (const char *)arraylist_get (messages, 0));
    STRCMP_EQUAL("2023-06-04 21:15:34.123456Z\t\tFirst line\n"
                 "of multiline message\n"
                 "\n"
                 "end of message",
                 (const char *)arraylist_get (messages, 1));
    STRCMP_EQUAL("2023-06-04 21:15:37.123456Z\t\tTwo lines with empty line\n",
                 (const char *)arraylist_get (messages, 2));
    STRCMP_EQUAL("2023-06-04 21:15:40.123456Z\t\tMessage on one line",
                 (const char *)arraylist_get (messages, 3));
    arraylist_free (messages);

    arraylist_clear (lines);

    /* Same messages as test_lines_2, with next lines indented by two tabs */
    for (i = 0; test_lines_3[i]; i++)
    {
        arraylist_add (lines, strdup (test_lines_3[i]));
    }

    messages = logger_backlog_group_messages (lines);
    CHECK(messages);
    LONGS_EQUAL(4, arraylist_size (messages));
    STRCMP_EQUAL("end of line",
                 (const char *)arraylist_get (messages, 0));
    STRCMP_EQUAL("2023-06-04 21:15:34.123456Z\t\tFirst line\n"
                 "of multiline message\n"
                 "\n"
                 "end of message",
                 (const char *)arraylist_get (messages, 1));
    STRCMP_EQUAL("2023-06-04 21:15:37.123456Z\t\tTwo lines with empty line\n",
                 (const char *)arraylist_get (messages, 2));
    STRCMP_EQUAL("2023-06-04 21:15:40.123456Z\t\tMessage on one line",
                 (const char *)arraylist_get (messages, 3));
    arraylist_free (messages);

    arraylist_clear (lines);

    /* Next lines looking like a message: not a message if indented */
    for (i = 0; test_lines_4[i]; i++)
    {
        arraylist_add (lines, strdup (test_lines_4[i]));
    }

    messages = logger_backlog_group_messages (lines);
    CHECK(messages);
    LONGS_EQUAL(2, arraylist_size (messages));
    STRCMP_EQUAL("2023-06-04 21:15:34.123456Z\tnick\tline 1\n"
                 "2023-06-04 21:15:35.123456Z\tfake\tmessage\n"
                 "\tline 3 with tab",
                 (const char *)arraylist_get (messages, 0));
    STRCMP_EQUAL("2023-06-04 21:15:40.123456Z\tnick\tMessage on one line",
                 (const char *)arraylist_get (messages, 1));
    arraylist_free (messages);

    arraylist_free (lines);
}

/*
 * Test functions:
 *   logger_backlog_file
 */

TEST(LoggerBacklog, File)
{
    /* TODO: write tests */
}

/*
 * Signal callback: close the buffer where a line is added ("pointer").
 */

int
test_logger_backlog_close_buffer_cb (const void *pointer, void *data,
                                     const char *signal, const char *type_data,
                                     void *signal_data)
{
    struct t_gui_line *ptr_line;

    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    ptr_line = (struct t_gui_line *)signal_data;
    if (ptr_line->data->buffer == (struct t_gui_buffer *)pointer)
        gui_buffer_close (ptr_line->data->buffer);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   logger_backlog_signal_cb
 */

TEST(LoggerBacklog, SignalCb)
{
    struct t_gui_buffer *buffer;
    struct t_logger_buffer *ptr_logger_buffer;
    struct t_hook *hook;

    buffer = gui_buffer_new_user ("test_backlog", GUI_BUFFER_TYPE_DEFAULT);
    CHECK(buffer);
    gui_chat_printf (buffer, "test 1");
    gui_chat_printf (buffer, "test 2");
    logger_buffer_flush ();
    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    CHECK(ptr_logger_buffer);
    CHECK(ptr_logger_buffer->log_filename);
    gui_buffer_clear (buffer);

    /* Display backlog: logging is still enabled after. */
    (void) hook_signal_send ("logger_backlog",
                             WEECHAT_HOOK_SIGNAL_POINTER, buffer);
    CHECK(buffer->own_lines->lines_count >= 3);
    LONGS_EQUAL(1, ptr_logger_buffer->log_enabled);

    /* Buffer closed by a callback when the backlog is displayed. */
    hook = hook_signal (NULL, "buffer_line_added",
                        &test_logger_backlog_close_buffer_cb, buffer, NULL);
    CHECK(hook);
    (void) hook_signal_send ("logger_backlog",
                             WEECHAT_HOOK_SIGNAL_POINTER, buffer);
    unhook (hook);
    LONGS_EQUAL(0, gui_buffer_valid (buffer));
    POINTERS_EQUAL(NULL, logger_buffer_search_buffer (buffer));
}
