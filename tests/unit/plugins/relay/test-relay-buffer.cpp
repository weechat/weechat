/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay buffer functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-buffer.h"
#include "src/plugins/relay/relay-client.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-raw.h"
#include "src/plugins/relay/relay-server.h"

extern int relay_buffer_line_removed_ignored (struct t_gui_buffer *buffer,
                                              struct t_gui_line_data *line_data);
}

TEST_GROUP(RelayBuffer)
{
    struct t_relay_server *server = NULL;
    int sock_peer = -1;

    void setup ()
    {
        /* Disable auto-open of relay buffer (it would pollute other tests). */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);

        /* UNIX socket: no TCP port is used on the local system. */
        server = relay_server_new (
            "unix.weechat", RELAY_PROTOCOL_WEECHAT, NULL,
            -1,  /* port */
            "%h/test_relay_buffer.sock",  /* path */
            0,  /* ipv4 */
            0,  /* ipv6 */
            0,  /* tls */
            1);  /* unix_socket */
        CHECK(server);
        sock_peer = -1;
    }

    void teardown ()
    {
        relay_client_free_all ();
        relay_server_free (server);
        server = NULL;
        if (sock_peer >= 0)
        {
            close (sock_peer);
            sock_peer = -1;
        }
        if (relay_buffer)
            gui_buffer_close (relay_buffer);
        if (relay_raw_buffer)
            gui_buffer_close (relay_raw_buffer);
        relay_buffer_selected_line = 0;
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }

    /*
     * Create a client connected on a socket; the other end of the socket
     * is in "sock_peer".
     */

    struct t_relay_client *new_client_with_socket ()
    {
        struct t_relay_client *new_client;
        int sv[2];

        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
        fcntl (sv[0], F_SETFL, fcntl (sv[0], F_GETFL) | O_NONBLOCK);
        fcntl (sv[1], F_SETFL, fcntl (sv[1], F_GETFL) | O_NONBLOCK);
        new_client = relay_client_new (sv[0], "test_sock", server);
        CHECK(new_client);
        relay_client_set_status (new_client, RELAY_STATUS_CONNECTED);
        if (sock_peer >= 0)
            close (sock_peer);
        sock_peer = sv[1];
        return new_client;
    }

    /*
     * Create a client without socket.
     */

    struct t_relay_client *new_client_without_socket (const char *address)
    {
        struct t_relay_client *new_client;

        new_client = relay_client_new (-1, address, server);
        CHECK(new_client);
        relay_client_set_status (new_client, RELAY_STATUS_CONNECTED);
        return new_client;
    }

    /*
     * Get content of line "y" in relay buffer, without colors.
     *
     * Note: result must be freed after use.
     */

    char *get_line_y (int y)
    {
        struct t_gui_line *ptr_line;

        if (!relay_buffer)
            return NULL;
        for (ptr_line = relay_buffer->own_lines->first_line; ptr_line;
             ptr_line = ptr_line->next_line)
        {
            if (ptr_line->data->y == y)
                return gui_color_decode (ptr_line->data->message, NULL);
        }
        return NULL;
    }
};

/*
 * Check content of line "y" with a mask; as "*" is a wildcard in mask, the
 * marker of selected line "*** " is checked separately.
 */
#define WEE_CHECK_LINE_Y(__y, __mask)                                   \
    str = get_line_y (__y);                                             \
    CHECK(str);                                                         \
    if (!string_match (str, __mask, 1)                                  \
        || ((strncmp (__mask, "*** ", 4) == 0)                          \
            && (strncmp (str, "*** ", 4) != 0)))                        \
    {                                                                   \
        FAIL(str);                                                      \
    }                                                                   \
    free (str);

/*
 * Test functions:
 *   relay_buffer_is_relay
 */

TEST(RelayBuffer, IsRelay)
{
    LONGS_EQUAL(0, relay_buffer_is_relay (NULL));
    LONGS_EQUAL(0, relay_buffer_is_relay (gui_buffers));

    relay_buffer_open ();
    CHECK(relay_buffer);
    LONGS_EQUAL(1, relay_buffer_is_relay (relay_buffer));
}

/*
 * Test functions:
 *   relay_buffer_line_removed_ignored
 */

