/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test command functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#ifndef HAVE_CONFIG_H
#define HAVE_CONFIG_H
#endif
#include <limits.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include "src/core/weechat.h"
#include "src/core/core-command.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-debug.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/hook/hook-timer.h"
#include "src/core/core-input.h"
#include "src/core/core-proxy.h"
#include "src/core/core-secure.h"
#include "src/core/core-secure-buffer.h"
#include "src/core/core-secure-config.h"
#include "src/core/core-string.h"
#include "src/core/core-theme.h"
#include "src/core/core-upgrade.h"
#include "src/core/core-url.h"
#include "src/core/core-util.h"
#include "src/gui/gui-bar-item.h"
#include "src/gui/gui-bar-item-custom.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-cursor.h"
#include "src/gui/gui-filter.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-key.h"
#include "src/gui/gui-layout.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-mouse.h"
#include "src/gui/gui-window.h"
#include "src/plugins/plugin.h"
#include "src/plugins/plugin-api.h"

extern int command_repeat_timer_cb (const void *pointer, void *data,
                                    int remaining_calls);
extern int input_data_timer_cb (const void *pointer, void *data,
                                int remaining_calls);
extern struct t_secure_kdf_key secure_kdf_key_saved;
extern struct t_secure_kdf_key secure_kdf_key_last;
extern int gui_color_use_term_colors;
extern int gui_color_timer;
extern int gui_color_timer_cb (const void *pointer, void *data,
                               int remaining_calls);
}

extern int gui_key_grab_command;
extern int gui_key_grab_delay;
extern char *test_secure_encrypt_base16 (const char *passphrase,
                                         const char *data);

#define WEE_CMD_BUFFER(__buffer_name, __command)                        \
    command_record (__buffer, __command);

#define WEE_CMD_CORE(__command)                                         \
    LONGS_EQUAL(WEECHAT_RC_OK,                                          \
                command_record ("core.weechat", __command));

#define WEE_CMD_CORE_MIN_ARGS(__command, __error_command)               \
    LONGS_EQUAL(WEECHAT_RC_ERROR,                                       \
                command_record ("core.weechat", __command));            \
    command_check_min_args (__command, __error_command);

#define WEE_CMD_CORE_ERROR_GENERIC(__command)                           \
    LONGS_EQUAL(WEECHAT_RC_ERROR,                                       \
                command_record ("core.weechat", __command));            \
    command_check_error_generic (__command);

#define WEE_CMD_CORE_ERROR_MSG(__command, __error_message)              \
    LONGS_EQUAL(WEECHAT_RC_ERROR,                                       \
                command_record ("core.weechat", __command));            \
    WEE_CHECK_MSG_BUFFER(                                               \
        "core.weechat",                                                 \
        GUI_CHAT_PREFIX_ERROR_DEFAULT,                                  \
        __error_message);

