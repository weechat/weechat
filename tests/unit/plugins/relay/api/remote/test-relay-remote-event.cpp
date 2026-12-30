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
 * along with WeeChat.  If not, see <http://www.gnu.org/licenses/>.
 */

/* Test event functions for relay remote */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include <cjson/cJSON.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-line.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-remote.h"
#include "src/plugins/relay/api/remote/relay-remote-event.h"

extern struct t_gui_buffer *relay_remote_event_search_buffer (struct t_relay_remote *remote,
                                                              long long id);
extern int relay_remote_event_get_last_y (struct t_gui_buffer *buffer);
extern int relay_remote_event_get_empty_lines (struct t_relay_remote *remote,
                                               long long buffer_id);
extern void relay_remote_event_set_empty_lines (struct t_relay_remote *remote,
                                                long long buffer_id,
                                                int empty_lines);
extern void relay_remote_event_line_add (struct t_relay_remote_event *event);
extern void relay_remote_event_clear_buffers (struct t_relay_remote *remote);
extern int relay_remote_event_check_local_var (const char *name);
}

TEST_GROUP(RelayRemoteEvent)
{
};

/*
 * Test functions:
 *   relay_remote_event_search_buffer
 */

TEST(RelayRemoteEvent, SearchBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_get_buffer_id
 */

TEST(RelayRemoteEvent, GetBufferId)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_build_string_tags
 */

TEST(RelayRemoteEvent, BuildStringTags)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_line_add
 */

TEST(RelayRemoteEvent, LineAdd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_search_line_by_id
 */

TEST(RelayRemoteEvent, SearchLineById)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_line_update
 */

TEST(RelayRemoteEvent, LineUpdate)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_line
 */

TEST(RelayRemoteEvent, CbLine)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_handle_nick
 */

TEST(RelayRemoteEvent, HandleNick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_handle_nick_group
 */

TEST(RelayRemoteEvent, HandleNickGroup)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_nick_group
 */

TEST(RelayRemoteEvent, CbNickGroup)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_nick
 */

TEST(RelayRemoteEvent, CbNick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_apply_props
 */

TEST(RelayRemoteEvent, ApplyProps)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_buffer_input_cb
 */

TEST(RelayRemoteEvent, BufferInputCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_check_local_var
 */

TEST(RelayRemoteEvent, CheckLocalVar)
{
    LONGS_EQUAL(0, relay_remote_event_check_local_var (NULL));
    LONGS_EQUAL(0, relay_remote_event_check_local_var ("plugin"));
    LONGS_EQUAL(0, relay_remote_event_check_local_var ("name"));
    LONGS_EQUAL(0, relay_remote_event_check_local_var ("relay_remote"));
    LONGS_EQUAL(0, relay_remote_event_check_local_var ("relay_remote_id"));
    LONGS_EQUAL(0, relay_remote_event_check_local_var ("completion_default_template"));

    LONGS_EQUAL(1, relay_remote_event_check_local_var ("channel"));
    LONGS_EQUAL(1, relay_remote_event_check_local_var ("nick"));
    LONGS_EQUAL(1, relay_remote_event_check_local_var ("type"));
}

/*
 * Test functions:
 *   relay_remote_event_remove_localvar_cb
 */

TEST(RelayRemoteEvent, RemoveLocalVarCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_initial_sync_buffers
 */

TEST(RelayRemoteEvent, InitialSyncBuffers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_buffer
 */

TEST(RelayRemoteEvent, CbBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_buffer_cleared
 */

TEST(RelayRemoteEvent, CbBufferCleared)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_buffer_closed
 */

TEST(RelayRemoteEvent, CbBufferClosed)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_vinput
 */

TEST(RelayRemoteEvent, CbInput)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_clear_buffers
 */

TEST(RelayRemoteEvent, ClearBuffers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_sync_with_remote
 */

TEST(RelayRemoteEvent, SyncWithRemote)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_version
 */

TEST(RelayRemoteEvent, CbVersion)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_upgrade
 */

TEST(RelayRemoteEvent, CbUpgrade)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_cb_quit
 */

TEST(RelayRemoteEvent, CbQuit)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_recv
 */

TEST(RelayRemoteEvent, Recv)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_event_recv
 *
 * Non-regression test: an event received with an array as body calls the
 * callback once per array item, and the callback for event "buffer_closed"
 * closes the buffer, so the buffer must be searched again before each call
 * (otherwise the pointer is used after the buffer has been freed).
 */

TEST(RelayRemoteEvent, RecvBufferClosedArray)
{
    struct t_relay_remote *remote;

    remote = relay_remote_new ("testbufclosed",
                               "https://localhost:9000",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);

    relay_remote_event_recv (
        remote,
        "{\"code\": 200, "
        "\"body_type\": \"buffer\", "
        "\"body\": {\"id\": 123, \"name\": \"core.weechat\"}}");
    CHECK(relay_remote_event_search_buffer (remote, 123));

    relay_remote_event_recv (
        remote,
        "{\"event_name\": \"buffer_closed\", "
        "\"buffer_id\": 123, "
        "\"body_type\": \"buffer\", "
        "\"body\": [{}, {}]}");
    POINTERS_EQUAL(NULL, relay_remote_event_search_buffer (remote, 123));

    relay_remote_free (remote);
}

TEST_GROUP(RelayRemoteEventWithRemote)
{
    struct t_relay_remote *remote;

    /*
     * Receive an event (JSON) from the remote.
     */

    void recv (const char *json)
    {
        relay_remote_event_recv (remote, json);
    }

    /*
     * Create a buffer for the remote, with the given id and name, and
     * optional extra JSON fields (must start with ", ").
     */

    struct t_gui_buffer *create_buffer (long long id, const char *name,
                                        const char *extra)
    {
        char json[8192];

        snprintf (json, sizeof (json),
                  "{\"code\": 200, \"body_type\": \"buffer\", "
                  "\"body\": {\"id\": %lld, \"name\": \"%s\"%s}}",
                  id, name, (extra) ? extra : "");
        recv (json);
        return relay_remote_event_search_buffer (remote, id);
    }

    /*
     * Close all buffers of the remote.
     */

    void close_buffers ()
    {
        struct t_gui_buffer *ptr_buffer, *ptr_next_buffer;
        const char *ptr_name;

        ptr_buffer = gui_buffers;
        while (ptr_buffer)
        {
            ptr_next_buffer = ptr_buffer->next_buffer;
            ptr_name = gui_buffer_get_string (ptr_buffer,
                                              "localvar_relay_remote");
            if (ptr_name && (strcmp (ptr_name, remote->name) == 0))
                gui_buffer_close (ptr_buffer);
            ptr_buffer = ptr_next_buffer;
        }
    }

    void setup ()
    {
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);

        remote = relay_remote_new ("testremote", "http://localhost:1",
                                   "off", "0", "", "off", "", "");
        CHECK(remote);
    }

    void teardown ()
    {
        close_buffers ();
        relay_remote_free (remote);
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

/*
 * Test functions:
 *   relay_remote_event_get_last_y
 *   relay_remote_event_get_empty_lines
 *   relay_remote_event_set_empty_lines
 *   relay_remote_event_line_add (buffer with free content)
 */

TEST(RelayRemoteEventWithRemote, LineAdd)
{
    struct t_gui_buffer *buffer;

    relay_remote_event_line_add (NULL);

    LONGS_EQUAL(-1, relay_remote_event_get_last_y (NULL));

    buffer = create_buffer (123, "fset.fset", ", \"type\": \"free\"");
    CHECK(buffer);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, buffer->type);
    LONGS_EQUAL(-1, relay_remote_event_get_last_y (buffer));
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));

    /* line after lines not received: ignored */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 2, \"y\": 2, \"message\": \"line 2\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1, \"y\": 2147483646, \"message\": \"line\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);

    /* empty lines received: not added */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1, \"y\": 1, \"message\": \"\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    LONGS_EQUAL(2, relay_remote_event_get_empty_lines (remote, 123));

    /* other buffer event: number of empty lines kept */
    recv ("{\"event_name\": \"buffer_title_changed\", \"buffer_id\": 123, "
          "\"body_type\": \"buffer\", "
          "\"body\": {\"id\": 123, \"name\": \"fset.fset\", "
          "\"type\": \"free\", \"title\": \"new title\"}}");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, buffer->type);
    LONGS_EQUAL(2, relay_remote_event_get_empty_lines (remote, 123));

    /* line after the empty lines received: empty lines created */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 2, \"y\": 2, \"message\": \"line 2\"}}");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    STRCMP_EQUAL("line 2", buffer->own_lines->last_line->data->message);
    LONGS_EQUAL(2, buffer->own_lines->last_line->data->y);
    LONGS_EQUAL(2, relay_remote_event_get_last_y (buffer));
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));
    LONGS_EQUAL(0, remote->buffers_empty_lines->items_count);

    /* line after lines not received: ignored */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 4, \"y\": 4, \"message\": \"line 4\"}}");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);

    /* line replaced */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1, \"y\": 1, \"message\": \"line 1\"}}");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    STRCMP_EQUAL("line 1", buffer->own_lines->last_line->prev_line->data->message);

    /* empty lines received, then one of them replaced */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 3, \"y\": 3, \"message\": \"\"}}");
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 4, \"y\": 4, \"message\": \"\"}}");
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 5, \"y\": 5, \"message\": \"\"}}");
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    LONGS_EQUAL(3, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 4, \"y\": 4, \"message\": \"line 4\"}}");
    LONGS_EQUAL(5, buffer->own_lines->lines_count);
    LONGS_EQUAL(1, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 7, \"y\": 7, \"message\": \"line 7\"}}");
    LONGS_EQUAL(5, buffer->own_lines->lines_count);
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 6, \"y\": 6, \"message\": \"line 6\"}}");
    LONGS_EQUAL(7, buffer->own_lines->lines_count);
    LONGS_EQUAL(6, buffer->own_lines->last_line->data->y);
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));

    /* empty message on the last line: line deleted, counted as empty */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 6, \"y\": 6, \"message\": \"\"}}");
    LONGS_EQUAL(6, buffer->own_lines->lines_count);
    LONGS_EQUAL(5, relay_remote_event_get_last_y (buffer));
    LONGS_EQUAL(1, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 7, \"y\": 7, \"message\": \"line 7\"}}");
    LONGS_EQUAL(8, buffer->own_lines->lines_count);
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));

    /* "y" greater than INT_MAX: ignored */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 10, \"y\": 6442450944, "
          "\"message\": \"line\"}}");
    LONGS_EQUAL(8, buffer->own_lines->lines_count);
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 10, \"y\": 4294967304, "
          "\"message\": \"line 8\"}}");
    LONGS_EQUAL(8, buffer->own_lines->lines_count);
    LONGS_EQUAL(7, buffer->own_lines->last_line->data->y);
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 10, \"y\": 1e300, \"message\": \"line\"}}");
    LONGS_EQUAL(8, buffer->own_lines->lines_count);

    /* get/set the number of empty lines */
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (NULL, 123));
    relay_remote_event_set_empty_lines (NULL, 123, 4);
    relay_remote_event_set_empty_lines (remote, 123, 4);
    LONGS_EQUAL(4, relay_remote_event_get_empty_lines (remote, 123));
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 124));
    relay_remote_event_set_empty_lines (remote, 123, -1);
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));
    LONGS_EQUAL(0, remote->buffers_empty_lines->items_count);
}

