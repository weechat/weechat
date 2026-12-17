/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test websocket functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <string.h>
#include <zlib.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-http.h"
#include "src/plugins/relay/relay-websocket.h"

extern void relay_websocket_deflate_free_stream_deflate (struct t_relay_websocket_deflate *ws_deflate);
extern void relay_websocket_deflate_free_stream_inflate (struct t_relay_websocket_deflate *ws_deflate);
extern char *relay_websocket_deflate (const void *data, size_t size, z_stream *strm,
                                      size_t *size_compressed);
extern char *relay_websocket_inflate (const void *data, size_t size, z_stream *strm,
                                      size_t *size_decompressed);
}

TEST_GROUP(RelayWebsocket)
{
};

/*
 * Test functions:
 *   relay_websocket_deflate_alloc
 *   relay_websocket_deflate_init_stream_deflate
 *   relay_websocket_deflate_free_stream_deflate
 *   relay_websocket_deflate_init_stream_inflate
 *   relay_websocket_deflate_free_stream_inflate
 *   relay_websocket_deflate_free
 */

TEST(RelayWebsocket, DeflateAllocFree)
{
    struct t_relay_websocket_deflate *ws_deflate;

    ws_deflate = relay_websocket_deflate_alloc ();
    LONGS_EQUAL(0, ws_deflate->enabled);
    LONGS_EQUAL(0, ws_deflate->server_context_takeover);
    LONGS_EQUAL(0, ws_deflate->client_context_takeover);
    LONGS_EQUAL(0, ws_deflate->window_bits_deflate);
    LONGS_EQUAL(0, ws_deflate->window_bits_inflate);
    LONGS_EQUAL(0, ws_deflate->server_max_window_bits_recv);
    LONGS_EQUAL(0, ws_deflate->client_max_window_bits_recv);
    POINTERS_EQUAL(NULL, ws_deflate->strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate->strm_inflate);

    ws_deflate->window_bits_deflate = 15;
    ws_deflate->window_bits_inflate = 15;

    ws_deflate->strm_deflate = (z_stream *)calloc (1, sizeof (*ws_deflate->strm_deflate));
    CHECK(ws_deflate->strm_deflate);
    relay_websocket_deflate_init_stream_deflate (ws_deflate);
    relay_websocket_deflate_free_stream_deflate (ws_deflate);
    POINTERS_EQUAL(NULL, ws_deflate->strm_deflate);

    ws_deflate->strm_inflate = (z_stream *)calloc (1, sizeof (*ws_deflate->strm_inflate));
    CHECK(ws_deflate->strm_inflate);
    relay_websocket_deflate_init_stream_inflate (ws_deflate);
    relay_websocket_deflate_free_stream_inflate (ws_deflate);
    POINTERS_EQUAL(NULL, ws_deflate->strm_inflate);

    relay_websocket_deflate_free (ws_deflate);

    /* Test free of NULL websocket deflate. */
    relay_websocket_deflate_free (NULL);
}

/*
 * Test functions:
 *   relay_websocket_is_valid_http_get
 */

TEST(RelayWebsocket, IsValidHttpGet)
{
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, NULL));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, ""));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, "xxx"));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, "GET /api\r\n"));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, "GET /api test\r\n"));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, "GET /api HTTP/1.1\r\n"));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_API, "GET /weechat\r\n"));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_API, "GET /weechat test\r\n"));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_API, "GET /weechat HTTP/1.1\r\n"));

    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, "GET /weechat test\r\n"));
    LONGS_EQUAL(0, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_API, "GET /api test\r\n"));

    LONGS_EQUAL(1, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, "GET /weechat\r\n"));
    LONGS_EQUAL(1, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_WEECHAT, "GET /weechat HTTP/1.1\r\n"));
    LONGS_EQUAL(1, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_API, "GET /api\r\n"));
    LONGS_EQUAL(1, relay_websocket_is_valid_http_get (RELAY_PROTOCOL_API, "GET /api HTTP/1.1\r\n"));
}

/*
 * Test functions:
 *   relay_websocket_client_handshake_valid
 *   relay_websocket_build_handshake
 */