#define WEE_CHECK_MSG_BUFFER(__buffer_name, __prefix, __message)        \
    if (!record_search (__buffer_name, __prefix, __message, NULL))      \
    {                                                                   \
        char **msg = command_build_error (__buffer_name, __prefix,      \
                                          __message);                   \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define WEE_CHECK_MSG_CORE(__prefix, __message)                         \
    WEE_CHECK_MSG_BUFFER("core.weechat", __prefix, __message);

#define WEE_CHECK_MSG_REGEX_BUFFER(__buffer_name, __regex)              \
    if (!record_search_msg_regex (__buffer_name, __regex))              \
    {                                                                   \
        char **msg = command_build_error (__buffer_name, NULL,          \
                                          __regex);                     \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define WEE_CHECK_MSG_REGEX_CORE(__regex)                               \
    WEE_CHECK_MSG_REGEX_BUFFER("core.weechat", __regex);


/*
 * Names of filters deleted by the callback of a signal (only once), and
 * string to search in message of line added (signal "buffer_line_added").
 */
const char *test_command_filter_to_delete = NULL;
const char *test_command_filter_to_delete2 = NULL;
const char *test_command_filter_line_match = NULL;

/*
 * Callback for signal "buffer_lines_hidden": delete the filters
 * test_command_filter_to_delete and test_command_filter_to_delete2 (if set).
 */

int
test_command_filter_delete_cb (const void *pointer, void *data,
                               const char *signal, const char *type_data,
                               void *signal_data)
{
    const char *name;

    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    if (test_command_filter_to_delete)
    {
        name = test_command_filter_to_delete;
        test_command_filter_to_delete = NULL;
        gui_filter_free (gui_filter_search_by_name (name));
        if (test_command_filter_to_delete2)
        {
            name = test_command_filter_to_delete2;
            test_command_filter_to_delete2 = NULL;
            gui_filter_free (gui_filter_search_by_name (name));
        }
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "buffer_line_added": delete the filter
 * test_command_filter_to_delete (if set) when the message of the line added
 * contains test_command_filter_line_match.
 */

int
test_command_filter_line_added_cb (const void *pointer, void *data,
                                   const char *signal, const char *type_data,
                                   void *signal_data)
{
    struct t_gui_line *ptr_line;

    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    ptr_line = (struct t_gui_line *)signal_data;
    if (test_command_filter_to_delete
        && test_command_filter_line_match
        && ptr_line && ptr_line->data && ptr_line->data->message
        && strstr (ptr_line->data->message, test_command_filter_line_match))
    {
        test_command_filter_delete_cb (NULL, NULL, NULL, NULL, NULL);
    }

    return WEECHAT_RC_OK;
}

TEST_GROUP(CoreCommand)
{
    int command_record (const char *buffer_name, const char *command)
    {
        struct t_gui_buffer *buffer;
        int rc;

        buffer = gui_buffer_search_by_full_name (buffer_name);
        if (!buffer)
        {
            FAIL("Buffer not found");
        }
        record_start ();
        rc = input_data (buffer, command, NULL, 0, 0);
        record_stop ();
        return rc;
    }

    char **command_build_error (const char *buffer_name, const char *prefix,
                                const char *message)
    {
        char **msg;

        msg = string_dyn_alloc (1024);
        string_dyn_concat (msg, "Message not displayed on buffer ", -1);
        string_dyn_concat (msg, buffer_name, -1);
        string_dyn_concat (msg, ": ", -1);
        if (prefix)
        {
            string_dyn_concat (msg, "prefix=\"", -1);
            string_dyn_concat (msg, prefix, -1);
            string_dyn_concat (msg, "\", ", -1);
        }
        string_dyn_concat (msg, "message=\"", -1);
        string_dyn_concat (msg, message, -1);
        string_dyn_concat (msg, "\"\n", -1);
        string_dyn_concat (msg, "All messages displayed:\n", -1);
        return msg;
    }

    void command_check_min_args (const char *command, const char *error_command)
    {
        char *pos, *command_name, error[1024];

        command_name = strdup (command + 1);
        pos = strchr (command_name, ' ');
        if (pos)
            pos[0] = '\0';
        snprintf (error, sizeof (error),
                  "Too few arguments for command \"%s\" (help on command: /help %s)",
                  error_command,
                  command_name);
        free (command_name);
        WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT, error);
    }

    void command_check_error_generic (const char *command)
    {
        char *pos, *command_name, error[1024];

        command_name = strdup (command + 1);
        pos = strchr (command_name, ' ');
        if (pos)
            pos[0] = '\0';
        snprintf (error, sizeof (error),
                  "Error with command \"%s\" (help on command: /help %s)",
                  command,
                  command_name);
        free (command_name);
        WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT, error);
    }
};

/*
 * Test functions:
 *   command_allbuf
 */

TEST(CoreCommand, Allbuf)
{
    WEE_CMD_CORE_MIN_ARGS("/allbuf", "/allbuf");

    WEE_CMD_CORE("/allbuf /print test allbuf");
    WEE_CHECK_MSG_CORE("", "test allbuf");
}

/*
 * Test functions:
 *   command_away
 */

TEST(CoreCommand, Away)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   command_bar
 */

TEST(CoreCommand, Bar)
{
    WEE_CMD_CORE_ERROR_GENERIC("/bar xxx");

    /* /bar, /bar list, /bar listfull, /bar listitems */
    WEE_CMD_CORE("/bar");
    WEE_CHECK_MSG_CORE("", "List of bars:");
    WEE_CMD_CORE("/bar list");
    WEE_CHECK_MSG_CORE("", "List of bars:");
    WEE_CMD_CORE("/bar listfull");
    WEE_CHECK_MSG_CORE("", "List of bars:");
    WEE_CMD_CORE("/bar listitems");
    WEE_CHECK_MSG_CORE("", "List of bar items:");

    /* /bar add, /bar del */
    WEE_CMD_CORE_MIN_ARGS("/bar add", "/bar add");
    WEE_CMD_CORE_MIN_ARGS("/bar del", "/bar del");
    WEE_CMD_CORE_MIN_ARGS("/bar add test", "/bar add");
    WEE_CMD_CORE_MIN_ARGS("/bar add test root", "/bar add");
    WEE_CMD_CORE_MIN_ARGS("/bar add test root top", "/bar add");
    WEE_CMD_CORE_MIN_ARGS("/bar add test root top 1", "/bar add");
    WEE_CMD_CORE_MIN_ARGS("/bar add test root top 1 0", "/bar add");
    WEE_CMD_CORE_ERROR_MSG("/bar add test type1 top 1 0 item1",
                           "Invalid type \"type1\" for bar \"test\"");
    WEE_CMD_CORE_ERROR_MSG("/bar add test root top_top 1 0 item1",
                           "Invalid position \"top_top\" for bar \"test\"");
    WEE_CMD_CORE_ERROR_MSG("/bar add test root top size1 0 item1",
                           "Invalid size \"size1\" for bar \"test\"");
    WEE_CMD_CORE("/bar add test root top 1 0 item1");
    WEE_CHECK_MSG_CORE("", "Bar \"test\" created");
    WEE_CMD_CORE_ERROR_MSG("/bar add test root top 1 0 item1",
                           "Bar \"test\" already exists");
    WEE_CMD_CORE("/bar addreplace test root top 1 0 item2");
    WEE_CHECK_MSG_CORE("", "Bar \"test\" updated");
    WEE_CMD_CORE("/bar addreplace test root,1 top 1 0 item3");
    WEE_CHECK_MSG_CORE("", "Bar \"test\" updated");
    WEE_CMD_CORE("/bar del test");
    WEE_CHECK_MSG_CORE("", "Bar \"test\" deleted");

    /* /bar default */
    WEE_CMD_CORE("/bar default");
    WEE_CMD_CORE("/bar default input title status nicklist");

    /* /bar rename */
    WEE_CMD_CORE_MIN_ARGS("/bar rename", "/bar rename");
    WEE_CMD_CORE_MIN_ARGS("/bar rename status", "/bar rename");
    WEE_CMD_CORE_ERROR_MSG("/bar rename xxx test", "Bar \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/bar rename status nicklist",
                           "Bar \"nicklist\" already exists for \"bar rename\" command");
    WEE_CMD_CORE("/bar rename status status2");
    WEE_CMD_CORE("/bar rename status2 status");

    /* /bar set */
    WEE_CMD_CORE_MIN_ARGS("/bar set", "/bar set");
    WEE_CMD_CORE_MIN_ARGS("/bar set status", "/bar set");
    WEE_CMD_CORE_MIN_ARGS("/bar set status position", "/bar set");
    WEE_CMD_CORE_ERROR_MSG("/bar set xxx position top", "Bar \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/bar set status xxx top",
                           "Unable to set option \"xxx\" for bar \"status\"");
    WEE_CMD_CORE("/bar set status position top");
    WEE_CMD_CORE("/bar set status position bottom");

    /* /bar hide, /bar show, /bar toggle */
    WEE_CMD_CORE_MIN_ARGS("/bar hide", "/bar hide");
    WEE_CMD_CORE_MIN_ARGS("/bar show", "/bar show");
    WEE_CMD_CORE_MIN_ARGS("/bar toggle", "/bar toggle");
    WEE_CMD_CORE_ERROR_MSG("/bar hide xxx", "Bar \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/bar show xxx", "Bar \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/bar toggle xxx", "Bar \"xxx\" not found");
    WEE_CMD_CORE("/bar toggle status");
    WEE_CMD_CORE("/bar toggle status");
    WEE_CMD_CORE("/bar hide status");
    WEE_CMD_CORE("/bar hide status");
    WEE_CMD_CORE("/bar show status");
    WEE_CMD_CORE("/bar show status");

    /* /bar scroll */
    WEE_CMD_CORE_MIN_ARGS("/bar scroll", "/bar scroll");
    WEE_CMD_CORE_MIN_ARGS("/bar scroll status", "/bar scroll");
    WEE_CMD_CORE_MIN_ARGS("/bar scroll status *", "/bar scroll");
    WEE_CMD_CORE_ERROR_MSG("/bar scroll xxx * +10", "Bar \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/bar scroll status 999999 +10", "Window not found for \"bar\" command");
    WEE_CMD_CORE_ERROR_MSG("/bar scroll status * +xxx", "Unable to scroll bar \"status\"");
    WEE_CMD_CORE("/bar scroll status * +10");
    WEE_CMD_CORE("/bar scroll status * -10");
    WEE_CMD_CORE("/bar scroll status 1 +10");
    WEE_CMD_CORE("/bar scroll status 1 -10");
}

/*
 * Test functions:
 *   command_buffer
 */

TEST(CoreCommand, Buffer)
{
    struct t_gui_buffer *ptr_buffer;
    char command[1024], string[1024];

    WEE_CMD_CORE_ERROR_GENERIC("/buffer xxx");

    /* /buffer, /buffer list */
    WEE_CMD_CORE("/buffer");
    WEE_CHECK_MSG_CORE("", "Buffers list:");
    WEE_CMD_CORE("/buffer list");
    WEE_CHECK_MSG_CORE("", "Buffers list:");

    /* /buffer add, /buffer close */
    WEE_CMD_CORE_MIN_ARGS("/buffer add", "/buffer add");
    WEE_CMD_CORE_ERROR_MSG("/buffer add weechat",
                           "Buffer name \"weechat\" is reserved for WeeChat");
    WEE_CMD_CORE_ERROR_GENERIC("/buffer close 1a-b");
    WEE_CMD_CORE_ERROR_GENERIC("/buffer close 2-b");
    WEE_CMD_CORE_ERROR_GENERIC("/buffer close 1a-5");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer close core.test");
    WEE_CMD_CORE("/buffer add -free -switch test");
    WEE_CMD_CORE("/buffer close");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer close 2");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer close 2-50");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer close core.test");
    WEE_CMD_CORE("/buffer close xxx");

    /* /buffer clear */
    WEE_CMD_CORE("/buffer clear");
    WEE_CMD_CORE("/buffer clear -all");
    WEE_CMD_CORE("/buffer clear -merged");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer clear core.test");
    WEE_CMD_CORE("/buffer close core.test");
    WEE_CMD_CORE_MIN_ARGS("/buffer clear -older", "/buffer clear -older");
    WEE_CMD_CORE_ERROR_GENERIC("/buffer clear -older xxx");
    WEE_CMD_CORE_ERROR_GENERIC("/buffer clear -older 1y");
    WEE_CMD_CORE("/buffer clear -older 1d");
    WEE_CMD_CORE("/buffer clear -older 1h -all");
    WEE_CMD_CORE("/buffer clear -older 15m -merged");
    WEE_CMD_CORE("/buffer add test");
    ptr_buffer = gui_buffer_search_by_full_name ("core.test");
    CHECK(ptr_buffer);
    gui_chat_printf_datetime_tags (ptr_buffer, time (NULL) - 7200, 0,
                                   NULL, "line 1");
    gui_chat_printf_datetime_tags (ptr_buffer, time (NULL) - 1800, 0,
                                   NULL, "line 2");
    gui_chat_printf_datetime_tags (ptr_buffer, time (NULL) - 10, 0,
                                   NULL, "line 3");
    LONGS_EQUAL(3, ptr_buffer->own_lines->lines_count);
    WEE_CMD_CORE("/buffer clear -older 1d core.test");
    LONGS_EQUAL(3, ptr_buffer->own_lines->lines_count);
    WEE_CMD_CORE("/buffer clear -older 1h core.test");
    LONGS_EQUAL(2, ptr_buffer->own_lines->lines_count);
    WEE_CMD_CORE("/buffer clear -older 1m core.test");
    LONGS_EQUAL(1, ptr_buffer->own_lines->lines_count);
    STRNCMP_EQUAL("line 3",
                  ptr_buffer->own_lines->first_line->data->message, 6);
    WEE_CMD_CORE("/buffer clear -older 0 core.test");
    LONGS_EQUAL(0, ptr_buffer->own_lines->lines_count);
    WEE_CMD_CORE("/buffer close core.test");

    /* /buffer move */
    WEE_CMD_CORE_MIN_ARGS("/buffer move", "/buffer move");
    WEE_CMD_CORE_ERROR_MSG("/buffer move xxx", "Invalid buffer number: \"xxx\"");
    snprintf (command, sizeof (command), "/buffer move +%d", INT_MAX - 1);
    snprintf (string, sizeof (string), "Invalid buffer number: \"+%d\"", INT_MAX - 1);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move -%d", INT_MAX - 1);
    snprintf (string, sizeof (string), "Invalid buffer number: \"-%d\"", INT_MAX - 1);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move +%d", INT_MAX);
    snprintf (string, sizeof (string), "Invalid buffer number: \"+%d\"", INT_MAX);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move -%d", INT_MAX);
    snprintf (string, sizeof (string), "Invalid buffer number: \"-%d\"", INT_MAX);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move +%ld", ((long)INT_MAX) + 1);
    snprintf (string, sizeof (string), "Invalid buffer number: \"+%ld\"", ((long)INT_MAX) + 1);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move -%ld", ((long)INT_MAX) + 1);
    snprintf (string, sizeof (string), "Invalid buffer number: \"-%ld\"", ((long)INT_MAX) + 1);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move +%d", GUI_BUFFER_NUMBER_MAX - 1);
    WEE_CMD_CORE(command);
    snprintf (command, sizeof (command), "/buffer move -%d", GUI_BUFFER_NUMBER_MAX - 1);
    snprintf (string, sizeof (string),
              "Buffer number %d is out of range (it must be between 1 and %d)",
              gui_buffers->number - (GUI_BUFFER_NUMBER_MAX - 1),
              GUI_BUFFER_NUMBER_MAX);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move +%d", GUI_BUFFER_NUMBER_MAX);
    snprintf (string, sizeof (string),
              "Buffer number %d is out of range (it must be between 1 and %d)",
              gui_buffers->number + GUI_BUFFER_NUMBER_MAX,
              GUI_BUFFER_NUMBER_MAX);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move -%d", GUI_BUFFER_NUMBER_MAX);
    snprintf (string, sizeof (string),
              "Buffer number %d is out of range (it must be between 1 and %d)",
              gui_buffers->number - GUI_BUFFER_NUMBER_MAX,
              GUI_BUFFER_NUMBER_MAX);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move +%d", GUI_BUFFER_NUMBER_MAX + 1);
    snprintf (string, sizeof (string),
              "Invalid buffer number: \"+%d\"", GUI_BUFFER_NUMBER_MAX + 1);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    snprintf (command, sizeof (command), "/buffer move -%d", GUI_BUFFER_NUMBER_MAX + 1);
    snprintf (string, sizeof (string),
              "Invalid buffer number: \"-%d\"", GUI_BUFFER_NUMBER_MAX + 1);
    WEE_CMD_CORE_ERROR_MSG(command, string);
    WEE_CMD_CORE("/buffer move -");
    WEE_CMD_CORE("/buffer move +");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer move +1");
    WEE_CMD_CORE("/buffer move -1");
    WEE_CMD_CORE("/buffer close core.test");

    /* /buffer swap */
    WEE_CMD_CORE_MIN_ARGS("/buffer swap", "/buffer swap");
    WEE_CMD_CORE_ERROR_MSG("/buffer swap xxx", "Buffer \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/buffer swap core.weechat xxx", "Buffer \"xxx\" not found");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer swap core.test");
    WEE_CMD_CORE("/buffer core.test");
    WEE_CMD_CORE("/buffer swap core.test");
    WEE_CMD_CORE("/buffer swap core.weechat core.test");
    WEE_CMD_CORE("/buffer close core.test");

    /* /buffer cycle */
    WEE_CMD_CORE_MIN_ARGS("/buffer cycle", "/buffer cycle");
    WEE_CMD_CORE("/buffer cycle xxx");
    WEE_CMD_CORE("/buffer cycle core.weechat");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer cycle core.test");
    WEE_CMD_CORE("/buffer cycle core.weechat core.test");
    WEE_CMD_CORE("/buffer cycle core.weechat core.test");
    WEE_CMD_CORE("/buffer cycle 1 2");
    WEE_CMD_CORE("/buffer cycle 1 2");
    WEE_CMD_CORE("/buffer close core.test");

    /* /buffer merge, /buffer unmerge */
    WEE_CMD_CORE_MIN_ARGS("/buffer merge", "/buffer merge");
    WEE_CMD_CORE_ERROR_MSG("/buffer merge xxx", "Buffer \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/buffer unmerge xxx", "Invalid buffer number: \"xxx\"");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer merge 2");
    WEE_CMD_CORE("/buffer unmerge");
    WEE_CMD_CORE("/buffer core.weechat");
    WEE_CMD_CORE("/buffer merge core.test");
    WEE_CMD_CORE("/buffer unmerge 1");
    WEE_CMD_CORE("/buffer core.weechat");
    WEE_CMD_CORE("/buffer merge core.test");
    WEE_CMD_CORE("/buffer unmerge -all");
    WEE_CMD_CORE("/buffer close core.test");

    /* /buffer hide, /buffer unhide */
    WEE_CMD_CORE("/buffer hide");
    WEE_CMD_CORE("/buffer unhide");
    WEE_CMD_CORE("/buffer hide -all");
    WEE_CMD_CORE("/buffer unhide -all");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer hide core.weechat 2");
    WEE_CMD_CORE("/buffer unhide 1 core.test");
    WEE_CMD_CORE("/buffer close core.test");

    /* /buffer switch */
    WEE_CMD_CORE("/buffer switch -previous");
    WEE_CMD_CORE("/buffer switch");

    /* /buffer zoom */
    WEE_CMD_CORE("/buffer zoom");

    /* /buffer renumber */
    WEE_CMD_CORE_ERROR_MSG(
        "/buffer renumber",
        "Renumbering is allowed only if option weechat.look.buffer_auto_renumber is off");
    WEE_CMD_CORE("/set weechat.look.buffer_auto_renumber off");
    WEE_CMD_CORE_ERROR_MSG("/buffer renumber xxx 2 5", "Invalid buffer number: \"xxx\"");
    WEE_CMD_CORE_ERROR_MSG("/buffer renumber 1 xxx 5", "Invalid buffer number: \"xxx\"");
    WEE_CMD_CORE_ERROR_MSG("/buffer renumber 1 2 xxx", "Invalid buffer number: \"xxx\"");
    snprintf (string, sizeof (string),
              "Buffer number -1 is out of range (it must be between 1 and %d)",
              GUI_BUFFER_NUMBER_MAX);
    WEE_CMD_CORE_ERROR_MSG("/buffer renumber 1 2 -1", string);
    WEE_CMD_CORE("/buffer renumber");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer add test2");
    WEE_CMD_CORE("/buffer renumber 1 2 5");
    WEE_CMD_CORE("/buffer close core.test core.test2");
    WEE_CMD_CORE("/reset weechat.look.buffer_auto_renumber");

    /* /buffer notify */
    WEE_CMD_CORE("/buffer notify");
    WEE_CHECK_MSG_CORE("", "Notify for \"core.weechat\": \"all\"");
    WEE_CMD_CORE_ERROR_MSG("/buffer notify xxx", "Unable to set notify level \"xxx\"");

    /* /buffer listvar */
    WEE_CMD_CORE("/buffer listvar");
    WEE_CHECK_MSG_CORE("", "Local variables for buffer \"core.weechat\":");
    WEE_CMD_CORE("/buffer localvar");
    WEE_CHECK_MSG_CORE("", "Local variables for buffer \"core.weechat\":");
    WEE_CMD_CORE_ERROR_MSG("/buffer listvar xxx", "Buffer \"xxx\" not found");

    /* /buffer setvar, /buffer delvar */
    WEE_CMD_CORE_MIN_ARGS("/buffer setvar", "/buffer setvar");
    WEE_CMD_CORE_MIN_ARGS("/buffer delvar", "/buffer delvar");
    WEE_CMD_CORE("/buffer setvar test");
    WEE_CMD_CORE("/buffer listvar core.weechat");
    WEE_CHECK_MSG_CORE("", "  test: \"\"");
    WEE_CMD_CORE("/buffer setvar test value");
    WEE_CMD_CORE("/buffer listvar core.weechat");
    WEE_CHECK_MSG_CORE("", "  test: \"value\"");
    WEE_CMD_CORE("/buffer setvar test \"value2\"");
    WEE_CMD_CORE("/buffer listvar core.weechat");
    WEE_CHECK_MSG_CORE("", "  test: \"value2\"");
    WEE_CMD_CORE("/buffer delvar test");

    /* /buffer set, /buffer setauto, /buffer get */
    WEE_CMD_CORE_MIN_ARGS("/buffer set", "/buffer set");
    WEE_CMD_CORE_MIN_ARGS("/buffer setauto", "/buffer setauto");
    WEE_CMD_CORE_MIN_ARGS("/buffer get", "/buffer get");
    WEE_CMD_CORE("/buffer set input");
    WEE_CMD_CORE("/buffer setauto input");
    WEE_CMD_CORE("/buffer set input test");
    WEE_CMD_CORE("/buffer get input");
    WEE_CHECK_MSG_CORE("", "core.weechat: (str) input = test");
    WEE_CMD_CORE("/buffer set input");
    WEE_CMD_CORE("/buffer get localvar_plugin");
    WEE_CHECK_MSG_CORE("", "core.weechat: (str) localvar_plugin = core");
    WEE_CMD_CORE("/buffer setauto short_name weechat2");
    WEE_CMD_CORE("/buffer get short_name");
    WEE_CHECK_MSG_CORE("", "core.weechat: (str) short_name = weechat2");
    WEE_CMD_CORE("/buffer setauto short_name weechat");
    WEE_CMD_CORE("/buffer get plugin");
    snprintf (string, sizeof (string), "core.weechat: (ptr) plugin = %p", (void *)NULL);
    WEE_CHECK_MSG_CORE("", string);

    /* /buffer jump */
    WEE_CMD_CORE_MIN_ARGS("/buffer jump", "/buffer jump");
    WEE_CMD_CORE_ERROR_GENERIC("/buffer jump xxx");
    WEE_CMD_CORE("/buffer jump smart");
    WEE_CMD_CORE("/buffer jump last_displayed");
    WEE_CMD_CORE("/buffer jump prev_visited");
    WEE_CMD_CORE("/buffer jump next_visited");

    /* relative jump */
    WEE_CMD_CORE("/buffer -");
    WEE_CMD_CORE("/buffer +");
    WEE_CMD_CORE("/buffer -10");
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer hide test");
    WEE_CMD_CORE("/buffer add test2");
    WEE_CMD_CORE("/buffer +1");
    WEE_CMD_CORE("/buffer -1");
    WEE_CMD_CORE("/buffer close core.test core.test2");

    /* smart jump */
    WEE_CMD_CORE_ERROR_MSG("/buffer *xxx", "Invalid buffer number: \"xxx\"");
    WEE_CMD_CORE_ERROR_GENERIC("/buffer *");
    WEE_CMD_CORE("/buffer *2");

    /* jump by id, number or name */
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/buffer 2");
    WEE_CMD_CORE("/buffer 1");
    WEE_CMD_CORE("/buffer core.test");
    WEE_CMD_CORE("/buffer core.weechat");
    snprintf (command, sizeof (command), "/buffer %lld", gui_buffers->id);
    WEE_CMD_CORE(command);
    WEE_CMD_CORE("/buffer close core.test");
}

/*
 * Test functions:
 *   command_color
 */

TEST(CoreCommand, Color)
{
    char string[1024];

    WEE_CMD_CORE_ERROR_GENERIC("/color xxx");

    /* /color */
    WEE_CMD_CORE("/color");
    WEE_CMD_CORE("/buffer close core.color");
    WEE_CMD_CORE("/buffer add -switch test");

    /* /color -o */
    WEE_CMD_CORE("/color -o");

    /* /color alias, /color unalias */
    WEE_CMD_CORE_MIN_ARGS("/color alias", "/color alias");
    WEE_CMD_CORE_MIN_ARGS("/color alias 214", "/color alias");
    WEE_CMD_CORE_MIN_ARGS("/color unalias", "/color unalias");
    WEE_CMD_CORE("/color alias 214 orange");
    WEE_CMD_CORE("/color unalias 214");
    snprintf (string, sizeof (string),
              "Invalid color number \"-2\" (must be between 0 and %d)",
              gui_color_get_term_colors ());
    WEE_CMD_CORE_ERROR_MSG("/color alias -2 red", string);
    WEE_CMD_CORE_ERROR_MSG("/color unalias -2", string);
    snprintf (string, sizeof (string),
              "Invalid color number \"9999999\" (must be between 0 and %d)",
              gui_color_get_term_colors ());
    WEE_CMD_CORE_ERROR_MSG("/color alias 9999999 red", string);
    WEE_CMD_CORE_ERROR_MSG("/color unalias 9999999", string);
    snprintf (string, sizeof (string),
              "Invalid color number \"xxx\" (must be between 0 and %d)",
              gui_color_get_term_colors ());
    WEE_CMD_CORE_ERROR_MSG("/color alias xxx red", string);
    WEE_CMD_CORE_ERROR_MSG("/color unalias xxx", string);
    WEE_CMD_CORE_ERROR_MSG("/color unalias 214",
                           "Color \"214\" is not defined in palette");
    WEE_CMD_CORE("/color alias 214 orange 255/175/0");
    WEE_CMD_CORE("/color unalias 214");

    /* /color reset */
    WEE_CMD_CORE("/color reset");

    /* /color switch */
    WEE_CMD_CORE("/color");
    WEE_CMD_CORE("/color switch");
    LONGS_EQUAL(1, gui_color_use_term_colors);
    /* A switch during the display of terminal colors adds time. */
    WEE_CMD_CORE("/color switch");
    LONGS_EQUAL(1, gui_color_use_term_colors);
    /* Terminal colors are kept while the color buffer is displayed. */
    gui_color_timer_cb (NULL, NULL, 0);
    LONGS_EQUAL(1, gui_color_use_term_colors);
    /* Back to WeeChat colors when the color buffer is closed. */
    WEE_CMD_CORE("/buffer close core.color");
    gui_color_timer_cb (NULL, NULL, 0);
    LONGS_EQUAL(0, gui_color_use_term_colors);

    /* /color term2rgb */
    WEE_CMD_CORE_MIN_ARGS("/color term2rgb", "/color term2rgb");
    WEE_CMD_CORE_ERROR_GENERIC("/color term2rgb xxx");
    WEE_CMD_CORE("/color term2rgb 214");
    WEE_CHECK_MSG_CORE("", "214 -> #ffaf00");

    /* /color rgb2term */
    WEE_CMD_CORE_MIN_ARGS("/color rgb2term", "/color rgb2term");
    WEE_CMD_CORE_ERROR_GENERIC("/color rgb2term xxx");
    WEE_CMD_CORE_ERROR_GENERIC("/color rgb2term fffffff");
    WEE_CMD_CORE_ERROR_GENERIC("/color rgb2term ffaf00 1000");
    WEE_CMD_CORE("/color rgb2term ffaf00");
    WEE_CHECK_MSG_CORE("", "#ffaf00 -> 214");
    WEE_CMD_CORE("/color rgb2term #ffaf00");
    WEE_CHECK_MSG_CORE("", "#ffaf00 -> 214");
    WEE_CMD_CORE("/color rgb2term #ffaf00 100");
    WEE_CHECK_MSG_CORE("", "#ffaf00 -> 11");
}

/*
 * Test functions:
 *   command_command
 */

TEST(CoreCommand, Command)
{
    WEE_CMD_CORE_MIN_ARGS("/command", "/command");
    WEE_CMD_CORE_MIN_ARGS("/command *", "/command");

    /* /command -s */
    WEE_CMD_CORE("/command -s /print test1;/print test2");
    WEE_CHECK_MSG_CORE("", "test1");
    WEE_CHECK_MSG_CORE("", "test2");

    /* /command -buffer */
    WEE_CMD_CORE_ERROR_MSG("/command -buffer xxx * /print test",
                           "Buffer \"xxx\" not found");

    /* /command <extension> <command> */
    WEE_CMD_CORE_ERROR_MSG("/command xxx /print test", "Plugin \"xxx\" not found");
    WEE_CMD_CORE("/command * /print test");
    WEE_CHECK_MSG_CORE("", "test");
    WEE_CMD_CORE("/command * print test");
    WEE_CHECK_MSG_CORE("", "test");
}

/*
 * Test functions:
 *   command_cursor
 */

TEST(CoreCommand, Cursor)
{
    WEE_CMD_CORE_ERROR_GENERIC("/cursor xxx");

    WEE_CMD_CORE("/window bare");
    WEE_CMD_CORE("/cursor");
    WEE_CMD_CORE("/window bare");
    WEE_CMD_CORE("/cursor");
    WEE_CMD_CORE("/cursor");

    /* /cursor go, /cursor stop */
    WEE_CMD_CORE_MIN_ARGS("/cursor go", "/cursor go");
    WEE_CMD_CORE_ERROR_GENERIC("/cursor go x,y");
    WEE_CMD_CORE_ERROR_GENERIC("/cursor go xxx");
    WEE_CMD_CORE("/cursor go 0,0");
    WEE_CMD_CORE("/cursor stop");
    WEE_CMD_CORE("/cursor go chat");
    WEE_CMD_CORE("/cursor stop");
    WEE_CMD_CORE("/cursor go chat bottom_left");
    WEE_CMD_CORE("/cursor stop");
    WEE_CMD_CORE_ERROR_GENERIC("/cursor go chat xxx");

    /* /cursor move, /cursor stop */
    WEE_CMD_CORE_MIN_ARGS("/cursor move", "/cursor move");
    WEE_CMD_CORE_ERROR_GENERIC("/cursor move xxx");
    WEE_CMD_CORE("/cursor move up");
    WEE_CMD_CORE("/cursor move down");
    WEE_CMD_CORE("/cursor move left");
    WEE_CMD_CORE("/cursor move right");
    WEE_CMD_CORE("/cursor move top_left");
    WEE_CMD_CORE("/cursor move top_right");
    WEE_CMD_CORE("/cursor move bottom_left");
    WEE_CMD_CORE("/cursor move bottom_right");
    WEE_CMD_CORE("/cursor move edge_top");
    WEE_CMD_CORE("/cursor move edge_bottom");
    WEE_CMD_CORE("/cursor move edge_left");
    WEE_CMD_CORE("/cursor move edge_right");
    WEE_CMD_CORE("/cursor move area_up");
    WEE_CMD_CORE("/cursor move area_down");
    WEE_CMD_CORE("/cursor move area_left");
    WEE_CMD_CORE("/cursor move area_right");
    WEE_CMD_CORE("/cursor stop");
}

/*
 * Test functions:
 *   command_debug
 */

TEST(CoreCommand, Debug)
{
    const char *command_debug_unicode =
        "/debug unicode "
        "\u00E9"  /* é */
        "\u26C4"  /* ⛄ (snowman without snow) */
        "";

    WEE_CMD_CORE_ERROR_GENERIC("/debug xxx");

    /* /debug, /debug list */
    WEE_CMD_CORE("/debug set core 1");
    WEE_CMD_CORE("/debug");
    WEE_CHECK_MSG_CORE("", "Debug:");
    WEE_CMD_CORE("/debug list");
    WEE_CHECK_MSG_CORE("", "Debug:");
    WEE_CMD_CORE("/debug set core 0");

    /* /debug buffer */
    WEE_CMD_CORE("/debug buffer");
    WEE_CHECK_MSG_CORE("", "Raw content of buffers has been written in log file");

    /* /debug callbacks */
    WEE_CMD_CORE_MIN_ARGS("/debug callbacks", "/debug callbacks");
    WEE_CMD_CORE_ERROR_GENERIC("/debug callbacks xxx");
    CHECK(debug_long_callbacks == 0);
    WEE_CMD_CORE("/debug callbacks 957ms");
    CHECK(debug_long_callbacks == 957000);
    WEE_CHECK_MSG_CORE("", "Debug enabled for callbacks (threshold: 0:00:00.957000)");
    WEE_CMD_CORE("/debug callbacks 0");
    CHECK(debug_long_callbacks == 0);
    WEE_CHECK_MSG_CORE("", "Debug disabled for callbacks");

    /* /debug certs */
    WEE_CMD_CORE("/debug certs");
    WEE_CHECK_MSG_REGEX_CORE("certificate.*loaded.*system.*user");

    /* /debug color */
    WEE_CMD_CORE("/debug color");
    WEE_CHECK_MSG_REGEX_CORE("TERM=.*COLORS:.*COLOR_PAIRS:.*");
    WEE_CHECK_MSG_REGEX_CORE("WeeChat colors");

    /* /debug cursor */
    LONGS_EQUAL(0, gui_cursor_debug);
    WEE_CMD_CORE("/debug cursor");
    LONGS_EQUAL(1, gui_cursor_debug);
    WEE_CHECK_MSG_CORE("", "Debug enabled for cursor mode (normal)");
    WEE_CMD_CORE("/debug cursor");
    LONGS_EQUAL(0, gui_cursor_debug);
    WEE_CHECK_MSG_CORE("", "Debug disabled for cursor mode");
    WEE_CMD_CORE("/debug cursor verbose");
    LONGS_EQUAL(2, gui_cursor_debug);
    WEE_CHECK_MSG_CORE("", "Debug enabled for cursor mode (verbose)");
    WEE_CMD_CORE("/debug cursor verbose");
    LONGS_EQUAL(0, gui_cursor_debug);
    WEE_CHECK_MSG_CORE("", "Debug disabled for cursor mode");

    /* /debug dirs */
    WEE_CMD_CORE("/debug dirs");
    WEE_CHECK_MSG_CORE("", "  home:");
    WEE_CHECK_MSG_REGEX_CORE("    config: ");
    WEE_CHECK_MSG_REGEX_CORE("    data: ");
    WEE_CHECK_MSG_REGEX_CORE("    state: ");
    WEE_CHECK_MSG_REGEX_CORE("    cache: ");
    WEE_CHECK_MSG_REGEX_CORE("    runtime: ");
    WEE_CHECK_MSG_REGEX_CORE("  lib: ");
    WEE_CHECK_MSG_REGEX_CORE("  lib \\(extra\\): ");
    WEE_CHECK_MSG_REGEX_CORE("  share: ");
    WEE_CHECK_MSG_REGEX_CORE("  locale: ");

    /* /debug dump */
    WEE_CMD_CORE("/debug dump");
    WEE_CMD_CORE("/debug dump irc");

    /* /debug hdata */
    WEE_CMD_CORE("/debug hdata");
    WEE_CHECK_MSG_REGEX_CORE("[0-9]+ hdata in memory");
    WEE_CMD_CORE("/debug hdata free");

    /* /debug hooks */
    WEE_CMD_CORE("/debug hooks");
    WEE_CHECK_MSG_CORE("", "hooks in memory:");
    WEE_CMD_CORE("/debug hooks irc");
    WEE_CHECK_MSG_REGEX_CORE("hooks \\([0-9]+\\):");
    WEE_CMD_CORE("/debug hooks irc timer");
    WEE_CHECK_MSG_REGEX_CORE("hooks \\([0-9]+\\):");

    /* /debug infolists */
    WEE_CMD_CORE("/debug infolists");
    WEE_CHECK_MSG_REGEX_CORE("[0-9]+ infolists in memory");

    /* /debug key */
    LONGS_EQUAL(0, gui_key_debug);
    WEE_CMD_CORE("/debug key");
    LONGS_EQUAL(1, gui_key_debug);
    gui_key_debug = 0;

    /* /debug libs */
    WEE_CMD_CORE("/debug libs");
    WEE_CHECK_MSG_CORE("", "Libs:");

    /* /debug memory */
    WEE_CMD_CORE("/debug memory");
    WEE_CHECK_MSG_REGEX_CORE("Memory usage");

    /* /debug mouse */
    LONGS_EQUAL(0, gui_mouse_debug);
    WEE_CMD_CORE("/debug mouse");
    LONGS_EQUAL(1, gui_mouse_debug);
    WEE_CHECK_MSG_CORE("", "Debug enabled for mouse (normal)");
    WEE_CMD_CORE("/debug mouse");
    LONGS_EQUAL(0, gui_mouse_debug);
    WEE_CHECK_MSG_CORE("", "Debug disabled for mouse");
    WEE_CMD_CORE("/debug mouse verbose");
    LONGS_EQUAL(2, gui_mouse_debug);
    WEE_CHECK_MSG_CORE("", "Debug enabled for mouse (verbose)");
    WEE_CMD_CORE("/debug mouse");
    LONGS_EQUAL(0, gui_mouse_debug);
    WEE_CHECK_MSG_CORE("", "Debug disabled for mouse");

    /* /debug set */
    LONGS_EQUAL(0, weechat_debug_core);
    WEE_CMD_CORE("/debug set core 1");
    WEE_CHECK_MSG_CORE("", "debug: \"core\" => 1");
    LONGS_EQUAL(1, weechat_debug_core);
    WEE_CMD_CORE("/debug set core 2");
    WEE_CHECK_MSG_CORE("", "debug: \"core\" => 2");
    LONGS_EQUAL(2, weechat_debug_core);
    WEE_CMD_CORE("/debug set core 0");
    WEE_CHECK_MSG_CORE("", "Debug disabled for \"core\"");
    LONGS_EQUAL(0, weechat_debug_core);

    /* /debug tags */
    LONGS_EQUAL(0, gui_chat_display_tags);
    WEE_CMD_CORE("/debug tags");
    LONGS_EQUAL(1, gui_chat_display_tags);
    WEE_CMD_CORE("/debug tags");
    LONGS_EQUAL(0, gui_chat_display_tags);

    /* /debug term */
    WEE_CMD_CORE("/debug term");
    WEE_CHECK_MSG_REGEX_CORE("TERM=.*size:");

    /* /debug time */
    WEE_CMD_CORE_MIN_ARGS("/debug time", "/debug time");
    WEE_CMD_CORE("/debug time /print test");
    WEE_CHECK_MSG_CORE("", "test");

    /* /debug unicode */
    WEE_CMD_CORE_MIN_ARGS("/debug unicode", "/debug unicode");
    WEE_CMD_CORE(command_debug_unicode);
    WEE_CHECK_MSG_CORE("", "  \"\u00E9\u26C4\": 5 / 2, 2 / 3, 3, 3");
    WEE_CHECK_MSG_CORE("", "  \"\u00E9\" (U+00E9, 233, 0xC3 0xA9): 2 / 1, 1 / 1, 1, 1, 1");
    WEE_CHECK_MSG_CORE("", "  \"\u26C4\" (U+26C4, 9924, 0xE2 0x9B 0x84): 3 / 1, 1 / 2, 2, 2, 2");

    /* /debug url */
    LONGS_EQUAL(0, url_debug);
    WEE_CMD_CORE("/debug url");
    LONGS_EQUAL(1, url_debug);
    WEE_CHECK_MSG_CORE("", "Debug hook_url: enabled");
    WEE_CMD_CORE("/debug url");
    LONGS_EQUAL(0, url_debug);
    WEE_CHECK_MSG_CORE("", "Debug hook_url: disabled");

    /* /debug windows */
    WEE_CMD_CORE("/debug windows");
    WEE_CHECK_MSG_CORE("", "Windows tree:");

    /* /debug whitespace */
    LONGS_EQUAL(0, gui_chat_whitespace_mode);
    WEE_CMD_CORE("/debug whitespace");
    LONGS_EQUAL(1, gui_chat_whitespace_mode);
    WEE_CMD_CORE("/debug whitespace");
    LONGS_EQUAL(0, gui_chat_whitespace_mode);
}

/*
 * Test functions:
 *   command_eval
 */

TEST(CoreCommand, Eval)
{
    WEE_CMD_CORE_MIN_ARGS("/eval", "/eval");

    /* /eval */
    WEE_CMD_CORE("/eval /print test");
    WEE_CHECK_MSG_CORE("", "test");

    /* /eval -d */
    WEE_CMD_CORE("/eval -d /print test");
    WEE_CHECK_MSG_REGEX_CORE("eval_expression\\(\"/print test\"\\)");
    WEE_CHECK_MSG_CORE("", "test");

    /* /eval -n */
    WEE_CMD_CORE("/eval -n ${calc:1+1}");
    WEE_CHECK_MSG_CORE("", "== [2]");

    /* /eval -c -n */
    WEE_CMD_CORE("/eval -c -n abc == abc");
    WEE_CHECK_MSG_CORE("", "== [1]");
    WEE_CMD_CORE("/eval -c -n abc != abc");
    WEE_CHECK_MSG_CORE("", "== [0]");

    /* /eval -c -n -d */
    WEE_CMD_CORE("/eval -c -n -d abc == abc");
    WEE_CHECK_MSG_REGEX_CORE("eval_expression\\(\"abc == abc\"\\)");
    WEE_CHECK_MSG_CORE("", "== [1]");

    /* /eval -s */
    WEE_CMD_CORE("/eval -s /print test1;/print test2");
    WEE_CHECK_MSG_CORE("", "test1");
    WEE_CHECK_MSG_CORE("", "test2");

    /* /eval -s -d */
    WEE_CMD_CORE("/eval -s -d /print test1;/print test2");
    WEE_CHECK_MSG_REGEX_CORE("eval_expression\\(\"/print test1\"\\)");
    WEE_CHECK_MSG_REGEX_CORE("eval_expression\\(\"/print test2\"\\)");
    WEE_CHECK_MSG_CORE("", "test1");
    WEE_CHECK_MSG_CORE("", "test2");
}

/*
 * Test functions:
 *   command_filter
 */

TEST(CoreCommand, Filter)
{
    WEE_CMD_CORE_ERROR_GENERIC("/filter xxx");

    /* /filter, /filter list */
    WEE_CMD_CORE("/filter");
    WEE_CHECK_MSG_CORE("", "Message filtering enabled");
    WEE_CHECK_MSG_CORE("", "No message filter defined");
    WEE_CMD_CORE("/filter list");
    WEE_CHECK_MSG_CORE("", "Message filtering enabled");
    WEE_CHECK_MSG_CORE("", "No message filter defined");
    WEE_CMD_CORE("/filter add test core.weechat * regex example");
    WEE_CMD_CORE("/filter list");
    WEE_CHECK_MSG_CORE("", "Message filtering enabled");
    WEE_CHECK_MSG_CORE("", "Message filters:");
    WEE_CHECK_MSG_CORE("", "  test: buffer: core.weechat / tags: * / regex: regex example");
    WEE_CMD_CORE("/filter del test");

    /* /filter enable, /filter disable, /filter toggle */
    WEE_CMD_CORE("/filter disable");
    WEE_CHECK_MSG_CORE("", "Message filtering disabled");
    WEE_CMD_CORE("/filter enable");
    WEE_CHECK_MSG_CORE("", "Message filtering enabled");
    WEE_CMD_CORE("/filter toggle");
    WEE_CHECK_MSG_CORE("", "Message filtering disabled");
    WEE_CMD_CORE("/filter toggle");
    WEE_CHECK_MSG_CORE("", "Message filtering enabled");
    WEE_CMD_CORE("/filter add test core.weechat * regex example");
    WEE_CMD_CORE("/filter disable test");
    WEE_CHECK_MSG_CORE("", "Filter \"test\" disabled");
    WEE_CMD_CORE("/filter enable test");
    WEE_CHECK_MSG_CORE("", "Filter \"test\" enabled");
    WEE_CMD_CORE("/filter toggle test");
    WEE_CHECK_MSG_CORE("", "Filter \"test\" disabled");
    WEE_CMD_CORE("/filter toggle test");
    WEE_CHECK_MSG_CORE("", "Filter \"test\" enabled");
    LONGS_EQUAL(1, gui_buffers->filter);
    WEE_CMD_CORE("/filter disable @");
    LONGS_EQUAL(0, gui_buffers->filter);
    WEE_CMD_CORE("/filter enable @");
    LONGS_EQUAL(1, gui_buffers->filter);
    WEE_CMD_CORE("/filter toggle @");
    LONGS_EQUAL(0, gui_buffers->filter);
    WEE_CMD_CORE("/filter toggle @");
    LONGS_EQUAL(1, gui_buffers->filter);
    WEE_CMD_CORE("/filter del test");

    /* /filter add, /filter addreplace, /filter recreate */
    WEE_CMD_CORE_MIN_ARGS("/filter add", "/filter add");
    WEE_CMD_CORE_MIN_ARGS("/filter add test", "/filter add");
    WEE_CMD_CORE_MIN_ARGS("/filter add test core.weechat", "/filter add");
    WEE_CMD_CORE_MIN_ARGS("/filter add test core.weechat *", "/filter add");
    WEE_CMD_CORE_ERROR_MSG("/filter add test core.weechat * *",
                           "You must specify at least tags or regex for filter");
    WEE_CMD_CORE("/filter add test core.weechat * regex example");
    WEE_CHECK_MSG_CORE("", "Filter \"test\" added:");
    WEE_CHECK_MSG_CORE("", "  test: buffer: core.weechat / tags: * / regex: regex example");
    WEE_CMD_CORE_MIN_ARGS("/filter addreplace", "/filter addreplace");
    WEE_CMD_CORE_MIN_ARGS("/filter addreplace test", "/filter addreplace");
    WEE_CMD_CORE_MIN_ARGS("/filter addreplace test core.weechat", "/filter addreplace");
    WEE_CMD_CORE_MIN_ARGS("/filter addreplace test core.weechat *", "/filter addreplace");
    WEE_CMD_CORE("/filter addreplace test core.weechat * regex example2");
    WEE_CHECK_MSG_CORE("", "Filter \"test\" updated:");
    WEE_CHECK_MSG_CORE("", "  test: buffer: core.weechat / tags: * / regex: regex example2");
    WEE_CMD_CORE_ERROR_MSG("/filter recreate xxx", "Filter \"xxx\" not found");
    WEE_CMD_CORE("/filter recreate test");
    STRCMP_EQUAL(gui_buffers->input_buffer,
                 "/filter addreplace test core.weechat * regex example2");
    WEE_CMD_CORE("/input delete_line");
    WEE_CMD_CORE("/filter del test");

    /* /filter rename */
    WEE_CMD_CORE_MIN_ARGS("/filter rename", "/filter rename");
    WEE_CMD_CORE_MIN_ARGS("/filter rename xxx", "/filter rename");
    WEE_CMD_CORE_ERROR_MSG("/filter rename xxx yyy", "Filter \"xxx\" not found");
    WEE_CMD_CORE("/filter add test1 core.weechat * regex example");
    WEE_CMD_CORE("/filter add test2 core.weechat * regex example");
    WEE_CMD_CORE_ERROR_MSG("/filter rename test1 test2",
                           "Unable to rename filter \"test1\" to \"test2\"");
    WEE_CMD_CORE("/filter rename test1 test3");
    WEE_CHECK_MSG_CORE("", "Filter \"test1\" renamed to \"test3\"");
    WEE_CMD_CORE("/filter del test2 test3");

    /* /filter del */
    WEE_CMD_CORE("/filter add test1 core.weechat * regex example");
    WEE_CMD_CORE("/filter add test2 core.weechat * regex example2");
    CHECK(gui_filters);
    CHECK(gui_filters->next_filter);
    WEE_CMD_CORE("/filter del test*");
    POINTERS_EQUAL(NULL, gui_filters);
}

/*
 * Test functions:
 *   command_filter (filter deleted by a signal callback)
 */

TEST(CoreCommand, FilterDeletedBySignal)
{
    struct t_hook *hook;

    gui_chat_printf_date_tags (gui_buffers, 0, "test_filter_cb", "test");
    hook = hook_signal (NULL, "buffer_lines_hidden",
                        &test_command_filter_delete_cb, NULL, NULL);
    CHECK(hook);

    /* Filter deleted when it is added */
    test_command_filter_to_delete = "test";
    WEE_CMD_CORE("/filter add test core.weechat test_filter_cb *");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filters);

    /* Filter deleted when it is replaced */
    WEE_CMD_CORE("/filter add test core.weechat test_filter_cb *");
    CHECK(gui_filters);
    test_command_filter_to_delete = "test";
    WEE_CMD_CORE("/filter addreplace test core.weechat test_filter_cb *");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    CHECK(gui_filter_search_by_name ("test"));

    /* Filter deleted when it is disabled, enabled or toggled */
    test_command_filter_to_delete = "test";
    WEE_CMD_CORE("/filter disable test");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filters);
    WEE_CMD_CORE("/filter add test core.weechat test_filter_cb *");
    WEE_CMD_CORE("/filter disable test");
    test_command_filter_to_delete = "test";
    WEE_CMD_CORE("/filter enable test");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filters);
    WEE_CMD_CORE("/filter add test core.weechat test_filter_cb *");
    test_command_filter_to_delete = "test";
    WEE_CMD_CORE("/filter toggle test");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filters);

    /* Filter deleted when it is deleted: freed only once */
    WEE_CMD_CORE("/filter add test core.weechat test_filter_cb *");
    test_command_filter_to_delete = "test";
    WEE_CMD_CORE("/filter del test");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filters);

    /*
     * Next filter deleted when a filter is disabled, enabled, toggled or
     * deleted (each filter hides its own line, so the signal is sent for
     * each filter)
     */
    gui_chat_printf_date_tags (gui_buffers, 0, "test_filter_cb1", "test1");
    gui_chat_printf_date_tags (gui_buffers, 0, "test_filter_cb2", "test2");
    gui_chat_printf_date_tags (gui_buffers, 0, "test_filter_cb3", "test3");
    WEE_CMD_CORE("/filter add test1 core.weechat test_filter_cb1 *");
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    WEE_CMD_CORE("/filter add test3 core.weechat test_filter_cb3 *");
    test_command_filter_to_delete = "test2";
    WEE_CMD_CORE("/filter disable test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filter_search_by_name ("test2"));
    LONGS_EQUAL(0, gui_filter_search_by_name ("test1")->enabled);
    LONGS_EQUAL(0, gui_filter_search_by_name ("test3")->enabled);
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    WEE_CMD_CORE("/filter disable test2");
    test_command_filter_to_delete = "test2";
    WEE_CMD_CORE("/filter enable test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filter_search_by_name ("test2"));
    LONGS_EQUAL(1, gui_filter_search_by_name ("test1")->enabled);
    LONGS_EQUAL(1, gui_filter_search_by_name ("test3")->enabled);
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    test_command_filter_to_delete = "test2";
    WEE_CMD_CORE("/filter toggle test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filter_search_by_name ("test2"));
    LONGS_EQUAL(0, gui_filter_search_by_name ("test1")->enabled);
    LONGS_EQUAL(0, gui_filter_search_by_name ("test3")->enabled);
    WEE_CMD_CORE("/filter enable test*");
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    test_command_filter_to_delete = "test2";
    WEE_CMD_CORE("/filter del test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    WEE_CHECK_MSG_CORE("", "Filter \"test1\" deleted");
    WEE_CHECK_MSG_CORE("", "Filter \"test3\" deleted");
    POINTERS_EQUAL(NULL, gui_filters);

    /*
     * Filter and next filter deleted when a filter is disabled, enabled,
     * toggled or deleted: the loop stops
     */
    WEE_CMD_CORE("/filter add test1 core.weechat test_filter_cb1 *");
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    WEE_CMD_CORE("/filter add test3 core.weechat test_filter_cb3 *");
    test_command_filter_to_delete = "test1";
    test_command_filter_to_delete2 = "test2";
    WEE_CMD_CORE("/filter disable test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete2);
    POINTERS_EQUAL(gui_filter_search_by_name ("test3"), gui_filters);
    POINTERS_EQUAL(NULL, gui_filters->next_filter);
    LONGS_EQUAL(1, gui_filters->enabled);
    WEE_CMD_CORE("/filter add test1 core.weechat test_filter_cb1 *");
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    WEE_CMD_CORE("/filter disable test*");
    test_command_filter_to_delete = "test1";
    test_command_filter_to_delete2 = "test2";
    WEE_CMD_CORE("/filter enable test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete2);
    POINTERS_EQUAL(gui_filter_search_by_name ("test3"), gui_filters);
    POINTERS_EQUAL(NULL, gui_filters->next_filter);
    LONGS_EQUAL(0, gui_filters->enabled);
    WEE_CMD_CORE("/filter enable test3");
    WEE_CMD_CORE("/filter add test1 core.weechat test_filter_cb1 *");
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    test_command_filter_to_delete = "test1";
    test_command_filter_to_delete2 = "test2";
    WEE_CMD_CORE("/filter toggle test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete2);
    POINTERS_EQUAL(gui_filter_search_by_name ("test3"), gui_filters);
    POINTERS_EQUAL(NULL, gui_filters->next_filter);
    LONGS_EQUAL(1, gui_filters->enabled);
    WEE_CMD_CORE("/filter add test1 core.weechat test_filter_cb1 *");
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    test_command_filter_to_delete = "test1";
    test_command_filter_to_delete2 = "test2";
    WEE_CMD_CORE("/filter del test*");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete2);
    POINTERS_EQUAL(gui_filter_search_by_name ("test3"), gui_filters);
    POINTERS_EQUAL(NULL, gui_filters->next_filter);
    WEE_CMD_CORE("/filter del test3");
    POINTERS_EQUAL(NULL, gui_filters);

    unhook (hook);

    /*
     * Filter displayed, or next filter, deleted when filters are listed
     */
    hook = hook_signal (NULL, "buffer_line_added",
                        &test_command_filter_line_added_cb, NULL, NULL);
    CHECK(hook);
    WEE_CMD_CORE("/filter add test1 core.weechat test_filter_cb1 *");
    WEE_CMD_CORE("/filter add test2 core.weechat test_filter_cb2 *");
    WEE_CMD_CORE("/filter add test3 core.weechat test_filter_cb3 *");
    test_command_filter_to_delete = "test1";
    test_command_filter_line_match = "test1";
    WEE_CMD_CORE("/filter list");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filter_search_by_name ("test1"));
    WEE_CHECK_MSG_CORE("", "  test2: buffer: core.weechat / tags: test_filter_cb2 / regex: *");
    WEE_CHECK_MSG_CORE("", "  test3: buffer: core.weechat / tags: test_filter_cb3 / regex: *");
    test_command_filter_to_delete = "test3";
    test_command_filter_line_match = "test2";
    WEE_CMD_CORE("/filter list");
    POINTERS_EQUAL(NULL, test_command_filter_to_delete);
    POINTERS_EQUAL(NULL, gui_filter_search_by_name ("test3"));
    WEE_CHECK_MSG_CORE("", "  test2: buffer: core.weechat / tags: test_filter_cb2 / regex: *");
    POINTERS_EQUAL(NULL,
                   record_search ("core.weechat", "",
                                  "  test3: buffer: core.weechat / tags: test_filter_cb3 / regex: *",
                                  NULL));
    test_command_filter_line_match = NULL;
    unhook (hook);
    WEE_CMD_CORE("/filter del test*");
    POINTERS_EQUAL(NULL, gui_filters);
}

/*
 * Test functions:
 *   command_help
 */

TEST(CoreCommand, Help)
{
    WEE_CMD_CORE_ERROR_MSG(
        "/help xxx",
        "No help available, \"xxx\" is not a command or an option");

    /* /help, /help -list, /help -listfull */
    WEE_CMD_CORE("/help");
    WEE_CHECK_MSG_CORE("", "[core]");
    WEE_CMD_CORE("/help -list");
    WEE_CHECK_MSG_CORE("", "[core]");
    WEE_CMD_CORE("/help -listfull");
    WEE_CHECK_MSG_CORE("", "[core]");
    WEE_CMD_CORE("/help -listfull core irc fset");
    WEE_CHECK_MSG_CORE("", "[core]");
    WEE_CHECK_MSG_CORE("", "[irc]");
    WEE_CHECK_MSG_CORE("", "[fset]");

    /* /help <command> */
    WEE_CMD_CORE("/help help");
    WEE_CHECK_MSG_CORE("", "display help about commands and options");

    /* /help <option> (with defined value) */
    /* boolean */
    WEE_CMD_CORE("/help weechat.look.confirm_quit");
    WEE_CHECK_MSG_CORE("", "Option \"weechat.look.confirm_quit\":");
    /* integer */
    WEE_CMD_CORE("/help weechat.look.color_pairs_auto_reset");
    WEE_CHECK_MSG_CORE("", "Option \"weechat.look.color_pairs_auto_reset\":");
    /* string */
    WEE_CMD_CORE("/help weechat.look.bar_more_down");
    WEE_CHECK_MSG_CORE("", "Option \"weechat.look.bar_more_down\":");
    /* color */
    WEE_CMD_CORE("/help weechat.color.bar_more");
    WEE_CHECK_MSG_CORE("", "Option \"weechat.color.bar_more\":");
    /* enum */
    WEE_CMD_CORE("/help weechat.look.input_share");
    WEE_CHECK_MSG_CORE("", "Option \"weechat.look.input_share\":");

    /* /help <option> (with undefined value: test with a new IRC server) */
    WEE_CMD_CORE("/server add test 127.0.0.1");
    /* boolean */
    WEE_CMD_CORE("/help irc.server.test.autojoin_dynamic");
    WEE_CHECK_MSG_CORE("", "Option \"irc.server.test.autojoin_dynamic\":");
    /* integer */
    WEE_CMD_CORE("/help irc.server.test.autojoin_delay");
    WEE_CHECK_MSG_CORE("", "Option \"irc.server.test.autojoin_delay\":");
    /* string */
    WEE_CMD_CORE("/help irc.server.test.autojoin");
    WEE_CHECK_MSG_CORE("", "Option \"irc.server.test.autojoin\":");
    /* enum */
    WEE_CMD_CORE("/help irc.server.test.sasl_fail");
    WEE_CHECK_MSG_CORE("", "Option \"irc.server.test.sasl_fail\":");
    WEE_CMD_CORE("/server del test");
}

/*
 * Test functions:
 *   command_history
 */

TEST(CoreCommand, History)
{
    WEE_CMD_CORE("/history");
    WEE_CMD_CORE("/history clear");
    WEE_CMD_CORE_ERROR_GENERIC("/history xxx");
    WEE_CMD_CORE_ERROR_GENERIC("/history -1");
}


/*
 * Test functions:
 *   command_hotlist
 */

TEST(CoreCommand, Hotlist)
{
    WEE_CMD_CORE_MIN_ARGS("/hotlist", "/hotlist");
    WEE_CMD_CORE_ERROR_GENERIC("/hotlist xxx");

    /* /hotlist add, /hotlist clear, /hotlist remove */
    WEE_CMD_CORE_ERROR_GENERIC("/hotlist add xxx");
    WEE_CMD_CORE("/hotlist clear");
    POINTERS_EQUAL(NULL, gui_buffers->hotlist);
    WEE_CMD_CORE("/hotlist add");
    CHECK(gui_buffers->hotlist);
    LONGS_EQUAL(GUI_HOTLIST_LOW, gui_buffers->hotlist->priority);
    WEE_CMD_CORE("/hotlist remove");
    POINTERS_EQUAL(NULL, gui_buffers->hotlist);
    WEE_CMD_CORE("/hotlist add message");
    CHECK(gui_buffers->hotlist);
    LONGS_EQUAL(GUI_HOTLIST_MESSAGE, gui_buffers->hotlist->priority);
    WEE_CMD_CORE("/hotlist remove");
    POINTERS_EQUAL(NULL, gui_buffers->hotlist);
    WEE_CMD_CORE("/hotlist add private");
    CHECK(gui_buffers->hotlist);
    LONGS_EQUAL(GUI_HOTLIST_PRIVATE, gui_buffers->hotlist->priority);
    WEE_CMD_CORE("/hotlist remove");
    POINTERS_EQUAL(NULL, gui_buffers->hotlist);
    WEE_CMD_CORE("/hotlist add highlight");
    CHECK(gui_buffers->hotlist);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_buffers->hotlist->priority);
    WEE_CMD_CORE("/hotlist remove");

    /* /hotlist restore */
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE("/command -buffer core.test * /hotlist add highlight");
    CHECK(gui_hotlist);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_hotlist->priority);
    WEE_CMD_CORE("/hotlist clear 1");
    CHECK(gui_hotlist);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_hotlist->priority);
    WEE_CMD_CORE("/hotlist clear");
    POINTERS_EQUAL(NULL, gui_hotlist);
    WEE_CMD_CORE("/hotlist restore -all");
    CHECK(gui_hotlist);
    WEE_CMD_CORE("/hotlist clear");
    POINTERS_EQUAL(NULL, gui_hotlist);
    WEE_CMD_CORE("/command -buffer core.test * /hotlist restore");
    CHECK(gui_hotlist);
    LONGS_EQUAL(GUI_HOTLIST_HIGHLIGHT, gui_hotlist->priority);
    WEE_CMD_CORE("/hotlist clear");
    WEE_CMD_CORE("/buffer close core.test");
}

