/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay client functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <gnutls/gnutls.h>
#include "src/core/core-config-file.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-client.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-http.h"
#include "src/plugins/relay/relay-network.h"
#include "src/plugins/relay/relay-server.h"
#include "src/plugins/relay/relay-websocket.h"
#include "src/plugins/weechat-plugin.h"

extern void relay_client_recv_text (struct t_relay_client *client,
                                    const char *data);
extern int relay_client_outqueue_add (struct t_relay_client *client,
                                     const char *data, int data_size,
                                     enum t_relay_msg_type raw_msg_type[2],
                                     int raw_flags[2],
                                     const char *raw_message[2],
                                     int raw_size[2]);
extern void relay_client_outqueue_free_all (struct t_relay_client *client);
extern int relay_client_handshake_timer_cb (const void *pointer, void *data,
                                            int remaining_calls);
extern void relay_client_read_websocket_frames (
    struct t_relay_client *client,
    struct t_relay_websocket_frame *frames,
    int num_frames);
}

/* certificate (self-signed) and key of the relay in TLS tests */
#define TEST_RELAY_TLS_CERT_PEM                                         \
    "-----BEGIN CERTIFICATE-----\n"                                     \
    "MIIBijCCATGgAwIBAgIUZhoAkeSskcr49B+Xx/wyewKUc3cwCgYIKoZIzj0EAwIw\n" \
    "GjEYMBYGA1UEAwwPV2VlQ2hhdCB0ZXN0IENBMCAXDTI2MTIwNTExNTkyMFoYDzIx\n" \
    "MjYxMTExMTE1OTIwWjAaMRgwFgYDVQQDDA9XZWVDaGF0IHRlc3QgQ0EwWTATBgcq\n" \
    "hkjOPQIBBggqhkjOPQMBBwNCAATeyBk2GzkC7hIrDOBKYT9Vd8Rg+6+bqk0I3ODE\n" \
    "+6Ug8rD4qRALQnyrjQ3PGuFWSwy/MykRESbKbfwnQGQsOMAJo1MwUTAdBgNVHQ4E\n" \
    "FgQUVL89vuBNYUeSWyrZE0s7hztIjgEwHwYDVR0jBBgwFoAUVL89vuBNYUeSWyrZ\n" \
    "E0s7hztIjgEwDwYDVR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAgNHADBEAiAIfZNI\n" \
    "mMWyfMlbbO6Sqmjau7S+TIVA+Ns75FSCkPk6vgIgPpt1C3UPHszRDru8cPbpOMDT\n" \
    "AWxUxbsjxVEVvsQuoeg=\n"                                             \
    "-----END CERTIFICATE-----\n"
#define TEST_RELAY_TLS_KEY_PEM                                          \
    "-----BEGIN PRIVATE KEY-----\n"                                     \
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgPSwgHHbciMM2Gbhr\n" \
    "w+idMryIinb30cSBaPsZlxrOVhqhRANCAATeyBk2GzkC7hIrDOBKYT9Vd8Rg+6+b\n" \
    "qk0I3ODE+6Ug8rD4qRALQnyrjQ3PGuFWSwy/MykRESbKbfwnQGQsOMAJ\n"         \
    "-----END PRIVATE KEY-----\n"

#define WEE_NEW_CHUNK(__size)                                           \
    free (chunk);                                                       \
    chunk = (char *)malloc (__size + 1);                                \
    CHECK(chunk);                                                       \
    memset (chunk, 'a', __size);                                        \
    chunk[__size] = '\0';

