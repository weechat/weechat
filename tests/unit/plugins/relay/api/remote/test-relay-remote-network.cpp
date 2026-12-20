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

/* Test network functions for relay remote */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <gnutls/gnutls.h>
#include <cjson/cJSON.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-print.h"
#include "src/core/hook/hook-timer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-auth.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-raw.h"
#include "src/plugins/relay/relay-remote.h"
#include "src/plugins/relay/api/remote/relay-remote-network.h"

extern char *relay_remote_network_get_url_resource (struct t_relay_remote *remote,
                                                    const char *resource);
extern char *relay_remote_network_get_handshake_request ();
extern int relay_remote_network_gnutls_callback (const void *pointer, void *data,
                                                 gnutls_session_t tls_session,
                                                 const gnutls_datum_t *req_ca,
                                                 int nreq,
                                                 const gnutls_pk_algorithm_t *pk_algos,
                                                 int pk_algos_len,
                                                 gnutls_retr2_st *answer,
                                                 int action);
extern struct t_relay_remote *relay_remote_network_remote_closing;
}

struct t_relay_remote *ptr_relay_remote = NULL;
struct t_relay_remote *ptr_relay_remote2 = NULL;

/*
 * Callback for a timer used as a fake connection in progress (never called).
 */

int
test_relay_remote_network_timer_cb (const void *pointer, void *data,
                                    int remaining_calls)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

/*
 * Fake function hook_url of the plugin API: save the URL and return a timer
 * hook as a URL transfer in progress (no transfer started).
 */

char test_relay_remote_network_url[256];

struct t_hook *
test_relay_remote_network_hook_url (struct t_weechat_plugin *plugin,
                                    const char *url,
                                    struct t_hashtable *options,
                                    int timeout,
                                    int (*callback)(const void *pointer,
                                                    void *data,
                                                    const char *url,
                                                    struct t_hashtable *options,
                                                    struct t_hashtable *output),
                                    const void *callback_pointer,
                                    void *callback_data)
{
    /* make C++ compiler happy */
    (void) plugin;
    (void) options;
    (void) timeout;
    (void) callback;
    (void) callback_pointer;
    (void) callback_data;

    snprintf (test_relay_remote_network_url,
              sizeof (test_relay_remote_network_url), "%s", url);

    return hook_timer (NULL, 60000, 0, 1, &test_relay_remote_network_timer_cb,
                       NULL, NULL);
}

TEST_GROUP(RelayRemoteNetwork)
{
};