/*
 * Test functions:
 *   command_input
 */

/*
 * Set input of a buffer and position of cursor (-1 = end of input).
 */

void
test_command_input_set (struct t_gui_buffer *buffer, const char *input,
                        int pos)
{
    char str_pos[32];

    gui_buffer_set (buffer, "input", input);
    snprintf (str_pos, sizeof (str_pos),
              "%d", (pos < 0) ? (int)strlen (input) : pos);
    gui_buffer_set (buffer, "input_pos", str_pos);
}

/*
 * Callback for signal "buffer_user_input_test_input": save data received.
 */

int
test_command_input_signal_cb (const void *pointer, void *data,
                              const char *signal, const char *type_data,
                              void *signal_data)
{
    /* Make C compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    if ((*((char **)pointer))[0])
        string_dyn_concat ((char **)pointer, "|", -1);
    string_dyn_concat ((char **)pointer, (const char *)signal_data, -1);

    return WEECHAT_RC_OK_EAT;
}

#define WEE_CMD_INPUT(__input, __pos, __command, __result, __result_pos) \
    test_command_input_set (ptr_buffer, __input, __pos);                \
    LONGS_EQUAL(WEECHAT_RC_OK,                                          \
                command_record ("core.test_input", __command));         \
    STRCMP_EQUAL(__result, ptr_buffer->input_buffer);                   \
    LONGS_EQUAL(__result_pos, ptr_buffer->input_buffer_pos);

TEST(CoreCommand, Input)
{
    struct t_gui_buffer *ptr_buffer, *ptr_old_buffer;
    struct t_hook *ptr_hook;
    char **received;

    received = string_dyn_alloc (64);
    CHECK(received);
    ptr_hook = hook_signal (NULL, "buffer_user_input_test_input",
                            &test_command_input_signal_cb, received, NULL);
    CHECK(ptr_hook);
    ptr_buffer = gui_buffer_new_user ("test_input", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(ptr_buffer);
    ptr_old_buffer = gui_current_window->buffer;
    gui_window_switch_to_buffer (gui_current_window, ptr_buffer, 1);

    LONGS_EQUAL(WEECHAT_RC_ERROR,
                command_record ("core.test_input", "/input"));
    LONGS_EQUAL(WEECHAT_RC_ERROR,
                command_record ("core.test_input", "/input xxx"));

    /* Delete chars/words/lines. */
    WEE_CMD_INPUT("abc def", -1, "/input delete_previous_char", "abc de", 6);
    WEE_CMD_INPUT("abc def", 0, "/input delete_next_char", "bc def", 0);
    WEE_CMD_INPUT("abc def", -1, "/input delete_previous_word", "abc ", 4);
    WEE_CMD_INPUT("abc d/e", -1,
                  "/input delete_previous_word_whitespace", "abc ", 4);
    WEE_CMD_INPUT("abc def", 0, "/input delete_next_word", " def", 0);
    WEE_CMD_INPUT("ab\ncd\nef", 4,
                  "/input delete_beginning_of_line", "ab\nd\nef", 3);
    WEE_CMD_INPUT("ab\ncd\nef", 4,
                  "/input delete_beginning_of_input", "d\nef", 0);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input delete_end_of_line", "ab\nc\nef", 4);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input delete_end_of_input", "ab\nc", 4);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input delete_line", "ab\n\nef", 3);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input delete_input", "", 0);
    WEE_CMD_INPUT("abc", -1, "/input transpose_chars", "acb", 3);

    /* Move cursor. */
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_beginning_of_line",
                  "ab\ncd\nef", 3);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_beginning_of_input",
                  "ab\ncd\nef", 0);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_end_of_line", "ab\ncd\nef", 5);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_end_of_input",
                  "ab\ncd\nef", 8);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_previous_char",
                  "ab\ncd\nef", 3);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_next_char", "ab\ncd\nef", 5);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_previous_line",
                  "ab\ncd\nef", 1);
    WEE_CMD_INPUT("ab\ncd\nef", 4, "/input move_next_line", "ab\ncd\nef", 7);
    WEE_CMD_INPUT("abc def", -1, "/input move_previous_word", "abc def", 4);
    WEE_CMD_INPUT("abc def", 0, "/input move_next_word", "abc def", 3);

    /* Insert text, undo/redo. */
    WEE_CMD_INPUT("ab", -1, "/input insert xy\\tz", "abxy\tz", 6);
    WEE_CMD_INPUT("ab", -1, "/input insert_raw xy\\tz", "abxy\\tz", 7);
    WEE_CMD_INPUT("ab", -1, "/input insert", "ab", 2);
    gui_buffer_undo_free_all (ptr_buffer);
    WEE_CMD_INPUT("ab", -1, "/input insert cd", "abcd", 4);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input undo"));
    STRCMP_EQUAL("ab", ptr_buffer->input_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input redo"));
    STRCMP_EQUAL("abcd", ptr_buffer->input_buffer);

    /* Send/return/split_return (text sent to the user buffer). */
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input send"));
    STRCMP_EQUAL("", *received);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input send test input send"));
    STRCMP_EQUAL("test input send", *received);
    string_dyn_copy (received, "");
    WEE_CMD_INPUT("test input return", -1, "/input return", "", 0);
    STRCMP_EQUAL("test input return", *received);
    string_dyn_copy (received, "");
    WEE_CMD_INPUT("line1\nline2", -1, "/input split_return", "", 0);
    STRCMP_EQUAL("line1|line2", *received);
    string_dyn_copy (received, "");

    /* History. */
    WEE_CMD_INPUT("", 0, "/input history_previous", "line2", 5);
    WEE_CMD_INPUT("line2", -1, "/input history_previous", "line1", 5);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input history_next"));
    STRCMP_EQUAL("line2", ptr_buffer->input_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input history_global_previous"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input history_global_next"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input history_use_get_next"));
    test_command_input_set (ptr_buffer, "", 0);

    /* Completion. */
    WEE_CMD_INPUT("/inp", -1, "/input complete_next", "/input ", 7);
    WEE_CMD_INPUT("/inp", -1, "/input complete_previous", "/input ", 7);
    test_command_input_set (ptr_buffer, "", 0);

    /* Search in lines. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input search_text"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_LINES, ptr_buffer->text_search);
    LONGS_EQUAL(0, ptr_buffer->text_search_exact);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input search_switch_case"));
    LONGS_EQUAL(1, ptr_buffer->text_search_exact);
    LONGS_EQUAL(0, ptr_buffer->text_search_regex);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input search_switch_regex"));
    LONGS_EQUAL(1, ptr_buffer->text_search_regex);
    ptr_buffer->text_search_where = GUI_BUFFER_SEARCH_IN_MESSAGE;
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input search_switch_where"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_IN_PREFIX, ptr_buffer->text_search_where);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input search_previous"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input search_next"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input search_stop"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DISABLED, ptr_buffer->text_search);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input search_text_here"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_LINES, ptr_buffer->text_search);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input search_stop_here"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DISABLED, ptr_buffer->text_search);

    /* Search in history. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input search_history"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_HISTORY, ptr_buffer->text_search);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input search_stop"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DISABLED, ptr_buffer->text_search);

    /* Grab key/mouse. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input grab_key"));
    LONGS_EQUAL(1, gui_key_grab);
    LONGS_EQUAL(0, gui_key_grab_command);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input grab_key_command 10"));
    LONGS_EQUAL(1, gui_key_grab);
    LONGS_EQUAL(1, gui_key_grab_command);
    LONGS_EQUAL(10, gui_key_grab_delay);
    gui_key_grab = 0;
    gui_key_grab_command = 0;
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input grab_mouse"));
    LONGS_EQUAL(1, gui_mouse_grab);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input grab_mouse_area"));
    LONGS_EQUAL(2, gui_mouse_grab);
    gui_mouse_grab = 0;

    /* Clipboard paste (clipboard filled by delete actions). */
    WEE_CMD_INPUT("ab cd", -1, "/input delete_previous_word", "ab ", 3);
    WEE_CMD_INPUT("xy", -1, "/input clipboard_paste", "xycd", 4);
    test_command_input_set (ptr_buffer, "", 0);

    /* Deprecated actions. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input hotlist_clear"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input hotlist_remove_buffer"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input hotlist_restore_buffer"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input hotlist_restore_all"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input set_unread_current_buffer"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input set_unread"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input switch_active_buffer"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input switch_active_buffer_previous"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input zoom_merged_buffer"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input jump_last_buffer_displayed"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input jump_previously_visited_buffer"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input jump_next_visited_buffer"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input", "/input jump_smart"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_input",
                                "/input jump_last_buffer"));

    gui_window_switch_to_buffer (gui_current_window, ptr_old_buffer, 1);
    gui_buffer_close (ptr_buffer);
    unhook (ptr_hook);
    string_dyn_free (received, 1);
}

/*
 * Test functions:
 *   command_item
 */

TEST(CoreCommand, Item)
{
    struct t_gui_bar_item_custom *ptr_item;

    WEE_CMD_CORE_ERROR_GENERIC("/item xxx");

    /* List custom bar items (none). */
    WEE_CMD_CORE("/item");
    WEE_CHECK_MSG_CORE("", "No custom bar item defined");

    /* Add custom bar items. */
    WEE_CMD_CORE_ERROR_GENERIC("/item add");
    WEE_CMD_CORE_ERROR_GENERIC("/item add test_item1");
    WEE_CMD_CORE_ERROR_GENERIC("/item add test_item1 \"\"");
    WEE_CMD_CORE("/item add test_item1 \"${buffer.number} == 1\" \"content 1\"");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item1\" added");
    ptr_item = gui_bar_item_custom_search ("test_item1");
    CHECK(ptr_item);
    STRCMP_EQUAL("${buffer.number} == 1",
                 CONFIG_STRING(ptr_item->options[GUI_BAR_ITEM_CUSTOM_OPTION_CONDITIONS]));
    STRCMP_EQUAL("content 1",
                 CONFIG_STRING(ptr_item->options[GUI_BAR_ITEM_CUSTOM_OPTION_CONTENT]));
    CHECK(gui_bar_item_search ("test_item1"));
    WEE_CMD_CORE("/item add test_item2 \"\" \"content 2\"");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item2\" added");
    WEE_CMD_CORE_ERROR_MSG("/item add test_item1 \"\" \"content\"",
                           "Unable to add custom bar item \"test_item1\"");
    WEE_CMD_CORE_ERROR_MSG("/item add time \"\" \"content\"",
                           "Unable to add custom bar item \"time\"");
    WEE_CMD_CORE_ERROR_MSG("/item add test.item \"\" \"content\"",
                           "Unable to add custom bar item \"test.item\"");

    /* Add or replace custom bar item. */
    WEE_CMD_CORE("/item addreplace test_item2 \"\" \"content 2b\"");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item2\" updated");
    ptr_item = gui_bar_item_custom_search ("test_item2");
    CHECK(ptr_item);
    STRCMP_EQUAL("content 2b",
                 CONFIG_STRING(ptr_item->options[GUI_BAR_ITEM_CUSTOM_OPTION_CONTENT]));
    WEE_CMD_CORE("/item addreplace test_item3 \"\" \"content 3\"");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item3\" added");

    /* List custom bar items. */
    WEE_CMD_CORE("/item list");
    WEE_CHECK_MSG_CORE("", "Custom bar items:");
    WEE_CHECK_MSG_CORE("", "  test_item1:");
    WEE_CHECK_MSG_CORE("", "    conditions: \"${buffer.number} == 1\"");
    WEE_CHECK_MSG_CORE("", "    content: \"content 1\"");
    WEE_CHECK_MSG_CORE("", "  test_item3:");
    WEE_CHECK_MSG_CORE("", "    content: \"content 3\"");

    /* Refresh bar items. */
    WEE_CMD_CORE("/item refresh");
    WEE_CMD_CORE("/item refresh test_item* time");

    /* Recreate custom bar item (command in input). */
    WEE_CMD_CORE_MIN_ARGS("/item recreate", "/item recreate");
    WEE_CMD_CORE_ERROR_MSG("/item recreate xxx",
                           "Custom bar item \"xxx\" not found");
    WEE_CMD_CORE("/item recreate test_item1");
    STRCMP_EQUAL("/item addreplace test_item1 \"${buffer.number} == 1\" "
                 "\"content 1\"",
                 gui_buffer_search_main ()->input_buffer);
    LONGS_EQUAL(63, gui_buffer_search_main ()->input_buffer_pos);
    gui_buffer_set (gui_buffer_search_main (), "input", "");

    /* Rename custom bar item. */
    WEE_CMD_CORE_MIN_ARGS("/item rename test_item1", "/item rename");
    WEE_CMD_CORE_ERROR_MSG("/item rename xxx test_item4",
                           "Custom bar item \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG(
        "/item rename test_item1 test_item2",
        "Unable to rename custom bar item \"test_item1\" to \"test_item2\"");
    WEE_CMD_CORE_ERROR_MSG(
        "/item rename test_item1 time",
        "Unable to rename custom bar item \"test_item1\" to \"time\"");
    WEE_CMD_CORE("/item rename test_item1 test_item4");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item1\" renamed to "
                       "\"test_item4\"");
    POINTERS_EQUAL(NULL, gui_bar_item_custom_search ("test_item1"));
    CHECK(gui_bar_item_custom_search ("test_item4"));

    /* Delete custom bar items. */
    WEE_CMD_CORE_MIN_ARGS("/item del", "/item del");
    WEE_CMD_CORE("/item del xxx");
    WEE_CMD_CORE("/item del test_item4");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item4\" deleted");
    POINTERS_EQUAL(NULL, gui_bar_item_custom_search ("test_item4"));
    POINTERS_EQUAL(NULL, gui_bar_item_search ("test_item4"));
    WEE_CMD_CORE("/item del test_item*");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item2\" deleted");
    WEE_CHECK_MSG_CORE("", "Custom bar item \"test_item3\" deleted");
    POINTERS_EQUAL(NULL, gui_custom_bar_items);
}

