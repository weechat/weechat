/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay client functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <gnutls/gnutls.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-client.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-http.h"
#include "src/plugins/relay/relay-network.h"
#include "src/plugins/relay/relay-raw.h"
#include "src/plugins/relay/relay-server.h"
#include "src/plugins/relay/relay-websocket.h"
#include "src/plugins/relay/irc/relay-irc.h"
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
extern void relay_client_set_desc (struct t_relay_client *client);
extern int relay_client_recv_cb (const void *pointer, void *data, int fd);
extern void relay_client_send_outqueue (struct t_relay_client *client);
extern int relay_client_handshake_timer_cb (const void *pointer, void *data,
                                            int remaining_calls);
extern int relay_client_timer_send_cb (const void *pointer, void *data,
                                       int remaining_calls);
extern void relay_client_outqueue_free (struct t_relay_client *client,
                                        struct t_relay_client_outqueue *outqueue);
}

/* Certificate (self-signed) and key of the relay in TLS tests. */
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

/*
 * Count variables with a given name in the first item of an infolist.
 */

int
test_relay_client_infolist_count_var (struct t_infolist *infolist,
                                      const char *name)
{
    struct t_infolist_var *ptr_var;
    int count;

    count = 0;
    for (ptr_var = infolist->items->vars; ptr_var; ptr_var = ptr_var->next_var)
    {
        if (strcmp (ptr_var->name, name) == 0)
            count++;
    }

    return count;
}

/*
 * Copy a variable of an infolist item to another item, with a new name.
 */

void
test_relay_client_infolist_copy_var (struct t_infolist_item *item,
                                     struct t_infolist_var *var,
                                     const char *name)
{
    switch (var->type)
    {
        case INFOLIST_INTEGER:
            infolist_new_var_integer (item, name, *((int *)var->value));
            break;
        case INFOLIST_STRING:
            infolist_new_var_string (item, name, (const char *)var->value);
            break;
        case INFOLIST_POINTER:
            infolist_new_var_pointer (item, name, var->value);
            break;
        case INFOLIST_BUFFER:
            infolist_new_var_buffer (item, name, var->value, var->size);
            break;
        case INFOLIST_TIME:
            infolist_new_var_time (item, name, *((time_t *)var->value));
            break;
        case INFOLIST_LONG:
            infolist_new_var_long (item, name, *((long *)var->value));
            break;
        case INFOLIST_LONGLONG:
            infolist_new_var_longlong (item, name,
                                       *((long long *)var->value));
            break;
        case INFOLIST_NUM_TYPES:
            break;
    }
}

/*
 * Build an infolist with a relay client saved by an older version of
 * WeeChat, from an infolist saved by the current version: the IRC address
 * is saved as "address" instead of "irc_address" (same name as the client
 * address).
 *
 * Note: result must be freed after use.
 */

struct t_infolist *
test_relay_client_infolist_old_format (struct t_infolist *infolist)
{
    struct t_infolist *old_infolist;
    struct t_infolist_item *item;
    struct t_infolist_var *ptr_var;

    old_infolist = infolist_new (NULL);
    if (!old_infolist)
        return NULL;
    item = infolist_new_item (old_infolist);
    if (!item)
        return old_infolist;

    for (ptr_var = infolist->items->vars; ptr_var; ptr_var = ptr_var->next_var)
    {
        test_relay_client_infolist_copy_var (
            item, ptr_var,
            (strcmp (ptr_var->name, "irc_address") == 0) ?
            "address" : ptr_var->name);
    }

    return old_infolist;
}