TEST_GROUP(RelayClient)
{
    struct t_relay_server *server;
    struct t_relay_client *client;
    char *chunk;

    void setup ()
    {
        /* disable auto-open of relay buffer (it would pollute other tests) */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);

        server = relay_server_new ("weechat", RELAY_PROTOCOL_WEECHAT, NULL,
                                   9000,
                                   NULL,  /* path */
                                   1,  /* ipv4 */
                                   0,  /* ipv6 */
                                   0,  /* tls */
                                   0);  /* unix_socket */
        client = (server) ? relay_client_new (-1, "test", server) : NULL;
        chunk = NULL;
    }

    void teardown ()
    {
        free (chunk);
        chunk = NULL;

        relay_client_free (client);
        client = NULL;

        relay_server_free (server);
        server = NULL;

        /* restore auto-open of relay buffer */
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

/*
 * Test functions:
 *   relay_client_recv_text
 */

TEST(RelayClient, RecvText)
{
    CHECK(server);
    CHECK(client);
    LONGS_EQUAL(RELAY_CLIENT_DATA_TEXT_LINE, client->recv_data_type);

    /* data without any end-of-line is kept as partial message */
    relay_client_recv_text (client, "unknown1");
    STRCMP_EQUAL("unknown1", client->partial_message);

    /* complete lines are consumed, the remaining data is kept */
    relay_client_recv_text (client, " arg\nunknown2 arg\npartial");
    STRCMP_EQUAL("partial", client->partial_message);

    /* data ending with end-of-line: nothing is kept */
    relay_client_recv_text (client, " end\n");
    POINTERS_EQUAL(NULL, client->partial_message);
}

/*
 * Test functions:
 *   relay_client_recv_text (the partial message accumulated is bounded)
 *
 * Check that data received without any end-of-line does not grow the partial
 * message without limit.
 */

TEST(RelayClient, RecvTextLimit)
{
    size_t chunk_size, length;
    int i;

    CHECK(server);
    CHECK(client);

    chunk_size = 1024 * 1024;
    WEE_NEW_CHUNK(chunk_size);

    /* feed 16 MB with no end-of-line */
    for (i = 0; i < 16; i++)
    {
        relay_client_recv_text (client, chunk);
    }
    CHECK(client->partial_message);
    length = strlen (client->partial_message);

    /* the partial message must be bounded (not ~16 MB) */
    LONGS_EQUAL(RELAY_CLIENT_PARTIAL_MESSAGE_MAX_LENGTH, length);

    /* feeding more data must not grow it any further */
    for (i = 0; i < 16; i++)
    {
        relay_client_recv_text (client, chunk);
    }
    LONGS_EQUAL(length, strlen (client->partial_message));
}

/*
 * Test functions:
 *   relay_client_recv_text (data not fitting in the partial message is
 *   ignored)
 */

TEST(RelayClient, RecvTextLimitIgnoreData)
{
    size_t chunk_size;

    CHECK(server);
    CHECK(client);

    chunk_size = 3 * 1024 * 1024;
    WEE_NEW_CHUNK(chunk_size);

    /* 3 MB, then 6 MB: below the limit, data is accumulated */
    relay_client_recv_text (client, chunk);
    LONGS_EQUAL(chunk_size, strlen (client->partial_message));
    relay_client_recv_text (client, chunk);
    LONGS_EQUAL(2 * chunk_size, strlen (client->partial_message));

    /* 9 MB would exceed the limit: all the data received is ignored */
    relay_client_recv_text (client, chunk);
    LONGS_EQUAL(2 * chunk_size, strlen (client->partial_message));

    /* smaller data still fitting in the partial message is accumulated */
    chunk_size = 1024 * 1024;
    WEE_NEW_CHUNK(chunk_size);
    relay_client_recv_text (client, chunk);
    LONGS_EQUAL(7 * 1024 * 1024, strlen (client->partial_message));
}

/*
 * Test functions:
 *   relay_client_recv_text (length of partial message)
 */

TEST(RelayClient, RecvTextPartialMessageLength)
{
    CHECK(server);
    CHECK(client);

    LONGS_EQUAL(0, client->partial_message_length);

    relay_client_recv_text (client, "unknown1");
    STRCMP_EQUAL("unknown1", client->partial_message);
    LONGS_EQUAL(8, client->partial_message_length);

    relay_client_recv_text (client, " arg");
    STRCMP_EQUAL("unknown1 arg", client->partial_message);
    LONGS_EQUAL(12, client->partial_message_length);

    relay_client_recv_text (client, "\nunknown2 arg\npartial");
    STRCMP_EQUAL("partial", client->partial_message);
    LONGS_EQUAL(7, client->partial_message_length);

    relay_client_recv_text (client, "");
    STRCMP_EQUAL("partial", client->partial_message);
    LONGS_EQUAL(7, client->partial_message_length);

    relay_client_recv_text (client, " end\n");
    POINTERS_EQUAL(NULL, client->partial_message);
    LONGS_EQUAL(0, client->partial_message_length);
}

/*
 * Test functions:
 *   relay_client_recv_text (data received when the partial message is full)
 *
 * Check that the partial message is not scanned again on each call: once the
 * limit is reached, receiving many small chunks of data must be fast.
 */

TEST(RelayClient, RecvTextLimitManyChunks)
{
    size_t chunk_size;
    clock_t start;
    double cpu_time;
    int i;

    CHECK(server);
    CHECK(client);

    chunk_size = RELAY_CLIENT_PARTIAL_MESSAGE_MAX_LENGTH;
    WEE_NEW_CHUNK(chunk_size);

    relay_client_recv_text (client, chunk);
    CHECK(client->partial_message);

    start = clock ();
    for (i = 0; i < 8192; i++)
    {
        relay_client_recv_text (client, "a");
    }
    cpu_time = (double)(clock () - start) / CLOCKS_PER_SEC;

    LONGS_EQUAL(RELAY_CLIENT_PARTIAL_MESSAGE_MAX_LENGTH,
                strlen (client->partial_message));

    /*
     * ignoring the data takes a few microseconds, scanning the partial
     * message on each call takes about one second
     */
    CHECK(cpu_time < 0.1);
}

/*
 * Test functions:
 *   relay_client_recv_buffer (end of websocket handshake "\r\n" received in
 *                             two parts)
 */

TEST(RelayClient, RecvBufferWebsocketSkipLf)
{
    CHECK(server);
    CHECK(client);

    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    client->bytes_recv = 1;

    /* '\n' alone: skipped, not decoded as the start of a websocket frame */
    client->http_req->skip_lf = 1;
    relay_client_recv_buffer (client, "\n", 1);
    LONGS_EQUAL(0, client->http_req->skip_lf);
    POINTERS_EQUAL(NULL, client->partial_ws_frame);
    LONGS_EQUAL(0, client->partial_ws_frame_size);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));

    /* '\n' then start of a frame: '\n' skipped, partial frame kept */
    client->http_req->skip_lf = 1;
    relay_client_recv_buffer (client, "\n\x81", 2);
    LONGS_EQUAL(0, client->http_req->skip_lf);
    LONGS_EQUAL(1, client->partial_ws_frame_size);
    MEMCMP_EQUAL("\x81", client->partial_ws_frame, 1);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));
}

