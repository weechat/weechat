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
#include "src/core/core-config-file.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-client.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-http.h"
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
extern void relay_client_read_websocket_frames (
    struct t_relay_client *client,
    struct t_relay_websocket_frame *frames,
    int num_frames);
}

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