TEST_GROUP(RelayClient)
{
    struct t_relay_server *server;
    struct t_relay_client *client;
    char *chunk;

    void setup ()
    {
        /* Disable auto-open of relay buffer (it would pollute other tests). */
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

        /* Restore auto-open of relay buffer. */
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

    /* Data without any end-of-line is kept as partial message. */
    relay_client_recv_text (client, "unknown1");
    STRCMP_EQUAL("unknown1", client->partial_message);

    /* Complete lines are consumed, the remaining data is kept. */
    relay_client_recv_text (client, " arg\nunknown2 arg\npartial");
    STRCMP_EQUAL("partial", client->partial_message);

    /* Data ending with end-of-line: nothing is kept. */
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

    /* Feed 16 MB with no end-of-line. */
    for (i = 0; i < 16; i++)
    {
        relay_client_recv_text (client, chunk);
    }
    CHECK(client->partial_message);
    length = strlen (client->partial_message);

    /* The partial message must be bounded (not ~16 MB). */
    LONGS_EQUAL(RELAY_CLIENT_PARTIAL_MESSAGE_MAX_LENGTH, length);

    /* Feeding more data must not grow it any further. */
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

    /* 3 MB, then 6 MB: below the limit, data is accumulated. */
    relay_client_recv_text (client, chunk);
    LONGS_EQUAL(chunk_size, strlen (client->partial_message));
    relay_client_recv_text (client, chunk);
    LONGS_EQUAL(2 * chunk_size, strlen (client->partial_message));

    /* 9 MB would exceed the limit: all the data received is ignored. */
    relay_client_recv_text (client, chunk);
    LONGS_EQUAL(2 * chunk_size, strlen (client->partial_message));

    /* Smaller data still fitting in the partial message is accumulated. */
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
     * Ignoring the data takes a few microseconds, scanning the partial
     * message on each call takes about one second.
     */
    CHECK(cpu_time < 0.1);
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

int test_relay_client_signal_count = 0;
char test_relay_client_signal[128];

TEST_GROUP(RelayClientWithSocket)
{
    struct t_relay_server *server;
    struct t_relay_client *client;
    int sock_peer;
    struct t_hook *hook_signal_client;
    gnutls_session_t peer_session;
    gnutls_certificate_credentials_t peer_cred;
    int tls_used;
    int tls_dh_params_set;

    /*
     * Callback for signals "relay_client_*".
     */

    static int
    signal_cb (const void *pointer, void *data, const char *signal,
               const char *type_data, void *signal_data)
    {
        (void) pointer;
        (void) data;
        (void) type_data;
        (void) signal_data;

        test_relay_client_signal_count++;
        snprintf (test_relay_client_signal, sizeof (test_relay_client_signal),
                  "%s", signal);

        return WEECHAT_RC_OK;
    }

    /*
     * Create a client connected with a socket pair: the other end of the
     * socket (the remote client) is in "sock_peer".
     */

    struct t_relay_client *new_client ()
    {
        return new_client_on_server (server);
    }

    /*
     * Create a client connected to a given server with a socket pair: the
     * other end of the socket (the remote client) is in "sock_peer".
     */

    struct t_relay_client *new_client_on_server (
        struct t_relay_server *ptr_server)
    {
        struct t_relay_client *new_client;
        int sv[2];

        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
        fcntl (sv[0], F_SETFL, fcntl (sv[0], F_GETFL) | O_NONBLOCK);
        fcntl (sv[1], F_SETFL, fcntl (sv[1], F_GETFL) | O_NONBLOCK);
        new_client = relay_client_new (sv[0], "test", ptr_server);
        CHECK(new_client);
        if (sock_peer >= 0)
            close (sock_peer);
        sock_peer = sv[1];
        return new_client;
    }

    /*
     * Free a client, closing its socket.
     */

    void free_client (struct t_relay_client *ptr_client)
    {
        if (!ptr_client)
            return;
        if (ptr_client->sock >= 0)
            close (ptr_client->sock);
        relay_client_free (ptr_client);
    }

    /*
     * Send data from the remote client, then read it in the relay client.
     */

    void peer_send (const void *data, int size)
    {
        LONGS_EQUAL(size, send (sock_peer, data, size, 0));
        relay_client_recv_cb (client, NULL, client->sock);
    }

    /*
     * Read all data received by the remote client.
     *
     * Return number of bytes read.
     */

    int peer_recv (char *buffer, int size)
    {
        int num_read, total;

        total = 0;
        while (total < size)
        {
            num_read = recv (sock_peer, buffer + total, size - total, 0);
            if (num_read <= 0)
                break;
            total += num_read;
        }
        return total;
    }

    /*
     * Build a websocket frame sent by a client (masked, payload < 126 bytes).
     *
     * Return size of frame.
     */

    int ws_frame (unsigned char *frame, int opcode, const char *payload)
    {
        const unsigned char mask[4] = { 0x12, 0x34, 0x56, 0x78 };
        int i, length;

        length = strlen (payload);
        frame[0] = 0x80 | opcode;
        frame[1] = 0x80 | length;
        memcpy (frame + 2, mask, 4);
        for (i = 0; i < length; i++)
        {
            frame[6 + i] = payload[i] ^ mask[i % 4];
        }
        return 6 + length;
    }

    /*
     * Replace the client by a TLS client (the server has a certificate and
     * a key loaded in memory), and create the TLS session of the remote
     * client, which does not check the certificate.
     */

    void tls_new_client ()
    {
        gnutls_datum_t cert, key;

        tls_used = 1;
        cert.data = (unsigned char *)TEST_RELAY_TLS_CERT_PEM;
        cert.size = strlen (TEST_RELAY_TLS_CERT_PEM);
        key.data = (unsigned char *)TEST_RELAY_TLS_KEY_PEM;
        key.size = strlen (TEST_RELAY_TLS_KEY_PEM);
        LONGS_EQUAL(0, gnutls_certificate_set_x509_key_mem (
                        relay_gnutls_x509_cred, &cert, &key,
                        GNUTLS_X509_FMT_PEM));

        /*
         * Set empty Diffie-Hellman parameters, so that they are not
         * generated on first TLS client (which is slow).
         */
        if (!relay_gnutls_dh_params)
        {
            relay_gnutls_dh_params = (gnutls_dh_params_t *)malloc (
                sizeof (*relay_gnutls_dh_params));
            CHECK(relay_gnutls_dh_params);
            gnutls_dh_params_init (relay_gnutls_dh_params);
            tls_dh_params_set = 1;
        }

        free_client (client);
        server->tls = 1;
        client = new_client ();
        server->tls = 0;
        CHECK(client->tls);
        CHECK(client->gnutls_sess);
        CHECK(client->hook_timer_handshake);
        LONGS_EQUAL(RELAY_STATUS_CONNECTING, client->status);

        LONGS_EQUAL(0, gnutls_certificate_allocate_credentials (&peer_cred));
        LONGS_EQUAL(0, gnutls_init (&peer_session,
                                    GNUTLS_CLIENT | GNUTLS_NONBLOCK));
        LONGS_EQUAL(0, gnutls_set_default_priority (peer_session));
        LONGS_EQUAL(0, gnutls_credentials_set (peer_session,
                                               GNUTLS_CRD_CERTIFICATE,
                                               peer_cred));
        gnutls_transport_set_int (peer_session, sock_peer);
    }

    /*
     * Do the TLS handshake between the remote client and the relay client.
     */

    void tls_handshake ()
    {
        int i, rc;

        rc = GNUTLS_E_AGAIN;
        for (i = 0; (i < 20) && ((rc != 0) || !client->gnutls_handshake_ok);
             i++)
        {
            if (rc != 0)
                rc = gnutls_handshake (peer_session);
            if (!client->gnutls_handshake_ok)
                relay_client_handshake_timer_cb (client, NULL, 10);
        }
        LONGS_EQUAL(0, rc);
        LONGS_EQUAL(1, client->gnutls_handshake_ok);
    }

    void setup ()
    {
        peer_session = NULL;
        peer_cred = NULL;
        tls_used = 0;
        tls_dh_params_set = 0;

        /* Disable auto-open of relay buffer (it would pollute other tests). */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);
        /* Disable compression, so that messages are sent as-is. */
        config_file_option_set (relay_config_network_compression, "0", 1);

        server = relay_server_new ("weechat", RELAY_PROTOCOL_WEECHAT, NULL,
                                   9000,
                                   NULL,  /* path */
                                   1,  /* ipv4 */
                                   0,  /* ipv6 */
                                   0,  /* tls */
                                   0);  /* unix_socket */
        CHECK(server);
        sock_peer = -1;
        client = new_client ();

        test_relay_client_signal_count = 0;
        test_relay_client_signal[0] = '\0';
        hook_signal_client = hook_signal (NULL, "relay_client_*", &signal_cb,
                                   NULL, NULL);
    }

    void teardown ()
    {
        unhook (hook_signal_client);
        /* Disconnect a TLS client, to free its TLS session. */
        if (client && client->tls && (client->sock >= 0))
            relay_client_set_status (client, RELAY_STATUS_DISCONNECTED);
        free_client (client);
        client = NULL;
        if (sock_peer >= 0)
            close (sock_peer);
        if (peer_session)
            gnutls_deinit (peer_session);
        if (peer_cred)
            gnutls_certificate_free_credentials (peer_cred);
        /* Remove the certificate/key loaded in memory. */
        if (tls_used)
            relay_network_set_tls_cert_key (0);
        if (tls_dh_params_set)
        {
            gnutls_dh_params_deinit (*relay_gnutls_dh_params);
            free (relay_gnutls_dh_params);
            relay_gnutls_dh_params = NULL;
        }
        relay_server_free (server);
        config_file_option_reset (relay_config_network_auth_timeout, 1);
        config_file_option_reset (relay_config_network_clients_purge_delay, 1);
        config_file_option_reset (relay_config_network_compression, 1);
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

/*
 * Test functions:
 *   relay_client_valid
 *   relay_client_search_by_number
 *   relay_client_search_by_id
 *   relay_client_count_active_by_port
 */

TEST(RelayClientWithSocket, Search)
{
    struct t_relay_client *client2, *client3, client_fake;

    client2 = relay_client_new (-1, "test2", server);
    CHECK(client2);
    client3 = relay_client_new (-1, "test3", server);
    CHECK(client3);

    /* New clients are added at the beginning of the list, with a new id. */
    LONGS_EQUAL(client->id + 1, client2->id);
    LONGS_EQUAL(client->id + 2, client3->id);

    LONGS_EQUAL(0, relay_client_valid (NULL));
    LONGS_EQUAL(0, relay_client_valid (&client_fake));
    LONGS_EQUAL(1, relay_client_valid (client));
    LONGS_EQUAL(1, relay_client_valid (client3));

    POINTERS_EQUAL(client3, relay_client_search_by_number (0));
    POINTERS_EQUAL(client2, relay_client_search_by_number (1));
    POINTERS_EQUAL(client, relay_client_search_by_number (2));
    POINTERS_EQUAL(NULL, relay_client_search_by_number (3));
    POINTERS_EQUAL(NULL, relay_client_search_by_number (-1));

    POINTERS_EQUAL(client, relay_client_search_by_id (client->id));
    POINTERS_EQUAL(client3, relay_client_search_by_id (client3->id));
    POINTERS_EQUAL(NULL, relay_client_search_by_id (client3->id + 1));
    POINTERS_EQUAL(NULL, relay_client_search_by_id (-1));

    /* Only clients not ended are counted. */
    LONGS_EQUAL(3, relay_client_count_active_by_port (9000));
    LONGS_EQUAL(0, relay_client_count_active_by_port (9001));
    relay_client_set_status (client2, RELAY_STATUS_DISCONNECTED);
    LONGS_EQUAL(2, relay_client_count_active_by_port (9000));
    relay_client_set_status (client3, RELAY_STATUS_AUTH_FAILED);
    LONGS_EQUAL(1, relay_client_count_active_by_port (9000));

    relay_client_free (client3);
    LONGS_EQUAL(0, relay_client_valid (client3));
    POINTERS_EQUAL(client2, relay_client_search_by_number (0));
    relay_client_free (client2);
    POINTERS_EQUAL(client, relay_client_search_by_number (0));
}

/*
 * Test functions:
 *   relay_client_set_desc
 */

TEST(RelayClientWithSocket, SetDesc)
{
    char expected[256];

    snprintf (expected, sizeof (expected), "%d/weechat/test", client->id);
    STRCMP_EQUAL(expected, client->desc);

    client->protocol_args = strdup ("args");
    client->real_ip = strdup ("192.168.1.2");
    client->tls = 1;
    relay_client_set_desc (client);
    snprintf (expected, sizeof (expected),
              "%d/tls.weechat.args/test(192.168.1.2)", client->id);
    STRCMP_EQUAL(expected, client->desc);
    client->tls = 0;
}

/*
 * Test functions:
 *   relay_client_recv_cb
 *   relay_client_recv_buffer
 */

TEST(RelayClientWithSocket, RecvCb)
{
    char buffer[4096];
    int sock;

    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);

    /* Handshake: reply is sent to the client. */
    peer_send ("handshake\n", 10);
    LONGS_EQUAL(10, client->bytes_recv);
    CHECK(client->bytes_sent > 0);
    LONGS_EQUAL(client->bytes_sent, peer_recv (buffer, sizeof (buffer)));

    /* Authentication (no password). */
    peer_send ("init\n", 5);
    LONGS_EQUAL(RELAY_STATUS_CONNECTED, client->status);
    STRCMP_EQUAL("relay_client_connected", test_relay_client_signal);

    /* Message received in two parts. */
    peer_send ("ping te", 7);
    STRCMP_EQUAL("ping te", client->partial_message);
    LONGS_EQUAL(0, peer_recv (buffer, sizeof (buffer)));
    peer_send ("st\r\n", 4);
    POINTERS_EQUAL(NULL, client->partial_message);
    CHECK(peer_recv (buffer, sizeof (buffer)) > 0);
    LONGS_EQUAL(26, client->bytes_recv);

    /* No data available: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_client_recv_cb (client, NULL, client->sock));
    LONGS_EQUAL(RELAY_STATUS_CONNECTED, client->status);

    /* Data is ignored if client is not authenticating or connected. */
    client->status = RELAY_STATUS_CONNECTING;
    peer_send ("ping\n", 5);
    LONGS_EQUAL(26, client->bytes_recv);
    client->status = RELAY_STATUS_CONNECTED;
    relay_client_recv_cb (client, NULL, client->sock);
    LONGS_EQUAL(31, client->bytes_recv);
    peer_recv (buffer, sizeof (buffer));

    /*
     * Connection closed by the remote client: client is disconnected (the
     * error code displayed is 0, not the last value of errno).
     */
    close (sock_peer);
    sock_peer = -1;
    sock = client->sock;
    errno = EAGAIN;
    record_start ();
    relay_client_recv_cb (client, NULL, sock);
    record_stop ();
    CHECK(record_search_msg_regex (
              "core.weechat",
              "reading data on socket for client .*: error 0 "
              "\\(connection closed by peer\\)"));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    LONGS_EQUAL(-1, client->sock);
    POINTERS_EQUAL(NULL, client->hook_fd);
    STRCMP_EQUAL("relay_client_disconnected", test_relay_client_signal);

    /* Socket closed: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK, relay_client_recv_cb (client, NULL, sock));
}

/*
 * Test functions:
 *   relay_client_recv_buffer (detection of websocket)
 */

TEST(RelayClientWithSocket, RecvBufferWebsocketDetection)
{
    const char *http_get = "GET /weechat HTTP/1.1\r\n";

    /* HTTP GET as first message: websocket is initializing. */
    relay_client_recv_buffer (client, http_get, strlen (http_get));
    LONGS_EQUAL(RELAY_CLIENT_WEBSOCKET_INITIALIZING, client->websocket);

    /* HTTP GET after another message: not a websocket. */
    free_client (client);
    client = new_client ();
    relay_client_recv_buffer (client, "test\n", 5);
    relay_client_recv_buffer (client, http_get, strlen (http_get));
    LONGS_EQUAL(RELAY_CLIENT_WEBSOCKET_NOT_USED, client->websocket);

    /* Invalid HTTP GET: not a websocket. */
    free_client (client);
    client = new_client ();
    relay_client_recv_buffer (client, "GET /api HTTP/1.1\r\n", 19);
    LONGS_EQUAL(RELAY_CLIENT_WEBSOCKET_NOT_USED, client->websocket);
}

/*
 * Test functions:
 *   relay_client_recv_buffer (end of websocket handshake "\r\n" received in
 *                             two parts)
 */

TEST(RelayClientWithSocket, RecvBufferWebsocketHandshakeSplit)
{
    const char *handshake =
        "GET /weechat HTTP/1.1\r\n"
        "Upgrade: websocket\r\n"
        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
        "\r";
    unsigned char frame[256];
    char buffer[4096];
    int size;

    /* Handshake ending with '\r': websocket is ready, '\n' expected. */
    relay_client_recv_buffer (client, handshake, strlen (handshake));
    LONGS_EQUAL(RELAY_CLIENT_WEBSOCKET_READY, client->websocket);
    LONGS_EQUAL(1, client->http_req->skip_lf);
    size = peer_recv (buffer, sizeof (buffer) - 1);
    CHECK(size > 0);
    buffer[size] = '\0';
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", buffer, 34);

    /* '\n' then a ping frame: '\n' skipped, answer with a pong frame. */
    frame[0] = '\n';
    size = ws_frame (frame + 1, 0x9, "abc");
    relay_client_recv_buffer (client, (char *)frame, size + 1);
    LONGS_EQUAL(0, client->http_req->skip_lf);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));
    LONGS_EQUAL(5, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("\x8a\x03" "abc", buffer, 5);
}

/*
 * Test functions:
 *   relay_client_recv_buffer (websocket frames)
 *   relay_client_read_websocket_frames
 */

TEST(RelayClientWithSocket, RecvBufferWebsocketFrames)
{
    unsigned char frame[256], frame2[512];
    char buffer[4096];
    int size, size2;

    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    client->bytes_recv = 1;

    /* Text frame: command is executed, reply is a binary frame. */
    size = ws_frame (frame, 0x1, "handshake\n");
    relay_client_recv_buffer (client, (char *)frame, size);
    size = peer_recv (buffer, sizeof (buffer));
    CHECK(size > 2);
    BYTES_EQUAL(0x82, buffer[0]);

    /* Empty frame: ignored. */
    size = ws_frame (frame, 0x1, "");
    relay_client_recv_buffer (client, (char *)frame, size);
    LONGS_EQUAL(0, peer_recv (buffer, sizeof (buffer)));

    /* Ping frame: answer with a pong frame. */
    size = ws_frame (frame, 0x9, "abc");
    relay_client_recv_buffer (client, (char *)frame, size);
    LONGS_EQUAL(5, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("\x8a\x03" "abc", buffer, 5);

    /* Ping frame received in two parts. */
    size = ws_frame (frame, 0x9, "defgh");
    relay_client_recv_buffer (client, (char *)frame, 3);
    CHECK(client->partial_ws_frame);
    LONGS_EQUAL(3, client->partial_ws_frame_size);
    LONGS_EQUAL(0, peer_recv (buffer, sizeof (buffer)));
    relay_client_recv_buffer (client, (char *)frame + 3, size - 3);
    POINTERS_EQUAL(NULL, client->partial_ws_frame);
    LONGS_EQUAL(7, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("\x8a\x05" "defgh", buffer, 7);

    /* Two ping frames in the same buffer. */
    size = ws_frame (frame2, 0x9, "1");
    size2 = ws_frame (frame2 + size, 0x9, "2");
    relay_client_recv_buffer (client, (char *)frame2, size + size2);
    LONGS_EQUAL(6, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("\x8a\x01" "1" "\x8a\x01" "2", buffer, 6);

    /*
     * '\n' of the end of websocket handshake ("\r\n" received in two
     * parts): skipped, then the frame is decoded.
     */
    client->http_req->skip_lf = 1;
    relay_client_recv_buffer (client, "\n", 1);
    LONGS_EQUAL(0, client->http_req->skip_lf);
    POINTERS_EQUAL(NULL, client->partial_ws_frame);
    CHECK(!RELAY_STATUS_HAS_ENDED(client->status));
    size = ws_frame (frame2, 0x9, "3");
    memmove (frame2 + 1, frame2, size);
    frame2[0] = '\n';
    client->http_req->skip_lf = 1;
    relay_client_recv_buffer (client, (char *)frame2, size + 1);
    LONGS_EQUAL(0, client->http_req->skip_lf);
    LONGS_EQUAL(3, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("\x8a\x01" "3", buffer, 3);

    /* Close frame: answer with a close frame, frames after are ignored. */
    size = ws_frame (frame2, 0x8, "bye");
    size2 = ws_frame (frame2 + size, 0x9, "ignored");
    relay_client_recv_buffer (client, (char *)frame2, size + size2);
    LONGS_EQUAL(5, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("\x88\x03" "bye", buffer, 5);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
}

/*
 * Test functions:
 *   relay_client_recv_buffer (websocket frames after disconnection)
 *   relay_client_read_websocket_frames
 */

TEST(RelayClientWithSocket, RecvBufferWebsocketFramesAfterDisconnection)
{
    unsigned char frame[512];
    char buffer[4096];
    int size, size2;

    config_file_option_set (relay_config_network_password, "secret", 1);

    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    client->bytes_recv = 1;

    /* Wrong password: authentication failed, close frame is ignored. */
    test_relay_client_signal_count = 0;
    size = ws_frame (frame, 0x1, "init password=wrong\n");
    size2 = ws_frame (frame + size, 0x8, "bye");
    relay_client_recv_buffer (client, (char *)frame, size + size2);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);
    LONGS_EQUAL(1, test_relay_client_signal_count);
    STRCMP_EQUAL("relay_client_auth_failed", test_relay_client_signal);
    LONGS_EQUAL(0, peer_recv (buffer, sizeof (buffer)));

    config_file_option_reset (relay_config_network_password, 1);
}

/*
 * Test functions:
 *   relay_client_recv_buffer (invalid websocket frame)
 */

TEST(RelayClientWithSocket, RecvBufferWebsocketInvalidFrame)
{
    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    client->bytes_recv = 1;

    /* Frame not masked: client is disconnected. */
    relay_client_recv_buffer (client, "\x89\x03" "abc", 5);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
}

/*
 * Test functions:
 *   relay_client_recv_buffer (big websocket frame received in many parts)
 */

TEST(RelayClientWithSocket, RecvBufferWebsocketBigFrame)
{
    unsigned char header[14];
    static char payload[256 * 1024];
    char *ptr_partial_ws_frame;
    int i, length, num_changes;

    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    client->bytes_recv = 1;

    /* Payload with only empty lines (no command is executed). */
    length = sizeof (payload);
    memset (payload, '\n', length);

    /* Header of a masked text frame (mask is 0) with a 64-bit length. */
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
     * Payload received in parts of 4096 bytes: the partial frame is not
     * allocated again (and copied) each time a part is received.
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

    /* End of payload: frame is decoded, partial frame is freed. */
    relay_client_recv_buffer (client, payload + i, length - i);
    POINTERS_EQUAL(NULL, client->partial_ws_frame);
    LONGS_EQUAL(0, client->partial_ws_frame_size);
    LONGS_EQUAL(0, client->partial_ws_frame_size_alloc);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);
}

/*
 * Test functions:
 *   relay_client_send
 *   relay_client_send_data
 *   relay_client_send_outqueue
 *   relay_client_timer_send_cb
 */

TEST(RelayClientWithSocket, Send)
{
    char *data, *buffer;
    int i, chunk_size, total_sent, total_read, size_read, sndbuf;

    client->send_data_type = RELAY_CLIENT_DATA_TEXT_LINE;

    /* Data sent immediately. */
    LONGS_EQUAL(4, relay_client_send (client, RELAY_MSG_STANDARD,
                                      "abc\n", 4, NULL));
    LONGS_EQUAL(4, client->bytes_sent);
    POINTERS_EQUAL(NULL, client->outqueue);
    POINTERS_EQUAL(NULL, client->hook_timer_send);

    chunk_size = 64 * 1024;
    buffer = (char *)malloc (64 * 1024 * 1024);
    CHECK(buffer);
    LONGS_EQUAL(4, peer_recv (buffer, chunk_size));
    MEMCMP_EQUAL("abc\n", buffer, 4);

    /* Fill the socket buffer: data is queued, then sent by a timer. */
    sndbuf = 4096;
    setsockopt (client->sock, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof (sndbuf));
    data = (char *)malloc (chunk_size + 1);
    CHECK(data);
    data[chunk_size] = '\0';
    total_sent = 0;
    for (i = 0; (i < 256) && !client->outqueue; i++)
    {
        memset (data, 'a' + (i % 26), chunk_size);
        relay_client_send (client, RELAY_MSG_STANDARD, data, chunk_size, NULL);
        total_sent += chunk_size;
    }
    CHECK(client->outqueue);
    CHECK(client->hook_timer_send);
    CHECK(client->outqueue_size > 0);

    /* Next messages are queued, to keep order of messages. */
    LONGS_EQUAL(-1, relay_client_send (client, RELAY_MSG_STANDARD,
                                       "end\n", 4, NULL));
    total_sent += 4;
    CHECK(client->outqueue->next_outqueue);
    STRNCMP_EQUAL("end\n", client->last_outqueue->data, 4);

    /* Read data in the remote client, and send the out queue. */
    total_read = 0;
    for (i = 0; (i < 100000) && client->outqueue; i++)
    {
        size_read = peer_recv (buffer + total_read,
                               (64 * 1024 * 1024) - total_read);
        total_read += size_read;
        relay_client_send_outqueue (client);
    }
    total_read += peer_recv (buffer + total_read,
                             (64 * 1024 * 1024) - total_read);
    POINTERS_EQUAL(NULL, client->outqueue);
    POINTERS_EQUAL(NULL, client->hook_timer_send);
    LONGS_EQUAL(0, client->outqueue_size);
    LONGS_EQUAL(total_sent, total_read);
    LONGS_EQUAL(total_sent + 4, (int)client->bytes_sent);
    MEMCMP_EQUAL("end\n", buffer + total_read - 4, 4);

    /* Data is received in the order it was sent. */
    for (i = 0; i < (total_read - 4) / chunk_size; i++)
    {
        BYTES_EQUAL('a' + (i % 26), buffer[i * chunk_size]);
        BYTES_EQUAL('a' + (i % 26), buffer[((i + 1) * chunk_size) - 1]);
    }

    free (data);
    free (buffer);
}

/*
 * Test functions:
 *   relay_client_send (error)
 */

TEST(RelayClientWithSocket, SendError)
{
    /* Remote client has closed the connection: client is disconnected. */
    close (sock_peer);
    sock_peer = -1;
    LONGS_EQUAL(-1, relay_client_send (client, RELAY_MSG_STANDARD,
                                       "abc\n", 4, NULL));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    LONGS_EQUAL(-1, client->sock);
}

/*
 * Test functions:
 *   relay_client_set_status
 */

TEST(RelayClientWithSocket, SetStatus)
{
    server->last_client_disconnect = 0;

    relay_client_set_status (client, RELAY_STATUS_CONNECTED);
    LONGS_EQUAL(1, test_relay_client_signal_count);
    STRCMP_EQUAL("relay_client_connected", test_relay_client_signal);
    CHECK(client->hook_fd);

    LONGS_EQUAL(1, relay_client_outqueue_add (client, "test", 4,
                                              NULL, NULL, NULL, NULL));
    CHECK(client->hook_timer_send);

    /* Disconnected: socket closed, out queue freed, hooks removed. */
    relay_client_set_status (client, RELAY_STATUS_DISCONNECTED);
    LONGS_EQUAL(2, test_relay_client_signal_count);
    STRCMP_EQUAL("relay_client_disconnected", test_relay_client_signal);
    LONGS_EQUAL(-1, client->sock);
    POINTERS_EQUAL(NULL, client->hook_fd);
    POINTERS_EQUAL(NULL, client->hook_timer_send);
    POINTERS_EQUAL(NULL, client->outqueue);
    CHECK(client->end_time > 0);
    LONGS_EQUAL(client->end_time, server->last_client_disconnect);

    /* Authentication failed: disconnect time not updated on server. */
    free_client (client);
    client = new_client ();
    server->last_client_disconnect = 0;
    relay_client_set_status (client, RELAY_STATUS_AUTH_FAILED);
    STRCMP_EQUAL("relay_client_auth_failed", test_relay_client_signal);
    LONGS_EQUAL(-1, client->sock);
    LONGS_EQUAL(0, server->last_client_disconnect);

    /* Client ended: it can not be connected again. */
    test_relay_client_signal_count = 0;
    relay_client_set_status (client, RELAY_STATUS_CONNECTED);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);
    LONGS_EQUAL(0, test_relay_client_signal_count);
    relay_client_set_status (client, RELAY_STATUS_CONNECTING);
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);
    LONGS_EQUAL(0, test_relay_client_signal_count);
}

/*
 * Test functions:
 *   relay_client_disconnect
 *   relay_client_disconnect_all
 */

TEST(RelayClientWithSocket, Disconnect)
{
    struct t_relay_client *client2, *client3;

    client2 = relay_client_new (-1, "test2", server);
    CHECK(client2);

    /* No socket: client is not disconnected. */
    relay_client_disconnect (client2);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client2->status);

    relay_client_disconnect (client);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);

    free_client (client);
    client = new_client ();
    client3 = client;
    client = new_client ();
    relay_client_disconnect_all ();
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client3->status);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client2->status);

    relay_client_free (client3);
    relay_client_free (client2);
}