/*
 * Test functions:
 *   relay_client_read_websocket_frames (frames after disconnection)
 */

TEST(RelayClient, ReadWebsocketFramesAfterDisconnection)
{
    struct t_relay_websocket_frame frames[2];
    char text[] = "init password=wrong\n", close_msg[] = "bye";

    CHECK(server);
    CHECK(client);

    config_file_option_set (relay_config_network_password, "secret", 1);

    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    client->bytes_recv = 1;

    /* wrong password: authentication failed, close frame is ignored */
    frames[0].opcode = RELAY_MSG_STANDARD;
    frames[0].payload_size = strlen (text);
    frames[0].payload = text;
    frames[1].opcode = RELAY_MSG_CLOSE;
    frames[1].payload_size = strlen (close_msg);
    frames[1].payload = close_msg;
    relay_client_read_websocket_frames (client, frames, 2);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);

    config_file_option_reset (relay_config_network_password, 1);
}

/*
 * Test functions:
 *   relay_client_set_status
 */

TEST(RelayClient, SetStatusEnded)
{
    CHECK(server);
    CHECK(client);

    relay_client_set_status (client, RELAY_STATUS_AUTH_FAILED);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);

    /* client ended: it can not be connected again */
    relay_client_set_status (client, RELAY_STATUS_CONNECTED);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);
    relay_client_set_status (client, RELAY_STATUS_CONNECTING);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);
    relay_client_set_status (client, RELAY_STATUS_AUTHENTICATING);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);
}

/*
 * Test functions:
 *   relay_client_recv_buffer (big websocket frame received in many parts)
 */