TEST(RelayWebsocket, ClientHandshakeValid)
{
    struct t_relay_http_request *request;
    char *str;

    LONGS_EQUAL(-1, relay_websocket_client_handshake_valid (NULL));

    request = relay_http_request_alloc ();
    CHECK(request);

    LONGS_EQUAL(-1, relay_websocket_client_handshake_valid (NULL));

    LONGS_EQUAL(-1, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "upgrade", NULL);
    LONGS_EQUAL(-1, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "upgrade", "test");
    LONGS_EQUAL(-1, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "upgrade", "websocket");
    LONGS_EQUAL(-1, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "sec-websocket-key", NULL);
    LONGS_EQUAL(-1, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "sec-websocket-key", "CI1sXhf/u2o34BfWK7NeIg==");
    LONGS_EQUAL(0, relay_websocket_client_handshake_valid (request));

    STRCMP_EQUAL(NULL, relay_websocket_build_handshake (NULL));

    WEE_TEST_STR(
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: fhLJYtv//ugX2vQXpifQgByRZ5Y=\r\n"
        "\r\n",
        relay_websocket_build_handshake (request));

    config_file_option_set (relay_config_network_websocket_allowed_origins, "example.com", 1);
    LONGS_EQUAL(-2, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "origin", NULL);
    LONGS_EQUAL(-2, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "origin", "weechat.org");
    LONGS_EQUAL(-2, relay_websocket_client_handshake_valid (request));
    hashtable_set (request->headers, "origin", "example.com");
    LONGS_EQUAL(0, relay_websocket_client_handshake_valid (request));
    config_file_option_reset (relay_config_network_websocket_allowed_origins, 1);

    relay_websocket_deflate_reinit (request->ws_deflate);
    relay_websocket_parse_extensions ("permessage-deflate", request->ws_deflate, 1);
    LONGS_EQUAL(1, request->ws_deflate->enabled);
    LONGS_EQUAL(1, request->ws_deflate->server_context_takeover);
    LONGS_EQUAL(1, request->ws_deflate->client_context_takeover);
    LONGS_EQUAL(15, request->ws_deflate->window_bits_deflate);
    LONGS_EQUAL(15, request->ws_deflate->window_bits_inflate);
    LONGS_EQUAL(0, request->ws_deflate->server_max_window_bits_recv);
    LONGS_EQUAL(0, request->ws_deflate->client_max_window_bits_recv);
    WEE_TEST_STR(
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: fhLJYtv//ugX2vQXpifQgByRZ5Y=\r\n"
        "Sec-WebSocket-Extensions: permessage-deflate\r\n"
        "\r\n",
        relay_websocket_build_handshake (request));

    relay_websocket_deflate_reinit (request->ws_deflate);
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits",
        request->ws_deflate,
        1);
    LONGS_EQUAL(1, request->ws_deflate->enabled);
    LONGS_EQUAL(1, request->ws_deflate->server_context_takeover);
    LONGS_EQUAL(1, request->ws_deflate->client_context_takeover);
    LONGS_EQUAL(15, request->ws_deflate->window_bits_deflate);
    LONGS_EQUAL(15, request->ws_deflate->window_bits_inflate);
    LONGS_EQUAL(0, request->ws_deflate->server_max_window_bits_recv);
    LONGS_EQUAL(1, request->ws_deflate->client_max_window_bits_recv);
    WEE_TEST_STR(
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: fhLJYtv//ugX2vQXpifQgByRZ5Y=\r\n"
        "Sec-WebSocket-Extensions: permessage-deflate; client_max_window_bits=15\r\n"
        "\r\n",
        relay_websocket_build_handshake (request));

    relay_websocket_deflate_reinit (request->ws_deflate);
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits = 12; server_no_context_takeover",
        request->ws_deflate,
        1);
    LONGS_EQUAL(1, request->ws_deflate->enabled);
    LONGS_EQUAL(0, request->ws_deflate->server_context_takeover);
    LONGS_EQUAL(1, request->ws_deflate->client_context_takeover);
    LONGS_EQUAL(15, request->ws_deflate->window_bits_deflate);
    LONGS_EQUAL(12, request->ws_deflate->window_bits_inflate);
    LONGS_EQUAL(0, request->ws_deflate->server_max_window_bits_recv);
    LONGS_EQUAL(1, request->ws_deflate->client_max_window_bits_recv);
    WEE_TEST_STR(
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: fhLJYtv//ugX2vQXpifQgByRZ5Y=\r\n"
        "Sec-WebSocket-Extensions: permessage-deflate; server_no_context_takeover; client_max_window_bits=12\r\n"
        "\r\n",
        relay_websocket_build_handshake (request));

    relay_websocket_deflate_reinit (request->ws_deflate);
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits = 12; server_max_window_bits=8; client_no_context_takeover; server_no_context_takeover",
        request->ws_deflate,
        1);
    LONGS_EQUAL(1, request->ws_deflate->enabled);
    LONGS_EQUAL(0, request->ws_deflate->server_context_takeover);
    LONGS_EQUAL(0, request->ws_deflate->client_context_takeover);
    LONGS_EQUAL(8, request->ws_deflate->window_bits_deflate);
    LONGS_EQUAL(12, request->ws_deflate->window_bits_inflate);
    LONGS_EQUAL(1, request->ws_deflate->server_max_window_bits_recv);
    LONGS_EQUAL(1, request->ws_deflate->client_max_window_bits_recv);
    WEE_TEST_STR(
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: fhLJYtv//ugX2vQXpifQgByRZ5Y=\r\n"
        "Sec-WebSocket-Extensions: permessage-deflate; server_no_context_takeover; client_no_context_takeover; server_max_window_bits=8; client_max_window_bits=12\r\n"
        "\r\n",
        relay_websocket_build_handshake (request));

    relay_websocket_deflate_reinit (request->ws_deflate);
    hashtable_set (request->headers, "sec-websocket-protocol",
                   WEBSOCKET_SUB_PROTOCOL_API_WEECHAT
                   ", base64url.bearer.authorization.weechat.cGxhaW46c2VjcmV0X3Bhc3N3b3Jk"
                   ", totp.weechat.123456");
    WEE_TEST_STR(
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: fhLJYtv//ugX2vQXpifQgByRZ5Y=\r\n"
        "Sec-WebSocket-Protocol: " WEBSOCKET_SUB_PROTOCOL_API_WEECHAT "\r\n"
        "\r\n",
        relay_websocket_build_handshake (request));

    hashtable_set (request->headers, "sec-websocket-protocol",
                   "chat, superchat");
    WEE_TEST_STR(
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: fhLJYtv//ugX2vQXpifQgByRZ5Y=\r\n"
        "\r\n",
        relay_websocket_build_handshake (request));

    relay_http_request_free (request);
}