/*
 * Test functions:
 *   relay_client_timer
 */

TEST(RelayClientWithSocket, Timer)
{
    struct t_relay_client *client2;

    /* Never purge clients ended (tested below). */
    config_file_option_set (relay_config_network_clients_purge_delay,
                            "-1", 1);

    /* Client not authenticated in time: authentication failed. */
    config_file_option_set (relay_config_network_auth_timeout, "60", 1);
    client->start_time = time (NULL) - 30;
    relay_client_timer ();
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);
    client->start_time = time (NULL) - 120;
    relay_client_timer ();
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED, client->status);

    /* No timeout. */
    config_file_option_set (relay_config_network_auth_timeout, "0", 1);
    client2 = relay_client_new (-1, "test2", server);
    CHECK(client2);
    client2->start_time = time (NULL) - 100000;
    relay_client_timer ();
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client2->status);
    relay_client_free (client2);

    /* Client ended: never purged. */
    client->end_time = time (NULL) - 100000;
    relay_client_timer ();
    LONGS_EQUAL(1, relay_client_valid (client));

    /* Client ended: purged after delay (in minutes). */
    config_file_option_set (relay_config_network_clients_purge_delay,
                            "10", 1);
    client->end_time = time (NULL) - 60;
    relay_client_timer ();
    LONGS_EQUAL(1, relay_client_valid (client));
    client->end_time = time (NULL) - 601;
    relay_client_timer ();
    LONGS_EQUAL(0, relay_client_valid (client));
    client = NULL;
}