/*
 * Test functions:
 *   relay_remote_event_line_add (buffer with free content, cleared or other
 *   buffers)
 */

TEST(RelayRemoteEventWithRemote, LineAddGapBufferCleared)
{
    struct t_gui_buffer *buffer, *buffer2;

    buffer = create_buffer (123, "fset.fset", ", \"type\": \"free\"");
    CHECK(buffer);
    buffer2 = create_buffer (124, "script.scripts", ", \"type\": \"free\"");
    CHECK(buffer2);

    /* each buffer: line after lines not received is ignored */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1000, \"y\": 1000, \"message\": \"line\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 124, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1000, \"y\": 1000, \"message\": \"line\"}}");
    LONGS_EQUAL(0, buffer2->own_lines->lines_count);

    /* lines received then buffer cleared: next line must start at y=0 */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"line 0\"}}");
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1, \"y\": 1, \"message\": \"line 1\"}}");
    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    recv ("{\"event_name\": \"buffer_cleared\", \"buffer_id\": 123, "
          "\"body_type\": \"buffer\", \"body\": {\"id\": 123}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1, \"y\": 1, \"message\": \"line 1\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);

    /* empty lines received then buffer cleared: number of empty lines reset */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1, \"y\": 1, \"message\": \"\"}}");
    LONGS_EQUAL(2, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_cleared\", \"buffer_id\": 123, "
          "\"body_type\": \"buffer\", \"body\": {\"id\": 123}}");
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 2, \"y\": 2, \"message\": \"line 2\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);

    /* buffer event without type: number of empty lines reset */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    LONGS_EQUAL(1, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_title_changed\", \"buffer_id\": 123, "
          "\"body_type\": \"buffer\", "
          "\"body\": {\"id\": 123, \"name\": \"fset.fset\", "
          "\"title\": \"new title\"}}");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, buffer->type);
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));

    /* empty lines received then type changed: number of empty lines reset */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    LONGS_EQUAL(1, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_type_changed\", \"buffer_id\": 123, "
          "\"body_type\": \"buffer\", "
          "\"body\": {\"id\": 123, \"name\": \"fset.fset\", "
          "\"type\": \"formatted\"}}");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));

    /* line with "y" in a buffer with formatted content: ignored */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 123));
    recv ("{\"event_name\": \"buffer_type_changed\", \"buffer_id\": 123, "
          "\"body_type\": \"buffer\", "
          "\"body\": {\"id\": 123, \"name\": \"fset.fset\", "
          "\"type\": \"free\"}}");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, buffer->type);
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 1, \"y\": 1, \"message\": \"line 1\"}}");
    LONGS_EQUAL(0, buffer->own_lines->lines_count);

    /* empty lines received in two buffers, then reconnection: all reset */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 123, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 124, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    LONGS_EQUAL(2, remote->buffers_empty_lines->items_count);
    relay_remote_event_clear_buffers (remote);
    LONGS_EQUAL(0, remote->buffers_empty_lines->items_count);

    /* empty lines received then buffer closed: number of empty lines removed */
    recv ("{\"event_name\": \"buffer_line_added\", \"buffer_id\": 124, "
          "\"body_type\": \"line\", "
          "\"body\": {\"id\": 0, \"y\": 0, \"message\": \"\"}}");
    LONGS_EQUAL(1, relay_remote_event_get_empty_lines (remote, 124));
    recv ("{\"event_name\": \"buffer_closed\", \"buffer_id\": 124, "
          "\"body_type\": null, \"body\": null}");
    POINTERS_EQUAL(NULL, relay_remote_event_search_buffer (remote, 124));
    LONGS_EQUAL(0, relay_remote_event_get_empty_lines (remote, 124));

    /* lines received in a new buffer, from y=0: added */
    recv ("{\"event_name\": \"buffer_opened\", \"buffer_id\": 125, "
          "\"body_type\": \"buffer\", "
          "\"body\": {\"id\": 125, \"name\": \"test.free\", "
          "\"type\": \"free\", "
          "\"lines\": [{\"id\": 0, \"y\": 0, \"message\": \"line 0\"}, "
          "{\"id\": 1, \"y\": 1, \"message\": \"\"}, "
          "{\"id\": 2, \"y\": 2, \"message\": \"line 2\"}, "
          "{\"id\": 9, \"y\": 9, \"message\": \"line 9\"}]}}");
    buffer2 = relay_remote_event_search_buffer (remote, 125);
    CHECK(buffer2);
    LONGS_EQUAL(3, buffer2->own_lines->lines_count);
    STRCMP_EQUAL("line 2", buffer2->own_lines->last_line->data->message);
}