TEST(RelayClient, RecvBufferWebsocketBigFrame)
{
    unsigned char header[14];
    static char payload[256 * 1024];
    char *ptr_partial_ws_frame;
    int i, length, num_changes;

    CHECK(server);
    CHECK(client);

    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    client->bytes_recv = 1;

    /* payload with only empty lines (no command is executed) */
    length = sizeof (payload);
    memset (payload, '\n', length);

    /* header of a masked text frame (mask is 0) with a 64-bit length */
    header[0] = 0x81;
    header[1] = 0x80 | 127;
    for (i = 0; i < 8; i++)
    {
        header[2 + i] = ((unsigned long long)length >> ((7 - i) * 8)) & 0xFF;
    }
    memset (header + 10, 0, 4);
    relay_client_recv_buffer (client, (char *)header, sizeof (header));
    CHECK(client->partial_ws_frame);
    LONGS_EQUAL(sizeof (header), client->partial_ws_frame_size);

    /*
     * payload received in parts of 4096 bytes: the partial frame is not
     * allocated again (and copied) each time a part is received
     */
    num_changes = 0;
    ptr_partial_ws_frame = client->partial_ws_frame;
    for (i = 0; i < length - 4096; i += 4096)
    {
        relay_client_recv_buffer (client, payload + i, 4096);
        CHECK(client->partial_ws_frame);
        LONGS_EQUAL((int)sizeof (header) + i + 4096,
                    client->partial_ws_frame_size);
        CHECK(client->partial_ws_frame_size_alloc
              <= (int)sizeof (header) + length);
        if (client->partial_ws_frame != ptr_partial_ws_frame)
        {
            num_changes++;
            ptr_partial_ws_frame = client->partial_ws_frame;
        }
    }
    CHECK(num_changes <= 16);

    /* end of payload: frame is decoded, partial frame is freed */
    relay_client_recv_buffer (client, payload + i, length - i);
    POINTERS_EQUAL(NULL, client->partial_ws_frame);
    LONGS_EQUAL(0, client->partial_ws_frame_size);
    LONGS_EQUAL(0, client->partial_ws_frame_size_alloc);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));
}

/*
 * Test functions:
 *   relay_client_outqueue_add
 *   relay_client_outqueue_free_all
 */