/*
 * Test functions:
 *   relay_client_timer (send out queue)
 */

TEST(RelayClientWithSocket, TimerSendOutqueue)
{
    char buffer[64];

    LONGS_EQUAL(1, relay_client_outqueue_add (client, "test", 4,
                                              NULL, NULL, NULL, NULL));
    relay_client_timer ();
    POINTERS_EQUAL(NULL, client->outqueue);
    LONGS_EQUAL(4, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("test", buffer, 4);
}

/*
 * Test functions:
 *   relay_client_add_to_infolist
 *   relay_client_new_with_infolist
 */

TEST(RelayClientWithSocket, Infolist)
{
    struct t_infolist *infolist;
    struct t_relay_client *client2;

    client->real_ip = strdup ("192.168.1.2");
    relay_client_set_desc (client);
    client->bytes_recv = 123;
    client->bytes_sent = 4567890123ULL;
    client->partial_message = strdup ("partial");
    client->partial_ws_frame = (char *)malloc (3);
    memcpy (client->partial_ws_frame, "abc", 3);
    client->partial_ws_frame_size = 3;

    LONGS_EQUAL(0, relay_client_add_to_infolist (NULL, client, 0));
    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(0, relay_client_add_to_infolist (infolist, NULL, 0));

    /*
     * Save client in its current state, then restore it (the hook on the
     * socket is removed first, as the socket is used by the restored client).
     */
    LONGS_EQUAL(1, relay_client_add_to_infolist (infolist, client, 0));
    unhook (client->hook_fd);
    client->hook_fd = NULL;
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(client->sock, infolist_integer (infolist, "sock"));
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING,
                infolist_integer (infolist, "status"));
    client2 = relay_client_new_with_infolist (infolist);
    CHECK(client2);
    POINTERS_EQUAL(client2, relay_clients);
    LONGS_EQUAL(client->id, client2->id);
    STRCMP_EQUAL(client->desc, client2->desc);
    LONGS_EQUAL(client->sock, client2->sock);
    CHECK(client2->hook_fd);
    LONGS_EQUAL(client->server_port, client2->server_port);
    LONGS_EQUAL(client->tls, client2->tls);
    STRCMP_EQUAL("test", client2->address);
    STRCMP_EQUAL("192.168.1.2", client2->real_ip);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client2->status);
    LONGS_EQUAL(RELAY_PROTOCOL_WEECHAT, client2->protocol);
    STRCMP_EQUAL("weechat", client2->protocol_string);
    POINTERS_EQUAL(NULL, client2->protocol_args);
    STRCMP_EQUAL(client->nonce, client2->nonce);
    LONGS_EQUAL(client->password_hash_algo, client2->password_hash_algo);
    LONGS_EQUAL(client->start_time, client2->start_time);
    LONGS_EQUAL(123, client2->bytes_recv);
    CHECK(4567890123ULL == client2->bytes_sent);
    LONGS_EQUAL(client->recv_data_type, client2->recv_data_type);
    LONGS_EQUAL(client->send_data_type, client2->send_data_type);
    STRCMP_EQUAL("partial", client2->partial_message);
    LONGS_EQUAL(7, client2->partial_message_length);
    LONGS_EQUAL(3, client2->partial_ws_frame_size);
    MEMCMP_EQUAL("abc", client2->partial_ws_frame, 3);
    CHECK(client2->protocol_data);
    POINTERS_EQUAL(NULL, client2->outqueue);
    relay_client_free (client2);
    infolist_free (infolist);

    /* Save client in a disconnected state: client is unchanged. */
    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(1, relay_client_add_to_infolist (infolist, client, 1));
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(-1, infolist_integer (infolist, "sock"));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED,
                infolist_integer (infolist, "status"));
    CHECK(infolist_time (infolist, "end_time") > 0);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);
    CHECK(client->sock >= 0);
    client2 = relay_client_new_with_infolist (infolist);
    CHECK(client2);
    LONGS_EQUAL(-1, client2->sock);
    POINTERS_EQUAL(NULL, client2->hook_fd);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client2->status);
    relay_client_free (client2);
    infolist_free (infolist);

    /* Client saved without description: description is computed. */
    infolist = infolist_new (NULL);
    CHECK(infolist);
    free (client->desc);
    client->desc = NULL;
    LONGS_EQUAL(1, relay_client_add_to_infolist (infolist, client, 1));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "desc"));
    client2 = relay_client_new_with_infolist (infolist);
    CHECK(client2);
    relay_client_set_desc (client);
    STRCMP_EQUAL(client->desc, client2->desc);
    relay_client_free (client2);
    infolist_free (infolist);
}