/*
 * Test functions:
 *   command_key
 */

TEST(CoreCommand, Key)
{
    int count;

    WEE_CMD_CORE_ERROR_GENERIC("/key xxx");

    /* List keys ("/key" without arguments is caught by fset). */
    WEE_CMD_CORE("/key list");
    WEE_CHECK_MSG_REGEX_CORE("^[0-9]+ key bindings for context \"default\":$");
    WEE_CHECK_MSG_CORE("", "  ctrl-l => /window refresh");
    WEE_CHECK_MSG_REGEX_CORE("^[0-9]+ key bindings for context \"mouse\":$");
    WEE_CMD_CORE("/key list search");
    WEE_CHECK_MSG_CORE("", "9 key bindings for context \"search\":");
    WEE_CHECK_MSG_CORE("", "  ctrl-q => /input search_stop");
    POINTERS_EQUAL(NULL,
                   record_search_msg_regex ("core.weechat",
                                            "context \"default\""));
    WEE_CMD_CORE("/key listdefault histsearch");
    WEE_CHECK_MSG_CORE("", "10 default key bindings for context "
                       "\"histsearch\":");
    WEE_CHECK_MSG_CORE("", "  ctrl-o => /input history_use_get_next");
    WEE_CMD_CORE("/key listdiff search");
    WEE_CHECK_MSG_CORE("", "No key binding added, redefined or removed "
                       "for context \"search\"");

    /* Bind/display/unbind key in default context. */
    WEE_CMD_CORE_MIN_ARGS("/key bind", "/key bind");
    WEE_CMD_CORE("/key bind meta-z,meta-z");
    WEE_CHECK_MSG_CORE("", "No key found");
    WEE_CMD_CORE("/key bind meta-z,meta-z \"/print test\"");
    WEE_CHECK_MSG_CORE("", "New key binding (context \"default\"): "
                       "meta-z,meta-z => /print test");
    STRCMP_EQUAL("/print test",
                 gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                                 "meta-z,meta-z")->command);
    WEE_CMD_CORE("/key bind meta-z,meta-z");
    WEE_CHECK_MSG_CORE("", "Key:");
    WEE_CHECK_MSG_CORE("", "  meta-z,meta-z => /print test");
    WEE_CMD_CORE("/key bind z /print test");
    WEE_CHECK_MSG_REGEX_CORE("^It is not safe to bind key \"z\"");
    POINTERS_EQUAL(NULL, gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                                         "z"));
    WEE_CMD_CORE_MIN_ARGS("/key unbind", "/key unbind");
    WEE_CMD_CORE("/key unbind meta-z,meta-z");
    WEE_CHECK_MSG_CORE("", "Key \"meta-z,meta-z\" unbound (context: "
                       "\"default\")");
    POINTERS_EQUAL(NULL, gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                                         "meta-z,meta-z"));
    WEE_CMD_CORE_ERROR_MSG("/key unbind meta-z,meta-z",
                           "Unable to unbind key \"meta-z,meta-z\"");

    /* Bind/display/unbind key in a given context. */
    WEE_CMD_CORE_MIN_ARGS("/key bindctxt search", "/key bindctxt");
    WEE_CMD_CORE_ERROR_MSG("/key bindctxt xxx meta-z",
                           "Context \"xxx\" not found");
    WEE_CMD_CORE("/key bindctxt search meta-z");
    WEE_CHECK_MSG_CORE("", "No key found");
    WEE_CMD_CORE("/key bindctxt search meta-z /print test");
    WEE_CHECK_MSG_CORE("", "New key binding (context \"search\"): "
                       "meta-z => /print test");
    WEE_CMD_CORE("/key bindctxt search meta-z");
    WEE_CHECK_MSG_CORE("", "  meta-z => /print test");
    WEE_CMD_CORE("/key listdiff search");
    WEE_CHECK_MSG_CORE("", "1 key binding added or redefined for context "
                       "\"search\":");
    WEE_CMD_CORE("/key bindctxt search ctrl-q /print stop");
    WEE_CMD_CORE("/key unbindctxt search ctrl-x");
    WEE_CMD_CORE("/key listdiff search");
    WEE_CHECK_MSG_CORE("", "2 key bindings added or redefined for context "
                       "\"search\":");
    WEE_CHECK_MSG_CORE("", "  ctrl-q => /print stop  (default command: "
                       "/input search_stop)");
    WEE_CHECK_MSG_CORE("", "  meta-z => /print test");
    WEE_CHECK_MSG_CORE("", "1 key binding deleted for context \"search\":");
    WEE_CHECK_MSG_CORE("", "  ctrl-x => /input search_switch_regex");
    WEE_CMD_CORE_MIN_ARGS("/key unbindctxt search", "/key unbindctxt");
    WEE_CMD_CORE_ERROR_MSG("/key unbindctxt xxx meta-z",
                           "Context \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/key unbindctxt search meta-y",
                           "Unable to unbind key \"meta-y\"");

    /* Reset keys. */
    WEE_CMD_CORE_MIN_ARGS("/key reset", "/key reset");
    WEE_CMD_CORE_ERROR_MSG("/key reset meta-z,meta-z",
                           "Key \"meta-z,meta-z\" not found");
    WEE_CMD_CORE("/key reset ctrl-l");
    WEE_CHECK_MSG_CORE("", "Key \"ctrl-l\" has already default value");
    WEE_CMD_CORE_MIN_ARGS("/key resetctxt search", "/key resetctxt");
    WEE_CMD_CORE_ERROR_MSG("/key resetctxt xxx ctrl-q",
                           "Context \"xxx\" not found");
    WEE_CMD_CORE("/key resetctxt search ctrl-q");
    WEE_CHECK_MSG_CORE("", "New key binding (context \"search\"): "
                       "ctrl-q => /input search_stop");
    WEE_CMD_CORE("/key resetctxt search ctrl-x");
    WEE_CHECK_MSG_CORE("", "New key binding (context \"search\"): "
                       "ctrl-x => /input search_switch_regex");
    WEE_CMD_CORE("/key resetctxt search meta-z");
    WEE_CHECK_MSG_CORE("", "Key \"meta-z\" unbound (context: \"search\")");
    WEE_CMD_CORE("/key listdiff search");
    WEE_CHECK_MSG_CORE("", "No key binding added, redefined or removed "
                       "for context \"search\"");

    /* Reset all keys (only for context "search"). */
    WEE_CMD_CORE_ERROR_MSG("/key resetall",
                           "Argument \"-yes\" is required for keys reset "
                           "(security reason)");
    WEE_CMD_CORE("/key bindctxt search meta-z /print test");
    WEE_CMD_CORE("/key resetall -yes search");
    WEE_CHECK_MSG_CORE("", "Default key bindings restored for context "
                       "\"search\"");
    POINTERS_EQUAL(NULL,
                   record_search_msg_regex ("core.weechat",
                                            "restored for context \"default\""));
    LONGS_EQUAL(9, gui_keys_count[GUI_KEY_CONTEXT_SEARCH]);
    POINTERS_EQUAL(NULL, gui_key_search (gui_keys[GUI_KEY_CONTEXT_SEARCH],
                                         "meta-z"));

    /* Add missing keys. */
    count = gui_keys_count[GUI_KEY_CONTEXT_SEARCH];
    WEE_CMD_CORE("/key missing search");
    WEE_CHECK_MSG_CORE("", "0 new keys added (context: \"search\")");
    WEE_CMD_CORE("/key unbindctxt search ctrl-x");
    WEE_CMD_CORE("/key missing search");
    WEE_CHECK_MSG_CORE("", "New key binding (context \"search\"): "
                       "ctrl-x => /input search_switch_regex");
    WEE_CHECK_MSG_CORE("", "1 new key added (context: \"search\")");
    LONGS_EQUAL(count, gui_keys_count[GUI_KEY_CONTEXT_SEARCH]);

    /* Legacy keys. */
    WEE_CMD_CORE("/key legacy meta-wmeta2-1;3A ctrl-Q");
    WEE_CHECK_MSG_CORE("", "\"meta-wmeta2-1;3A\" => \"meta-w,meta-up\"");
    WEE_CHECK_MSG_CORE("", "\"ctrl-Q\" => \"ctrl-q\"");
}