TEST(RelayClient, OutqueueAdd)
{
    CHECK(server);
    CHECK(client);

    /* The out queue is empty on a new client. */
    POINTERS_EQUAL(NULL, client->outqueue);
    LONGS_EQUAL(0, client->outqueue_size);

    /* Nothing is queued with invalid arguments. */
    LONGS_EQUAL(0, relay_client_outqueue_add (NULL, "test", 4,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(0, relay_client_outqueue_add (client, NULL, 4,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(0, relay_client_outqueue_add (client, "test", 0,
                                              NULL, NULL, NULL, NULL));
    POINTERS_EQUAL(NULL, client->outqueue);
    LONGS_EQUAL(0, client->outqueue_size);

    /* The size of the messages queued is accumulated. */
    LONGS_EQUAL(1, relay_client_outqueue_add (client, "test", 4,
                                              NULL, NULL, NULL, NULL));
    CHECK(client->outqueue);
    LONGS_EQUAL(4, client->outqueue_size);
    LONGS_EQUAL(1, relay_client_outqueue_add (client, "message", 7,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(11, client->outqueue_size);

    /* The size is back to 0 when the out queue is freed. */
    relay_client_outqueue_free_all (client);
    POINTERS_EQUAL(NULL, client->outqueue);
    LONGS_EQUAL(0, client->outqueue_size);
}

/*
 * Test functions:
 *   relay_client_outqueue_add (the data queued is bounded)
 *
 * Check that a client which does not read data from the socket is
 * disconnected once the data queued exceeds the limit.
 */

TEST(RelayClient, OutqueueAddLimit)
{
    int chunk_size, i;

    CHECK(server);
    CHECK(client);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));

    chunk_size = 1024 * 1024;
    WEE_NEW_CHUNK(chunk_size);

    /* Queue 9 MB: the limit is not exceeded before the last message. */
    for (i = 0; i < 9; i++)
    {
        LONGS_EQUAL(1, relay_client_outqueue_add (client, chunk, chunk_size,
                                                  NULL, NULL, NULL, NULL));
    }
    LONGS_EQUAL(9 * 1024 * 1024, client->outqueue_size);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));

    /*
     * The data queued now exceeds the limit: the next message is not queued,
     * the client is disconnected and its out queue is freed.
     */
    LONGS_EQUAL(0, relay_client_outqueue_add (client, "test", 4,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    POINTERS_EQUAL(NULL, client->outqueue);
    LONGS_EQUAL(0, client->outqueue_size);
}

/*
 * Test functions:
 *   relay_client_outqueue_add (a single large message is queued)
 *
 * Check that a message larger than the limit is queued, so that a client
 * reading data from the socket is not disconnected because of a single large
 * message.
 */

TEST(RelayClient, OutqueueAddLimitSingleMessage)
{
    int chunk_size;

    CHECK(server);
    CHECK(client);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));

    chunk_size = 16 * 1024 * 1024;
    WEE_NEW_CHUNK(chunk_size);

    /* The message is queued although it is larger than the limit. */
    LONGS_EQUAL(1, relay_client_outqueue_add (client, chunk, chunk_size,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(16 * 1024 * 1024, client->outqueue_size);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));

    /* The next message is not queued and the client is disconnected. */
    LONGS_EQUAL(0, relay_client_outqueue_add (client, "test", 4,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    LONGS_EQUAL(0, client->outqueue_size);
}

/*
 * Test functions:
 *   relay_network_free_x509_cred
 *   relay_network_set_tls_cert_key (during TLS handshake)
 */

TEST(RelayClient, TlsCertKeySetDuringHandshake)
{
    gnutls_certificate_credentials_t old_x509_cred, peer_cred;
    gnutls_session_t peer_session;
    gnutls_datum_t cert, key;
    int i, rc, sv[2], dh_params_set;

    /* load certificate and key in memory */
    cert.data = (unsigned char *)TEST_RELAY_TLS_CERT_PEM;
    cert.size = strlen (TEST_RELAY_TLS_CERT_PEM);
    key.data = (unsigned char *)TEST_RELAY_TLS_KEY_PEM;
    key.size = strlen (TEST_RELAY_TLS_KEY_PEM);
    LONGS_EQUAL(0, gnutls_certificate_set_x509_key_mem (
                    relay_gnutls_x509_cred, &cert, &key,
                    GNUTLS_X509_FMT_PEM));

    /*
     * set empty Diffie-Hellman parameters, so that they are not generated on
     * first TLS client (which is slow)
     */
    dh_params_set = 0;
    if (!relay_gnutls_dh_params)
    {
        relay_gnutls_dh_params = (gnutls_dh_params_t *)malloc (
            sizeof (*relay_gnutls_dh_params));
        CHECK(relay_gnutls_dh_params);
        gnutls_dh_params_init (relay_gnutls_dh_params);
        dh_params_set = 1;
    }

    /* replace the client by a TLS client, connected with a socket pair */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    fcntl (sv[0], F_SETFL, fcntl (sv[0], F_GETFL) | O_NONBLOCK);
    fcntl (sv[1], F_SETFL, fcntl (sv[1], F_GETFL) | O_NONBLOCK);
    relay_client_free (client);
    server->tls = 1;
    client = relay_client_new (sv[0], "test", server);
    server->tls = 0;
    CHECK(client);
    old_x509_cred = relay_gnutls_x509_cred;
    POINTERS_EQUAL(old_x509_cred, client->gnutls_x509_cred);

    /* create the TLS session of the remote client */
    LONGS_EQUAL(0, gnutls_certificate_allocate_credentials (&peer_cred));
    LONGS_EQUAL(0, gnutls_init (&peer_session,
                                GNUTLS_CLIENT | GNUTLS_NONBLOCK));
    LONGS_EQUAL(0, gnutls_set_default_priority (peer_session));
    LONGS_EQUAL(0, gnutls_credentials_set (peer_session,
                                           GNUTLS_CRD_CERTIFICATE,
                                           peer_cred));
    gnutls_transport_set_int (peer_session, sv[1]);

    /* handshake in progress: nothing received yet from the remote client */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_client_handshake_timer_cb (client, NULL, 10));
    LONGS_EQUAL(0, client->gnutls_handshake_ok);

    /* certificate/key set two times during the handshake */
    relay_network_set_tls_cert_key (0);
    relay_network_set_tls_cert_key (0);
    CHECK(relay_gnutls_x509_cred != old_x509_cred);
    POINTERS_EQUAL(old_x509_cred, client->gnutls_x509_cred);

    /* the handshake uses the credentials set when the client was created */
    rc = GNUTLS_E_AGAIN;
    for (i = 0; (i < 20) && ((rc != 0) || !client->gnutls_handshake_ok); i++)
    {
        if (rc != 0)
            rc = gnutls_handshake (peer_session);
        if (!client->gnutls_handshake_ok)
            relay_client_handshake_timer_cb (client, NULL, 10);
    }
    LONGS_EQUAL(0, rc);
    LONGS_EQUAL(1, client->gnutls_handshake_ok);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);

    /* client disconnected: the old credentials are freed */
    relay_client_set_status (client, RELAY_STATUS_DISCONNECTED);
    POINTERS_EQUAL(NULL, client->gnutls_x509_cred);

    gnutls_deinit (peer_session);
    gnutls_certificate_free_credentials (peer_cred);
    close (sv[1]);
    if (dh_params_set)
    {
        gnutls_dh_params_deinit (*relay_gnutls_dh_params);
        free (relay_gnutls_dh_params);
        relay_gnutls_dh_params = NULL;
    }
}