/*
 * Test functions:
 *   relay_client_add_to_infolist (protocols "irc" and "api")
 *   relay_client_new_with_infolist (protocols "irc" and "api")
 */

TEST(RelayClient, InfolistIrcApi)
{
    struct t_relay_server *server_irc, *server_api;
    struct t_relay_client *client_irc, *client_api, *client2;
    struct t_infolist *infolist, *old_infolist;

    server_irc = relay_server_new ("irc.libera", RELAY_PROTOCOL_IRC, "libera",
                                   9001,
                                   NULL,  /* path */
                                   1,  /* ipv4 */
                                   0,  /* ipv6 */
                                   0,  /* tls */
                                   0);  /* unix_socket */
    CHECK(server_irc);
    server_api = relay_server_new ("api", RELAY_PROTOCOL_API, NULL,
                                   9002,
                                   NULL,  /* path */
                                   1,  /* ipv4 */
                                   0,  /* ipv6 */
                                   0,  /* tls */
                                   0);  /* unix_socket */
    CHECK(server_api);

    /* Client with protocol "irc". */
    client_irc = relay_client_new (-1, "192.168.1.3", server_irc);
    CHECK(client_irc);
    STRCMP_EQUAL("irc.libera", client_irc->protocol_string);
    RELAY_IRC_DATA(client_irc, nick) = strdup ("alice");
    RELAY_IRC_DATA(client_irc, user_received) = 1;
    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(1, relay_client_add_to_infolist (infolist, client_irc, 0));
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(RELAY_PROTOCOL_IRC, infolist_integer (infolist, "protocol"));
    STRCMP_EQUAL("libera", infolist_string (infolist, "protocol_args"));
    STRCMP_EQUAL("alice", infolist_string (infolist, "nick"));
    LONGS_EQUAL(1, infolist_integer (infolist, "user_received"));
    LONGS_EQUAL(0, infolist_integer (infolist, "connected"));
    LONGS_EQUAL(1, test_relay_client_infolist_count_var (infolist,
                                                         "protocol_string"));
    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    client2 = relay_client_new_with_infolist (infolist);
    CHECK(client2);
    STRCMP_EQUAL("192.168.1.3", client2->address);
    LONGS_EQUAL(RELAY_PROTOCOL_IRC, client2->protocol);
    STRCMP_EQUAL("irc.libera", client2->protocol_string);
    STRCMP_EQUAL("libera", client2->protocol_args);
    CHECK(client2->protocol_data);
    STRCMP_EQUAL("weechat.relay.irc", RELAY_IRC_DATA(client2, address));
    STRCMP_EQUAL("alice", RELAY_IRC_DATA(client2, nick));
    LONGS_EQUAL(1, RELAY_IRC_DATA(client2, user_received));
    LONGS_EQUAL(0, RELAY_IRC_DATA(client2, connected));
    POINTERS_EQUAL(NULL, RELAY_IRC_DATA(client2, hook_signal_irc_in2));
    relay_client_free (client2);

    /* Restore of a client saved by an older version. */
    old_infolist = test_relay_client_infolist_old_format (infolist);
    CHECK(old_infolist);
    CHECK(infolist_next (old_infolist));
    client2 = relay_client_new_with_infolist (old_infolist);
    CHECK(client2);
    STRCMP_EQUAL("192.168.1.3", client2->address);
    STRCMP_EQUAL("weechat.relay.irc", RELAY_IRC_DATA(client2, address));
    STRCMP_EQUAL("alice", RELAY_IRC_DATA(client2, nick));
    relay_client_free (client2);
    infolist_free (old_infolist);


    infolist_free (infolist);
    relay_client_free (client_irc);

    /* Client with protocol "api". */
    client_api = relay_client_new (-1, "192.168.1.4", server_api);
    CHECK(client_api);
    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(1, relay_client_add_to_infolist (infolist, client_api, 0));
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(RELAY_PROTOCOL_API, infolist_integer (infolist, "protocol"));
    STRCMP_EQUAL("api", infolist_string (infolist, "protocol_string"));
    LONGS_EQUAL(1, test_relay_client_infolist_count_var (infolist,
                                                         "protocol_string"));
    LONGS_EQUAL(0, infolist_integer (infolist, "sync_enabled"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "sync_options"));
    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    client2 = relay_client_new_with_infolist (infolist);
    CHECK(client2);
    STRCMP_EQUAL("192.168.1.4", client2->address);
    LONGS_EQUAL(RELAY_PROTOCOL_API, client2->protocol);
    STRCMP_EQUAL("api", client2->protocol_string);
    CHECK(client2->protocol_data);
    relay_client_free (client2);
    infolist_free (infolist);
    relay_client_free (client_api);

    relay_server_free (server_irc);
    relay_server_free (server_api);
}