/*
 * Test functions:
 *   command_layout
 */

TEST(CoreCommand, Layout)
{
    /* /layout apply while a window is zoomed */
    WEE_CMD_CORE("/layout store test windows");
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE("/window zoom");
    CHECK(gui_layout_search (GUI_LAYOUT_ZOOM));
    WEE_CMD_CORE("/layout apply test");
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
    POINTERS_EQUAL(NULL, gui_windows->next_window);

    /* /layout apply _zoom */
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE("/window zoom");
    CHECK(gui_layout_search (GUI_LAYOUT_ZOOM));
    WEE_CMD_CORE("/layout apply _zoom");
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
    CHECK(gui_windows->next_window);
    STRCMP_EQUAL("test", gui_layout_current->name);

    /* /layout store _zoom, /layout rename with _zoom */
    WEE_CMD_CORE_ERROR_MSG("/layout store _zoom",
                           "Layout \"_zoom\" is reserved for internal use");
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
    WEE_CMD_CORE_ERROR_MSG("/layout rename test _zoom",
                           "Layout \"_zoom\" is reserved for internal use");
    CHECK(gui_layout_search ("test"));
    WEE_CMD_CORE("/window zoom");
    WEE_CMD_CORE_ERROR_MSG("/layout rename _zoom test2",
                           "Layout \"_zoom\" is reserved for internal use");
    CHECK(gui_layout_search (GUI_LAYOUT_ZOOM));
    WEE_CMD_CORE("/window zoom");

    WEE_CMD_CORE("/window merge all");
    WEE_CMD_CORE("/layout del test");
}

/*
 * Test functions:
 *   command_mouse
 */

TEST(CoreCommand, Mouse)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   command_mute
 */

TEST(CoreCommand, Mute)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   command_pipe
 */

char **test_pipe_input = NULL;
struct t_hashtable *test_pipe_hsignal = NULL;

/*
 * Callback for signal "buffer_user_input_test_pipe": save input sent to the
 * buffer (inputs are separated by "|").
 */

int
test_pipe_input_cb (const void *pointer, void *data, const char *signal,
                    const char *type_data, void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    if (!test_pipe_input)
        return WEECHAT_RC_OK;

    if ((*test_pipe_input)[0])
        string_dyn_concat (test_pipe_input, "|", -1);
    string_dyn_concat (test_pipe_input, (const char *)signal_data, -1);

    return WEECHAT_RC_OK_EAT;
}

/*
 * Callback for hsignal "test_pipe": save the hashtable received.
 */

int
test_pipe_hsignal_cb (const void *pointer, void *data, const char *signal,
                      struct t_hashtable *hashtable)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;

    hashtable_free (test_pipe_hsignal);
    test_pipe_hsignal = hashtable_dup (hashtable);

    return WEECHAT_RC_OK;
}

/*
 * Read content of a file (result must be freed after use).
 */

char *
test_pipe_read_file (const char *filename)
{
    FILE *file;
    char *content;
    long size;

    file = fopen (filename, "r");
    if (!file)
        return NULL;
    fseek (file, 0, SEEK_END);
    size = ftell (file);
    fseek (file, 0, SEEK_SET);
    content = (char *)malloc (size + 1);
    if (content)
    {
        if (fread (content, 1, size, file) != (size_t)size)
            size = 0;
        content[size] = '\0';
    }
    fclose (file);
    return content;
}

/*
 * Return the message of the last line of a buffer.
 */

const char *
test_pipe_last_message (struct t_gui_buffer *buffer)
{
    if (!buffer || !buffer->own_lines || !buffer->own_lines->last_line)
        return NULL;
    return buffer->own_lines->last_line->data->message;
}

TEST(CoreCommand, Pipe)
{
    struct t_gui_buffer *ptr_buffer, *ptr_buffer2, *ptr_buffer_free;
    struct t_hook *ptr_hook_signal, *ptr_hook_hsignal;
    char filename[PATH_MAX], command[PATH_MAX + 256], *content;
    int lines_count;
    struct stat st;

    ptr_buffer = gui_buffer_new_user ("test_pipe", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(ptr_buffer);
    ptr_buffer2 = gui_buffer_new_user ("test_pipe2",
                                       GUI_BUFFER_TYPE_FORMATTED);
    CHECK(ptr_buffer2);
    ptr_buffer_free = gui_buffer_new_user ("test_pipe_free",
                                           GUI_BUFFER_TYPE_FREE);
    CHECK(ptr_buffer_free);

    /* Missing arguments or command: ignored. */
    WEE_CMD_CORE("/pipe");
    LONGS_EQUAL(0, record_count_messages ());
    WEE_CMD_CORE("/pipe -o");
    LONGS_EQUAL(0, record_count_messages ());
    LONGS_EQUAL(0, gui_chat_pipe);

    /* Missing arguments for options. */
    WEE_CMD_CORE_MIN_ARGS("/pipe -concat", "/pipe -concat");
    WEE_CMD_CORE_MIN_ARGS("/pipe -strip", "/pipe -strip");
    WEE_CMD_CORE_MIN_ARGS("/pipe -buffer", "/pipe -buffer");
    WEE_CMD_CORE_MIN_ARGS("/pipe -file", "/pipe -file");
    WEE_CMD_CORE_MIN_ARGS("/pipe -hsignal", "/pipe -hsignal");
    WEE_CMD_CORE_MIN_ARGS("/pipe -color", "/pipe -color");

    /* Invalid buffer or color. */
    WEE_CMD_CORE_ERROR_MSG("/pipe -buffer xxx /print test",
                           "Buffer \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/pipe -color xxx /print test",
                           "Invalid color: \"xxx\"");
    LONGS_EQUAL(0, gui_chat_pipe);

    /* Buffer with free content. */
    WEE_CMD_CORE_ERROR_MSG("/pipe -buffer core.test_pipe_free /print test",
                           "Command /pipe can only use buffers with "
                           "formatted content");
    LONGS_EQUAL(0, gui_chat_pipe);
    POINTERS_EQUAL(NULL, gui_chat_pipe_buffer);
    POINTERS_EQUAL(NULL, gui_chat_pipe_command);

    /* Output to current buffer, "/" added before command if missing. */
    WEE_CMD_CORE("/pipe print test current");
    STRCMP_EQUAL("test current", test_pipe_last_message (gui_buffers));

    /* Output to another buffer. */
    WEE_CMD_CORE("/pipe -buffer core.test_pipe /print test buffer");
    STRCMP_EQUAL("test buffer", test_pipe_last_message (ptr_buffer));
    LONGS_EQUAL(1, ptr_buffer->own_lines->lines_count);
    LONGS_EQUAL(0, gui_chat_pipe);
    POINTERS_EQUAL(NULL, gui_chat_pipe_buffer);
    POINTERS_EQUAL(NULL, gui_chat_pipe_command);

    /* Chained /pipe: the first one wins. */
    WEE_CMD_CORE("/pipe -buffer core.test_pipe "
                 "/pipe -buffer core.test_pipe2 /print test chained");
    STRCMP_EQUAL("test chained", test_pipe_last_message (ptr_buffer));
    LONGS_EQUAL(0, ptr_buffer2->own_lines->lines_count);
    LONGS_EQUAL(0, gui_chat_pipe);

    /* Concatenate lines with a separator (chars can be escaped). */
    WEE_CMD_CORE("/pipe -buffer core.test_pipe -concat \\x2C "
                 "/print -escape line1\\nline2\\nline3");
    STRCMP_EQUAL("line1,line2,line3", test_pipe_last_message (ptr_buffer));
    LONGS_EQUAL(3, ptr_buffer->own_lines->lines_count);

    /* Strip chars, skip empty lines. */
    WEE_CMD_CORE("/pipe -buffer core.test_pipe -concat , -strip x -skipempty "
                 "/print -escape xxline1x\\nxx\\nline2x");
    STRCMP_EQUAL("line1,line2", test_pipe_last_message (ptr_buffer));
    WEE_CMD_CORE("/pipe -buffer core.test_pipe -concat , -strip x "
                 "/print -escape xxline1x\\nxx\\nline2x");
    STRCMP_EQUAL("line1,,line2", test_pipe_last_message (ptr_buffer));

    /* Option -c: concatenate with spaces, strip spaces, skip empty lines. */
    WEE_CMD_CORE("/pipe -buffer core.test_pipe -c "
                 "/print -escape   line1  \\n\\n  line2  ");
    STRCMP_EQUAL("line1 line2", test_pipe_last_message (ptr_buffer));

    /* Output sent as input to the buffer (commands are not executed). */
    test_pipe_input = string_dyn_alloc (256);
    ptr_hook_signal = hook_signal (NULL, "buffer_user_input_test_pipe",
                                   &test_pipe_input_cb, NULL, NULL);
    CHECK(ptr_hook_signal);
    WEE_CMD_CORE("/pipe -o -buffer core.test_pipe "
                 "/print -escape line1\\n/quit\\n\\nline2");
    STRCMP_EQUAL("line1|/quit| |line2", *test_pipe_input);
    string_dyn_copy (test_pipe_input, "");
    WEE_CMD_CORE("/pipe -o -c -buffer core.test_pipe "
                 "/print -escape line1\\nline2");
    STRCMP_EQUAL("line1 line2", *test_pipe_input);
    unhook (ptr_hook_signal);
    string_dyn_free (test_pipe_input, 1);
    test_pipe_input = NULL;

    /* Output sent as hsignal. */
    ptr_hook_hsignal = hook_hsignal (NULL, "test_pipe",
                                     &test_pipe_hsignal_cb, NULL, NULL);
    CHECK(ptr_hook_hsignal);
    lines_count = gui_buffers->own_lines->lines_count;
    WEE_CMD_CORE("/pipe -hsignal test_pipe "
                 "/print -tags tag1,tag2 -escape line1\\nline2");
    LONGS_EQUAL(lines_count, gui_buffers->own_lines->lines_count);
    CHECK(test_pipe_hsignal);
    STRCMP_EQUAL("/print -tags tag1,tag2 -escape line1\\nline2",
                 (const char *)hashtable_get (test_pipe_hsignal, "command"));
    STRCMP_EQUAL("line1\nline2",
                 (const char *)hashtable_get (test_pipe_hsignal, "output"));
    STRCMP_EQUAL("tag1,tag2\ntag1,tag2",
                 (const char *)hashtable_get (test_pipe_hsignal, "tags"));
    WEE_CMD_CORE("/pipe -hsignal test_pipe -concat , "
                 "/print -escape line1\\nline2");
    STRCMP_EQUAL("line1,line2",
                 (const char *)hashtable_get (test_pipe_hsignal, "output"));
    unhook (ptr_hook_hsignal);
    hashtable_free (test_pipe_hsignal);
    test_pipe_hsignal = NULL;

    /* Output written in a file (with permissions 0600). */
    snprintf (filename, sizeof (filename),
              "%s/test_pipe.txt", weechat_data_dir);
    unlink (filename);
    snprintf (command, sizeof (command),
              "/pipe -file %s /print -escape line1\\nline2", filename);
    lines_count = gui_buffers->own_lines->lines_count;
    WEE_CMD_CORE(command);
    LONGS_EQUAL(lines_count, gui_buffers->own_lines->lines_count);
    content = test_pipe_read_file (filename);
    STRCMP_EQUAL("line1\nline2\n", content);
    free (content);
    LONGS_EQUAL(0, stat (filename, &st));
    LONGS_EQUAL(0600, st.st_mode & 0777);
    snprintf (command, sizeof (command),
              "/pipe -file %s -concat , /print -escape line1\\nline2",
              filename);
    WEE_CMD_CORE(command);
    content = test_pipe_read_file (filename);
    STRCMP_EQUAL("line1,line2\n", content);
    free (content);
    unlink (filename);

    /* File that can not be opened. */
    snprintf (command, sizeof (command),
              "/pipe -file %s/xxx/test_pipe.txt /print test",
              weechat_data_dir);
    LONGS_EQUAL(WEECHAT_RC_ERROR, command_record ("core.weechat", command));
    WEE_CHECK_MSG_REGEX_CORE("Unable to open file .*/xxx/test_pipe.txt");
    LONGS_EQUAL(0, gui_chat_pipe);
    POINTERS_EQUAL(NULL, gui_chat_pipe_command);

    /* Colors: stripped by default in a file, kept in a buffer. */
    snprintf (command, sizeof (command),
              "/pipe -file %s /eval /print ${color:red}red", filename);
    WEE_CMD_CORE(command);
    content = test_pipe_read_file (filename);
    STRCMP_EQUAL("red\n", content);
    free (content);
    snprintf (command, sizeof (command),
              "/pipe -file %s -color ansi /eval /print ${color:red}red",
              filename);
    WEE_CMD_CORE(command);
    content = test_pipe_read_file (filename);
    STRCMP_EQUAL("\x1B[31mred\n", content);
    free (content);
    unlink (filename);

    /* Messages in English. */
    WEE_CMD_CORE("/pipe -nl -buffer core.test_pipe /print test english");
    STRCMP_EQUAL("test english", test_pipe_last_message (ptr_buffer));

    gui_buffer_close (ptr_buffer);
    gui_buffer_close (ptr_buffer2);
    gui_buffer_close (ptr_buffer_free);
}

/*
 * Test functions:
 *   command_plugin
 */

TEST(CoreCommand, Plugin)
{
    struct t_hook *ptr_last_timer;
    struct timeval time_start, time_now;

    /* Unload/reload executed by the user: immediate. */
    WEE_CMD_CORE("/plugin unload xxx");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT,
                       "Plugin \"xxx\" not found");
    WEE_CMD_CORE("/plugin reload xxx");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT,
                       "Plugin \"xxx\" not found");

    /*
     * Unload/reload executed by a plugin: delayed (executed again by a
     * timer).
     */
    ptr_last_timer = last_weechat_hook[HOOK_TYPE_TIMER];
    plugin_api_command_running = 1;
    WEE_CMD_CORE("/plugin unload xxx");
    plugin_api_command_running = 0;
    if (record_search ("core.weechat", GUI_CHAT_PREFIX_ERROR_DEFAULT,
                       "Plugin \"xxx\" not found", NULL))
    {
        FAIL("Unexpected message: plugin unloaded immediately");
    }
    CHECK(last_weechat_hook[HOOK_TYPE_TIMER] != ptr_last_timer);
    record_start ();
    gettimeofday (&time_start, NULL);
    while (!record_search ("core.weechat", GUI_CHAT_PREFIX_ERROR_DEFAULT,
                           "Plugin \"xxx\" not found", NULL))
    {
        hook_timer_exec ();
        gettimeofday (&time_now, NULL);
        if (util_timeval_diff (&time_start, &time_now) >= 1000 * 1000)
            break;
    }
    record_stop ();
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT,
                       "Plugin \"xxx\" not found");
}

/*
 * Test functions:
 *   command_print
 */

TEST(CoreCommand, Print)
{
    WEE_CMD_CORE_ERROR_GENERIC("/print -xxx");

    /* /print */
    WEE_CMD_CORE("/print");
    WEE_CHECK_MSG_CORE("", "");
    WEE_CMD_CORE("/print hello");
    WEE_CHECK_MSG_CORE("", "hello");
    WEE_CMD_CORE("/print \\-hello");
    WEE_CHECK_MSG_CORE("", "-hello");
    WEE_CMD_CORE("/print prefix\\thello");
    WEE_CHECK_MSG_CORE("prefix", "hello");

    /* /print -buffer */
    WEE_CMD_CORE("/buffer add test");
    WEE_CMD_CORE_ERROR_GENERIC("/print -buffer");
    WEE_CMD_CORE_ERROR_GENERIC("/print -buffer xxx");
    WEE_CMD_CORE("/print -buffer core.test hello");
    WEE_CHECK_MSG_BUFFER("core.test", "", "hello");
    WEE_CMD_CORE("/print -buffer core.weechat hello");
    WEE_CHECK_MSG_CORE("", "hello");
    WEE_CMD_CORE("/buffer close test");

    /* /print -core, /print -current */
    WEE_CMD_CORE("/print -core hello");
    WEE_CHECK_MSG_CORE("", "hello");
    WEE_CMD_CORE("/print -current hello");
    WEE_CHECK_MSG_CORE("", "hello");

    /* /print -newbuffer */
    WEE_CMD_CORE_ERROR_GENERIC("/print -newbuffer");
    WEE_CMD_CORE_ERROR_MSG("/print -newbuffer weechat",
                           "Buffer name \"weechat\" is reserved for WeeChat");
    WEE_CMD_CORE("/print -newbuffer test hello");
    WEE_CHECK_MSG_BUFFER("core.test", "", "hello");
    WEE_CMD_CORE("/buffer close test");
    WEE_CMD_CORE("/print -newbuffer test -free -switch hello");
    WEE_CHECK_MSG_BUFFER("core.test", "", "hello");
    WEE_CMD_CORE("/buffer close test");

    /* /print -escape */
    WEE_CMD_CORE("/print -escape hello\\a");
    WEE_CHECK_MSG_CORE("", "hello\a");

    /* /print -y */
    WEE_CMD_CORE("/buffer add -free test");
    WEE_CMD_CORE_ERROR_GENERIC("/print -buffer core.test -y");
    WEE_CMD_CORE_ERROR_GENERIC("/print -buffer core.test -y xxx hello");
    WEE_CMD_CORE("/print -buffer core.test -y 5 hello");
    WEE_CHECK_MSG_BUFFER("core.test", "", "hello");
    WEE_CMD_CORE("/print -buffer core.test -y -1 hello");
    WEE_CHECK_MSG_BUFFER("core.test", "", "hello");
    WEE_CMD_CORE("/buffer close test");

    /* /print -date */
    WEE_CMD_CORE_ERROR_GENERIC("/print -date");
    WEE_CMD_CORE_ERROR_GENERIC("/print -date xxx");
    WEE_CMD_CORE_ERROR_GENERIC("/print -date -x");
    WEE_CMD_CORE_ERROR_GENERIC("/print -date +x");
    WEE_CMD_CORE("/print -date 0 hello");
    WEE_CHECK_MSG_CORE("", "hello");
    WEE_CMD_CORE("/print -date -1 hello");
    WEE_CHECK_MSG_CORE("", "hello");
    WEE_CMD_CORE("/print -date +1 hello");
    WEE_CHECK_MSG_CORE("", "hello");
    WEE_CMD_CORE("/print -date 10:32:05 hello");
    WEE_CHECK_MSG_CORE("", "hello");
    WEE_CMD_CORE("/print -date 2025-10-11T10:32:09.123456Z hello");
    WEE_CHECK_MSG_CORE("", "hello");

    /* /print -tags */
    WEE_CMD_CORE_ERROR_GENERIC("/print -tags");
    WEE_CMD_CORE("/print -tags tag1,tag2,tag3 hello");
    WEE_CHECK_MSG_CORE("", "hello");

    /* /print -action, /print -error, /print -join, /print -network, /print -quit */
    WEE_CMD_CORE("/print -action hello");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ACTION_DEFAULT, "hello");
    WEE_CMD_CORE("/print -error hello");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT, "hello");
    WEE_CMD_CORE("/print -join hello");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_JOIN_DEFAULT, "hello");
    WEE_CMD_CORE("/print -network hello");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_NETWORK_DEFAULT, "hello");
    WEE_CMD_CORE("/print -quit hello");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_QUIT_DEFAULT, "hello");

    /* /print -stdout, /print -stderr */
    WEE_CMD_CORE("/print -stdout hello");
    WEE_CMD_CORE("/print -stderr hello");

    /* /print -beep */
    WEE_CMD_CORE("/print -beep");
}