TEST(RelayBuffer, LineRemovedIgnored)
{
    struct t_gui_buffer *buffer;
    struct t_gui_line_data line_data;

    memset (&line_data, 0, sizeof (line_data));

    LONGS_EQUAL(1, relay_buffer_line_removed_ignored (NULL, NULL));
    LONGS_EQUAL(1, relay_buffer_line_removed_ignored (gui_buffers, NULL));
    LONGS_EQUAL(1, relay_buffer_line_removed_ignored (NULL, &line_data));

    /* Buffer closed: line ignored. */
    LONGS_EQUAL(1, relay_buffer_line_removed_ignored (
                    (struct t_gui_buffer *)0x1, &line_data));

    buffer = gui_buffer_new_user ("test_relay_free", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);

    /* No lines in buffer: line sent. */
    line_data.y = 0;
    LONGS_EQUAL(0, relay_buffer_line_removed_ignored (buffer, &line_data));

    /* Line added again at same position or after: line ignored. */
    gui_chat_printf_y (buffer, 0, "line 0");
    gui_chat_printf_y (buffer, 2, "line 2");
    line_data.y = 1;
    LONGS_EQUAL(1, relay_buffer_line_removed_ignored (buffer, &line_data));
    line_data.y = 2;
    LONGS_EQUAL(1, relay_buffer_line_removed_ignored (buffer, &line_data));

    /* Last line of buffer removed: line sent. */
    line_data.y = 3;
    LONGS_EQUAL(0, relay_buffer_line_removed_ignored (buffer, &line_data));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   relay_buffer_refresh
 *   relay_buffer_open
 */

TEST(RelayBuffer, Refresh)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_relay_client *client1, *client2;
    char *str;

    /* Relay buffer not opened: nothing done. */
    relay_buffer_refresh (NULL);
    POINTERS_EQUAL(NULL, relay_buffer);

    relay_buffer_open ();
    CHECK(relay_buffer);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, relay_buffer->type);
    STRCMP_EQUAL("List of clients for relay", relay_buffer->title);
    STRCMP_EQUAL("relay",
                 (const char *)hashtable_get (relay_buffer->local_variables,
                                              "type"));

    /* Already opened: same buffer. */
    ptr_buffer = relay_buffer;
    relay_buffer_open ();
    POINTERS_EQUAL(ptr_buffer, relay_buffer);

    /* No clients: only actions purge and close. */
    relay_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [p] Purge finished  "
                     "[q] Close this buffer");
    POINTERS_EQUAL(NULL, get_line_y (2));

    /* Two clients connected: first one selected (last created). */
    client1 = new_client_without_socket ("test1");
    client2 = new_client_without_socket ("test2");
    POINTERS_EQUAL(client2, relay_clients);
    relay_buffer_refresh (WEECHAT_HOTLIST_MESSAGE);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [d] Disconnect  "
                     "[p] Purge finished  [q] Close this buffer");
    WEE_CHECK_LINE_Y(2, "*** [connected           ] *test2, received: 0 *, "
                     "sent: 0 *");
    WEE_CHECK_LINE_Y(3, "* started on: *, ended on: -");
    WEE_CHECK_LINE_Y(4, "    [connected           ] *test1, received: 0 *, "
                     "sent: 0 *");
    WEE_CHECK_LINE_Y(5, "* started on: *, ended on: -");
    POINTERS_EQUAL(NULL, get_line_y (6));

    /* Second client selected and disconnected: action remove. */
    relay_client_set_status (client1, RELAY_STATUS_DISCONNECTED);
    relay_buffer_selected_line = 1;
    relay_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [r] Remove  "
                     "[p] Purge finished  [q] Close this buffer");
    WEE_CHECK_LINE_Y(2, "    [connected           ] *test2, *");
    WEE_CHECK_LINE_Y(4, "*** [disconnected        ] *test1, *");
    str = get_line_y (5);
    CHECK(str);
    CHECK(strstr (str, ", ended on: "));
    CHECK(!strstr (str, ", ended on: -"));
    free (str);

    /* Selected line without client: only actions purge and close. */
    relay_buffer_selected_line = 2;
    relay_buffer_refresh (NULL);
    WEE_CHECK_LINE_Y(0, "Actions (letter+enter):  [p] Purge finished  "
                     "[q] Close this buffer");
}

/*
 * Test functions:
 *   relay_buffer_input_cb
 *   relay_buffer_close_cb
 */

TEST(RelayBuffer, InputCb)
{
    struct t_gui_buffer *buffer;
    struct t_relay_client *client_sock, *client1, *client2;

    /* Raw buffer: only "q" closes the buffer. */
    relay_raw_open (0);
    CHECK(relay_raw_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_raw_buffer, "x"));
    CHECK(relay_raw_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_raw_buffer, "q"));
    POINTERS_EQUAL(NULL, relay_raw_buffer);

    relay_buffer_open ();
    CHECK(relay_buffer);

    /* Clients in buffer: client1 (line 0), client_sock (line 1). */
    client_sock = new_client_with_socket ();
    client1 = new_client_without_socket ("test1");

    /* Unknown action: ignored. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "z"));
    LONGS_EQUAL(2, relay_client_count);

    /* Disconnect a client without socket: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "d"));
    LONGS_EQUAL(RELAY_STATUS_CONNECTED, client1->status);

    /* Remove a client connected: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "r"));
    LONGS_EQUAL(2, relay_client_count);

    /* Disconnect client with socket. */
    relay_buffer_selected_line = 1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "d"));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client_sock->status);
    LONGS_EQUAL(-1, client_sock->sock);

    /* Disconnect a client already disconnected: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "d"));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client_sock->status);

    /* Remove client disconnected. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "r"));
    LONGS_EQUAL(1, relay_client_count);
    POINTERS_EQUAL(client1, relay_clients);

    /* Purge finished clients: client1 removed, client2 kept. */
    relay_client_set_status (client1, RELAY_STATUS_DISCONNECTED);
    client2 = new_client_without_socket ("test2");
    LONGS_EQUAL(2, relay_client_count);
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "p"));
    LONGS_EQUAL(1, relay_client_count);
    POINTERS_EQUAL(client2, relay_clients);

    /* Purge without finished clients: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "p"));
    LONGS_EQUAL(1, relay_client_count);

    /* Close relay buffer. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, relay_buffer, "q"));
    POINTERS_EQUAL(NULL, relay_buffer);

    /* Other buffer, without remote or with an unknown remote. */
    buffer = gui_buffer_new_user ("test_relay_input",
                                  GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, buffer, "test"));
    gui_buffer_set (buffer, "localvar_set_relay_remote", "unknown");
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, buffer, "test"));
    gui_buffer_set (buffer, "localvar_set_relay_remote_id", "1");
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_buffer_input_cb (NULL, NULL, buffer, "test"));

    /* Close of another buffer: ignored. */
    LONGS_EQUAL(WEECHAT_RC_OK, relay_buffer_close_cb (NULL, NULL, buffer));

    gui_buffer_close (buffer);
}