/*
 * Test functions:
 *   relay_client_new (TLS)
 *   relay_client_handshake_timer_cb
 *   relay_client_recv_cb (TLS)
 *   relay_client_send_data (TLS)
 *   relay_client_set_status (TLS)
 */

TEST(RelayClientWithSocket, TlsHandshake)
{
    char buffer[64];
    int i, rc;

    tls_new_client ();

    /* Handshake in progress: nothing received yet from the remote client. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_client_handshake_timer_cb (client, NULL, 10));
    LONGS_EQUAL(0, client->gnutls_handshake_ok);
    LONGS_EQUAL(RELAY_STATUS_CONNECTING, client->status);
    CHECK(client->hook_timer_handshake);

    /* Data is not read until the client is authenticating. */
    LONGS_EQUAL(WEECHAT_RC_OK, relay_client_recv_cb (client, NULL, 0));

    tls_handshake ();
    POINTERS_EQUAL(NULL, client->hook_timer_handshake);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);

    /* Data sent to the remote client. */
    client->send_data_type = RELAY_CLIENT_DATA_TEXT_LINE;
    LONGS_EQUAL(4, relay_client_send (client, RELAY_MSG_STANDARD,
                                      "abc\n", 4, NULL));
    memset (buffer, 0, sizeof (buffer));
    rc = GNUTLS_E_AGAIN;
    for (i = 0; (i < 10) && (rc == GNUTLS_E_AGAIN); i++)
    {
        rc = gnutls_record_recv (peer_session, buffer, sizeof (buffer) - 1);
    }
    LONGS_EQUAL(4, rc);
    STRCMP_EQUAL("abc\n", buffer);

    /* Data received from the remote client (partial message). */
    LONGS_EQUAL(4, gnutls_record_send (peer_session, "test", 4));
    LONGS_EQUAL(WEECHAT_RC_OK, relay_client_recv_cb (client, NULL, 0));
    LONGS_EQUAL(4, client->bytes_recv);
    STRCMP_EQUAL("test", client->partial_message);

    /* Nothing to read: client still connected. */
    LONGS_EQUAL(WEECHAT_RC_OK, relay_client_recv_cb (client, NULL, 0));
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);

    /* Remote client closes the connection: client disconnected. */
    gnutls_bye (peer_session, GNUTLS_SHUT_WR);
    close (sock_peer);
    sock_peer = -1;
    LONGS_EQUAL(WEECHAT_RC_OK, relay_client_recv_cb (client, NULL, 0));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    LONGS_EQUAL(-1, client->sock);
    LONGS_EQUAL(0, client->gnutls_handshake_ok);
}