/*
 * Test functions:
 *   command_proxy
 */

TEST(CoreCommand, Proxy)
{
    WEE_CMD_CORE_ERROR_GENERIC("/proxy xxx");

    /* /proxy, /proxy list */
    WEE_CMD_CORE("/proxy");
    WEE_CHECK_MSG_CORE("", "No proxy defined");
    WEE_CMD_CORE("/proxy list");
    WEE_CHECK_MSG_CORE("", "No proxy defined");

    /* /proxy add, /proxy addreplace, /proxy del */
    WEE_CMD_CORE_MIN_ARGS("/proxy add", "/proxy add");
    WEE_CMD_CORE_MIN_ARGS("/proxy add local", "/proxy add");
    WEE_CMD_CORE_MIN_ARGS("/proxy add local http", "/proxy add");
    WEE_CMD_CORE_MIN_ARGS("/proxy add local http 127.0.0.1", "/proxy add");
    WEE_CMD_CORE_MIN_ARGS("/proxy addreplace", "/proxy addreplace");
    WEE_CMD_CORE_MIN_ARGS("/proxy addreplace local", "/proxy addreplace");
    WEE_CMD_CORE_MIN_ARGS("/proxy addreplace local http", "/proxy addreplace");
    WEE_CMD_CORE_MIN_ARGS("/proxy addreplace local http 127.0.0.1", "/proxy addreplace");
    WEE_CMD_CORE_ERROR_MSG("/proxy add local xxx 127.0.0.1 8888",
                           "Invalid type \"xxx\" for proxy \"local\"");
    WEE_CMD_CORE_ERROR_MSG("/proxy add local http 127.0.0.1 xxx",
                           "Invalid port \"xxx\" for proxy \"local\"");
    WEE_CMD_CORE_ERROR_MSG("/proxy add local http 127.0.0.1 -1",
                           "Invalid port \"-1\" for proxy \"local\"");
    WEE_CMD_CORE_ERROR_MSG("/proxy add local http 127.0.0.1 65536",
                           "Invalid port \"65536\" for proxy \"local\"");
    POINTERS_EQUAL(NULL, proxy_search ("local"));
    WEE_CMD_CORE("/proxy add local http 127.0.0.1 8888");
    WEE_CHECK_MSG_CORE("", "Proxy \"local\" added");
    WEE_CMD_CORE("/proxy list");
    WEE_CHECK_MSG_CORE("", "List of proxies:");
    WEE_CMD_CORE_ERROR_MSG("/proxy add local http 127.0.0.1 8888",
                           "Proxy \"local\" already exists");
    WEE_CMD_CORE("/proxy addreplace local http 127.0.0.1 9999");
    WEE_CHECK_MSG_CORE("", "Proxy \"local\" updated");
    WEE_CMD_CORE("/proxy addreplace local http 127.0.0.1 9999 user password");
    WEE_CHECK_MSG_CORE("", "Proxy \"local\" updated");
    /* Replace with invalid type or port: the proxy is kept. */
    WEE_CMD_CORE_ERROR_MSG("/proxy addreplace local xxx 127.0.0.1 8888",
                           "Invalid type \"xxx\" for proxy \"local\"");
    CHECK(proxy_search ("local"));
    WEE_CMD_CORE_ERROR_MSG("/proxy addreplace local http 127.0.0.1 xxx",
                           "Invalid port \"xxx\" for proxy \"local\"");
    CHECK(proxy_search ("local"));
    WEE_CMD_CORE_ERROR_MSG("/proxy addreplace local http 127.0.0.1 99999",
                           "Invalid port \"99999\" for proxy \"local\"");
    LONGS_EQUAL(9999,
                CONFIG_INTEGER(proxy_search ("local")->options[PROXY_OPTION_PORT]));
    WEE_CMD_CORE("/proxy del local");
    WEE_CHECK_MSG_CORE("", "Proxy \"local\" deleted");

    /* /proxy set */
    WEE_CMD_CORE("/proxy add local http 127.0.0.1 9999 user password");
    WEE_CMD_CORE_MIN_ARGS("/proxy set", "/proxy set");
    WEE_CMD_CORE_MIN_ARGS("/proxy set local", "/proxy set");
    WEE_CMD_CORE_MIN_ARGS("/proxy set local name", "/proxy set");
    WEE_CMD_CORE_ERROR_MSG("/proxy set local xxx yyy",
                           "Unable to set option \"xxx\" for proxy \"local\"");
    WEE_CMD_CORE("/proxy set local name local2");
    WEE_CMD_CORE_ERROR_MSG("/proxy set local name local2", "Proxy \"local\" not found");
    WEE_CMD_CORE("/proxy add local3 http 127.0.0.1 9999");
    WEE_CMD_CORE_ERROR_MSG("/proxy set local2 name local3",
                           "Unable to set option \"name\" for proxy \"local2\"");
    WEE_CMD_CORE("/proxy del local3");
    WEE_CMD_CORE_ERROR_MSG("/proxy set local2 type xxx",
                           "Unable to set option \"type\" for proxy \"local2\"");
    WEE_CMD_CORE_ERROR_MSG("/proxy set local2 port 65536",
                           "Unable to set option \"port\" for proxy \"local2\"");
    WEE_CMD_CORE("/proxy set local2 type socks4");
    WEE_CMD_CORE("/proxy set local2 ipv6 disable");
    WEE_CMD_CORE("/proxy set local2 address localhost");
    WEE_CMD_CORE("/proxy set local2 port 1234");
    WEE_CMD_CORE("/proxy set local2 username user2");
    WEE_CMD_CORE("/proxy set local2 password password2");
    WEE_CMD_CORE("/proxy del local2");
}

/*
 * Test functions:
 *   command_quit
 */

TEST(CoreCommand, Quit)
{
    /* Upgrade scheduled: command is ignored. */
    upgrade_weechat_schedule (NULL, 1);
    WEE_CMD_CORE("/quit -yes");
    LONGS_EQUAL(0, weechat_quit);
    LONGS_EQUAL(1, upgrade_pending);
    upgrade_weechat_cancel ();
}

/*
 * Test functions:
 *   command_reload
 */

TEST(CoreCommand, Reload)
{
    WEE_CMD_CORE("/save");
    WEE_CMD_CORE("/reload");
    WEE_CHECK_MSG_CORE("", "Options reloaded from sec.conf");
    WEE_CHECK_MSG_CORE("", "Options reloaded from weechat.conf");
    WEE_CHECK_MSG_CORE("", "Options reloaded from plugins.conf");
    WEE_CHECK_MSG_CORE("", "Options reloaded from charset.conf");
}

/*
 * Test functions:
 *   command_repeat_exec
 *   command_repeat_timer_cb
 *   command_repeat
 */

TEST(CoreCommand, Repeat)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_hook *ptr_hook;

    WEE_CMD_CORE_MIN_ARGS("/repeat", "/repeat");
    WEE_CMD_CORE_MIN_ARGS("/repeat 2", "/repeat");

    /* /repeat <count> */
    WEE_CMD_CORE_ERROR_MSG("/repeat xxx /yyy", "Invalid number: \"xxx\"");
    WEE_CMD_CORE("/repeat 2 /print test ${repeat_index}");
    WEE_CHECK_MSG_CORE("", "test 1");
    WEE_CHECK_MSG_CORE("", "test 2");

    /* /repeat -interval */
    WEE_CMD_CORE_MIN_ARGS("/repeat -interval", "/repeat");
    WEE_CMD_CORE_ERROR_GENERIC("/repeat -interval xxx 2 /yyy");
    WEE_CMD_CORE("/repeat -interval 0 2 /print test");
    WEE_CHECK_MSG_CORE("", "test");
    WEE_CMD_CORE("/repeat -interval 0 2 /print test ${repeat_index}");
    WEE_CHECK_MSG_CORE("", "test 1");
    WEE_CHECK_MSG_CORE("", "test 2");

    /* Invalid count. */
    WEE_CMD_CORE_ERROR_MSG("/repeat 0 /print test", "Invalid number: \"0\"");
    WEE_CMD_CORE_ERROR_MSG("/repeat -1 /print test",
                           "Invalid number: \"-1\"");
    WEE_CMD_CORE_ERROR_MSG("/repeat -interval 1 /print",
                           "Invalid number: \"-interval\"");
    WEE_CMD_CORE_ERROR_MSG("/repeat -interval 1 0 /print test",
                           "Invalid number: \"0\"");

    /* Variables. */
    WEE_CMD_CORE("/repeat 3 /print ${repeat_count} ${repeat_index} "
                 "${repeat_index0} ${repeat_revindex} ${repeat_revindex0} "
                 "${repeat_first} ${repeat_last}");
    WEE_CHECK_MSG_CORE("", "3 1 0 3 2 1 0");
    WEE_CHECK_MSG_CORE("", "3 2 1 2 1 0 0");
    WEE_CHECK_MSG_CORE("", "3 3 2 1 0 0 1");

    /* Execution once: no timer. */
    ptr_hook = last_weechat_hook[HOOK_TYPE_TIMER];
    WEE_CMD_CORE("/repeat -interval 1h 1 /print test once");
    WEE_CHECK_MSG_CORE("", "test once");
    POINTERS_EQUAL(ptr_hook, last_weechat_hook[HOOK_TYPE_TIMER]);

    /* Interval lower than 1 millisecond: all executions now. */
    WEE_CMD_CORE("/repeat -interval 1us 2 /print test us ${repeat_index}");
    WEE_CHECK_MSG_CORE("", "test us 1");
    WEE_CHECK_MSG_CORE("", "test us 2");
    POINTERS_EQUAL(ptr_hook, last_weechat_hook[HOOK_TYPE_TIMER]);

    /* Interval: first execution now, then with a timer. */
    WEE_CMD_CORE("/repeat -interval 2h 3 /print test timer ${repeat_index}");
    WEE_CHECK_MSG_CORE("", "test timer 1");
    POINTERS_EQUAL(NULL, record_search ("core.weechat", "", "test timer 2",
                                        NULL));
    ptr_hook = last_weechat_hook[HOOK_TYPE_TIMER];
    CHECK(ptr_hook);
    POINTERS_EQUAL(&command_repeat_timer_cb, HOOK_TIMER(ptr_hook, callback));
    LONGS_EQUAL(2 * 3600 * 1000, HOOK_TIMER(ptr_hook, interval));
    LONGS_EQUAL(2, HOOK_TIMER(ptr_hook, remaining_calls));
    record_start ();
    (void) (HOOK_TIMER(ptr_hook, callback)) (ptr_hook->callback_pointer,
                                             NULL, 1);
    WEE_CHECK_MSG_CORE("", "test timer 2");
    (void) (HOOK_TIMER(ptr_hook, callback)) (ptr_hook->callback_pointer,
                                             NULL, 0);
    WEE_CHECK_MSG_CORE("", "test timer 3");
    record_stop ();
    unhook (ptr_hook);

    /* Buffer closed before next executions: command not executed. */
    ptr_buffer = gui_buffer_new_user ("test_repeat", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(ptr_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                command_record ("core.test_repeat",
                                "/repeat -interval 1h 3 /print -core "
                                "test closed ${repeat_index}"));
    WEE_CHECK_MSG_CORE("", "test closed 1");
    ptr_hook = last_weechat_hook[HOOK_TYPE_TIMER];
    CHECK(ptr_hook);
    POINTERS_EQUAL(&command_repeat_timer_cb, HOOK_TIMER(ptr_hook, callback));
    gui_buffer_close (ptr_buffer);
    record_start ();
    (void) (HOOK_TIMER(ptr_hook, callback)) (ptr_hook->callback_pointer,
                                             NULL, 1);
    (void) (HOOK_TIMER(ptr_hook, callback)) (ptr_hook->callback_pointer,
                                             NULL, 0);
    record_stop ();
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "^test closed"));
    unhook (ptr_hook);
}

/*
 * Test functions:
 *   command_reset
 */

TEST(CoreCommand, Reset)
{
    WEE_CMD_CORE_MIN_ARGS("/reset", "/reset");
    WEE_CMD_CORE_MIN_ARGS("/reset -mask", "/reset -mask");
    WEE_CMD_CORE_ERROR_MSG("/reset -mask *",
                           "Reset of all options is not allowed");

    /* Option not found, or with default value. */
    WEE_CMD_CORE("/reset weechat.look.xxx");
    WEE_CHECK_MSG_CORE("", "Options reset: 0");
    WEE_CMD_CORE("/reset weechat.look.scroll_amount");
    WEE_CHECK_MSG_CORE("", "Options reset: 0");

    /* Reset one option. */
    config_file_option_set (config_look_scroll_amount, "5", 1);
    WEE_CMD_CORE("/reset weechat.look.scroll_amount");
    LONGS_EQUAL(3, CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CHECK_MSG_CORE("", "Option reset: weechat.look.scroll_amount = 3");
    WEE_CHECK_MSG_CORE("", "Options reset: 1");

    /* Reset options with a mask. */
    config_file_option_set (config_look_scroll_amount, "5", 1);
    config_file_option_set (config_look_scroll_page_percent, "50", 1);
    WEE_CMD_CORE("/reset -mask weechat.look.scroll_*");
    LONGS_EQUAL(3, CONFIG_INTEGER(config_look_scroll_amount));
    LONGS_EQUAL(100, CONFIG_INTEGER(config_look_scroll_page_percent));
    WEE_CHECK_MSG_CORE("", "Option reset: weechat.look.scroll_amount = 3");
    WEE_CHECK_MSG_CORE("", "Option reset: weechat.look.scroll_page_percent "
                       "= 100");
    WEE_CHECK_MSG_CORE("", "Options reset: 2");
}

/*
 * Test functions:
 *   command_save
 */

TEST(CoreCommand, Save)
{
    struct t_config_file *ptr_config;
    char path[PATH_MAX], *filename, message[PATH_MAX + 64];
    struct stat st;

    ptr_config = config_file_new (NULL, "test_save", NULL, NULL, NULL);
    CHECK(ptr_config);
    snprintf (path, sizeof (path), "%s/test_save.conf", weechat_config_dir);
    unlink (path);

    /* Unknown configuration file. */
    WEE_CMD_CORE("/save xxx");
    WEE_CHECK_MSG_CORE("", "Unknown configuration file \"xxx\"");

    /* Save one file. */
    WEE_CMD_CORE("/save test_save");
    WEE_CHECK_MSG_CORE("", "Options saved to test_save.conf");
    LONGS_EQUAL(0, stat (path, &st));
    unlink (path);

    /* Save multiple files, including an unknown one. */
    WEE_CMD_CORE("/save test_save xxx");
    WEE_CHECK_MSG_CORE("", "Options saved to test_save.conf");
    WEE_CHECK_MSG_CORE("", "Unknown configuration file \"xxx\"");
    LONGS_EQUAL(0, stat (path, &st));
    unlink (path);

    /* Save all files. */
    WEE_CMD_CORE("/save");
    WEE_CHECK_MSG_CORE("", "Options saved to weechat.conf");
    WEE_CHECK_MSG_CORE("", "Options saved to test_save.conf");
    LONGS_EQUAL(0, stat (path, &st));
    unlink (path);

    /* Error: file can not be written. */
    filename = ptr_config->filename;
    ptr_config->filename = strdup ("nonexistent_dir/test_save.conf");
    WEE_CMD_CORE("/save test_save");
    snprintf (message, sizeof (message),
              "Failed to save options to %s", ptr_config->filename);
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT, message);
    free (ptr_config->filename);
    ptr_config->filename = filename;

    config_file_free (ptr_config);
}

/*
 * Test functions:
 *   command_secure
 */