TEST_GROUP(RelayRemoteNetworkWithRemote)
{
    void setup ()
    {
        /* disable auto-open of relay buffer */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);

        /* create two relay remotes */
        ptr_relay_remote = relay_remote_new ("remote",
                                             "http://localhost:9000",
                                             NULL, "off", NULL, "on",
                                             "secret", "secretbase32");
        ptr_relay_remote2 = relay_remote_new ("remote2",
                                              "https://localhost:9001/",
                                              "30", "off", "my_proxy", "off",
                                              "secret", "secretbase32");
    }

    void teardown ()
    {
        relay_remote_free (ptr_relay_remote);
        ptr_relay_remote = NULL;

        /* restore auto-open of relay buffer */
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

/*
 * Test functions:
 *   relay_remote_network_get_url_resource
 */

TEST(RelayRemoteNetworkWithRemote, GetUrlResource)
{
    char *str;

    WEE_TEST_STR(NULL, relay_remote_network_get_url_resource (NULL, NULL));
    WEE_TEST_STR(NULL, relay_remote_network_get_url_resource (NULL, ""));
    WEE_TEST_STR(NULL, relay_remote_network_get_url_resource (NULL, "/api/buffers"));

    WEE_TEST_STR(
        "http://localhost:9000/api/buffers",
        relay_remote_network_get_url_resource (ptr_relay_remote, "buffers"));
    WEE_TEST_STR(
        "https://localhost:9001/api/buffers",
        relay_remote_network_get_url_resource (ptr_relay_remote2, "buffers"));
}

/*
 * Test functions:
 *   relay_remote_network_close_connection
 */

TEST(RelayRemoteNetwork, CloseConnection)
{
    struct t_relay_remote *remote;
    int sv[2];
    char buffer[256];

    relay_remote_network_close_connection (NULL);

    remote = relay_remote_new ("remoteclose", "http://localhost:9000",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);

    remote->version_ok = 1;
    remote->synced = 1;
    remote->partial_ws_frame = (char *)malloc (3);
    memcpy (remote->partial_ws_frame, "abc", 3);
    remote->partial_ws_frame_size = 3;
    remote->partial_ws_frame_size_alloc = 3;

    relay_remote_network_close_connection (remote);
    LONGS_EQUAL(-1, remote->sock);
    POINTERS_EQUAL(NULL, remote->hook_fd);
    LONGS_EQUAL(0, remote->version_ok);
    LONGS_EQUAL(0, remote->synced);
    POINTERS_EQUAL(NULL, remote->partial_ws_frame);
    LONGS_EQUAL(0, remote->partial_ws_frame_size);
    LONGS_EQUAL(0, remote->partial_ws_frame_size_alloc);

    /* connection in progress with TLS: TLS session freed */
    remote->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_relay_remote_network_timer_cb,
                                       NULL, NULL);
    CHECK(remote->hook_connect);
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_init (&remote->gnutls_sess, GNUTLS_CLIENT));
    relay_remote_network_close_connection (remote);
    POINTERS_EQUAL(NULL, remote->hook_connect);
    POINTERS_EQUAL(NULL, remote->gnutls_sess);

    /* connected with TLS: TLS session freed and socket closed */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    remote->sock = sv[0];
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_init (&remote->gnutls_sess, GNUTLS_CLIENT));
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_set_default_priority (remote->gnutls_sess));
    gnutls_transport_set_int (remote->gnutls_sess, remote->sock);
    relay_remote_network_close_connection (remote);
    LONGS_EQUAL(-1, remote->sock);
    POINTERS_EQUAL(NULL, remote->gnutls_sess);
    close (sv[1]);

    relay_remote_free (remote);

    /* remote freed while connected with TLS: connection closed */
    remote = relay_remote_new ("remoteclose", "https://localhost:9000",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    remote->sock = sv[0];
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_init (&remote->gnutls_sess, GNUTLS_CLIENT));
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_set_default_priority (remote->gnutls_sess));
    gnutls_transport_set_int (remote->gnutls_sess, remote->sock);
    relay_remote_free (remote);
    /*
     * the other end of the socket receives the TLS alert "close notify",
     * then sees the connection closed
     */
    LONGS_EQUAL(0, fcntl (sv[1], F_SETFL, O_NONBLOCK));
    CHECK(recv (sv[1], buffer, sizeof (buffer), 0) > 0);
    LONGS_EQUAL(0, recv (sv[1], buffer, sizeof (buffer), 0));
    close (sv[1]);
}

/*
 * Callback for a print hook: delete the remote given as pointer (only the
 * first time it is called).
 */