/*
 * Test functions:
 *   relay_client_handshake_timer_cb (errors)
 */

TEST(RelayClientWithSocket, TlsHandshakeErrors)
{
    /* Remote client sends data which is not TLS: client disconnected. */
    tls_new_client ();
    LONGS_EQUAL(14, send (sock_peer, "garbage data\r\n", 14, 0));
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_client_handshake_timer_cb (client, NULL, 10));
    record_stop ();
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "TLS handshake failed for client [0-9]+/tls\\.weechat/test: "
        "error -[0-9]+ ");
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    POINTERS_EQUAL(NULL, client->hook_timer_handshake);
    LONGS_EQUAL(-1, client->sock);

    /* Handshake timeout: client disconnected. */
    gnutls_deinit (peer_session);
    peer_session = NULL;
    gnutls_certificate_free_credentials (peer_cred);
    peer_cred = NULL;
    tls_new_client ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_client_handshake_timer_cb (client, NULL, 0));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    POINTERS_EQUAL(NULL, client->hook_timer_handshake);
    LONGS_EQUAL(-1, client->sock);
}

/*
 * Test functions:
 *   relay_network_free_x509_cred
 *   relay_network_set_tls_cert_key (during TLS handshake)
 */

TEST(RelayClientWithSocket, TlsCertKeySetDuringHandshake)
{
    gnutls_certificate_credentials_t old_x509_cred;

    tls_new_client ();
    old_x509_cred = relay_gnutls_x509_cred;
    POINTERS_EQUAL(old_x509_cred, client->gnutls_x509_cred);

    /* Handshake in progress: nothing received yet from the remote client. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_client_handshake_timer_cb (client, NULL, 10));
    LONGS_EQUAL(0, client->gnutls_handshake_ok);

    /* Certificate/key set two times during the handshake. */
    relay_network_set_tls_cert_key (0);
    relay_network_set_tls_cert_key (0);
    CHECK(relay_gnutls_x509_cred != old_x509_cred);
    POINTERS_EQUAL(old_x509_cred, client->gnutls_x509_cred);

    /* The handshake uses the credentials set when the client was created. */
    tls_handshake ();
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);

    /* Client disconnected: the old credentials are freed. */
    relay_client_set_status (client, RELAY_STATUS_DISCONNECTED);
    POINTERS_EQUAL(NULL, client->gnutls_x509_cred);
}

/*
 * Test functions:
 *   relay_client_send (TLS, error)
 */

TEST(RelayClientWithSocket, TlsSendError)
{
    tls_new_client ();
    tls_handshake ();

    /* Remote client has closed the connection: client is disconnected. */
    close (sock_peer);
    sock_peer = -1;
    client->send_data_type = RELAY_CLIENT_DATA_TEXT_LINE;
    CHECK(relay_client_send (client, RELAY_MSG_STANDARD,
                             "abc\n", 4, NULL) < 0);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    LONGS_EQUAL(-1, client->sock);
}

char test_relay_client_fake_send_data[64];

/*
 * Fake send function: save data sent.
 */

void
test_relay_client_fake_send (void *client, const char *data, int data_size)
{
    (void) client;

    if (data_size >= (int)sizeof (test_relay_client_fake_send_data))
        data_size = sizeof (test_relay_client_fake_send_data) - 1;
    memcpy (test_relay_client_fake_send_data, data, data_size);
    test_relay_client_fake_send_data[data_size] = '\0';
}

/*
 * Test functions:
 *   relay_client_send (fake send, raw messages, websocket ping)
 */

TEST(RelayClientWithSocket, SendFakeRawWebsocket)
{
    unsigned char buffer[64];
    int old_debug;

    client->send_data_type = RELAY_CLIENT_DATA_TEXT_LINE;

    /* Fake send function called. */
    test_relay_client_fake_send_data[0] = '\0';
    client->fake_send_func = &test_relay_client_fake_send;
    LONGS_EQUAL(4, relay_client_send (client, RELAY_MSG_STANDARD,
                                      "abc\n", 4, NULL));
    STRCMP_EQUAL("abc\n", test_relay_client_fake_send_data);
    client->fake_send_func = NULL;
    LONGS_EQUAL(4, peer_recv ((char *)buffer, sizeof (buffer)));

    /* Raw message displayed with the data sent (debug >= 2). */
    old_debug = weechat_relay_plugin->debug;
    weechat_relay_plugin->debug = 2;
    LONGS_EQUAL(4, relay_client_send (client, RELAY_MSG_STANDARD,
                                      "def\n", 4, "raw message"));
    weechat_relay_plugin->debug = old_debug;
    if (relay_raw_buffer)
        gui_buffer_close ((struct t_gui_buffer *)relay_raw_buffer);
    CHECK(last_relay_raw_message);
    CHECK(last_relay_raw_message->prev_message);
    STRCMP_EQUAL("raw message",
                 last_relay_raw_message->prev_message->message);
    LONGS_EQUAL(4, peer_recv ((char *)buffer, sizeof (buffer)));
    MEMCMP_EQUAL("def\n", buffer, 4);

    /* Websocket ping: sent in a websocket frame (2 bytes + payload). */
    client->websocket = RELAY_CLIENT_WEBSOCKET_READY;
    LONGS_EQUAL(6, relay_client_send (client, RELAY_MSG_PING,
                                      "ping", 4, NULL));
    LONGS_EQUAL(6, peer_recv ((char *)buffer, sizeof (buffer)));
    BYTES_EQUAL(0x80 | WEBSOCKET_FRAME_OPCODE_PING, buffer[0]);
    BYTES_EQUAL(4, buffer[1]);
    MEMCMP_EQUAL("ping", buffer + 2, 4);
    client->websocket = RELAY_CLIENT_WEBSOCKET_NOT_USED;
}