TEST(CoreCommand, Secure)
{
    char *old_passphrase, *passphrase_too_long, *command, *value;

    /* Save current passphrase, start without passphrase and data. */
    old_passphrase = (secure_passphrase) ? strdup (secure_passphrase) : NULL;
    free (secure_passphrase);
    secure_passphrase = NULL;
    hashtable_remove_all (secure_hashtable_data);
    hashtable_remove_all (secure_hashtable_data_encrypted);

    WEE_CMD_CORE_ERROR_GENERIC("/secure xxx");

    /* Open secured data buffer, toggle values. */
    WEE_CMD_CORE("/secure");
    CHECK(secure_buffer);
    LONGS_EQUAL(0, secure_buffer_display_values);
    WEE_CMD_CORE("/secure toggle_values");
    LONGS_EQUAL(1, secure_buffer_display_values);
    WEE_CMD_CORE("/secure toggle_values");
    LONGS_EQUAL(0, secure_buffer_display_values);
    gui_buffer_close (secure_buffer);
    WEE_CMD_CORE("/secure toggle_values");
    LONGS_EQUAL(0, secure_buffer_display_values);

    /* Set secured data (without passphrase). */
    WEE_CMD_CORE_MIN_ARGS("/secure set", "/secure set");
    WEE_CMD_CORE_MIN_ARGS("/secure set name1", "/secure set");
    WEE_CMD_CORE("/secure set name1 value 1");
    WEE_CHECK_MSG_CORE("", "Secured data \"name1\" set");
    WEE_CHECK_MSG_CORE("", "Options saved to sec.conf");
    STRCMP_EQUAL("value 1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    WEE_CMD_CORE("/secure set name1 value 1b");
    STRCMP_EQUAL("value 1b",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));

    /* Add, change, delete passphrase. */
    WEE_CMD_CORE_MIN_ARGS("/secure passphrase", "/secure passphrase");
    WEE_CMD_CORE("/secure passphrase -delete");
    WEE_CHECK_MSG_CORE("", "Passphrase is not set");
    WEE_CMD_CORE("/secure passphrase my secret");
    WEE_CHECK_MSG_CORE("", "Passphrase added");
    WEE_CHECK_MSG_CORE("", "Options saved to sec.conf");
    STRCMP_EQUAL("my secret", secure_passphrase);
    WEE_CMD_CORE("/secure passphrase my secret 2");
    WEE_CHECK_MSG_CORE("", "Passphrase changed");
    STRCMP_EQUAL("my secret 2", secure_passphrase);
    WEE_CMD_CORE("/secure passphrase -delete");
    WEE_CHECK_MSG_CORE("", "Passphrase deleted");
    WEE_CHECK_MSG_CORE("", "Options saved to sec.conf");
    POINTERS_EQUAL(NULL, secure_passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);

    /* Passphrase too long. */
    passphrase_too_long = (char *)malloc (SECURE_PASSPHRASE_MAX_LENGTH + 2);
    CHECK(passphrase_too_long);
    memset (passphrase_too_long, 'a', SECURE_PASSPHRASE_MAX_LENGTH + 1);
    passphrase_too_long[SECURE_PASSPHRASE_MAX_LENGTH + 1] = '\0';
    string_asprintf (&command, "/secure passphrase %s", passphrase_too_long);
    CHECK(command);
    WEE_CMD_CORE_ERROR_MSG(command,
                           "Passphrase is too long (max length: 4096)");
    POINTERS_EQUAL(NULL, secure_passphrase);
    free (command);
    passphrase_too_long[SECURE_PASSPHRASE_MAX_LENGTH] = '\0';
    string_asprintf (&command, "/secure passphrase %s", passphrase_too_long);
    CHECK(command);
    WEE_CMD_CORE(command);
    STRCMP_EQUAL(passphrase_too_long, secure_passphrase);
    free (command);
    free (passphrase_too_long);

    /* Passphrase with an external command: a warning is displayed. */
    config_file_option_set (secure_config_crypt_passphrase_command,
                            "echo test", 1);
    WEE_CMD_CORE("/secure passphrase test");
    WEE_CHECK_MSG_REGEX_CORE("^Important: an external program is configured "
                             "to read the passphrase on startup");
    config_file_option_reset (secure_config_crypt_passphrase_command, 1);

    /* Delete secured data. */
    WEE_CMD_CORE_MIN_ARGS("/secure del", "/secure del");
    WEE_CMD_CORE_ERROR_MSG("/secure del xxx", "Secured data \"xxx\" not found");
    WEE_CMD_CORE("/secure del name1");
    WEE_CHECK_MSG_CORE("", "Secured data \"name1\" deleted");
    WEE_CHECK_MSG_CORE("", "Options saved to sec.conf");
    POINTERS_EQUAL(NULL, hashtable_get (secure_hashtable_data, "name1"));

    /* Decrypt: no encrypted data. */
    WEE_CMD_CORE_MIN_ARGS("/secure decrypt", "/secure decrypt");
    WEE_CMD_CORE("/secure decrypt test");
    WEE_CHECK_MSG_CORE("", "There is no encrypted data");

    /* Encrypted data: other actions are not allowed. */
    value = test_secure_encrypt_base16 ("pass 1", "secret value");
    CHECK(value);
    hashtable_set (secure_hashtable_data_encrypted, "name2", value);
    free (value);
    WEE_CMD_CORE_ERROR_MSG("/secure set name3 value3",
                           "You must decrypt data still encrypted before "
                           "doing any operation on secured data or passphrase");
    WEE_CMD_CORE_ERROR_MSG("/secure passphrase test",
                           "You must decrypt data still encrypted before "
                           "doing any operation on secured data or passphrase");

    /* Decrypt with wrong passphrase, then with right passphrase. */
    WEE_CMD_CORE_ERROR_MSG("/secure decrypt wrong",
                           "Failed to decrypt data: wrong passphrase?");
    LONGS_EQUAL(1, secure_hashtable_data_encrypted->items_count);
    STRCMP_EQUAL("test", secure_passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    WEE_CMD_CORE("/secure decrypt pass 1");
    WEE_CHECK_MSG_CORE("", "Encrypted data has been successfully decrypted");
    LONGS_EQUAL(0, secure_hashtable_data_encrypted->items_count);
    STRCMP_EQUAL("secret value",
                 (const char *)hashtable_get (secure_hashtable_data, "name2"));
    STRCMP_EQUAL("pass 1", secure_passphrase);
    STRCMP_EQUAL("pass 1", secure_kdf_key_saved.passphrase);

    /*
     * Decrypt data in old format (encrypted by WeeChat ≤ 4.10) with another
     * passphrase: the key saved with the previous passphrase is freed.
     */
    hashtable_set (secure_hashtable_data_encrypted, "name3",
                   "8CB899DD2CC1C7910EB768C96CFF4679F2F1321C39B288E30FBE29A2"
                   "2E44C4E87AE8231E97C09B8496F91E8C3FEFA6EF983DEB48EB837BA96"
                   "43FB3E1C193DDFF4C4A");
    WEE_CMD_CORE("/secure decrypt this_is_a_secret_passphrase");
    WEE_CHECK_MSG_CORE("", "Encrypted data has been successfully decrypted");
    STRCMP_EQUAL("this_is_a_secret_password",
                 (const char *)hashtable_get (secure_hashtable_data, "name3"));
    STRCMP_EQUAL("this_is_a_secret_passphrase", secure_passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    hashtable_remove (secure_hashtable_data, "name3");

    /*
     * Decrypt data with invalid parameters of Argon2id (time cost too high):
     * the error is displayed and the data is kept encrypted.
     */
    value = test_secure_encrypt_base16 ("pass 1", "secret value");
    CHECK(value);
    memcpy (value + 16, "00000009", 8);
    hashtable_set (secure_hashtable_data_encrypted, "name5", value);
    free (value);
    WEE_CMD_CORE_ERROR_MSG("/secure decrypt pass 1",
                           "Failed to decrypt data: wrong passphrase?");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT,
                       "Failed to decrypt data \"name5\" "
                       "(decrypt error: key derivation)");
    LONGS_EQUAL(1, secure_hashtable_data_encrypted->items_count);

    /* Another data can be decrypted: some data is still encrypted. */
    value = test_secure_encrypt_base16 ("pass 1", "secret value 6");
    CHECK(value);
    hashtable_set (secure_hashtable_data_encrypted, "name6", value);
    free (value);
    WEE_CMD_CORE("/secure decrypt pass 1");
    WEE_CHECK_MSG_CORE("", "Encrypted data has been successfully decrypted");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT,
                       "Some data could not be decrypted and is still "
                       "encrypted (use /secure decrypt again, or "
                       "/secure decrypt -discard to delete it)");
    STRCMP_EQUAL("secret value 6",
                 (const char *)hashtable_get (secure_hashtable_data, "name6"));
    LONGS_EQUAL(1, secure_hashtable_data_encrypted->items_count);
    CHECK(hashtable_has_key (secure_hashtable_data_encrypted, "name5"));
    hashtable_remove (secure_hashtable_data, "name6");

    /* Discard encrypted data. */
    hashtable_set (secure_hashtable_data_encrypted, "name4", "0123");
    WEE_CMD_CORE("/secure decrypt -discard");
    WEE_CHECK_MSG_CORE("", "All encrypted data has been deleted");
    LONGS_EQUAL(0, secure_hashtable_data_encrypted->items_count);

    /* Delete last data (file saved without data), restore passphrase. */
    WEE_CMD_CORE("/secure del name2");
    LONGS_EQUAL(0, secure_hashtable_data->items_count);
    free (secure_passphrase);
    secure_passphrase = old_passphrase;
}

/*
 * Test functions:
 *   command_set
 */

TEST(CoreCommand, Set)
{
    struct t_config_option *ptr_option;
    char *value;

    /* Display options in core buffer (not in fset buffer). */
    config_file_search_with_string ("fset.look.condition_catch_set",
                                    NULL, NULL, &ptr_option, NULL);
    if (ptr_option)
        config_file_option_set (ptr_option, "", 1);

    WEE_CMD_CORE("/set weechat.look.scroll_amount");
    WEE_CHECK_MSG_CORE("", "[look] (weechat.conf)");
    WEE_CHECK_MSG_CORE("", "  weechat.look.scroll_amount = 3");
    WEE_CHECK_MSG_CORE("", "1 option (matching with \"weechat.look.scroll_amount\")");
    WEE_CMD_CORE("/set weechat.look.scroll_*");
    WEE_CHECK_MSG_CORE("", "  weechat.look.scroll_amount = 3");
    WEE_CHECK_MSG_CORE("", "  weechat.look.scroll_page_percent = 100");
    WEE_CHECK_MSG_REGEX_CORE("^[0-9]+ options \\(matching with "
                             "\"weechat\\.look\\.scroll_\\*\"\\)$");
    WEE_CMD_CORE("/set weechat.look.xxx_*");
    WEE_CHECK_MSG_CORE(GUI_CHAT_PREFIX_ERROR_DEFAULT,
                       "Option \"weechat.look.xxx_*\" not found (tip: you can "
                       "use wildcard \"*\" in option to see a sublist)");

    /* Set option. */
    WEE_CMD_CORE("/set weechat.look.scroll_amount 5");
    LONGS_EQUAL(5, CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CHECK_MSG_CORE("", "Option changed: weechat.look.scroll_amount = 5  "
                       "(default: 3)");
    WEE_CMD_CORE("/set weechat.look.scroll_amount 5");
    WEE_CHECK_MSG_CORE("", "Option unchanged: weechat.look.scroll_amount = 5  "
                       "(default: 3)");
    WEE_CMD_CORE("/set weechat.look.scroll_amount ++2");
    LONGS_EQUAL(7, CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CMD_CORE_ERROR_MSG(
        "/set weechat.look.scroll_amount xxx",
        "Failed to set option \"weechat.look.scroll_amount\"");
    LONGS_EQUAL(7, CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CMD_CORE_ERROR_MSG("/set weechat.look.xxx 1",
                           "Option \"weechat.look.xxx\" not found");

    /* Display only changed options. */
    WEE_CMD_CORE("/set diff weechat.look.scroll_*");
    WEE_CHECK_MSG_CORE("", "  weechat.look.scroll_amount = 7  (default: 3)");
    WEE_CHECK_MSG_CORE("", "1 option with value changed (matching with "
                       "\"weechat.look.scroll_*\")");
    POINTERS_EQUAL(NULL,
                   record_search_msg_regex ("core.weechat",
                                            "scroll_page_percent"));
    WEE_CMD_CORE("/set diff weechat.look.scroll_* weechat.look.xxx");
    WEE_CHECK_MSG_CORE("", "1 option with value changed");
    config_file_option_reset (config_look_scroll_amount, 1);
    WEE_CMD_CORE("/set diff weechat.look.scroll_*");
    WEE_CHECK_MSG_CORE("", "0 options with value changed (matching with "
                       "\"weechat.look.scroll_*\")");
    WEE_CMD_CORE("/set diff weechat.look.scroll_amount "
                 "weechat.look.scroll_page_percent");
    WEE_CHECK_MSG_CORE("", "0 options with value changed (matching with "
                       "\"weechat.look.scroll_amount\")");
    WEE_CHECK_MSG_CORE("", "0 options with value changed (matching with "
                       "\"weechat.look.scroll_page_percent\")");
    WEE_CHECK_MSG_CORE("", "0 options with value changed");
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "not found"));

    /* String option, with quotes. */
    WEE_CMD_CORE("/set weechat.look.item_buffer_filter \"a b\"");
    STRCMP_EQUAL("a b", CONFIG_STRING(config_look_item_buffer_filter));
    WEE_CHECK_MSG_CORE("", "Option changed: weechat.look.item_buffer_filter = "
                       "\"a b\"  (default: \"*\")");
    WEE_CMD_CORE("/set weechat.look.item_buffer_filter ''");
    STRCMP_EQUAL("", CONFIG_STRING(config_look_item_buffer_filter));
    config_file_option_reset (config_look_item_buffer_filter, 1);

    /* New option in plugins.var. */
    WEE_CMD_CORE("/set plugins.var.test.set_option \"value\"");
    config_file_search_with_string ("plugins.var.test.set_option", NULL, NULL,
                                    &ptr_option, NULL);
    CHECK(ptr_option);
    STRCMP_EQUAL("value", CONFIG_STRING(ptr_option));
    WEE_CHECK_MSG_CORE("", "Option created: plugins.var.test.set_option = "
                       "\"value\"");
    WEE_CMD_CORE("/unset plugins.var.test.set_option");

    /* Null value, inherited value. */
    WEE_CMD_CORE("/mute /server add test_set 127.0.0.1");
    WEE_CMD_CORE("/set irc.server.test_set.nicks \"alice\"");
    WEE_CHECK_MSG_REGEX_CORE("^Option changed: irc\\.server\\.test_set\\.nicks "
                             "= \"alice\"  \\(default if null: \"\\$\\{username\\}");
    WEE_CMD_CORE("/set irc.server.test_set.nicks null");
    config_file_search_with_string ("irc.server.test_set.nicks", NULL, NULL,
                                    &ptr_option, NULL);
    CHECK(ptr_option);
    POINTERS_EQUAL(NULL, ptr_option->value);
    WEE_CHECK_MSG_REGEX_CORE("^Option changed: irc\\.server\\.test_set\\.nicks "
                             "= null -> ");
    WEE_CMD_CORE("/mute /server del test_set");

    /* Environment variables. */
    WEE_CMD_CORE("/set env");
    WEE_CMD_CORE("/set env WEECHAT_TEST_SET_ENV");
    WEE_CHECK_MSG_CORE("", "Environment variable \"WEECHAT_TEST_SET_ENV\" is "
                       "not defined");
    WEE_CMD_CORE("/set env WEECHAT_TEST_SET_ENV \"test value\"");
    WEE_CHECK_MSG_CORE("", "WEECHAT_TEST_SET_ENV=test value");
    value = getenv ("WEECHAT_TEST_SET_ENV");
    STRCMP_EQUAL("test value", value);
    WEE_CMD_CORE("/set env WEECHAT_TEST_SET_ENV");
    WEE_CHECK_MSG_CORE("", "WEECHAT_TEST_SET_ENV=test value");
    WEE_CMD_CORE("/set env WEECHAT_TEST_SET_ENV \"\"");
    WEE_CHECK_MSG_CORE("", "Variable \"WEECHAT_TEST_SET_ENV\" unset");
    POINTERS_EQUAL(NULL, getenv ("WEECHAT_TEST_SET_ENV"));

    config_file_search_with_string ("fset.look.condition_catch_set",
                                    NULL, NULL, &ptr_option, NULL);
    if (ptr_option)
        config_file_option_reset (ptr_option, 1);
}

TEST(CoreCommand, Sys)
{
    WEE_CMD_CORE_MIN_ARGS("/sys", "/sys");
    WEE_CMD_CORE_ERROR_GENERIC("/sys xxx");

    /* /sys get */
    WEE_CMD_CORE_ERROR_GENERIC("/sys get xxx");
    WEE_CMD_CORE("/sys get rlimit");
    WEE_CHECK_MSG_CORE("", "Resource limits (see \"man getrlimit\" for help):");
    WEE_CMD_CORE("/sys get rusage");
    WEE_CHECK_MSG_CORE("", "Resource usage (see \"man getrusage\" for help):");

    /* /sys suspend */
    /* TODO: write tests. */

    /* /sys malloc_trim */
#ifdef HAVE_MALLOC_TRIM
    WEE_CMD_CORE_ERROR_GENERIC("/sys malloc_trim xxx");
    WEE_CMD_CORE_ERROR_GENERIC("/sys malloc_trim -10");
    WEE_CMD_CORE("/sys malloc_trim 512");
    WEE_CMD_CORE("/sys malloc_trim");
#else
    WEE_CMD_CORE_ERROR_MSG(
        "/sys malloc_trim",
        "Function \"malloc_trim\" is not available on this system");
#endif

    /* /sys waitpid */
    WEE_CMD_CORE_ERROR_GENERIC("/sys waitpid xxx");
    WEE_CMD_CORE("/sys waitpid 3");
}

/*
 * Delete files "*.theme" created by tests in directory "themes".
 */

void
test_command_theme_delete_files ()
{
    char path[PATH_MAX];
    DIR *dir;
    struct dirent *entry;
    int length;

    snprintf (path, sizeof (path), "%s/themes", weechat_config_dir);
    dir = opendir (path);
    if (!dir)
        return;
    while ((entry = readdir (dir)) != NULL)
    {
        length = strlen (entry->d_name);
        if ((length > 6)
            && (strcmp (entry->d_name + length - 6, ".theme") == 0)
            && ((strncmp (entry->d_name, "test_", 5) == 0)
                || (strncmp (entry->d_name, "backup-", 7) == 0)))
        {
            snprintf (path, sizeof (path), "%s/themes/%s",
                      weechat_config_dir, entry->d_name);
            unlink (path);
        }
    }
    closedir (dir);
}

/*
 * Test functions:
 *   command_theme_collect_file_cb
 *   command_theme_strcmp_cb
 *   command_theme
 */

TEST(CoreCommand, Theme)
{
    struct t_theme *old_themes, *old_last_theme, *ptr_theme;
    struct t_hashtable *overrides;
    char *path, message[PATH_MAX + 64];

    /* Use an empty theme registry and no theme file. */
    old_themes = themes;
    old_last_theme = last_theme;
    themes = NULL;
    last_theme = NULL;
    test_command_theme_delete_files ();
    config_file_option_set (config_look_theme_backup, "off", 1);

    WEE_CMD_CORE_ERROR_GENERIC("/theme xxx");

    /* No theme. */
    WEE_CMD_CORE("/theme");
    WEE_CHECK_MSG_CORE("", "No theme available");

    /* Register a theme. */
    overrides = hashtable_new (8, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(overrides);
    hashtable_set (overrides, "weechat.color.chat_time", "red");
    hashtable_set (overrides, "weechat.color.chat_delimiters", "blue");
    ptr_theme = theme_register (NULL, NULL, "test_builtin", overrides);
    hashtable_free (overrides);
    CHECK(ptr_theme);
    free (ptr_theme->description);
    ptr_theme->description = strdup ("Test theme");

    /* List themes. */
    WEE_CMD_CORE("/theme list");
    WEE_CHECK_MSG_CORE("", "Themes:");
    WEE_CHECK_MSG_CORE("", "     test_builtin: Test theme");

    /* Info on a theme. */
    WEE_CMD_CORE_MIN_ARGS("/theme info", "/theme info");
    WEE_CMD_CORE_ERROR_MSG("/theme info xxx", "Theme \"xxx\" not found");
    WEE_CMD_CORE("/theme info test_builtin");
    WEE_CHECK_MSG_CORE("", "Theme \"test_builtin\":");
    WEE_CHECK_MSG_CORE("", "  source: built-in (in-memory)");
    WEE_CHECK_MSG_CORE("", "  description: Test theme");
    WEE_CHECK_MSG_CORE("", "  overrides: 2");

    /* Apply a theme. */
    WEE_CMD_CORE_MIN_ARGS("/theme apply", "/theme apply");
    WEE_CMD_CORE_MIN_ARGS("/theme apply -default", "/theme apply -default");
    WEE_CMD_CORE_ERROR_MSG("/theme apply xxx", "Theme \"xxx\" not found");
    WEE_CMD_CORE("/theme apply test_builtin");
    STRCMP_EQUAL("red",
                 gui_color_get_name (CONFIG_COLOR(config_color_chat_time)));
    STRCMP_EQUAL("blue",
                 gui_color_get_name (
                     CONFIG_COLOR(config_color_chat_delimiters)));
    STRCMP_EQUAL("test_builtin", CONFIG_STRING(config_look_theme));
    WEE_CMD_CORE("/theme list");
    WEE_CHECK_MSG_CORE("", "  -> test_builtin: Test theme");

    /* Reset themable options matching a mask. */
    WEE_CMD_CORE("/theme reset weechat.color.chat_time");
    STRCMP_EQUAL("default",
                 gui_color_get_name (CONFIG_COLOR(config_color_chat_time)));
    STRCMP_EQUAL("blue",
                 gui_color_get_name (
                     CONFIG_COLOR(config_color_chat_delimiters)));
    STRCMP_EQUAL("test_builtin", CONFIG_STRING(config_look_theme));

    /* Apply only options with default value, then apply with a mask. */
    WEE_CMD_CORE("/theme apply -default test_builtin");
    STRCMP_EQUAL("red",
                 gui_color_get_name (CONFIG_COLOR(config_color_chat_time)));
    WEE_CMD_CORE("/theme reset");
    STRCMP_EQUAL("default",
                 gui_color_get_name (CONFIG_COLOR(config_color_chat_time)));
    LONGS_EQUAL(CONFIG_COLOR_DEFAULT(config_color_chat_delimiters),
                CONFIG_COLOR(config_color_chat_delimiters));
    STRCMP_EQUAL("", CONFIG_STRING(config_look_theme));
    WEE_CMD_CORE("/theme apply test_builtin weechat.color.chat_delimiters");
    STRCMP_EQUAL("default",
                 gui_color_get_name (CONFIG_COLOR(config_color_chat_time)));
    STRCMP_EQUAL("blue",
                 gui_color_get_name (
                     CONFIG_COLOR(config_color_chat_delimiters)));
    STRCMP_EQUAL("", CONFIG_STRING(config_look_theme));
    WEE_CMD_CORE("/theme reset");

    /* Save a theme to a file. */
    WEE_CMD_CORE_MIN_ARGS("/theme save", "/theme save");
    WEE_CMD_CORE_ERROR_MSG("/theme save test_builtin",
                           "Name \"test_builtin\" is reserved for a "
                           "built-in theme");
    WEE_CMD_CORE_ERROR_MSG("/theme save backup-test",
                           "Name \"backup-test\" is reserved for automatic "
                           "backups");
    config_file_option_set (config_color_chat_time, "green", 1);
    WEE_CMD_CORE("/theme save test_file1");
    path = theme_user_file_path ("test_file1");
    CHECK(path);
    snprintf (message, sizeof (message), "Theme saved to: %s", path);
    WEE_CHECK_MSG_CORE("", message);
    LONGS_EQUAL(0, access (path, F_OK));
    WEE_CMD_CORE("/theme reset");

    /* List themes, including files. */
    WEE_CMD_CORE("/theme list");
    WEE_CHECK_MSG_CORE("", "     test_builtin: Test theme");
    WEE_CHECK_MSG_CORE("", "     test_file1 (file)");

    /* Info on a theme file. */
    WEE_CMD_CORE("/theme info test_file1");
    WEE_CHECK_MSG_CORE("", "Theme \"test_file1\":");
    snprintf (message, sizeof (message), "  source: %s", path);
    WEE_CHECK_MSG_CORE("", message);
    free (path);

    /* Apply a theme file. */
    WEE_CMD_CORE("/theme apply test_file1");
    STRCMP_EQUAL("green",
                 gui_color_get_name (CONFIG_COLOR(config_color_chat_time)));
    STRCMP_EQUAL("test_file1", CONFIG_STRING(config_look_theme));
    WEE_CMD_CORE("/theme list");
    WEE_CHECK_MSG_CORE("", "  -> test_file1 (file)");

    /* Reset with a backup of the current state. */
    config_file_option_set (config_look_theme_backup, "on", 1);
    WEE_CMD_CORE("/theme reset");
    STRCMP_EQUAL("default",
                 gui_color_get_name (CONFIG_COLOR(config_color_chat_time)));
    WEE_CHECK_MSG_REGEX_CORE("^Previous state saved as theme "
                             "\"backup-[^\"]+\"; to restore: "
                             "/theme apply backup-");
    config_file_option_set (config_look_theme_backup, "off", 1);
    WEE_CMD_CORE("/theme list");
    POINTERS_EQUAL(NULL,
                   record_search_msg_regex ("core.weechat",
                                            "^     backup-.* \\(file\\)$"));
    WEE_CMD_CORE("/theme list -backups");
    WEE_CHECK_MSG_REGEX_CORE("^     backup-.* \\(file\\)$");

    /* Rename a theme file. */
    WEE_CMD_CORE_MIN_ARGS("/theme rename test_file1", "/theme rename");
    WEE_CMD_CORE_ERROR_MSG("/theme rename test_builtin test_file2",
                           "Cannot rename built-in theme \"test_builtin\"");
    WEE_CMD_CORE_ERROR_MSG("/theme rename xxx test_file2",
                           "Theme \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/theme rename test_file1 test_file1",
                           "New name is the same as old name");
    WEE_CMD_CORE("/theme rename test_file1 test_file2");
    WEE_CHECK_MSG_CORE("", "Theme \"test_file1\" renamed to \"test_file2\"");
    WEE_CMD_CORE_ERROR_MSG("/theme info test_file1",
                           "Theme \"test_file1\" not found");
    WEE_CMD_CORE("/theme info test_file2");

    /* Delete a theme file. */
    WEE_CMD_CORE_MIN_ARGS("/theme del", "/theme del");
    WEE_CMD_CORE_ERROR_MSG("/theme del test_builtin",
                           "Cannot delete built-in theme \"test_builtin\"");
    WEE_CMD_CORE("/theme del test_file2");
    WEE_CHECK_MSG_CORE("", "Theme deleted: test_file2");
    WEE_CMD_CORE_ERROR_MSG("/theme info test_file2",
                           "Theme \"test_file2\" not found");

    /* Restore themes and options. */
    test_command_theme_delete_files ();
    theme_end ();
    themes = old_themes;
    last_theme = old_last_theme;
    config_file_option_reset (config_look_theme_backup, 1);
    config_file_option_reset (config_look_theme, 1);
}

/*
 * Test functions:
 *   command_toggle
 */

TEST(CoreCommand, Toggle)
{
    struct t_config_option *ptr_option;

    WEE_CMD_CORE_MIN_ARGS("/toggle", "/toggle");
    WEE_CMD_CORE_ERROR_MSG("/toggle xxx", "Option \"xxx\" not found");
    WEE_CMD_CORE_ERROR_MSG("/toggle weechat.look.xxx",
                           "Option \"weechat.look.xxx\" not found");

    /* Boolean option, without values. */
    WEE_CMD_CORE("/toggle weechat.look.confirm_quit");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(config_look_confirm_quit));
    WEE_CHECK_MSG_REGEX_CORE("^Option changed: +weechat\\.look\\.confirm_quit "
                             "= on");
    WEE_CMD_CORE("/toggle weechat.look.confirm_quit");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(config_look_confirm_quit));

    /* Boolean option, with values. */
    WEE_CMD_CORE("/toggle weechat.look.confirm_quit off on");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(config_look_confirm_quit));
    WEE_CMD_CORE("/toggle weechat.look.confirm_quit off on");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(config_look_confirm_quit));

    /* Integer option: values are required. */
    WEE_CMD_CORE_MIN_ARGS("/toggle weechat.look.scroll_amount", "/toggle");
    WEE_CMD_CORE("/toggle weechat.look.scroll_amount 3 5 7");
    LONGS_EQUAL(5, CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CMD_CORE("/toggle weechat.look.scroll_amount 3 5 7");
    LONGS_EQUAL(7, CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CMD_CORE("/toggle weechat.look.scroll_amount 3 5 7");
    LONGS_EQUAL(3, CONFIG_INTEGER(config_look_scroll_amount));

    /* Current value not in list: first value is used. */
    WEE_CMD_CORE("/toggle weechat.look.scroll_amount 10");
    LONGS_EQUAL(10, CONFIG_INTEGER(config_look_scroll_amount));

    /* Single value which is the current value: option is reset. */
    WEE_CMD_CORE("/toggle weechat.look.scroll_amount 10");
    LONGS_EQUAL(3, CONFIG_INTEGER(config_look_scroll_amount));

    /* Invalid value. */
    WEE_CMD_CORE_ERROR_MSG(
        "/toggle weechat.look.scroll_amount xxx",
        "Failed to set option \"weechat.look.scroll_amount\"");
    LONGS_EQUAL(3, CONFIG_INTEGER(config_look_scroll_amount));

    /* String option, without values: empty value, then default value. */
    WEE_CMD_CORE("/toggle weechat.look.item_buffer_filter");
    STRCMP_EQUAL("", CONFIG_STRING(config_look_item_buffer_filter));
    WEE_CMD_CORE("/toggle weechat.look.item_buffer_filter");
    STRCMP_EQUAL("*", CONFIG_STRING(config_look_item_buffer_filter));

    /* String option, with quoted values. */
    WEE_CMD_CORE("/toggle weechat.look.item_buffer_filter \"a b\" 'c d'");
    STRCMP_EQUAL("a b", CONFIG_STRING(config_look_item_buffer_filter));
    WEE_CMD_CORE("/toggle weechat.look.item_buffer_filter \"a b\" 'c d'");
    STRCMP_EQUAL("c d", CONFIG_STRING(config_look_item_buffer_filter));
    config_file_option_reset (config_look_item_buffer_filter, 1);

    /* Same value: no message displayed. */
    WEE_CMD_CORE("/toggle weechat.look.item_buffer_filter * *");
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "^Option changed"));

    /* Option created if not existing (with empty value). */
    WEE_CMD_CORE("/toggle plugins.var.test_toggle");
    config_file_search_with_string ("plugins.var.test_toggle", NULL, NULL,
                                    &ptr_option, NULL);
    CHECK(ptr_option);
    STRCMP_EQUAL("", CONFIG_STRING(ptr_option));
    WEE_CMD_CORE("/unset plugins.var.test_toggle");

    /* Null value. */
    WEE_CMD_CORE("/mute /server add test_toggle 127.0.0.1");
    config_file_search_with_string ("irc.server.test_toggle.nicks", NULL, NULL,
                                    &ptr_option, NULL);
    CHECK(ptr_option);
    POINTERS_EQUAL(NULL, ptr_option->value);
    WEE_CMD_CORE("/toggle irc.server.test_toggle.nicks null alice");
    STRCMP_EQUAL("alice", CONFIG_STRING(ptr_option));
    WEE_CMD_CORE("/toggle irc.server.test_toggle.nicks null alice");
    POINTERS_EQUAL(NULL, ptr_option->value);
    WEE_CMD_CORE("/mute /server del test_toggle");
}