int
test_relay_remote_network_print_free_cb (const void *pointer, void *data,
                                         struct t_gui_buffer *buffer,
                                         time_t date, int date_usec,
                                         int tags_count, const char **tags,
                                         int displayed, int highlight,
                                         const char *prefix,
                                         const char *message)
{
    struct t_relay_remote **ptr_remote;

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

    ptr_remote = (struct t_relay_remote **)pointer;
    if (*ptr_remote)
    {
        relay_remote_free (*ptr_remote);
        *ptr_remote = NULL;
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   relay_remote_network_gnutls_callback
 */

TEST(RelayRemoteNetwork, GnutlsCallback)
{
    struct t_relay_remote *remote, *remote_to_free;
    struct t_hook *ptr_hook;
    gnutls_session_t session;
    gnutls_certificate_credentials_t credentials;
    gnutls_retr2_st answer;

    memset (&answer, 0, sizeof (answer));

    LONGS_EQUAL(-1,
                relay_remote_network_gnutls_callback (
                    NULL, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    remote = relay_remote_new ("remotetls", "https://localhost:9000",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);

    /* set certificate: nothing to do */
    LONGS_EQUAL(0,
                relay_remote_network_gnutls_callback (
                    remote, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));

    /* verify certificate: no certificate received (no handshake done) */
    LONGS_EQUAL(0, gnutls_init (&session, GNUTLS_CLIENT));
    LONGS_EQUAL(0, gnutls_certificate_allocate_credentials (&credentials));
    LONGS_EQUAL(0, gnutls_credentials_set (session, GNUTLS_CRD_CERTIFICATE,
                                           credentials));

    /* TLS verification enabled: error */
    LONGS_EQUAL(-1,
                relay_remote_network_gnutls_callback (
                    remote, NULL, session, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* TLS verification disabled: OK */
    config_file_option_set (remote->options[RELAY_REMOTE_OPTION_TLS_VERIFY],
                            "off", 1);
    LONGS_EQUAL(0,
                relay_remote_network_gnutls_callback (
                    remote, NULL, session, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /*
     * TLS verification disabled, remote deleted on first message: error
     * (the remote is not used any more)
     */
    remote_to_free = remote;
    ptr_hook = hook_print (NULL, NULL, "tls", NULL, 0,
                           &test_relay_remote_network_print_free_cb,
                           &remote_to_free, NULL);
    CHECK(ptr_hook);
    LONGS_EQUAL(-1,
                relay_remote_network_gnutls_callback (
                    remote, NULL, session, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));
    POINTERS_EQUAL(NULL, remote_to_free);
    POINTERS_EQUAL(NULL, relay_remote_search ("remotetls"));
    unhook (ptr_hook);

    gnutls_deinit (session);
    gnutls_certificate_free_credentials (credentials);
}

/*
 * Test functions:
 *   relay_remote_network_close_connection (URL handshake in progress)
 *   relay_remote_network_url_handshake_cb
 */

TEST(RelayRemoteNetwork, CloseConnectionUrlHandshake)
{
    struct t_relay_remote *remote;
    struct sockaddr_in addr;
    socklen_t length;
    char url[128];
    int sock_listen;

    /* local server which never answers: the URL transfer stays in progress */
    sock_listen = socket (AF_INET, SOCK_STREAM, 0);
    CHECK(sock_listen >= 0);
    memset (&addr, 0, sizeof (addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    addr.sin_port = 0;
    LONGS_EQUAL(0, bind (sock_listen, (struct sockaddr *)&addr, sizeof (addr)));
    LONGS_EQUAL(0, listen (sock_listen, 1));
    length = sizeof (addr);
    LONGS_EQUAL(0, getsockname (sock_listen, (struct sockaddr *)&addr, &length));
    snprintf (url, sizeof (url), "http://127.0.0.1:%d", ntohs (addr.sin_port));

    remote = relay_remote_new ("remoteurl", url,
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);
    LONGS_EQUAL(1, relay_remote_network_connect (remote));
    CHECK(remote->hook_url_handshake);

    /*
     * connection closed: the URL callback, called with error "transfer
     * stopped", is ignored (no error, no disconnection, no reconnection)
     */
    record_start ();
    relay_remote_network_close_connection (remote);
    record_stop ();
    POINTERS_EQUAL(NULL, remote->hook_url_handshake);
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "handshake failed"));
    LONGS_EQUAL(RELAY_STATUS_CONNECTING, remote->status);
    LONGS_EQUAL(0, remote->reconnect_start);
    POINTERS_EQUAL(NULL, relay_remote_network_remote_closing);

    relay_remote_free (remote);
    close (sock_listen);
}

/*
 * Test functions:
 *   relay_remote_network_disconnect
 */

TEST(RelayRemoteNetwork, Disconnect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_check_auth
 */

TEST(RelayRemoteNetwork, CheckAuth)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_send_data
 */

TEST(RelayRemoteNetwork, SendData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_send
 */

TEST(RelayRemoteNetwork, Send)
{
    struct t_relay_remote *remote;
    char buffer[256], *dump;
    int sv[2], length_message, length_dump;

    LONGS_EQUAL(0, relay_remote_network_send (NULL, RELAY_MSG_STANDARD,
                                              "abc", 3));

    remote = relay_remote_new ("remotesend", "http://localhost:9000",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    remote->sock = sv[0];

    /* connected: data sent in a websocket frame */
    relay_remote_set_status (remote, RELAY_STATUS_CONNECTED);
    CHECK(relay_remote_network_send (remote, RELAY_MSG_PING, "abc", 3) > 3);
    CHECK(recv (sv[1], buffer, sizeof (buffer), MSG_DONTWAIT) > 3);

    /* raw message: the data sent (3 bytes), not the websocket frame */
    CHECK(last_relay_raw_message);
    dump = string_hex_dump ("abc", 3, 16, "  > ", NULL);
    CHECK(dump);
    length_message = strlen (last_relay_raw_message->message);
    length_dump = strlen (dump);
    CHECK(length_message >= length_dump);
    STRCMP_EQUAL(dump,
                 last_relay_raw_message->message + length_message - length_dump);
    free (dump);

    relay_remote_free (remote);
    close (sv[1]);
}

/*
 * Test functions:
 *   relay_remote_network_send_json
 */

TEST(RelayRemoteNetwork, SendJson)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_recv_text
 */

TEST(RelayRemoteNetwork, RecvText)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_read_websocket_frames
 */

TEST(RelayRemoteNetwork, ReadWebsocketFrames)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_recv_buffer
 */

TEST(RelayRemoteNetwork, RecvBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_recv_cb
 */

TEST(RelayRemoteNetwork, RecvCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_connect_ws_auth
 */

TEST(RelayRemoteNetwork, ConnectWsAuth)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_connect_cb
 */

TEST(RelayRemoteNetwork, ConnectCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_url_handshake_cb
 */

TEST(RelayRemoteNetwork, UrlHandshakeCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_network_get_handshake_request
 */

TEST(RelayRemoteNetwork, GetHandshakeRequest)
{
    char *str;

    WEE_TEST_STR("{\"password_hash_algo\":["
                 "\"plain\","
                 "\"sha256\","
                 "\"sha512\","
                 "\"pbkdf2+sha256\","
                 "\"pbkdf2+sha512\""
                 "]}",
                 relay_remote_network_get_handshake_request ());
}

/*
 * Test functions:
 *   relay_remote_network_connect
 */

TEST(RelayRemoteNetwork, Connect)
{
    struct t_relay_remote *remote;
    struct t_hook *ptr_hook;
    struct t_hook *(*old_hook_url) (struct t_weechat_plugin *plugin,
                                    const char *url,
                                    struct t_hashtable *options,
                                    int timeout,
                                    int (*callback)(const void *pointer,
                                                    void *data,
                                                    const char *url,
                                                    struct t_hashtable *options,
                                                    struct t_hashtable *output),
                                    const void *callback_pointer,
                                    void *callback_data);
    int sv[2];

    LONGS_EQUAL(0, relay_remote_network_connect (NULL));

    remote = relay_remote_new ("remoteconnect", "http://localhost:1",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);

    /* already connected */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    remote->sock = sv[0];
    LONGS_EQUAL(0, relay_remote_network_connect (remote));
    POINTERS_EQUAL(NULL, remote->hook_url_handshake);

    /* handshake started with the URL */
    remote->sock = -1;
    test_relay_remote_network_url[0] = '\0';
    old_hook_url = weechat_relay_plugin->hook_url;
    weechat_relay_plugin->hook_url = &test_relay_remote_network_hook_url;
    LONGS_EQUAL(1, relay_remote_network_connect (remote));
    weechat_relay_plugin->hook_url = old_hook_url;
    LONGS_EQUAL(RELAY_STATUS_CONNECTING, remote->status);
    CHECK(remote->hook_url_handshake);
    STRCMP_EQUAL("http://localhost:1/api/handshake",
                 test_relay_remote_network_url);

    /* URL handshake in progress: no new connection */
    ptr_hook = remote->hook_url_handshake;
    LONGS_EQUAL(0, relay_remote_network_connect (remote));
    POINTERS_EQUAL(ptr_hook, remote->hook_url_handshake);

    /* connection to remote in progress: no new connection */
    remote->hook_url_handshake = NULL;
    remote->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_relay_remote_network_timer_cb,
                                       NULL, NULL);
    CHECK(remote->hook_connect);
    LONGS_EQUAL(0, relay_remote_network_connect (remote));
    POINTERS_EQUAL(NULL, remote->hook_url_handshake);
    unhook (remote->hook_connect);
    remote->hook_connect = NULL;
    remote->hook_url_handshake = ptr_hook;

    remote->sock = sv[0];
    relay_remote_free (remote);
    close (sv[1]);
}
