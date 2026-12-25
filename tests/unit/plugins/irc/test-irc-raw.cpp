/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC raw functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-print.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-raw.h"
#include "src/plugins/irc/irc-server.h"

extern void irc_raw_message_free_all (void);
extern void irc_raw_message_remove_old (void);
}

TEST_GROUP(IrcRawWithServer)
{
    struct t_irc_server *server;
    int old_debug;

    void setup ()
    {
        server = irc_server_alloc ("server_raw");
        CHECK(server);
        irc_raw_message_free_all ();
        old_debug = weechat_irc_plugin->debug;
    }

    void teardown ()
    {
        weechat_irc_plugin->debug = old_debug;
        if (irc_raw_buffer)
            gui_buffer_close (irc_raw_buffer);
        irc_raw_set_filter (NULL);
        irc_raw_message_free_all ();
        irc_server_free (server);
        config_file_option_reset (irc_config_look_raw_messages, 1);
    }

    /* add a raw message for the test server */
    struct t_irc_raw_message *add (int flags, const char *message)
    {
        struct t_irc_raw_message *raw_message;

        raw_message = irc_raw_message_add_to_list (1700000000, 123456, server,
                                                   flags, message);
        CHECK(raw_message);
        return raw_message;
    }

    /* return the prefix + message (without colors) of last line in raw buffer */
    char *last_line ()
    {
        struct t_gui_line *ptr_line;
        char *prefix, *message, *result;

        ptr_line = irc_raw_buffer->own_lines->last_line;
        if (!ptr_line)
            return NULL;
        prefix = gui_color_decode (ptr_line->data->prefix, NULL);
        message = gui_color_decode (ptr_line->data->message, NULL);
        string_asprintf (&result, "%s|%s", prefix, message);
        free (prefix);
        free (message);
        return result;
    }
};

/*
 * Print callback: add another raw message.
 */

int
test_irc_raw_print_cb (const void *pointer, void *data,
                       struct t_gui_buffer *buffer,
                       time_t date, int date_usec,
                       int tags_count, const char **tags,
                       int displayed, int highlight,
                       const char *prefix, const char *message)
{
    /* make C++ compiler happy */
    (void) data;
    (void) buffer;
    (void) date;
    (void) date_usec;
    (void) tags_count;
    (void) tags;
    (void) displayed;
    (void) highlight;
    (void) prefix;
    (void) message;

    irc_raw_print ((struct t_irc_server *)pointer, IRC_RAW_FLAG_SEND, "other");

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_raw_message_remove_old
 *   irc_raw_print (message added by a callback)
 *   irc_raw_refresh (message added by a callback)
 */

TEST(IrcRawWithServer, MessageAddedByCallback)
{
    struct t_hook *hook;

    irc_raw_open (0);
    hook = hook_print (NULL, irc_raw_buffer, NULL, NULL, 1,
                       &test_irc_raw_print_cb, server, NULL);
    CHECK(hook);

    /* raw messages are not kept in memory */
    config_file_option_set (irc_config_look_raw_messages, "0", 1);
    irc_raw_print (server, IRC_RAW_FLAG_SEND, "test");
    LONGS_EQUAL(2, irc_raw_buffer->own_lines->lines_count);
    LONGS_EQUAL(0, irc_raw_messages_count);
    POINTERS_EQUAL(NULL, irc_raw_messages);
    POINTERS_EQUAL(NULL, last_irc_raw_message);

    /* same test with debug (binary messages) */
    weechat_irc_plugin->debug = 2;
    irc_raw_print (server, IRC_RAW_FLAG_SEND, "test");
    weechat_irc_plugin->debug = old_debug;
    LONGS_EQUAL(0, irc_raw_messages_count);
    POINTERS_EQUAL(NULL, irc_raw_messages);

    /* list of messages is full when the buffer is refreshed */
    config_file_option_set (irc_config_look_raw_messages, "2", 1);
    add (IRC_RAW_FLAG_SEND, "test1");
    add (IRC_RAW_FLAG_SEND, "test2");
    irc_raw_refresh (1);
    LONGS_EQUAL(4, irc_raw_buffer->own_lines->lines_count);
    LONGS_EQUAL(4, irc_raw_messages_count);
    unhook (hook);

    /* old messages are removed when a new one is added */
    add (IRC_RAW_FLAG_SEND, "test3");
    LONGS_EQUAL(2, irc_raw_messages_count);
    STRCMP_EQUAL("other", irc_raw_messages->message);
    STRCMP_EQUAL("test3", last_irc_raw_message->message);
}