/*
 * Test functions:
 *   command_unset
 */

TEST(CoreCommand, Unset)
{
    struct t_config_option *ptr_option;

    WEE_CMD_CORE_MIN_ARGS("/unset", "/unset");
    WEE_CMD_CORE_MIN_ARGS("/unset -mask", "/unset -mask");
    WEE_CMD_CORE_ERROR_MSG("/unset -mask *",
                           "Reset of all options is not allowed");

    /* Option not found, or with default value. */
    WEE_CMD_CORE("/unset weechat.look.xxx");
    WEE_CHECK_MSG_CORE("", "Options reset: 0, options removed: 0");
    WEE_CMD_CORE("/unset weechat.look.scroll_amount");
    WEE_CHECK_MSG_CORE("", "Options reset: 0, options removed: 0");

    /* Option which can not be removed: reset. */
    config_file_option_set (config_look_scroll_amount, "5", 1);
    WEE_CMD_CORE("/unset weechat.look.scroll_amount");
    LONGS_EQUAL(3, CONFIG_INTEGER(config_look_scroll_amount));
    WEE_CHECK_MSG_CORE("", "Option reset: weechat.look.scroll_amount = 3");
    WEE_CHECK_MSG_CORE("", "Options reset: 1, options removed: 0");

    /* Option removed. */
    WEE_CMD_CORE("/set plugins.var.test.unset1 \"value1\"");
    WEE_CMD_CORE("/unset plugins.var.test.unset1");
    WEE_CHECK_MSG_CORE("", "Option removed: plugins.var.test.unset1");
    WEE_CHECK_MSG_CORE("", "Options reset: 0, options removed: 1");
    config_file_search_with_string ("plugins.var.test.unset1", NULL, NULL,
                                    &ptr_option, NULL);
    POINTERS_EQUAL(NULL, ptr_option);

    /* Options removed or reset with a mask. */
    WEE_CMD_CORE("/set plugins.var.test.unset1 \"value1\"");
    WEE_CMD_CORE("/set plugins.var.test.unset2 \"value2\"");
    WEE_CMD_CORE("/set plugins.var.test.unset3 \"value3\"");
    WEE_CMD_CORE("/unset -mask plugins.var.test.unset*");
    WEE_CHECK_MSG_CORE("", "Options reset: 0, options removed: 3");
    config_file_search_with_string ("plugins.var.test.unset2", NULL, NULL,
                                    &ptr_option, NULL);
    POINTERS_EQUAL(NULL, ptr_option);
    config_file_option_set (config_look_scroll_amount, "5", 1);
    config_file_option_set (config_look_scroll_page_percent, "50", 1);
    WEE_CMD_CORE("/unset -mask weechat.look.scroll_*");
    LONGS_EQUAL(3, CONFIG_INTEGER(config_look_scroll_amount));
    LONGS_EQUAL(100, CONFIG_INTEGER(config_look_scroll_page_percent));
    WEE_CHECK_MSG_CORE("", "Options reset: 2, options removed: 0");
}

/*
 * Test functions:
 *   command_upgrade
 */

TEST(CoreCommand, Upgrade)
{
    /* Dummy upgrade: nothing is done. */
    WEE_CMD_CORE("/upgrade -dummy");
    LONGS_EQUAL(0, upgrade_pending);

    /* Binary not found. */
    WEE_CMD_CORE_ERROR_MSG(
        "/upgrade /path/to/nonexistent/weechat",
        "Can't upgrade: WeeChat binary \"/path/to/nonexistent/weechat\" "
        "does not exist");
    LONGS_EQUAL(0, upgrade_pending);

    /* Upgrade is scheduled, not executed immediately. */
    WEE_CMD_CORE("/upgrade -quit");
    LONGS_EQUAL(1, upgrade_pending);
    POINTERS_EQUAL(NULL, upgrade_pending_binary);
    LONGS_EQUAL(1, upgrade_pending_quit);
    LONGS_EQUAL(0, weechat_quit);
    LONGS_EQUAL(0, weechat_upgrading);

    /* Upgrade already scheduled: command is ignored. */
    WEE_CMD_CORE("/upgrade");
    LONGS_EQUAL(1, upgrade_pending);
    POINTERS_EQUAL(NULL, upgrade_pending_binary);
    LONGS_EQUAL(1, upgrade_pending_quit);

    upgrade_weechat_cancel ();
    LONGS_EQUAL(0, upgrade_pending);

    /* Quitting: command is ignored. */
    weechat_quit = 1;
    WEE_CMD_CORE("/upgrade -quit");
    LONGS_EQUAL(0, upgrade_pending);
    weechat_quit = 0;
}

/*
 * Test functions:
 *   command_uptime
 */

TEST(CoreCommand, Uptime)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   command_version
 */

TEST(CoreCommand, Version)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   command_wait
 */

TEST(CoreCommand, Wait)
{
    struct t_hook *ptr_hook;

    WEE_CMD_CORE_MIN_ARGS("/wait", "/wait");
    WEE_CMD_CORE_MIN_ARGS("/wait 1", "/wait");

    /* Invalid delay. */
    WEE_CMD_CORE_ERROR_GENERIC("/wait xxx /print test");
    WEE_CMD_CORE_ERROR_GENERIC("/wait -1 /print test");
    WEE_CMD_CORE_ERROR_GENERIC("/wait 0 /print test");
    WEE_CMD_CORE_ERROR_GENERIC("/wait 1xyz /print test");

    /* Delay lower than 1 millisecond: command executed now. */
    ptr_hook = last_weechat_hook[HOOK_TYPE_TIMER];
    WEE_CMD_CORE("/wait 1us /print test wait now");
    WEE_CHECK_MSG_CORE("", "test wait now");
    POINTERS_EQUAL(ptr_hook, last_weechat_hook[HOOK_TYPE_TIMER]);

    /* Command scheduled with a timer (default unit: seconds). */
    WEE_CMD_CORE("/wait 90 /print test wait later");
    POINTERS_EQUAL(NULL, record_search ("core.weechat", "", "test wait later",
                                        NULL));
    ptr_hook = last_weechat_hook[HOOK_TYPE_TIMER];
    CHECK(ptr_hook);
    POINTERS_EQUAL(&input_data_timer_cb, HOOK_TIMER(ptr_hook, callback));
    LONGS_EQUAL(90 * 1000, HOOK_TIMER(ptr_hook, interval));
    LONGS_EQUAL(1, HOOK_TIMER(ptr_hook, remaining_calls));
    record_start ();
    (void) (HOOK_TIMER(ptr_hook, callback)) (ptr_hook->callback_pointer,
                                             NULL, 0);
    WEE_CHECK_MSG_CORE("", "test wait later");
    record_stop ();
    unhook (ptr_hook);

    /* Other units. */
    WEE_CMD_CORE("/wait 250ms /print test");
    ptr_hook = last_weechat_hook[HOOK_TYPE_TIMER];
    LONGS_EQUAL(250, HOOK_TIMER(ptr_hook, interval));
    (void) (HOOK_TIMER(ptr_hook, callback)) (ptr_hook->callback_pointer,
                                             NULL, 0);
    unhook (ptr_hook);
    WEE_CMD_CORE("/wait 2m /print test");
    ptr_hook = last_weechat_hook[HOOK_TYPE_TIMER];
    LONGS_EQUAL(2 * 60 * 1000, HOOK_TIMER(ptr_hook, interval));
    (void) (HOOK_TIMER(ptr_hook, callback)) (ptr_hook->callback_pointer,
                                             NULL, 0);
    unhook (ptr_hook);
}

/*
 * Test functions:
 *   command_window
 */

TEST(CoreCommand, Window)
{
    WEE_CMD_CORE_ERROR_GENERIC("/window xxx");

    /* /window, /window list */
    WEE_CMD_CORE("/window");
    WEE_CHECK_MSG_CORE("", "Windows list:");

    /* /window * */
    WEE_CMD_CORE("/window *");

    /* /window refresh */
    WEE_CMD_CORE("/window refresh");

    /* /window balance */
    WEE_CMD_CORE("/window balance");

    /* /window xxx -window N */
    WEE_CMD_CORE_ERROR_MSG("/window page_up -window xxx", "Invalid window number: \"xxx\"");
    WEE_CMD_CORE_ERROR_MSG("/window page_up -window -1", "Invalid window number: \"-1\"");
    WEE_CMD_CORE_ERROR_MSG("/window page_up -window 0", "Invalid window number: \"0\"");
    WEE_CMD_CORE_ERROR_MSG("/window page_up -window 999999", "Window \"999999\" not found");
    WEE_CMD_CORE("/window page_down -window 1");

    /* /window page_up, /window page_down, /window scroll_up, /window scroll_down */
    /* /window scroll_top, /window scroll_bottom, /window scroll_beyond_end */
    /* /window scroll_previous_highlight, /window scroll_next_highlight */
    /* /window scroll_unread */
    WEE_CMD_CORE("/window page_up");
    WEE_CMD_CORE("/window page_down");
    WEE_CMD_CORE("/window scroll_up");
    WEE_CMD_CORE("/window scroll_down");
    WEE_CMD_CORE("/window scroll_top");
    WEE_CMD_CORE("/window scroll_bottom");
    WEE_CMD_CORE("/window scroll_beyond_end");
    WEE_CMD_CORE("/window scroll_previous_highlight");
    WEE_CMD_CORE("/window scroll_next_highlight");
    WEE_CMD_CORE("/window scroll_unread");

    /* /window scroll */
    WEE_CMD_CORE_MIN_ARGS("/window scroll", "/window scroll");
    WEE_CMD_CORE("/window scroll -1");
    WEE_CMD_CORE("/window scroll +1");

    /* /window scroll_horiz */
    WEE_CMD_CORE_MIN_ARGS("/window scroll_horiz", "/window scroll_horiz");
    WEE_CMD_CORE_ERROR_GENERIC("/window scroll_horiz +1");
    WEE_CMD_CORE("/buffer add -free -switch test");
    WEE_CMD_CORE("/window scroll_horiz +1");
    WEE_CMD_CORE("/window scroll_horiz -1");
    WEE_CMD_CORE("/buffer close core.test");

    /* /window splith, /window splitv, /window merge */
    WEE_CMD_CORE_ERROR_GENERIC("/window splith xxx");
    WEE_CMD_CORE_ERROR_GENERIC("/window splith 0");
    WEE_CMD_CORE_ERROR_GENERIC("/window splith 100");
    WEE_CMD_CORE_ERROR_GENERIC("/window splitv xxx");
    WEE_CMD_CORE_ERROR_GENERIC("/window splitv 0");
    WEE_CMD_CORE_ERROR_GENERIC("/window splitv 100");
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE("/window merge");
    WEE_CMD_CORE("/window splith 40");
    WEE_CMD_CORE("/window merge");
    WEE_CMD_CORE("/window splitv");
    WEE_CMD_CORE("/window merge");
    WEE_CMD_CORE("/window splitv 40");
    WEE_CMD_CORE_ERROR_GENERIC("/window merge xxx");
    WEE_CMD_CORE("/window merge all");
    WEE_CMD_CORE_ERROR_MSG(
        "/window merge",
        "Cannot merge windows, there's no other window with same size near current one");

    /* /window resize */
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE_MIN_ARGS("/window resize", "/window resize");
    WEE_CMD_CORE_ERROR_GENERIC("/window resize xxx");
    WEE_CMD_CORE("/window resize 40");
    WEE_CMD_CORE("/window resize h45");
    WEE_CMD_CORE("/window resize h-2");
    WEE_CMD_CORE("/window resize h+3");
    WEE_CMD_CORE("/window merge");
    WEE_CMD_CORE("/window splitv");
    WEE_CMD_CORE("/window resize 40");
    WEE_CMD_CORE("/window resize v45");
    WEE_CMD_CORE("/window resize v-2");
    WEE_CMD_CORE("/window resize v+3");
    WEE_CMD_CORE("/window merge");

    /* /window close */
    WEE_CMD_CORE_ERROR_MSG(
        "/window close",
        "Cannot close window, there's no other window with same size near current one");
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE("/window close");

    /* /window -1, /window +1, /window up, /window down, /window left, /window right */
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE("/window +1");
    WEE_CMD_CORE("/window -1");
    WEE_CMD_CORE("/window down");
    WEE_CMD_CORE("/window up");
    WEE_CMD_CORE("/window close");
    WEE_CMD_CORE("/window splitv");
    WEE_CMD_CORE("/window +1");
    WEE_CMD_CORE("/window -1");
    WEE_CMD_CORE("/window left");
    WEE_CMD_CORE("/window right");
    WEE_CMD_CORE("/window close");

    /* /window swap */
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE_ERROR_GENERIC("/window swap xxx");
    WEE_CMD_CORE("/window swap");
    WEE_CMD_CORE("/window swap down");
    WEE_CMD_CORE("/window down");
    WEE_CMD_CORE("/window swap up");
    WEE_CMD_CORE("/window up");
    WEE_CMD_CORE("/window close");
    WEE_CMD_CORE("/window splitv");
    WEE_CMD_CORE("/window swap");
    WEE_CMD_CORE("/window swap left");
    WEE_CMD_CORE("/window left");
    WEE_CMD_CORE("/window swap right");
    WEE_CMD_CORE("/window right");
    WEE_CMD_CORE("/window close");

    /* /window zoom */
    WEE_CMD_CORE("/window splith");
    WEE_CMD_CORE("/window zoom");
    WEE_CMD_CORE("/window zoom");
    WEE_CMD_CORE("/window close");

    /* /window bare */
    WEE_CMD_CORE("/window bare");
    WEE_CMD_CORE("/window bare");
    WEE_CMD_CORE("/window bare 10");
    WEE_CMD_CORE("/window bare");

    /* /window b<N> */
    WEE_CMD_CORE("/window b1");

    /* /window N */
    WEE_CMD_CORE("/window 1");
}