/*
 * Test functions:
 *   relay_client_send (socket buffer full)
 *   relay_client_send_outqueue (socket buffer full, error)
 */

TEST(RelayClientWithSocket, SendSocketFull)
{
    char *data;
    int i, chunk_size, sndbuf;

    client->send_data_type = RELAY_CLIENT_DATA_TEXT_LINE;

    /* Fill the socket buffer (data partially sent is queued). */
    sndbuf = 4096;
    setsockopt (client->sock, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof (sndbuf));
    chunk_size = 64 * 1024;
    data = (char *)malloc (chunk_size + 1);
    CHECK(data);
    memset (data, 'a', chunk_size);
    data[chunk_size] = '\0';
    for (i = 0; (i < 256) && !client->outqueue; i++)
    {
        relay_client_send (client, RELAY_MSG_STANDARD, data, chunk_size, NULL);
    }
    CHECK(client->outqueue);

    /*
     * Out queue empty and socket buffer full: send fails with EAGAIN,
     * the message is queued.
     */
    relay_client_outqueue_free_all (client);
    LONGS_EQUAL(-1, relay_client_send (client, RELAY_MSG_STANDARD,
                                       "abc\n", 4, NULL));
    CHECK(client->outqueue);
    LONGS_EQUAL(4, client->outqueue->data_size);
    MEMCMP_EQUAL("abc\n", client->outqueue->data, 4);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);

    /* Socket buffer still full: out queue kept. */
    relay_client_send_outqueue (client);
    CHECK(client->outqueue);
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING, client->status);

    /* Remote client has closed the connection: client is disconnected. */
    close (sock_peer);
    sock_peer = -1;
    relay_client_send_outqueue (client);
    POINTERS_EQUAL(NULL, client->outqueue);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, client->status);
    LONGS_EQUAL(-1, client->sock);

    free (data);
}

/*
 * Test functions:
 *   relay_client_outqueue_free
 *   relay_client_timer_send_cb
 */

TEST(RelayClientWithSocket, OutqueueFreeTimerSendCb)
{
    struct t_relay_client_outqueue *ptr_outqueue1, *ptr_outqueue2;
    struct t_relay_client_outqueue *ptr_outqueue3;
    char buffer[64];

    relay_client_outqueue_free (NULL, NULL);
    relay_client_outqueue_free (client, NULL);

    LONGS_EQUAL(1, relay_client_outqueue_add (client, "aa", 2,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_client_outqueue_add (client, "bbb", 3,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_client_outqueue_add (client, "cccc", 4,
                                              NULL, NULL, NULL, NULL));
    LONGS_EQUAL(9, client->outqueue_size);
    ptr_outqueue1 = client->outqueue;
    ptr_outqueue2 = ptr_outqueue1->next_outqueue;
    ptr_outqueue3 = ptr_outqueue2->next_outqueue;
    POINTERS_EQUAL(ptr_outqueue3, client->last_outqueue);

    /* Free message in the middle of the queue. */
    relay_client_outqueue_free (client, ptr_outqueue2);
    LONGS_EQUAL(6, client->outqueue_size);
    POINTERS_EQUAL(ptr_outqueue1, client->outqueue);
    POINTERS_EQUAL(ptr_outqueue3, client->last_outqueue);
    POINTERS_EQUAL(ptr_outqueue3, ptr_outqueue1->next_outqueue);
    POINTERS_EQUAL(ptr_outqueue1, ptr_outqueue3->prev_outqueue);

    /* Free last message of the queue. */
    relay_client_outqueue_free (client, ptr_outqueue3);
    LONGS_EQUAL(2, client->outqueue_size);
    POINTERS_EQUAL(ptr_outqueue1, client->outqueue);
    POINTERS_EQUAL(ptr_outqueue1, client->last_outqueue);
    POINTERS_EQUAL(NULL, ptr_outqueue1->next_outqueue);

    /* Out queue sent by the timer. */
    LONGS_EQUAL(WEECHAT_RC_OK, relay_client_timer_send_cb (client, NULL, 0));
    POINTERS_EQUAL(NULL, client->outqueue);
    POINTERS_EQUAL(NULL, client->last_outqueue);
    LONGS_EQUAL(0, client->outqueue_size);
    LONGS_EQUAL(2, peer_recv (buffer, sizeof (buffer)));
    MEMCMP_EQUAL("aa", buffer, 2);
}

/*
 * Test functions:
 *   relay_client_new (protocols "irc" and "api")
 *   relay_client_recv_text_single_line (protocol "irc")
 *   relay_client_recv_text_multi_line
 *   relay_client_set_status (protocols "irc" and "api")
 *   relay_client_free (protocols "irc" and "api")
 */

TEST(RelayClientWithSocket, Protocols)
{
    struct t_relay_server *server2;
    char buffer[4096];
    int size;

    /* Protocol "irc". */
    server2 = relay_server_new ("irc.test", RELAY_PROTOCOL_IRC, "test",
                                0, "0", 1, 0, 0, 0);
    CHECK(server2);
    free_client (client);
    client = new_client_on_server (server2);
    LONGS_EQUAL(RELAY_PROTOCOL_IRC, client->protocol);
    LONGS_EQUAL(RELAY_CLIENT_DATA_TEXT_LINE, client->recv_data_type);
    LONGS_EQUAL(RELAY_CLIENT_DATA_TEXT_LINE, client->send_data_type);
    STRCMP_EQUAL("1/irc.test/test", client->desc);
    peer_send ("NICK alice\r\n", 12);
    POINTERS_EQUAL(NULL, client->partial_message);
    STRCMP_EQUAL("alice", RELAY_IRC_DATA(client, nick));
    relay_client_set_status (client, RELAY_STATUS_DISCONNECTED);
    LONGS_EQUAL(-1, client->sock);
    relay_client_free (client);
    client = NULL;
    relay_server_free (server2);

    /* Protocol "api": multi-line messages (JSON). */
    server2 = relay_server_new ("api", RELAY_PROTOCOL_API, NULL,
                                0, "0", 1, 0, 0, 0);
    CHECK(server2);
    client = new_client_on_server (server2);
    LONGS_EQUAL(RELAY_PROTOCOL_API, client->protocol);
    LONGS_EQUAL(RELAY_CLIENT_DATA_HTTP, client->recv_data_type);
    client->recv_data_type = RELAY_CLIENT_DATA_TEXT_MULTILINE;
    client->send_data_type = RELAY_CLIENT_DATA_TEXT_MULTILINE;
    relay_client_recv_text (client, "invalid");
    POINTERS_EQUAL(NULL, client->partial_message);
    size = peer_recv (buffer, sizeof (buffer) - 1);
    CHECK(size > 0);
    buffer[size] = '\0';
    STRCMP_CONTAINS("HTTP/1.1 400 Bad Request\r\n", buffer);
    STRCMP_CONTAINS("{\"error\":\"Bad request: invalid JSON\"}", buffer);
    relay_client_set_status (client, RELAY_STATUS_DISCONNECTED);
    relay_client_free (client);
    client = NULL;
    relay_server_free (server2);
}

/*
 * Test functions:
 *   relay_client_free_all
 */

TEST(RelayClientWithSocket, FreeAll)
{
    struct t_relay_client *client2;

    client2 = relay_client_new (-1, "test2", server);
    CHECK(client2);
    close (client->sock);
    relay_client_free_all ();
    client = NULL;
    POINTERS_EQUAL(NULL, relay_clients);
    POINTERS_EQUAL(NULL, last_relay_client);
    LONGS_EQUAL(0, relay_client_count);
}