/*
 * Test functions:
 *   relay_websocket_parse_extensions
 */

TEST(RelayWebsocket, ParseExtensions)
{
    struct t_relay_websocket_deflate ws_deflate;

    relay_websocket_parse_extensions (NULL, NULL, 1);
    relay_websocket_parse_extensions ("test", NULL, 1);
    relay_websocket_parse_extensions (NULL, &ws_deflate, 1);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions ("test", &ws_deflate, 1);
    LONGS_EQUAL(0, ws_deflate.enabled);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions ("permessage-deflate", &ws_deflate, 0);
    LONGS_EQUAL(0, ws_deflate.enabled);
    LONGS_EQUAL(0, ws_deflate.server_context_takeover);
    LONGS_EQUAL(0, ws_deflate.client_context_takeover);
    LONGS_EQUAL(0, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(0, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions ("permessage-deflate", &ws_deflate, 1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(1, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(15, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(15, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions ("permessage-deflate; client_max_window_bits",
                                      &ws_deflate,
                                      1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(1, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(15, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(15, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    /* Client_max_window_bits < 8 (min value) */
    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits=4",
        &ws_deflate,
        1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(1, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(15, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(8, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    /* Client_max_window_bits > 15 (max value) */
    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits=30",
        &ws_deflate,
        1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(1, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(15, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(15, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    /* Invalid value for client_max_window_bits */
    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits=test",
        &ws_deflate,
        1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(1, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(15, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(15, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits=9",
        &ws_deflate,
        1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(1, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(15, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(9, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits=9; server_max_window_bits=10",
        &ws_deflate,
        1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(1, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(10, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(9, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits=9; server_max_window_bits=10; "
        "server_no_context_takeover",
        &ws_deflate,
        1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(0, ws_deflate.server_context_takeover);
    LONGS_EQUAL(1, ws_deflate.client_context_takeover);
    LONGS_EQUAL(10, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(9, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);

    memset (&ws_deflate, 0, sizeof (ws_deflate));
    relay_websocket_parse_extensions (
        "permessage-deflate; client_max_window_bits=9; server_max_window_bits=10; "
        "server_no_context_takeover; client_no_context_takeover",
        &ws_deflate,
        1);
    LONGS_EQUAL(1, ws_deflate.enabled);
    LONGS_EQUAL(0, ws_deflate.server_context_takeover);
    LONGS_EQUAL(0, ws_deflate.client_context_takeover);
    LONGS_EQUAL(10, ws_deflate.window_bits_deflate);
    LONGS_EQUAL(9, ws_deflate.window_bits_inflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_deflate);
    POINTERS_EQUAL(NULL, ws_deflate.strm_inflate);
}

/*
 * Test functions:
 *   relay_websocket_deflate
 *   relay_websocket_inflate
 */

TEST(RelayWebsocket, Inflate)
{
    struct t_relay_websocket_deflate *ws_deflate;
    char payload[256], *payload_comp, *payload_decomp;
    size_t size_comp, size_decomp;
    int i;

    ws_deflate = relay_websocket_deflate_alloc ();
    CHECK(ws_deflate);

    ws_deflate->window_bits_deflate = 15;
    ws_deflate->window_bits_inflate = 15;

    ws_deflate->strm_deflate = (z_stream *)calloc (1, sizeof (*ws_deflate->strm_deflate));
    CHECK(ws_deflate->strm_deflate);
    LONGS_EQUAL(1, relay_websocket_deflate_init_stream_deflate (ws_deflate));

    ws_deflate->strm_inflate = (z_stream *)calloc (1, sizeof (*ws_deflate->strm_inflate));
    CHECK(ws_deflate->strm_inflate);
    LONGS_EQUAL(1, relay_websocket_deflate_init_stream_inflate (ws_deflate));

    for (i = 0; i < (int)sizeof (payload); i++)
    {
        payload[i] = i % 64;
    }

    POINTERS_EQUAL(NULL, relay_websocket_deflate (NULL, 0, NULL, NULL));
    POINTERS_EQUAL(NULL, relay_websocket_deflate (payload, 0, NULL, NULL));
    POINTERS_EQUAL(NULL, relay_websocket_deflate (payload, sizeof (payload),
                                                  NULL, NULL));
    POINTERS_EQUAL(NULL, relay_websocket_deflate (payload, sizeof (payload),
                                                  ws_deflate->strm_deflate, NULL));

    payload_comp = (char *)relay_websocket_deflate (payload, sizeof (payload),
                                                    ws_deflate->strm_deflate, &size_comp);
    CHECK(payload_comp);
    CHECK((size_comp > 0) && (size_comp < (int)sizeof (payload)));

    payload_decomp = (char *)relay_websocket_inflate (payload_comp, size_comp,
                                                      ws_deflate->strm_inflate, &size_decomp);
    CHECK(payload_decomp);
    LONGS_EQUAL(sizeof (payload), size_decomp);
    MEMCMP_EQUAL(payload, payload_decomp, sizeof (payload));

    free (payload_decomp);
    free (payload_comp);

    relay_websocket_deflate_free (ws_deflate);

    /*
     * Protection against "deflate bomb": a small compressed frame that
     * decompresses to more than WEBSOCKET_INFLATE_MAX_SIZE must be rejected
     * (relay_websocket_inflate returns NULL).
     */
    ws_deflate = relay_websocket_deflate_alloc ();
    CHECK(ws_deflate);
    ws_deflate->window_bits_deflate = 15;
    ws_deflate->window_bits_inflate = 15;
    ws_deflate->strm_deflate = (z_stream *)calloc (1, sizeof (*ws_deflate->strm_deflate));
    CHECK(ws_deflate->strm_deflate);
    LONGS_EQUAL(1, relay_websocket_deflate_init_stream_deflate (ws_deflate));
    ws_deflate->strm_inflate = (z_stream *)calloc (1, sizeof (*ws_deflate->strm_inflate));
    CHECK(ws_deflate->strm_inflate);
    LONGS_EQUAL(1, relay_websocket_deflate_init_stream_inflate (ws_deflate));

    /* Highly compressible payload that decompresses past the maximum size */
    size_t bomb_size = WEBSOCKET_INFLATE_MAX_SIZE + (1024 * 1024);
    char *bomb = (char *)calloc (1, bomb_size);
    CHECK(bomb);

    payload_comp = (char *)relay_websocket_deflate (bomb, bomb_size,
                                                    ws_deflate->strm_deflate, &size_comp);
    CHECK(payload_comp);
    CHECK(size_comp < bomb_size);

    payload_decomp = (char *)relay_websocket_inflate (payload_comp, size_comp,
                                                      ws_deflate->strm_inflate, &size_decomp);
    POINTERS_EQUAL(NULL, payload_decomp);

    free (payload_comp);
    free (bomb);

    relay_websocket_deflate_free (ws_deflate);
}

/*
 * Test functions:
 *   relay_websocket_decode_frame
 */

TEST(RelayWebsocket, DecodeFrame)
{
    struct t_relay_websocket_frame *frames;
    char *partial_ws_frame;
    int num_frames, partial_ws_frame_size, partial_ws_frame_size_alloc;
    /* Small unmasked binary frame with payload "hello" */
    unsigned char frame_ok[7] = { 0x82, 0x05, 'h', 'e', 'l', 'l', 'o' };
    /* Masked frame announcing a 1 GB payload (64-bit length field) */
    unsigned char frame_too_big[10] = {
        0x82, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00,
    };
    /* Unmasked PING frame with payload "hi" */
    unsigned char frame_ping[4] = { 0x89, 0x02, 'h', 'i' };
    /* Same PING frame, fragmented (FIN not set) */
    unsigned char frame_ping_frag[4] = { 0x09, 0x02, 'h', 'i' };
    /* Same PING frame, compressed (RSV1 set) */
    unsigned char frame_ping_comp[4] = { 0xC9, 0x02, 'h', 'i' };
    /* PING frame announcing a payload of 126 bytes (16-bit length field) */
    unsigned char frame_ping_too_big[4] = { 0x89, 0x7E, 0x00, 0x7E };
    /* CLOSE frame with a payload of 125 bytes (the maximum allowed) */
    unsigned char frame_close_max[2 + WEBSOCKET_CONTROL_FRAME_MAX_LENGTH] = {
        0x88, WEBSOCKET_CONTROL_FRAME_MAX_LENGTH,
    };
    /* Binary frame with a payload of 126 bytes (16-bit length field) */
    unsigned char frame_binary_126[4 + 126] = { 0x82, 0x7E, 0x00, 0x7E };

    /* A valid small frame is decoded. */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_ok, sizeof (frame_ok), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    LONGS_EQUAL(5, frames[0].payload_size);
    MEMCMP_EQUAL("hello", frames[0].payload, 5);
    free (frames[0].payload);
    free (frames);
    free (partial_ws_frame);

    /* A frame announcing an oversized payload is rejected (return 0). */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(0, relay_websocket_decode_frame (
                    frame_too_big, sizeof (frame_too_big), 1, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    free (frames);
    free (partial_ws_frame);

    /* A valid control frame is decoded. */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_ping, sizeof (frame_ping), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    LONGS_EQUAL(RELAY_MSG_PING, frames[0].opcode);
    LONGS_EQUAL(2, frames[0].payload_size);
    MEMCMP_EQUAL("hi", frames[0].payload, 2);
    free (frames[0].payload);
    free (frames);
    free (partial_ws_frame);

    /* A fragmented control frame is rejected (return 0). */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(0, relay_websocket_decode_frame (
                    frame_ping_frag, sizeof (frame_ping_frag), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    free (frames);
    free (partial_ws_frame);

    /* A compressed control frame is rejected (return 0). */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(0, relay_websocket_decode_frame (
                    frame_ping_comp, sizeof (frame_ping_comp), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    free (frames);
    free (partial_ws_frame);

    /*
     * A control frame announcing a payload larger than 125 bytes is rejected
     * (return 0).
     */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(0, relay_websocket_decode_frame (
                    frame_ping_too_big, sizeof (frame_ping_too_big), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    free (frames);
    free (partial_ws_frame);

    /* A control frame with a payload of exactly 125 bytes is decoded. */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_close_max, sizeof (frame_close_max), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    LONGS_EQUAL(RELAY_MSG_CLOSE, frames[0].opcode);
    LONGS_EQUAL(WEBSOCKET_CONTROL_FRAME_MAX_LENGTH, frames[0].payload_size);
    free (frames[0].payload);
    free (frames);
    free (partial_ws_frame);

    /* The control frame length limit does not apply to a data frame. */
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_binary_126, sizeof (frame_binary_126), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    LONGS_EQUAL(RELAY_MSG_STANDARD, frames[0].opcode);
    LONGS_EQUAL(126, frames[0].payload_size);
    free (frames[0].payload);
    free (frames);
    free (partial_ws_frame);
}

/*
 * Test functions:
 *   relay_websocket_decode_frame (frames received in many parts)
 */

TEST(RelayWebsocket, DecodeFramePartial)
{
    struct t_relay_websocket_frame *frames;
    char *partial_ws_frame;
    int i, num_frames, partial_ws_frame_size, partial_ws_frame_size_alloc;
    int num_alloc_changes, size_alloc;
    /* Small unmasked binary frame with payload "hello" */
    unsigned char frame_ok[7] = { 0x82, 0x05, 'h', 'e', 'l', 'l', 'o' };
    /* Unmasked binary frame with a payload of 1000 bytes */
    unsigned char frame_binary_1000[4 + 1000] = { 0x82, 0x7E, 0x03, 0xE8 };
    unsigned char buffer[4 + 10];
    unsigned char buffer_end[1004 - 500 + 3];

    for (i = 0; i < 1000; i++)
    {
        frame_binary_1000[4 + i] = 'a' + (i % 26);
    }

    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;

    /* First part of the small frame: frame is incomplete. */
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_ok, 3, 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(0, num_frames);
    POINTERS_EQUAL(NULL, frames);
    CHECK(partial_ws_frame);
    LONGS_EQUAL(3, partial_ws_frame_size);
    LONGS_EQUAL(3, partial_ws_frame_size_alloc);
    MEMCMP_EQUAL(frame_ok, partial_ws_frame, 3);

    /*
     * End of the small frame and beginning of the big frame: the small frame
     * is decoded and the beginning of the big frame is kept.
     */
    memcpy (buffer, frame_ok + 3, 4);
    memcpy (buffer + 4, frame_binary_1000, 10);
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    buffer, sizeof (buffer), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    LONGS_EQUAL(5, frames[0].payload_size);
    MEMCMP_EQUAL("hello", frames[0].payload, 5);
    free (frames[0].payload);
    free (frames);
    CHECK(partial_ws_frame);
    LONGS_EQUAL(10, partial_ws_frame_size);
    CHECK(partial_ws_frame_size_alloc >= 10);
    MEMCMP_EQUAL(frame_binary_1000, partial_ws_frame, 10);

    /*
     * Rest of the big frame received in parts of 10 bytes: the size
     * allocated for the partial frame grows exponentially, so it changes
     * only a few times.
     */
    num_alloc_changes = 0;
    size_alloc = partial_ws_frame_size_alloc;
    for (i = 10; i < (int)sizeof (frame_binary_1000) - 10; i += 10)
    {
        frames = NULL;
        num_frames = 0;
        LONGS_EQUAL(1, relay_websocket_decode_frame (
                        frame_binary_1000 + i, 10, 0, NULL,
                        &frames, &num_frames, &partial_ws_frame,
                        &partial_ws_frame_size,
                        &partial_ws_frame_size_alloc));
        LONGS_EQUAL(0, num_frames);
        CHECK(partial_ws_frame);
        LONGS_EQUAL(i + 10, partial_ws_frame_size);
        CHECK(partial_ws_frame_size_alloc >= partial_ws_frame_size);
        CHECK(partial_ws_frame_size_alloc <= (int)sizeof (frame_binary_1000));
        if (partial_ws_frame_size_alloc != size_alloc)
        {
            num_alloc_changes++;
            size_alloc = partial_ws_frame_size_alloc;
        }
    }
    CHECK(num_alloc_changes <= 8);
    MEMCMP_EQUAL(frame_binary_1000, partial_ws_frame, partial_ws_frame_size);

    /* End of the big frame: frame is decoded, partial frame is freed. */
    frames = NULL;
    num_frames = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_binary_1000 + i, sizeof (frame_binary_1000) - i,
                    0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    LONGS_EQUAL(1000, frames[0].payload_size);
    MEMCMP_EQUAL(frame_binary_1000 + 4, frames[0].payload, 1000);
    free (frames[0].payload);
    free (frames);
    POINTERS_EQUAL(NULL, partial_ws_frame);
    LONGS_EQUAL(0, partial_ws_frame_size);
    LONGS_EQUAL(0, partial_ws_frame_size_alloc);

    /* Big frame received in two parts: first part. */
    frames = NULL;
    num_frames = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_binary_1000, 500, 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(0, num_frames);
    CHECK(partial_ws_frame);
    LONGS_EQUAL(500, partial_ws_frame_size);

    /*
     * End of the big frame and beginning of the small frame: the big frame
     * is decoded, and the allocated size is reduced to the size of the
     * small frame.
     */
    memcpy (buffer_end, frame_binary_1000 + 500,
            sizeof (frame_binary_1000) - 500);
    memcpy (buffer_end + sizeof (frame_binary_1000) - 500, frame_ok, 3);
    frames = NULL;
    num_frames = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    buffer_end, sizeof (buffer_end), 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    LONGS_EQUAL(1000, frames[0].payload_size);
    MEMCMP_EQUAL(frame_binary_1000 + 4, frames[0].payload, 1000);
    free (frames[0].payload);
    free (frames);
    CHECK(partial_ws_frame);
    LONGS_EQUAL(3, partial_ws_frame_size);
    LONGS_EQUAL((int)sizeof (frame_ok), partial_ws_frame_size_alloc);
    MEMCMP_EQUAL(frame_ok, partial_ws_frame, 3);

    /* End of the small frame: frame is decoded, partial frame is freed. */
    frames = NULL;
    num_frames = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    frame_ok + 3, sizeof (frame_ok) - 3, 0, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    CHECK(frames);
    MEMCMP_EQUAL("hello", frames[0].payload, 5);
    free (frames[0].payload);
    free (frames);
    POINTERS_EQUAL(NULL, partial_ws_frame);
    LONGS_EQUAL(0, partial_ws_frame_size);
    LONGS_EQUAL(0, partial_ws_frame_size_alloc);
}

/*
 * Test functions:
 *   relay_websocket_encode_frame
 */

TEST(RelayWebsocket, EncodeFrame)
{
    struct t_relay_websocket_deflate *ws_deflate, *ws_inflate;
    struct t_relay_websocket_frame *frames;
    char *frame, *payload, *partial_ws_frame;
    unsigned long long length_frame;
    int i, num_frames, partial_ws_frame_size, partial_ws_frame_size_alloc;

    /* Small frame, not masked. */
    frame = relay_websocket_encode_frame (NULL, WEBSOCKET_FRAME_OPCODE_TEXT,
                                          0, "hello", 5, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(7, length_frame);
    MEMCMP_EQUAL("\x81\x05hello", frame, 7);
    free (frame);

    /* Empty frame (pong). */
    frame = relay_websocket_encode_frame (NULL, WEBSOCKET_FRAME_OPCODE_PONG,
                                          0, "", 0, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(2, length_frame);
    MEMCMP_EQUAL("\x8A\x00", frame, 2);
    free (frame);

    /* Small frame, masked: decoded as a masked frame. */
    frame = relay_websocket_encode_frame (NULL, WEBSOCKET_FRAME_OPCODE_BINARY,
                                          1, "hello", 5, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(11, length_frame);
    LONGS_EQUAL(0x82, (unsigned char)frame[0]);
    LONGS_EQUAL(0x85, (unsigned char)frame[1]);
    frames = NULL;
    num_frames = 0;
    partial_ws_frame = NULL;
    partial_ws_frame_size = 0;
    partial_ws_frame_size_alloc = 0;
    LONGS_EQUAL(1, relay_websocket_decode_frame (
                    (unsigned char *)frame, length_frame, 1, NULL,
                    &frames, &num_frames, &partial_ws_frame,
                    &partial_ws_frame_size,
                    &partial_ws_frame_size_alloc));
    LONGS_EQUAL(1, num_frames);
    LONGS_EQUAL(5, frames[0].payload_size);
    MEMCMP_EQUAL("hello", frames[0].payload, 5);
    free (frames[0].payload);
    free (frames);
    free (partial_ws_frame);
    free (frame);

    payload = (char *)malloc (70000);
    CHECK(payload);
    for (i = 0; i < 70000; i++)
    {
        payload[i] = 'a' + (i % 26);
    }

    /* Length on 2 bytes (126 to 65535 bytes). */
    frame = relay_websocket_encode_frame (NULL, WEBSOCKET_FRAME_OPCODE_TEXT,
                                          0, payload, 300, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(4 + 300, length_frame);
    MEMCMP_EQUAL("\x81\x7E\x01\x2C", frame, 4);
    MEMCMP_EQUAL(payload, frame + 4, 300);
    free (frame);

    /* Length on 8 bytes (more than 65535 bytes). */
    frame = relay_websocket_encode_frame (NULL, WEBSOCKET_FRAME_OPCODE_TEXT,
                                          0, payload, 70000, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(10 + 70000, length_frame);
    MEMCMP_EQUAL("\x81\x7F\x00\x00\x00\x00\x00\x01\x11\x70",
                 frame, 10);
    MEMCMP_EQUAL(payload, frame + 10, 70000);
    free (frame);

    /* Masked with length on 8 bytes. */
    frame = relay_websocket_encode_frame (NULL, WEBSOCKET_FRAME_OPCODE_TEXT,
                                          1, payload, 70000, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(14 + 70000, length_frame);
    LONGS_EQUAL(0xFF, (unsigned char)frame[1]);
    free (frame);

    /* Compression (permessage-deflate), with context takeover. */
    ws_deflate = relay_websocket_deflate_alloc ();
    CHECK(ws_deflate);
    ws_deflate->enabled = 1;
    ws_deflate->server_context_takeover = 1;
    ws_deflate->window_bits_deflate = 15;
    ws_inflate = relay_websocket_deflate_alloc ();
    CHECK(ws_inflate);
    ws_inflate->enabled = 1;
    ws_inflate->client_context_takeover = 1;
    ws_inflate->window_bits_inflate = 15;
    for (i = 0; i < 2; i++)
    {
        frame = relay_websocket_encode_frame (ws_deflate,
                                              WEBSOCKET_FRAME_OPCODE_TEXT,
                                              0, payload, 1000,
                                              &length_frame);
        CHECK(frame);
        /* Bits FIN and RSV1 set. */
        LONGS_EQUAL(0xC1, (unsigned char)frame[0]);
        CHECK(length_frame < 1000);
        CHECK(ws_deflate->strm_deflate);
        frames = NULL;
        num_frames = 0;
        partial_ws_frame = NULL;
        partial_ws_frame_size = 0;
        partial_ws_frame_size_alloc = 0;
        LONGS_EQUAL(1, relay_websocket_decode_frame (
                        (unsigned char *)frame, length_frame, 0, ws_inflate,
                        &frames, &num_frames, &partial_ws_frame,
                        &partial_ws_frame_size,
                        &partial_ws_frame_size_alloc));
        LONGS_EQUAL(1, num_frames);
        LONGS_EQUAL(1000, frames[0].payload_size);
        MEMCMP_EQUAL(payload, frames[0].payload, 1000);
        free (frames[0].payload);
        free (frames);
        free (partial_ws_frame);
        free (frame);
    }

    /* Control frame: not compressed. */
    frame = relay_websocket_encode_frame (ws_deflate,
                                          WEBSOCKET_FRAME_OPCODE_PING,
                                          0, "hi", 2, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(4, length_frame);
    MEMCMP_EQUAL("\x89\x02hi", frame, 4);
    free (frame);

    /* Empty payload: not compressed. */
    frame = relay_websocket_encode_frame (ws_deflate,
                                          WEBSOCKET_FRAME_OPCODE_TEXT,
                                          0, "", 0, &length_frame);
    CHECK(frame);
    LONGS_EQUAL(2, length_frame);
    MEMCMP_EQUAL("\x81\x00", frame, 2);
    free (frame);

    relay_websocket_deflate_free (ws_deflate);
    relay_websocket_deflate_free (ws_inflate);

    /* Compression without context takeover: stream freed after use. */
    ws_deflate = relay_websocket_deflate_alloc ();
    CHECK(ws_deflate);
    ws_deflate->enabled = 1;
    ws_deflate->server_context_takeover = 0;
    ws_deflate->window_bits_deflate = 15;
    ws_inflate = relay_websocket_deflate_alloc ();
    CHECK(ws_inflate);
    ws_inflate->enabled = 1;
    ws_inflate->window_bits_inflate = 15;
    for (i = 0; i < 2; i++)
    {
        frame = relay_websocket_encode_frame (ws_deflate,
                                              WEBSOCKET_FRAME_OPCODE_BINARY,
                                              0, payload, 1000,
                                              &length_frame);
        CHECK(frame);
        LONGS_EQUAL(0xC2, (unsigned char)frame[0]);
        POINTERS_EQUAL(NULL, ws_deflate->strm_deflate);
        frames = NULL;
        num_frames = 0;
        partial_ws_frame = NULL;
        partial_ws_frame_size = 0;
        partial_ws_frame_size_alloc = 0;
        LONGS_EQUAL(1, relay_websocket_decode_frame (
                        (unsigned char *)frame, length_frame, 0, ws_inflate,
                        &frames, &num_frames, &partial_ws_frame,
                        &partial_ws_frame_size,
                        &partial_ws_frame_size_alloc));
        LONGS_EQUAL(1, num_frames);
        LONGS_EQUAL(1000, frames[0].payload_size);
        MEMCMP_EQUAL(payload, frames[0].payload, 1000);
        free (frames[0].payload);
        free (frames);
        free (partial_ws_frame);
        free (frame);
        POINTERS_EQUAL(NULL, ws_inflate->strm_inflate);
    }
    relay_websocket_deflate_free (ws_deflate);
    relay_websocket_deflate_free (ws_inflate);

    free (payload);
}

/*
 * Test functions:
 *   relay_websocket_deflate_print_log
 */

TEST(RelayWebsocket, DeflatePrintLog)
{
    /* TODO: write tests */
}
