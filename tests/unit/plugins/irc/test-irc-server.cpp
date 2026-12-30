/*
 * SPDX-FileCopyrightText: 2020-2026 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test IRC protocol functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-info.h"
#include "src/core/hook/hook-modifier.h"
#include "src/core/hook/hook-print.h"
#include "src/core/hook/hook-timer.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-nick.h"
#include "src/plugins/irc/irc-protocol.h"
#include "src/plugins/irc/irc-raw.h"
#include "src/plugins/irc/irc-redirect.h"
#include "src/plugins/irc/irc-sasl.h"
#include "src/plugins/irc/irc-server.h"

extern int irc_server_fingerprint_search_algo_with_size (int size);
extern char *irc_server_eval_fingerprint (struct t_irc_server *server);
extern char *irc_server_build_autojoin (struct t_irc_server *server);
extern void irc_server_login (struct t_irc_server *server);
extern void irc_server_outqueue_free_msg (struct t_irc_outqueue *outqueue);
extern void irc_server_outqueue_send_first_msg (struct t_irc_server *server,
                                                int priority);
extern void irc_server_remove_cr (char *message);
extern void irc_server_free_tls_cert (struct t_irc_server *server);
extern void irc_server_close_connection (struct t_irc_server *server);
extern int irc_server_gnutls_callback (const void *pointer, void *data,
                                       gnutls_session_t tls_session,
                                       const gnutls_datum_t *req_ca, int nreq,
                                       const gnutls_pk_algorithm_t *pk_algos,
                                       int pk_algos_len,
                                       gnutls_retr2_st *answer,
                                       int action);
extern void irc_server_outqueue_add (struct t_irc_server *server,
                                     int priority, const char *command,
                                     const char *msg1, const char *msg2,
                                     int modified, const char *tags,
                                     struct t_irc_redirect *redirect);
extern int irc_server_outqueue_all_empty (struct t_irc_server *server);
extern void irc_server_outqueue_send (struct t_irc_server *server);
extern int irc_server_connect_cb (const void *pointer, void *data,
                                  int status, int gnutls_rc, int sock,
                                  const char *error, const char *ip_address);
extern void irc_server_send_one_msg (struct t_irc_server *server, int flags,
                                     const char *message, const char *nick,
                                     const char *command, const char *channel,
                                     const char *tags);
}

#define IRC_FAKE_SERVER "fake"

/* self-signed certificate (EC P-256, CN=weechat.test), without private key */
#define IRC_TEST_CERT                                                   \
    "-----BEGIN CERTIFICATE-----\n"                                     \
    "MIIBhDCCASugAwIBAgIUFV/1wDW8MZC8yAaFkAtGtqDKitUwCgYIKoZIzj0EAwIw\n" \
    "FzEVMBMGA1UEAwwMd2VlY2hhdC50ZXN0MCAXDTI2MTEwNDIwMzcxMloYDzIxMjYx\n" \
    "MDExMjAzNzEyWjAXMRUwEwYDVQQDDAx3ZWVjaGF0LnRlc3QwWTATBgcqhkjOPQIB\n" \
    "BggqhkjOPQMBBwNCAATYSec4mq4mTKXVrEKBEHKxiD2ptHgmeSVr57qATeci/Ivr\n" \
    "dIPhoI0mrBFUwdOzjnHwHtKerQR1Eobrxub/b0hvo1MwUTAdBgNVHQ4EFgQUZrh/\n" \
    "OVFjfDjYpGP3lfjlYXqcVvEwHwYDVR0jBBgwFoAUZrh/OVFjfDjYpGP3lfjlYXqc\n" \
    "VvEwDwYDVR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAgNHADBEAiARL0WkLAD1JZON\n" \
    "nSvJm2xpJyxjrYx6n9SHj959rbWlvwIgG1SYsjdSsZqTnyz3FIkdl9B7hR8ulkJa\n" \
    "XlUUmOWG29E=\n"                                                     \
    "-----END CERTIFICATE-----\n"

/* SHA-256 fingerprint of the certificate above */
#define IRC_TEST_CERT_SHA256                                            \
    "214a2b3083b38dae6c305647958a6d7bca79b9819fb4b19d048f683ee32436ef"
#define IRC_TEST_CERT_SHA512                                            \
    "dee9a796f2a78031834ea060186bb242c3da42776235c8982e7f792c5a1c7c05"  \
    "b2ddaac1af607b1b27c4d4a97467a547d79f8d523082982ff3f9b5588318f89f"

/* pre-shared key used for TLS connections in memory (no certificate) */
#define IRC_TEST_TLS_PSK "0123456789abcdef0123456789abcdef"
#define IRC_TEST_TLS_PSK_SIZE 32

/* in-memory pipe, for one direction of a TLS connection */
struct t_test_irc_tls_pipe
{
    unsigned char data[65536];         /* data sent, not yet received       */
    size_t size;                       /* size of data                      */
};

/* endpoint (client or server) of a TLS connection in memory */
struct t_test_irc_tls_endpoint
{
    gnutls_session_t session;          /* GnuTLS session                    */
    struct t_test_irc_tls_pipe *read_pipe;  /* pipe to read data from       */
    struct t_test_irc_tls_pipe *write_pipe; /* pipe to write data to        */
};

/* TLS connection in memory, between a client and a server */
struct t_test_irc_tls
{
    struct t_test_irc_tls_pipe pipe_client_to_server;
    struct t_test_irc_tls_pipe pipe_server_to_client;
    struct t_test_irc_tls_endpoint client;
    struct t_test_irc_tls_endpoint server;
    gnutls_psk_client_credentials_t client_cred;
    gnutls_psk_server_credentials_t server_cred;
    gnutls_certificate_credentials_t client_cert_cred;
    gnutls_certificate_credentials_t server_cert_cred;
    gnutls_x509_privkey_t key;         /* key of server certificate         */
    gnutls_x509_crt_t cert;            /* server certificate (self-signed)  */
};

/*
 * Callback for a timer used as a fake connection in progress (never called).
 */

int
test_irc_server_timer_cb (const void *pointer, void *data,
                          int remaining_calls)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

/*
 * Callback for IRC modifiers: add "\r" and an IRC command at the end.
 */

char *
test_irc_server_modifier_cr_cb (const void *pointer, void *data,
                                const char *modifier,
                                const char *modifier_data,
                                const char *string)
{
    char *result;

    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) modifier;
    (void) modifier_data;

    string_asprintf (&result, "%s\rQUIT", string);
    return result;
}

/*
 * Push data to the in-memory pipe of a TLS test endpoint (transport function
 * for GnuTLS).
 */

ssize_t
test_irc_server_tls_push (gnutls_transport_ptr_t ptr, const void *data,
                          size_t size)
{
    struct t_test_irc_tls_endpoint *ptr_endpoint;
    struct t_test_irc_tls_pipe *ptr_pipe;

    ptr_endpoint = (struct t_test_irc_tls_endpoint *)ptr;
    ptr_pipe = ptr_endpoint->write_pipe;

    if (size > sizeof (ptr_pipe->data) - ptr_pipe->size)
    {
        gnutls_transport_set_errno (ptr_endpoint->session, ENOBUFS);
        return -1;
    }

    memcpy (ptr_pipe->data + ptr_pipe->size, data, size);
    ptr_pipe->size += size;

    return (ssize_t)size;
}

/*
 * Pull data from the in-memory pipe of a TLS test endpoint (transport
 * function for GnuTLS).
 */

ssize_t
test_irc_server_tls_pull (gnutls_transport_ptr_t ptr, void *data, size_t size)
{
    struct t_test_irc_tls_endpoint *ptr_endpoint;
    struct t_test_irc_tls_pipe *ptr_pipe;

    ptr_endpoint = (struct t_test_irc_tls_endpoint *)ptr;
    ptr_pipe = ptr_endpoint->read_pipe;

    if (ptr_pipe->size == 0)
    {
        gnutls_transport_set_errno (ptr_endpoint->session, EAGAIN);
        return -1;
    }

    if (size > ptr_pipe->size)
        size = ptr_pipe->size;
    memcpy (data, ptr_pipe->data, size);
    memmove (ptr_pipe->data, ptr_pipe->data + size, ptr_pipe->size - size);
    ptr_pipe->size -= size;

    return (ssize_t)size;
}

/*
 * Check if data is available in the in-memory pipe of a TLS test endpoint
 * (transport function for GnuTLS, never waits).
 */

int
test_irc_server_tls_pull_timeout (gnutls_transport_ptr_t ptr,
                                  unsigned int ms)
{
    struct t_test_irc_tls_endpoint *ptr_endpoint;

    (void) ms;

    ptr_endpoint = (struct t_test_irc_tls_endpoint *)ptr;

    return (ptr_endpoint->read_pipe->size > 0) ? 1 : 0;
}

/*
 * Give the pre-shared key of a user to the TLS test server (callback for
 * GnuTLS).
 */

int
test_irc_server_tls_psk_cb (gnutls_session_t session, const char *username,
                            gnutls_datum_t *key)
{
    (void) session;
    (void) username;

    key->data = (unsigned char *)gnutls_malloc (IRC_TEST_TLS_PSK_SIZE);
    if (!key->data)
        return -1;
    memcpy (key->data, IRC_TEST_TLS_PSK, IRC_TEST_TLS_PSK_SIZE);
    key->size = IRC_TEST_TLS_PSK_SIZE;

    return 0;
}

/*
 * Initialize an endpoint (client or server) of a TLS test connection.
 *
 * Return 1 if OK, 0 if error.
 */

int
test_irc_server_tls_init_endpoint (struct t_test_irc_tls_endpoint *endpoint,
                                   unsigned int flags,
                                   const char *priority,
                                   struct t_test_irc_tls_pipe *read_pipe,
                                   struct t_test_irc_tls_pipe *write_pipe)
{
    endpoint->read_pipe = read_pipe;
    endpoint->write_pipe = write_pipe;

    if (gnutls_init (&endpoint->session,
                     flags | GNUTLS_NONBLOCK) != GNUTLS_E_SUCCESS)
    {
        endpoint->session = NULL;
        return 0;
    }
    if (gnutls_priority_set_direct (endpoint->session, priority,
                                    NULL) != GNUTLS_E_SUCCESS)
    {
        return 0;
    }
    gnutls_transport_set_ptr (endpoint->session, endpoint);
    gnutls_transport_set_push_function (endpoint->session,
                                        &test_irc_server_tls_push);
    gnutls_transport_set_pull_function (endpoint->session,
                                        &test_irc_server_tls_pull);
    gnutls_transport_set_pull_timeout_function (
        endpoint->session, &test_irc_server_tls_pull_timeout);

    return 1;
}

/*
 * Free a TLS test connection.
 */

void
test_irc_server_tls_free (struct t_test_irc_tls *tls)
{
    if (!tls)
        return;

    if (tls->client.session)
        gnutls_deinit (tls->client.session);
    if (tls->server.session)
        gnutls_deinit (tls->server.session);
    if (tls->client_cred)
        gnutls_psk_free_client_credentials (tls->client_cred);
    if (tls->server_cred)
        gnutls_psk_free_server_credentials (tls->server_cred);
    if (tls->client_cert_cred)
        gnutls_certificate_free_credentials (tls->client_cert_cred);
    if (tls->server_cert_cred)
        gnutls_certificate_free_credentials (tls->server_cert_cred);
    if (tls->cert)
        gnutls_x509_crt_deinit (tls->cert);
    if (tls->key)
        gnutls_x509_privkey_deinit (tls->key);
    free (tls);
}

/*
 * Perform the handshake of a TLS connection in memory.
 *
 * Return 1 if OK, 0 if error.
 */

int
test_irc_server_tls_handshake (struct t_test_irc_tls *tls)
{
    int i, rc, client_done, server_done;

    /* a few round trips are enough, limit to 50 steps */
    client_done = 0;
    server_done = 0;
    for (i = 0; (i < 50) && (!client_done || !server_done); i++)
    {
        if (!client_done)
        {
            rc = gnutls_handshake (tls->client.session);
            if (rc == GNUTLS_E_SUCCESS)
                client_done = 1;
            else if (gnutls_error_is_fatal (rc))
                return 0;
        }
        if (!server_done)
        {
            rc = gnutls_handshake (tls->server.session);
            if (rc == GNUTLS_E_SUCCESS)
                server_done = 1;
            else if (gnutls_error_is_fatal (rc))
                return 0;
        }
    }

    return (client_done && server_done) ? 1 : 0;
}

/*
 * Create a TLS connection between a client and a server in memory (without
 * network), authenticated with a pre-shared key (without certificate), and
 * perform the handshake.
 *
 * The priority string must enable a PSK key exchange, for example "+PSK" or
 * "+ECDHE-PSK"; with TLS 1.3, the key is used with SHA-256, so cipher
 * "AES-256-GCM" (SHA-384) can not be used.
 *
 * Tests use only algorithms allowed in FIPS mode (no X25519 or
 * CHACHA20-POLY1305), so that they pass with strict system crypto policies.
 *
 * Return the TLS connection (to free with test_irc_server_tls_free), NULL if
 * error.
 */

struct t_test_irc_tls *
test_irc_server_tls_new (const char *priority)
{
    struct t_test_irc_tls *tls;
    gnutls_datum_t key;

    tls = (struct t_test_irc_tls *)calloc (1, sizeof (*tls));
    if (!tls)
        return NULL;

    key.data = (unsigned char *)IRC_TEST_TLS_PSK;
    key.size = IRC_TEST_TLS_PSK_SIZE;

    if ((gnutls_psk_allocate_client_credentials (
             &tls->client_cred) != GNUTLS_E_SUCCESS)
        || (gnutls_psk_set_client_credentials (
                tls->client_cred, "weechat", &key,
                GNUTLS_PSK_KEY_RAW) != GNUTLS_E_SUCCESS)
        || (gnutls_psk_allocate_server_credentials (
                &tls->server_cred) != GNUTLS_E_SUCCESS))
    {
        goto error;
    }
    gnutls_psk_set_server_credentials_function (tls->server_cred,
                                                &test_irc_server_tls_psk_cb);

    if (!test_irc_server_tls_init_endpoint (&tls->client, GNUTLS_CLIENT,
                                            priority,
                                            &tls->pipe_server_to_client,
                                            &tls->pipe_client_to_server)
        || !test_irc_server_tls_init_endpoint (&tls->server, GNUTLS_SERVER,
                                               priority,
                                               &tls->pipe_client_to_server,
                                               &tls->pipe_server_to_client))
    {
        goto error;
    }
    if ((gnutls_credentials_set (tls->client.session, GNUTLS_CRD_PSK,
                                 tls->client_cred) != GNUTLS_E_SUCCESS)
        || (gnutls_credentials_set (tls->server.session, GNUTLS_CRD_PSK,
                                    tls->server_cred) != GNUTLS_E_SUCCESS))
    {
        goto error;
    }

    if (!test_irc_server_tls_handshake (tls))
        goto error;

    return tls;

error:
    test_irc_server_tls_free (tls);
    return NULL;
}

/*
 * Create a TLS connection between a client and a server in memory (without
 * network), authenticated with a self-signed certificate of the server
 * (ECDSA key on curve SECP256R1, generated by this function), and perform
 * the handshake.
 *
 * The client does not verify the certificate during the handshake.
 *
 * Return the TLS connection (to free with test_irc_server_tls_free), NULL if
 * error.
 */

struct t_test_irc_tls *
test_irc_server_tls_new_cert (const char *priority)
{
    struct t_test_irc_tls *tls;
    unsigned char serial[1] = { 1 };
    time_t now;

    tls = (struct t_test_irc_tls *)calloc (1, sizeof (*tls));
    if (!tls)
        return NULL;

    /* generate a key and a self-signed certificate valid for one hour */
    if (gnutls_x509_privkey_init (&tls->key) != GNUTLS_E_SUCCESS)
    {
        tls->key = NULL;
        goto error;
    }
    if (gnutls_x509_privkey_generate (
            tls->key, GNUTLS_PK_ECDSA,
            GNUTLS_CURVE_TO_BITS(GNUTLS_ECC_CURVE_SECP256R1),
            0) != GNUTLS_E_SUCCESS)
    {
        goto error;
    }
    if (gnutls_x509_crt_init (&tls->cert) != GNUTLS_E_SUCCESS)
    {
        tls->cert = NULL;
        goto error;
    }
    now = time (NULL);
    if ((gnutls_x509_crt_set_version (tls->cert, 3) != GNUTLS_E_SUCCESS)
        || (gnutls_x509_crt_set_serial (tls->cert, serial,
                                        sizeof (serial)) != GNUTLS_E_SUCCESS)
        || (gnutls_x509_crt_set_activation_time (
                tls->cert, now - 3600) != GNUTLS_E_SUCCESS)
        || (gnutls_x509_crt_set_expiration_time (
                tls->cert, now + 3600) != GNUTLS_E_SUCCESS)
        || (gnutls_x509_crt_set_dn (tls->cert, "CN=weechat.test",
                                    NULL) != GNUTLS_E_SUCCESS)
        || (gnutls_x509_crt_set_key (tls->cert,
                                     tls->key) != GNUTLS_E_SUCCESS)
        || (gnutls_x509_crt_sign2 (tls->cert, tls->cert, tls->key,
                                   GNUTLS_DIG_SHA256, 0) != GNUTLS_E_SUCCESS))
    {
        goto error;
    }

    if ((gnutls_certificate_allocate_credentials (
             &tls->client_cert_cred) != GNUTLS_E_SUCCESS)
        || (gnutls_certificate_allocate_credentials (
                &tls->server_cert_cred) != GNUTLS_E_SUCCESS)
        || (gnutls_certificate_set_x509_key (tls->server_cert_cred,
                                             &tls->cert, 1,
                                             tls->key) != GNUTLS_E_SUCCESS))
    {
        goto error;
    }

    if (!test_irc_server_tls_init_endpoint (&tls->client, GNUTLS_CLIENT,
                                            priority,
                                            &tls->pipe_server_to_client,
                                            &tls->pipe_client_to_server)
        || !test_irc_server_tls_init_endpoint (&tls->server, GNUTLS_SERVER,
                                               priority,
                                               &tls->pipe_client_to_server,
                                               &tls->pipe_server_to_client))
    {
        goto error;
    }
    if ((gnutls_credentials_set (tls->client.session, GNUTLS_CRD_CERTIFICATE,
                                 tls->client_cert_cred) != GNUTLS_E_SUCCESS)
        || (gnutls_credentials_set (tls->server.session,
                                    GNUTLS_CRD_CERTIFICATE,
                                    tls->server_cert_cred) != GNUTLS_E_SUCCESS))
    {
        goto error;
    }

    if (!test_irc_server_tls_handshake (tls))
        goto error;

    return tls;

error:
    test_irc_server_tls_free (tls);
    return NULL;
}

/*
 * Get the SHA-256 fingerprint of the server certificate of a TLS connection
 * created with test_irc_server_tls_new_cert, as hexadecimal string
 * (64 chars + final '\0').
 *
 * Return 1 if OK, 0 if error.
 */

int
test_irc_server_tls_cert_fingerprint (struct t_test_irc_tls *tls,
                                      char *fingerprint)
{
    unsigned char hash[32];
    size_t size, i;

    size = sizeof (hash);
    if ((gnutls_x509_crt_get_fingerprint (tls->cert, GNUTLS_DIG_SHA256, hash,
                                          &size) != GNUTLS_E_SUCCESS)
        || (size != sizeof (hash)))
    {
        return 0;
    }
    for (i = 0; i < size; i++)
    {
        snprintf (fingerprint + (i * 2), 3, "%02x", hash[i]);
    }

    return 1;
}

TEST_GROUP(IrcServer)
{
};

/*
 * Test functions:
 *   irc_server_valid
 */

TEST(IrcServer, Valid)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");

    LONGS_EQUAL(0, irc_server_valid (NULL));
    LONGS_EQUAL(0, irc_server_valid ((struct t_irc_server *)0x1));
    LONGS_EQUAL(0, irc_server_valid (server + 1));

    LONGS_EQUAL(1, irc_server_valid (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_msgq_add_unterminated (via irc_server_msgq_add_buffer)
 *
 * Check that data received without any end-of-line does not grow the
 * unterminated message buffer without limit.
 */

TEST(IrcServer, MsgqAddBufferLimit)
{
    struct t_irc_server *server;
    char chunk[4097];
    int i;
    size_t length1, length2;

    server = irc_server_alloc ("server_msgq");
    CHECK(server);

    memset (chunk, 'a', sizeof (chunk) - 1);
    chunk[sizeof (chunk) - 1] = '\0';

    /* feed a lot of data with no end-of-line */
    for (i = 0; i < 100; i++)
    {
        irc_server_msgq_add_buffer (server, chunk);
    }
    CHECK(server->unterminated_message);
    length1 = strlen (server->unterminated_message);

    /* the buffer must be bounded (not ~400 KB) */
    CHECK(length1 <= IRC_SERVER_RECV_MSG_MAX_LENGTH + sizeof (chunk));

    /* feeding more data must not grow the buffer any further */
    for (i = 0; i < 100; i++)
    {
        irc_server_msgq_add_buffer (server, chunk);
    }
    length2 = strlen (server->unterminated_message);
    LONGS_EQUAL(length1, length2);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_search
 */

TEST(IrcServer, Search)
{
    struct t_irc_server *server1, *server2;

    server1 = irc_server_alloc ("srv1");
    server2 = irc_server_alloc ("abc");

    POINTERS_EQUAL(NULL, irc_server_search (NULL));
    POINTERS_EQUAL(NULL, irc_server_search ("does_not_exist"));
    POINTERS_EQUAL(NULL, irc_server_search ("SRV1"));
    POINTERS_EQUAL(NULL, irc_server_search ("ABC"));

    POINTERS_EQUAL(server1, irc_server_search ("srv1"));
    POINTERS_EQUAL(server2, irc_server_search ("abc"));

    irc_server_free (server1);
    irc_server_free (server2);
}

/*
 * Test functions:
 *   irc_server_search_option
 */

TEST(IrcServer, SearchOption)
{
    LONGS_EQUAL(-1, irc_server_search_option (NULL));
    LONGS_EQUAL(-1, irc_server_search_option (""));
    LONGS_EQUAL(-1, irc_server_search_option ("does_not_exist"));

    CHECK(irc_server_search_option ("addresses") >= 0);
    CHECK(irc_server_search_option ("ADDRESSES") >= 0);
    CHECK(irc_server_search_option ("autojoin") >= 0);
    CHECK(irc_server_search_option ("AUTOJOIN") >= 0);
}

/*
 * Test functions:
 *   irc_server_search_casemapping
 */

TEST(IrcServer, SearchCasemapping)
{
    LONGS_EQUAL(-1, irc_server_search_casemapping (NULL));
    LONGS_EQUAL(-1, irc_server_search_casemapping (""));
    LONGS_EQUAL(-1, irc_server_search_casemapping ("does_not_exist"));

    CHECK(irc_server_search_casemapping ("rfc1459") >= 0);
    CHECK(irc_server_search_casemapping ("RFC1459") >= 0);
    CHECK(irc_server_search_casemapping ("strict-rfc1459") >= 0);
    CHECK(irc_server_search_casemapping ("STRICT-RFC1459") >= 0);
}

/*
 * Test functions:
 *   irc_server_search_utf8mapping
 */

TEST(IrcServer, SearchUtf8mapping)
{
    LONGS_EQUAL(-1, irc_server_search_utf8mapping (NULL));
    LONGS_EQUAL(-1, irc_server_search_utf8mapping (""));
    LONGS_EQUAL(-1, irc_server_search_utf8mapping ("does_not_exist"));

    CHECK(irc_server_search_utf8mapping ("none") >= 0);
    CHECK(irc_server_search_utf8mapping ("NONE") >= 0);
    CHECK(irc_server_search_utf8mapping ("rfc8265") >= 0);
    CHECK(irc_server_search_utf8mapping ("RFC8265") >= 0);
}

/*
 * Test functions:
 *   irc_server_strcasecmp
 *   irc_server_strncasecmp
 */

TEST(IrcServer, Strcasecmp)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    LONGS_EQUAL(0, irc_server_strcasecmp (NULL, NULL, NULL));
    LONGS_EQUAL(0, irc_server_strcasecmp (NULL, "", ""));

    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, NULL, NULL, 0));
    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, "", "", 0));
    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, NULL, NULL, 1));
    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, "", "", 1));

    LONGS_EQUAL(0, irc_server_strcasecmp (NULL, "abc", "abc"));
    LONGS_EQUAL(0, irc_server_strcasecmp (NULL, "abc", "ABC"));

    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, "abc", "abc", 1));
    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, "abc", "ABC", 1));

    LONGS_EQUAL(-19, irc_server_strcasecmp (NULL, "abc", "test"));
    LONGS_EQUAL(19, irc_server_strcasecmp (NULL, "test", "abc"));

    LONGS_EQUAL(-19, irc_server_strncasecmp (NULL, "abc", "test", 1));
    LONGS_EQUAL(19, irc_server_strncasecmp (NULL, "test", "abc", 1));

    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, "atest", "abc", 1));

    LONGS_EQUAL(0, irc_server_strcasecmp (NULL, "nick[a]", "nick{a}"));
    LONGS_EQUAL(0, irc_server_strcasecmp (NULL, "nick^a", "nick~a"));

    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, "nick[a]", "nick{a}", 10));
    LONGS_EQUAL(0, irc_server_strncasecmp (NULL, "nick^a", "nick~a", 10));

    LONGS_EQUAL(0, irc_server_strcasecmp (server, "nick[a]", "nick{a}"));
    LONGS_EQUAL(0, irc_server_strcasecmp (server, "nick^a", "nick~a"));

    LONGS_EQUAL(0, irc_server_strncasecmp (server, "nick[a]", "nick{a}", 10));
    LONGS_EQUAL(0, irc_server_strncasecmp (server, "nick^a", "nick~a", 10));

    server->casemapping = IRC_SERVER_CASEMAPPING_STRICT_RFC1459;

    LONGS_EQUAL(0, irc_server_strcasecmp (server, "nick[a]", "nick{a}"));
    LONGS_EQUAL(-32, irc_server_strcasecmp (server, "nick^a", "nick~a"));
    LONGS_EQUAL(32, irc_server_strcasecmp (server, "nick~a", "nick^a"));

    LONGS_EQUAL(0, irc_server_strncasecmp (server, "nick[a]", "nick{a}", 10));
    LONGS_EQUAL(-32, irc_server_strncasecmp (server, "nick^a", "nick~a", 10));
    LONGS_EQUAL(32, irc_server_strncasecmp (server, "nick~a", "nick^a", 10));
    LONGS_EQUAL(32, irc_server_strncasecmp (server, "nick_ô", "nick_Ô", 10));

    server->casemapping = IRC_SERVER_CASEMAPPING_ASCII;

    LONGS_EQUAL(-32, irc_server_strcasecmp (server, "nick[a]", "nick{a}"));
    LONGS_EQUAL(32, irc_server_strcasecmp (server, "nick{a}", "nick[a]"));
    LONGS_EQUAL(-32, irc_server_strcasecmp (server, "nick^a", "nick~a"));
    LONGS_EQUAL(32, irc_server_strcasecmp (server, "nick~a", "nick^a"));
    LONGS_EQUAL(32, irc_server_strncasecmp (server, "nick_ô", "nick_Ô", 10));

    LONGS_EQUAL(-32, irc_server_strncasecmp (server, "nick[a]", "nick{a}", 10));
    LONGS_EQUAL(32, irc_server_strncasecmp (server, "nick{a}", "nick[a]", 10));
    LONGS_EQUAL(-32, irc_server_strncasecmp (server, "nick^a", "nick~a", 10));
    LONGS_EQUAL(32, irc_server_strncasecmp (server, "nick~a", "nick^a", 10));
    LONGS_EQUAL(32, irc_server_strncasecmp (server, "nick_ô", "nick_Ô", 10));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_eval_expression
 */

TEST(IrcServer, EvalExpression)
{
    struct t_irc_server *server;
    char *str;

    server = irc_server_alloc ("server1");
    CHECK(server);

    WEE_TEST_STR("", irc_server_eval_expression (NULL, "${server}"));
    WEE_TEST_STR("", irc_server_eval_expression (NULL, "${irc_server}"));
    WEE_TEST_STR("", irc_server_eval_expression (NULL, "${irc_server.name}"));

    WEE_TEST_STR("server1", irc_server_eval_expression (server, "${server}"));
    WEE_TEST_STR("server1", irc_server_eval_expression (server, "${irc_server.name}"));

    str = irc_server_eval_expression (server, "${irc_server}");
    STRNCMP_EQUAL("0x", str, 2);
    free (str);

    str = irc_server_eval_expression (server, "${username}");
    CHECK(str && str[0]);
    free (str);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_fingerprint_search_algo_with_size
 */

TEST(IrcServer, FingerprintSearchAlgoWithSize)
{
    LONGS_EQUAL(-1, irc_server_fingerprint_search_algo_with_size (-1));
    LONGS_EQUAL(-1, irc_server_fingerprint_search_algo_with_size (0));
    LONGS_EQUAL(-1, irc_server_fingerprint_search_algo_with_size (-1));
    LONGS_EQUAL(-1, irc_server_fingerprint_search_algo_with_size (1024));

    LONGS_EQUAL(IRC_FINGERPRINT_ALGO_SHA1,
                irc_server_fingerprint_search_algo_with_size (160));
    LONGS_EQUAL(IRC_FINGERPRINT_ALGO_SHA256,
                irc_server_fingerprint_search_algo_with_size (256));
    LONGS_EQUAL(IRC_FINGERPRINT_ALGO_SHA512,
                irc_server_fingerprint_search_algo_with_size (512));
}

/*
 * Test functions:
 *   irc_server_eval_fingerprint
 */

TEST(IrcServer, EvalFingerprint)
{
    struct t_irc_server *server;
    char *str;

    server = irc_server_alloc ("server1");
    CHECK(server);

    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (NULL));

    WEE_TEST_STR("", irc_server_eval_fingerprint (server));

    /* invalid: evaluated to empty string */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "${empty_value}", 1);
    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (server));

    /* invalid fingerprint value */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "invalid", 1);
    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (server));

    /* invalid fingerprint value (same length as SHA-1) */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "zzzz0aeb5ebce80ad5c201ebc358d616904czzzz", 1);
    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (server));

    /* valid SHA-1 fingerprint */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "340b0aeb5ebce80ad5c201ebc358d616904ca84e", 1);
    WEE_TEST_STR("340b0aeb5ebce80ad5c201ebc358d616904ca84e",
                 irc_server_eval_fingerprint (server));

    /* valid SHA-256 fingerprint */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9", 1);
    WEE_TEST_STR("6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9",
                 irc_server_eval_fingerprint (server));

    /* valid SHA-256 fingerprint */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
        "738c7bb821afe25b6be60386883bd8edb3e972bee442f7d75c01aa65155b5887"
        "c3512362e1008eb71cdd343449440b0ea0559b1e11743009ddf62ab1d3618ace", 1);
    WEE_TEST_STR(
        "738c7bb821afe25b6be60386883bd8edb3e972bee442f7d75c01aa65155b5887"
        "c3512362e1008eb71cdd343449440b0ea0559b1e11743009ddf62ab1d3618ace",
        irc_server_eval_fingerprint (server));

    /* valid SHA-1 + SHA-256 fingerprints */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
        "340b0aeb5ebce80ad5c201ebc358d616904ca84e,"
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9", 1);
    WEE_TEST_STR(
        "340b0aeb5ebce80ad5c201ebc358d616904ca84e,"
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9",
        irc_server_eval_fingerprint (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_sasl_get_creds
 */

TEST(IrcServer, SaslGetCreds)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_sasl_enabled
 */

TEST(IrcServer, SaslEnabled)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_cap_list_has_sasl
 */

TEST(IrcServer, CapListHasSasl)
{
    LONGS_EQUAL(0, irc_server_cap_list_has_sasl (NULL));
    LONGS_EQUAL(0, irc_server_cap_list_has_sasl (""));
    LONGS_EQUAL(0, irc_server_cap_list_has_sasl ("multi-prefix"));
    LONGS_EQUAL(0, irc_server_cap_list_has_sasl ("-sasl"));
    LONGS_EQUAL(0, irc_server_cap_list_has_sasl ("sasl2 sasl=plain"));
    LONGS_EQUAL(0, irc_server_cap_list_has_sasl ("multi-prefix,sasl"));
    LONGS_EQUAL(1, irc_server_cap_list_has_sasl ("sasl"));
    LONGS_EQUAL(1, irc_server_cap_list_has_sasl ("  sasl  "));
    LONGS_EQUAL(1, irc_server_cap_list_has_sasl ("multi-prefix sasl"));
    LONGS_EQUAL(1, irc_server_cap_list_has_sasl ("sasl -away-notify"));
}

/*
 * Test functions:
 *   irc_server_get_name_without_port
 */

TEST(IrcServer, GetNameWithoutPort)
{
    char *str;

    STRCMP_EQUAL(NULL, irc_server_get_name_without_port (NULL));

    WEE_TEST_STR("", irc_server_get_name_without_port (""));
    WEE_TEST_STR("example.com", irc_server_get_name_without_port ("example.com"));
    WEE_TEST_STR("example.com", irc_server_get_name_without_port ("example.com/6697"));
}

/*
 * Test functions:
 *   irc_server_get_short_description
 *   irc_server_set_addresses
 */

TEST(IrcServer, SetAddresses)
{
    struct t_irc_server *server;
    char *str;

    STRCMP_EQUAL(NULL, irc_server_get_short_description (NULL));

    server = irc_server_alloc ("server1");

    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS], "off", 1);

    LONGS_EQUAL(0, irc_server_set_addresses (NULL, NULL, 0));
    LONGS_EQUAL(0, irc_server_set_addresses (NULL, "irc.example.org", 0));

    LONGS_EQUAL(1, irc_server_set_addresses (server, "fake:irc.fake.org", 0));
    LONGS_EQUAL(1, server->fake_server);
    STRCMP_EQUAL("irc.fake.org", server->addresses_eval);
    LONGS_EQUAL(1, server->addresses_count);
    STRCMP_EQUAL("irc.fake.org", server->addresses_array[0]);
    LONGS_EQUAL(6667, server->ports_array[0]);
    LONGS_EQUAL(0, server->retry_array[0]);

    WEE_TEST_STR("irc.fake.org/6667 (fake, TLS: disabled)",
                 irc_server_get_short_description (server));

    LONGS_EQUAL(1, irc_server_set_addresses (server, "irc.example.org", 0));
    LONGS_EQUAL(0, server->fake_server);
    STRCMP_EQUAL("irc.example.org", server->addresses_eval);
    LONGS_EQUAL(1, server->addresses_count);
    STRCMP_EQUAL("irc.example.org", server->addresses_array[0]);
    LONGS_EQUAL(6667, server->ports_array[0]);
    LONGS_EQUAL(0, server->retry_array[0]);

    WEE_TEST_STR("irc.example.org/6667 (TLS: disabled)",
                 irc_server_get_short_description (server));

    LONGS_EQUAL(1,
                irc_server_set_addresses (
                    server, "irc.example.org,irc2.example.org/6666", 0));
    LONGS_EQUAL(0, server->fake_server);
    STRCMP_EQUAL("irc.example.org,irc2.example.org/6666", server->addresses_eval);
    LONGS_EQUAL(2, server->addresses_count);
    STRCMP_EQUAL("irc.example.org", server->addresses_array[0]);
    STRCMP_EQUAL("irc2.example.org", server->addresses_array[1]);
    LONGS_EQUAL(6667, server->ports_array[0]);
    LONGS_EQUAL(6666, server->ports_array[1]);
    LONGS_EQUAL(0, server->retry_array[0]);
    LONGS_EQUAL(0, server->retry_array[1]);

    WEE_TEST_STR("irc.example.org/6667, irc2.example.org/6666 (TLS: disabled)",
                 irc_server_get_short_description (server));

    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS], "on", 1);

    LONGS_EQUAL(1,
                irc_server_set_addresses (
                    server, "irc.example.org,irc2.example.org/7000", 1));
    LONGS_EQUAL(0, server->fake_server);
    STRCMP_EQUAL("irc.example.org,irc2.example.org/7000", server->addresses_eval);
    LONGS_EQUAL(2, server->addresses_count);
    STRCMP_EQUAL("irc.example.org", server->addresses_array[0]);
    STRCMP_EQUAL("irc2.example.org", server->addresses_array[1]);
    LONGS_EQUAL(6697, server->ports_array[0]);
    LONGS_EQUAL(7000, server->ports_array[1]);
    LONGS_EQUAL(0, server->retry_array[0]);
    LONGS_EQUAL(0, server->retry_array[1]);

    WEE_TEST_STR("irc.example.org/6697, irc2.example.org/7000 (TLS: enabled)",
                 irc_server_get_short_description (server));

    LONGS_EQUAL(0,
                irc_server_set_addresses (
                    server, "irc.example.org,irc2.example.org/7000", 1));
    LONGS_EQUAL(0, server->fake_server);
    STRCMP_EQUAL("irc.example.org,irc2.example.org/7000", server->addresses_eval);
    LONGS_EQUAL(2, server->addresses_count);
    STRCMP_EQUAL("irc.example.org", server->addresses_array[0]);
    STRCMP_EQUAL("irc2.example.org", server->addresses_array[1]);
    LONGS_EQUAL(6697, server->ports_array[0]);
    LONGS_EQUAL(7000, server->ports_array[1]);
    LONGS_EQUAL(0, server->retry_array[0]);
    LONGS_EQUAL(0, server->retry_array[1]);

    WEE_TEST_STR("irc.example.org/6697, irc2.example.org/7000 (TLS: enabled)",
                 irc_server_get_short_description (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_set_index_current_address
 */

TEST(IrcServer, SetIndexCurrentAddress)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_set_nicks
 */

TEST(IrcServer, SetNicks)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_set_nick
 */

TEST(IrcServer, SetNick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_set_host
 */

TEST(IrcServer, SetHost)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_nick_index
 */

TEST(IrcServer, GetNickIndex)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_alternate_nick
 */

TEST(IrcServer, GetAlternateNick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_isupport_value
 */

TEST(IrcServer, GetIsupportValue)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("test_clienttagdeny");
    CHECK(server);

    if (server->isupport)
        free (server->isupport);
    server->isupport = strdup ("");

    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, NULL));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, ""));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "TEST"));

    if (server->isupport)
        free (server->isupport);
    server->isupport = strdup ("AWAYLEN=307 BOT=B CASEMAPPING=ascii "
                               "CHANLIMIT=#:10 EMPTY= INVEX KICKLEN=307 WHOX");

    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, NULL));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, ""));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "xxx"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "AWAYLE"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "WHO"));

    STRCMP_EQUAL("307", irc_server_get_isupport_value (server, "AWAYLEN"));
    STRCMP_EQUAL("B", irc_server_get_isupport_value (server, "BOT"));
    STRCMP_EQUAL("ascii", irc_server_get_isupport_value (server, "CASEMAPPING"));
    STRCMP_EQUAL("#:10", irc_server_get_isupport_value (server, "CHANLIMIT"));
    STRCMP_EQUAL("", irc_server_get_isupport_value (server, "EMPTY"));
    STRCMP_EQUAL("", irc_server_get_isupport_value (server, "INVEX"));
    STRCMP_EQUAL("307", irc_server_get_isupport_value (server, "KICKLEN"));
    STRCMP_EQUAL("", irc_server_get_isupport_value (server, "WHOX"));

    if (server->isupport)
        free (server->isupport);
    server->isupport = strdup ("TEST SECOND");

    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "T"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "TES"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "EST"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "TESTT"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "SEC"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "COND"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "SECONDD"));

    STRCMP_EQUAL("", irc_server_get_isupport_value (server, "TEST"));
    STRCMP_EQUAL("", irc_server_get_isupport_value (server, "SECOND"));

    if (server->isupport)
        free (server->isupport);
    server->isupport = strdup ("TEST=abc");

    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "T"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "TES"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "EST"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "TESTT"));

    STRCMP_EQUAL("abc", irc_server_get_isupport_value (server, "TEST"));

    if (server->isupport)
        free (server->isupport);
    server->isupport = strdup ("  TEST=abc  ");

    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "T"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "TES"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "EST"));
    STRCMP_EQUAL(NULL, irc_server_get_isupport_value (server, "TESTT"));

    STRCMP_EQUAL("abc", irc_server_get_isupport_value (server, "TEST"));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_set_prefix_modes_chars
 */

TEST(IrcServer, SetPrefixModesChars)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;
    struct t_irc_nick *nick;
    char modes[IRC_SERVER_PREFIX_MAX_MODES * 2 + 1];
    char chars[IRC_SERVER_PREFIX_MAX_MODES * 2 + 1];
    char prefix[IRC_SERVER_PREFIX_MAX_MODES * 4 + 8];

    irc_server_set_prefix_modes_chars (NULL, NULL);
    irc_server_set_prefix_modes_chars (NULL, "(ov)@+");

    run_cmd_quiet ("/mute /server add test_prefix fake:127.0.0.1");
    run_cmd_quiet ("/connect test_prefix");

    server = irc_server_search ("test_prefix");
    CHECK(server);

    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);

    nick = irc_nick_new (server, channel, "bob", "user@host", "@", 0, NULL, NULL);
    CHECK(nick);

    STRCMP_EQUAL(NULL, server->prefix_modes);
    STRCMP_EQUAL(NULL, server->prefix_chars);
    STRCMP_EQUAL("@ ", nick->prefixes);

    /* reset with default values already set: no change */
    irc_server_set_prefix_modes_chars (server, NULL);
    STRCMP_EQUAL(NULL, server->prefix_modes);
    STRCMP_EQUAL(NULL, server->prefix_chars);
    STRCMP_EQUAL("@ ", nick->prefixes);

    /* more prefix chars: nick prefixes are extended */
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    STRCMP_EQUAL("qaohv", server->prefix_modes);
    STRCMP_EQUAL("~&@%+", server->prefix_chars);
    STRCMP_EQUAL("@    ", nick->prefixes);

    /* less prefix chars: nick prefixes are truncated */
    irc_server_set_prefix_modes_chars (server, "(ov)@+");
    STRCMP_EQUAL("ov", server->prefix_modes);
    STRCMP_EQUAL("@+", server->prefix_chars);
    STRCMP_EQUAL("@ ", nick->prefixes);

    /* missing prefix chars are replaced by spaces */
    irc_server_set_prefix_modes_chars (server, "(ohv)@");
    STRCMP_EQUAL("ohv", server->prefix_modes);
    STRCMP_EQUAL("@  ", server->prefix_chars);
    STRCMP_EQUAL("@  ", nick->prefixes);

    /* too many prefix modes: extra modes and chars are ignored */
    memset (modes, 'a', sizeof (modes) - 1);
    modes[sizeof (modes) - 1] = '\0';
    memset (chars, '!', sizeof (chars) - 1);
    chars[sizeof (chars) - 1] = '\0';
    snprintf (prefix, sizeof (prefix), "(%s)%s", modes, chars);
    irc_server_set_prefix_modes_chars (server, prefix);
    LONGS_EQUAL(IRC_SERVER_PREFIX_MAX_MODES, strlen (server->prefix_modes));
    LONGS_EQUAL(IRC_SERVER_PREFIX_MAX_MODES, strlen (server->prefix_chars));
    LONGS_EQUAL(IRC_SERVER_PREFIX_MAX_MODES, strlen (nick->prefixes));
    LONGS_EQUAL(IRC_SERVER_PREFIX_MAX_MODES,
                strspn (server->prefix_modes, "a"));
    LONGS_EQUAL(IRC_SERVER_PREFIX_MAX_MODES,
                strspn (server->prefix_chars, "!"));
    CHECK(nick->prefixes[0] == '@');

    /* no prefix at all */
    irc_server_set_prefix_modes_chars (server, "()");
    STRCMP_EQUAL("", server->prefix_modes);
    STRCMP_EQUAL("", server->prefix_chars);
    STRCMP_EQUAL("", nick->prefixes);

    /* reset: default values are used, nick prefixes are extended */
    irc_server_set_prefix_modes_chars (server, NULL);
    STRCMP_EQUAL(NULL, server->prefix_modes);
    STRCMP_EQUAL(NULL, server->prefix_chars);
    STRCMP_EQUAL("  ", nick->prefixes);

    irc_nick_free (server, channel, nick);
    if (channel->buffer)
        gui_buffer_close (channel->buffer);

    run_cmd_quiet ("/mute /disconnect test_prefix");
    run_cmd_quiet ("/mute /server del test_prefix");
}

/*
 * Test functions:
 *   irc_server_set_clienttagdeny
 */

TEST(IrcServer, SetClienttagdeny)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("test_clienttagdeny");
    CHECK(server);

    STRCMP_EQUAL(NULL, server->clienttagdeny);
    LONGS_EQUAL(0, server->clienttagdeny_count);
    POINTERS_EQUAL(NULL, server->clienttagdeny_array);
    LONGS_EQUAL(1, server->typing_allowed);

    irc_server_set_clienttagdeny (server, "*");
    irc_server_set_clienttagdeny (server, NULL);
    STRCMP_EQUAL(NULL, server->clienttagdeny);
    LONGS_EQUAL(0, server->clienttagdeny_count);
    POINTERS_EQUAL(NULL, server->clienttagdeny_array);
    LONGS_EQUAL(1, server->typing_allowed);

    irc_server_set_clienttagdeny (server, "*");
    irc_server_set_clienttagdeny (server, "");
    STRCMP_EQUAL(NULL, server->clienttagdeny);
    LONGS_EQUAL(0, server->clienttagdeny_count);
    POINTERS_EQUAL(NULL, server->clienttagdeny_array);
    LONGS_EQUAL(1, server->typing_allowed);

    irc_server_set_clienttagdeny (server, "*");
    STRCMP_EQUAL("*", server->clienttagdeny);
    LONGS_EQUAL(1, server->clienttagdeny_count);
    STRCMP_EQUAL("*", server->clienttagdeny_array[0]);
    STRCMP_EQUAL(NULL, server->clienttagdeny_array[1]);
    LONGS_EQUAL(0, server->typing_allowed);

    irc_server_set_clienttagdeny (server, "*,-foo");
    STRCMP_EQUAL("*,-foo", server->clienttagdeny);
    LONGS_EQUAL(2, server->clienttagdeny_count);
    STRCMP_EQUAL("*", server->clienttagdeny_array[0]);
    STRCMP_EQUAL("!foo", server->clienttagdeny_array[1]);
    STRCMP_EQUAL(NULL, server->clienttagdeny_array[2]);
    LONGS_EQUAL(0, server->typing_allowed);

    irc_server_set_clienttagdeny (server, "*,-foo,-example/bar");
    STRCMP_EQUAL("*,-foo,-example/bar", server->clienttagdeny);
    LONGS_EQUAL(3, server->clienttagdeny_count);
    STRCMP_EQUAL("*", server->clienttagdeny_array[0]);
    STRCMP_EQUAL("!foo", server->clienttagdeny_array[1]);
    STRCMP_EQUAL("!example/bar", server->clienttagdeny_array[2]);
    STRCMP_EQUAL(NULL, server->clienttagdeny_array[3]);
    LONGS_EQUAL(0, server->typing_allowed);

    irc_server_set_clienttagdeny (server, "*,-foo,-example/bar,-typing");
    STRCMP_EQUAL("*,-foo,-example/bar,-typing", server->clienttagdeny);
    LONGS_EQUAL(4, server->clienttagdeny_count);
    STRCMP_EQUAL("*", server->clienttagdeny_array[0]);
    STRCMP_EQUAL("!foo", server->clienttagdeny_array[1]);
    STRCMP_EQUAL("!example/bar", server->clienttagdeny_array[2]);
    STRCMP_EQUAL("!typing", server->clienttagdeny_array[3]);
    STRCMP_EQUAL(NULL, server->clienttagdeny_array[4]);
    LONGS_EQUAL(1, server->typing_allowed);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_set_lag
 */

TEST(IrcServer, SetLag)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_prefix_modes
 */

TEST(IrcServer, GetPrefixModes)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_prefix_chars
 */

TEST(IrcServer, GetPrefixChars)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_prefix_mode_index
 */

TEST(IrcServer, GetPrefixModeIndex)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_prefix_char_index
 */

TEST(IrcServer, GetPrefixCharIndex)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_prefix_mode_for_char
 */

TEST(IrcServer, GetPrefixModeForChar)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_prefix_char_for_mode
 */

TEST(IrcServer, GetPrefixCharForMode)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_chanmodes
 */

TEST(IrcServer, GetChanmodes)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_prefix_char_statusmsg
 */

TEST(IrcServer, PrefixCharStatusmsg)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_max_modes
 */

TEST(IrcServer, GetMaxModes)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_default_msg
 */

TEST(IrcServer, GetDefaultMsg)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_has_channels
 */

TEST(IrcServer, HasChannels)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_alloc
 */

TEST(IrcServer, Alloc)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_option_set_no_eval
 */

TEST(IrcServer, OptionSetNoEval)
{
    struct t_irc_server *server;
    char *str;

    server = irc_server_alloc ("my_ircd");
    CHECK(server);

    irc_server_option_set_no_eval (NULL, "test");
    irc_server_option_set_no_eval (
        server->options[IRC_SERVER_OPTION_PASSWORD], NULL);
    POINTERS_EQUAL(NULL,
                   CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));

    irc_server_option_set_no_eval (
        server->options[IRC_SERVER_OPTION_PASSWORD], "secret");
    STRCMP_EQUAL("secret",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));

    irc_server_option_set_no_eval (
        server->options[IRC_SERVER_OPTION_PASSWORD], "a${info:version}b${x}");
    STRCMP_EQUAL("a\\${info:version}b\\${x}",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    str = irc_server_eval_expression (
        server,
        CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL("a${info:version}b${x}", str);
    free (str);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_alloc_with_url
 */

TEST(IrcServer, AllocWithUrl)
{
    struct t_irc_server *server;

    POINTERS_EQUAL(NULL, irc_server_alloc_with_url (NULL));
    POINTERS_EQUAL(NULL, irc_server_alloc_with_url (""));
    POINTERS_EQUAL(NULL, irc_server_alloc_with_url ("test"));
    POINTERS_EQUAL(NULL, irc_server_alloc_with_url ("test://irc.example.org"));

    /* address */
    server = irc_server_alloc_with_url ("irc://irc.example.org");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/6667",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address/port */
    server = irc_server_alloc_with_url ("irc://irc.example.org:7000");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/7000",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address/port, IPv6 */
    server = irc_server_alloc_with_url ("irc6://irc.example.org:7000");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/7000",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(1, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address, TLS */
    server = irc_server_alloc_with_url ("ircs://irc.example.org");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/6697",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(1, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address, IPv6, TLS */
    server = irc_server_alloc_with_url ("irc6s://irc.example.org");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/6697",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(1, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(1, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address/port, TLS */
    server = irc_server_alloc_with_url ("ircs://irc.example.org:7000");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/7000",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(1, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address, nick */
    server = irc_server_alloc_with_url ("irc://alice@irc.example.org");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/6667",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL("alice,alice2,alice3,alice4,alice5",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address, nick, password */
    server = irc_server_alloc_with_url ("irc://alice:secret@irc.example.org");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/6667",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL("secret",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL("alice,alice2,alice3,alice4,alice5",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL(NULL, CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* address, nick, password, channels */
    server = irc_server_alloc_with_url (
        "irc://alice:secret@irc.example.org/#test1,#test2");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/6667",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_IPV6]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    STRCMP_EQUAL("secret",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL("alice,alice2,alice3,alice4,alice5",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL("#test1,#test2",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);

    /* "${" is escaped in options (they must not be evaluated) */
    server = irc_server_alloc_with_url (
        "irc://${n}:${p}@irc.example.org:${x}/#${info:version},#a${b}");
    CHECK(server);
    STRCMP_EQUAL(server->name, "irc.example.org");
    STRCMP_EQUAL("irc.example.org/\\${x}",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_ADDRESSES]));
    STRCMP_EQUAL("\\${p}",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_PASSWORD]));
    STRCMP_EQUAL("\\${n},\\${n}2,\\${n}3,\\${n}4,\\${n}5",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));
    STRCMP_EQUAL("#\\${info:version},#a\\${b}",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    irc_server_free (server);
}


/*
 * Test functions:
 *   irc_server_apply_command_line_options
 */

TEST(IrcServer, ApplyCommandLineOptions)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_add
 */

TEST(IrcServer, OutqueueAdd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_free
 */

TEST(IrcServer, OutqueueFree)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_free_all
 */

TEST(IrcServer, OutqueueFreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_free_tls_cert
 */

TEST(IrcServer, FreeTlsCert)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* no certificate */
    irc_server_free_tls_cert (server);
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* certificate and key */
    LONGS_EQUAL(GNUTLS_E_SUCCESS, gnutls_x509_crt_init (&server->tls_cert));
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_x509_privkey_init (&server->tls_cert_key));
    irc_server_free_tls_cert (server);
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_free_data
 */

TEST(IrcServer, FreeData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_free
 *   irc_raw_message_free_server
 */

TEST(IrcServer, Free)
{
    struct t_irc_server *server1, *server2;
    struct t_irc_raw_message *ptr_raw_message, *raw_msg1, *raw_msg2;
    int count;

    irc_server_free (NULL);

    server1 = irc_server_alloc ("server1");
    CHECK(server1);
    server2 = irc_server_alloc ("server2");
    CHECK(server2);

    /* raw messages of the server are freed with the server */
    count = irc_raw_messages_count;
    raw_msg1 = irc_raw_message_add_to_list (time (NULL), 0, server1,
                                            IRC_RAW_FLAG_RECV, "PING :a");
    CHECK(raw_msg1);
    raw_msg2 = irc_raw_message_add_to_list (time (NULL), 0, server2,
                                            IRC_RAW_FLAG_RECV, "PING :b");
    CHECK(raw_msg2);
    CHECK(irc_raw_message_add_to_list (time (NULL), 0, server1,
                                       IRC_RAW_FLAG_SEND, "PONG :a"));
    LONGS_EQUAL(count + 3, irc_raw_messages_count);

    irc_raw_message_free_server (NULL);
    LONGS_EQUAL(count + 3, irc_raw_messages_count);

    irc_server_free (server1);
    LONGS_EQUAL(count + 1, irc_raw_messages_count);
    for (ptr_raw_message = irc_raw_messages; ptr_raw_message;
         ptr_raw_message = ptr_raw_message->next_message)
    {
        CHECK(ptr_raw_message->server != server1);
    }
    POINTERS_EQUAL(raw_msg2, last_irc_raw_message);
    POINTERS_EQUAL(server2, last_irc_raw_message->server);

    irc_server_free (server2);
    LONGS_EQUAL(count, irc_raw_messages_count);
}

/*
 * Test functions:
 *   irc_server_free_all
 */

TEST(IrcServer, FreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_copy
 */

TEST(IrcServer, Copy)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_rename
 */

TEST(IrcServer, Rename)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_reorder
 */

TEST(IrcServer, Reorder)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_send_signal
 */

TEST(IrcServer, SendSignal)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_send
 */

TEST(IrcServer, Send)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_set_send_default_tags
 */

TEST(IrcServer, SetSendDefaultTags)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_tags_to_send
 */

TEST(IrcServer, GetTagsToSend)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_all_empty
 */

TEST(IrcServer, OutqueueAllEmpty)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_timer_cb
 */

TEST(IrcServer, OutqueueTimerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_timer_remove
 */

TEST(IrcServer, OutqueueTimerRemove)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_timer_add
 */

TEST(IrcServer, OutqueueTimerAdd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_send_one_msg
 */

TEST(IrcServer, OutqueueSendOneMsg)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_outqueue_send
 */

TEST(IrcServer, OutqueueSend)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_send_one_msg
 */

TEST(IrcServer, SendOneMsg)
{
    struct t_irc_server *server;
    struct t_hook *hook;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;

    /* multiple lines: one message queued per line, "\r" is removed */
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                             "PING :a\rb\r\nPING :c", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[1]);
    STRCMP_EQUAL("PING :ab\r\n", server->outqueue[1]->message_after_mod);
    CHECK(server->outqueue[1]->next_outqueue);
    STRCMP_EQUAL("PING :c\r\n",
                 server->outqueue[1]->next_outqueue->message_after_mod);
    irc_server_outqueue_free_all (server, 1);

    /* "\r" added by a modifier: removed */
    hook = hook_modifier (NULL, "irc_out_PING",
                          &test_irc_server_modifier_cr_cb, NULL, NULL);
    CHECK(hook);
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                             "PING :x", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[1]);
    STRCMP_EQUAL("PING :xQUIT\r\n", server->outqueue[1]->message_after_mod);
    irc_server_outqueue_free_all (server, 1);
    unhook (hook);

    irc_server_free (server);
}

/*
 * Signal callback: send messages in out queues of the server.
 */

int
test_irc_server_signal_send_cb (const void *pointer, void *data,
                                const char *signal, const char *type_data,
                                void *signal_data)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    irc_server_outqueue_send ((struct t_irc_server *)pointer);

    return WEECHAT_RC_OK;
}

/*
 * Signal callback: remove all redirects of the server.
 */

int
test_irc_server_signal_free_redirects_cb (const void *pointer, void *data,
                                          const char *signal,
                                          const char *type_data,
                                          void *signal_data)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    irc_redirect_free_all ((struct t_irc_server *)pointer);

    return WEECHAT_RC_OK;
}

/*
 * Signal callback: send a message to the server.
 */

int
test_irc_server_signal_sendf_cb (const void *pointer, void *data,
                                 const char *signal, const char *type_data,
                                 void *signal_data)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    irc_server_sendf ((struct t_irc_server *)pointer,
                      IRC_SERVER_SEND_OUTQ_PRIO_HIGH, NULL,
                      "PRIVMSG #log :callback");

    return WEECHAT_RC_OK;
}

/*
 * Signal callback: disconnect from the server.
 */

int
test_irc_server_signal_disconnect_cb (const void *pointer, void *data,
                                      const char *signal,
                                      const char *type_data,
                                      void *signal_data)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    irc_server_disconnect ((struct t_irc_server *)pointer, 0, 0);

    return WEECHAT_RC_OK;
}

/*
 * Send a message with 3 lines to a server connected to a local socket, with a
 * callback called when a message PRIVMSG is sent, and return the data received
 * by the server in "received".
 */

void
test_irc_server_send_lines (const char *anti_flood, int multiline,
                            t_hook_callback_signal *callback,
                            char *received, int size)
{
    struct t_irc_server *server;
    struct t_hook *hook;
    int sock[2], num_read;

    received[0] = '\0';

    server = irc_server_alloc ("server1");
    CHECK(server);
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
    server->sock = sock[0];
    server->is_connected = 1;
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            anti_flood, 1);
    if (multiline)
    {
        hashtable_set (server->cap_list, "batch", NULL);
        hashtable_set (server->cap_list, "message-tags", NULL);
        hashtable_set (server->cap_list, "draft/multiline", NULL);
    }

    hook = hook_signal (NULL, "server1,irc_out_PRIVMSG", callback, server,
                        NULL);
    CHECK(hook);
    irc_server_sendf (server,
                      IRC_SERVER_SEND_OUTQ_PRIO_HIGH | IRC_SERVER_SEND_MULTILINE,
                      NULL, "PRIVMSG #chan :line1\nline2\nline3");
    unhook (hook);

    num_read = recv (sock[1], received, size - 1, MSG_DONTWAIT);
    received[(num_read > 0) ? num_read : 0] = '\0';
    close (sock[1]);

    if (server->sock >= 0)
    {
        close (server->sock);
        server->sock = -1;
    }
    else
    {
        /* disconnected by the callback: no timer, nothing in queues */
        POINTERS_EQUAL(NULL, server->hook_timer_anti_flood);
        LONGS_EQUAL(1, irc_server_outqueue_all_empty (server));
    }
    server->is_connected = 0;
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_send_one_msg (messages sent by a callback)
 *   irc_server_outqueue_send_first_msg (messages sent by a callback)
 */

TEST(IrcServer, OutqueueSendOrder)
{
    char received[4096], *pos_start, *pos_line1, *pos_line2, *pos_line3;
    char *pos_end, *pos_callback;

    /* anti-flood disabled: the message of the callback is sent last */
    test_irc_server_send_lines ("0", 0, &test_irc_server_signal_sendf_cb,
                                received, sizeof (received));
    STRCMP_EQUAL("PRIVMSG #chan :line1\r\n"
                 "PRIVMSG #chan :line2\r\n"
                 "PRIVMSG #chan :line3\r\n"
                 "PRIVMSG #log :callback\r\n",
                 received);

    /* anti-flood enabled: first messages are sent in the right order */
    test_irc_server_send_lines ("2000", 0, &test_irc_server_signal_sendf_cb,
                                received, sizeof (received));
    STRCMP_EQUAL("PRIVMSG #chan :line1\r\n"
                 "PRIVMSG #chan :line2\r\n",
                 received);

    /* multiline message: the batch is opened, then lines, then closed */
    test_irc_server_send_lines ("0", 1, &test_irc_server_signal_sendf_cb,
                                received, sizeof (received));
    pos_start = strstr (received, "BATCH +");
    pos_line1 = strstr (received, "line1");
    pos_line2 = strstr (received, "line2");
    pos_line3 = strstr (received, "line3");
    pos_end = strstr (received, "BATCH -");
    pos_callback = strstr (received, "PRIVMSG #log :callback");
    POINTERS_EQUAL(received, pos_start);
    CHECK(pos_line1 > pos_start);
    CHECK(pos_line2 > pos_line1);
    CHECK(pos_line3 > pos_line2);
    CHECK(pos_end > pos_line3);
    CHECK(pos_callback > pos_end);

    /* callback disconnects from the server: only first message is sent */
    test_irc_server_send_lines ("2000", 0,
                                &test_irc_server_signal_disconnect_cb,
                                received, sizeof (received));
    STRCMP_EQUAL("PRIVMSG #chan :line1\r\n", received);
}

/*
 * Modifier callback: disconnect from the server.
 */

char *
test_irc_server_modifier_disconnect_cb (const void *pointer, void *data,
                                        const char *modifier,
                                        const char *modifier_data,
                                        const char *string)
{
    struct t_irc_server *server;

    /* make C++ compiler happy */
    (void) data;
    (void) modifier;
    (void) modifier_data;
    (void) string;

    server = (struct t_irc_server *)pointer;

    /* disconnect only once (on first message) */
    if (irc_server_can_send (server))
        irc_server_disconnect (server, 0, 0);

    return NULL;
}

/*
 * Test functions:
 *   irc_server_send_one_msg (disconnection by a callback)
 *   irc_server_sendf (list returned after disconnection by a callback)
 *
 * Messages must not stay in the queue, they would be sent on the next
 * connection, and they must not be returned, they would be displayed.
 */

TEST(IrcServer, DisconnectInModifier)
{
    struct t_irc_server *server;
    struct t_hook *hook;
    struct t_arraylist *list_messages;
    int i, j, sock[2];

    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "2000", 1);

    for (i = 0; i < 2; i++)
    {
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
        server->sock = sock[0];
        server->is_connected = 1;
        if (i == 1)
        {
            /* multiline message */
            hashtable_set (server->cap_list, "batch", NULL);
            hashtable_set (server->cap_list, "message-tags", NULL);
            hashtable_set (server->cap_list, "draft/multiline", NULL);
        }

        hook = hook_modifier (NULL, "irc_out_privmsg",
                              &test_irc_server_modifier_disconnect_cb,
                              server, NULL);
        CHECK(hook);
        list_messages = irc_server_sendf (
            server,
            IRC_SERVER_SEND_OUTQ_PRIO_HIGH
            | IRC_SERVER_SEND_RETURN_LIST
            | IRC_SERVER_SEND_MULTILINE,
            NULL, "PRIVMSG #chan :line1\nline2\nline3");
        unhook (hook);
        close (sock[1]);

        /* messages are not sent: there is nothing to display */
        CHECK(list_messages);
        LONGS_EQUAL(0, arraylist_size (list_messages));
        arraylist_free (list_messages);

        LONGS_EQUAL(-1, server->sock);
        for (j = 0; j < IRC_SERVER_NUM_OUTQUEUES_PRIO; j++)
        {
            POINTERS_EQUAL(NULL, server->outqueue[j]);
        }
        POINTERS_EQUAL(NULL, server->hook_timer_anti_flood);
    }

    irc_server_free (server);
}

int test_irc_server_signal_count = 0;

char test_irc_server_signal[256];

char test_irc_server_signal_commands[1024];

char test_irc_server_signal_data[1024];

/*
 * Callback for IRC signals: store the last signal and its data, and the
 * list of commands (the part after the last "_" in signal name).
 */

int
test_irc_server_signal_cb (const void *pointer, void *data,
                           const char *signal, const char *type_data,
                           void *signal_data)
{
    const char *pos;

    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) type_data;

    test_irc_server_signal_count++;
    snprintf (test_irc_server_signal, sizeof (test_irc_server_signal),
              "%s", signal);
    snprintf (test_irc_server_signal_data,
              sizeof (test_irc_server_signal_data),
              "%s", (signal_data) ? (const char *)signal_data : "");
    pos = strrchr (signal, '_');
    if (test_irc_server_signal_commands[0])
    {
        strncat (test_irc_server_signal_commands, ",",
                 sizeof (test_irc_server_signal_commands)
                 - strlen (test_irc_server_signal_commands) - 1);
    }
    strncat (test_irc_server_signal_commands, (pos) ? pos + 1 : signal,
             sizeof (test_irc_server_signal_commands)
             - strlen (test_irc_server_signal_commands) - 1);

    return WEECHAT_RC_OK;
}

/*
 * Reset data of signals received.
 */

void
test_irc_server_signal_reset ()
{
    test_irc_server_signal_count = 0;
    test_irc_server_signal[0] = '\0';
    test_irc_server_signal_data[0] = '\0';
    test_irc_server_signal_commands[0] = '\0';
}

/*
 * Test functions:
 *   irc_server_can_send
 *   irc_server_sendf (disconnection by a callback)
 *   irc_server_login (disconnection by a callback)
 *   irc_server_timer_cb (disconnection by a callback)
 *   irc_protocol_cb_cap (disconnection by a callback)
 */

TEST(IrcServer, DisconnectInCallback)
{
    struct t_irc_server *server;
    struct t_hook *hook, *hook_count;
    int i, sock[2], num_read;
    char received[4096];

    LONGS_EQUAL(0, irc_server_can_send (NULL));

    server = irc_server_alloc ("server1");
    CHECK(server);
    LONGS_EQUAL(0, irc_server_can_send (server));
    server->fake_server = 1;
    LONGS_EQUAL(1, irc_server_can_send (server));
    server->fake_server = 0;
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);

    hook_count = hook_signal (NULL, "server1,irc_out_*",
                              &test_irc_server_signal_cb, NULL, NULL);
    CHECK(hook_count);
    hook = hook_signal (NULL, "server1,irc_out_*",
                        &test_irc_server_signal_disconnect_cb, server, NULL);
    CHECK(hook);

    for (i = 0; i < 5; i++)
    {
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
        server->sock = sock[0];
        LONGS_EQUAL(1, irc_server_can_send (server));
        server->is_connected = (i < 2) ? 1 : 0;
        test_irc_server_signal_reset ();
        switch (i)
        {
            case 0:  /* second message is ignored */
                irc_server_sendf (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH, NULL,
                                  "TEST 1");
                POINTERS_EQUAL(
                    NULL,
                    irc_server_sendf (server,
                                      IRC_SERVER_SEND_OUTQ_PRIO_HIGH
                                      | IRC_SERVER_SEND_RETURN_LIST,
                                      NULL, "TEST 2"));
                break;
            case 1:  /* lag check */
                server->lag_next_check = 0;
                irc_server_timer_cb (NULL, NULL, 0);
                LONGS_EQUAL(0, server->lag_check_time.tv_sec);
                break;
            case 2:  /* login without password */
                irc_server_login (server);
                break;
            case 3:  /* login with password */
                config_file_option_set (
                    server->options[IRC_SERVER_OPTION_PASSWORD], "secret", 1);
                irc_server_login (server);
                POINTERS_EQUAL(NULL, server->nick);
                break;
            case 4:  /* SASL authentication */
                config_file_option_set (
                    server->options[IRC_SERVER_OPTION_SASL_MECHANISM],
                    "scram-sha-256", 1);
                server->cap_req_sasl = IRC_SERVER_CAP_REQ_SASL_PENDING;
                record_start ();
                irc_protocol_recv_command (server, ":server CAP * ACK :sasl",
                                           "CAP", NULL, 0);
                record_stop ();
                LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE,
                            server->sasl_scram_status);
                break;
        }
        num_read = recv (sock[1], received, sizeof (received) - 1,
                         MSG_DONTWAIT);
        received[(num_read > 0) ? num_read : 0] = '\0';
        close (sock[1]);
        switch (i)
        {
            case 0:
                STRCMP_EQUAL("TEST 1\r\n", received);
                break;
            case 1:
                STRCMP_EQUAL("PING weechat\r\n", received);
                break;
            case 2:
                STRNCMP_EQUAL("CAP LS ", received, 7);
                break;
            case 3:
                STRCMP_EQUAL("PASS secret\r\n", received);
                break;
            case 4:
                STRCMP_EQUAL("AUTHENTICATE SCRAM-SHA-256\r\n", received);
                break;
        }
        LONGS_EQUAL(1, test_irc_server_signal_count);
        LONGS_EQUAL(-1, server->sock);
        LONGS_EQUAL(0, irc_server_can_send (server));
        POINTERS_EQUAL(NULL, server->hook_timer_connection);
        POINTERS_EQUAL(NULL, server->hook_timer_sasl);
        LONGS_EQUAL(0, server->reconnect_start);
    }

    /* login when already disconnected: nothing is done */
    config_file_option_reset (server->options[IRC_SERVER_OPTION_PASSWORD], 1);
    test_irc_server_signal_reset ();
    irc_server_login (server);
    LONGS_EQUAL(0, test_irc_server_signal_count);
    POINTERS_EQUAL(NULL, server->nick);
    POINTERS_EQUAL(NULL, server->hook_timer_connection);

    unhook (hook);
    unhook (hook_count);
    irc_server_free (server);
}

/*
 * Print callback: count calls and disconnect from the server.
 */

int
test_irc_server_print_count_disconnect_cb (const void *pointer, void *data,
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

    test_irc_server_signal_count++;
    irc_server_disconnect ((struct t_irc_server *)pointer, 0, 0);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_protocol_cb_001 (disconnection by a callback)
 *   irc_protocol_cb_432 (disconnection by a callback)
 *   irc_protocol_cb_433 (disconnection by a callback)
 *   irc_protocol_cb_437 (disconnection by a callback)
 *   irc_protocol_cb_cap (disconnection by a callback)
 *   irc_protocol_cb_error (disconnection by a callback)
 *   irc_protocol_cb_sasl_end_fail (disconnection by a callback)
 *   irc_protocol_cb_sasl_end_ok (disconnection by a callback)
 *   irc_server_recv_cb (disconnection by a callback)
 *   irc_server_timer_cb (disconnection by a callback)
 *   irc_server_timer_connection_cb (disconnection by a callback)
 *   irc_server_timer_sasl_cb (disconnection by a callback)
 *
 * A callback disconnects from the server when a message is displayed: the
 * server must stay disconnected, without reconnection.
 */

TEST(IrcServer, DisconnectInPrintCallback)
{
    /*
     * command and message received (or function called if the command is NULL),
     * nicks of server, message displayed for which the callback disconnects
     */
    const char *tests[][4] = {
        { "001", ":server 001 alice :Welcome", "alice", "Welcome" },
        { "ERROR", "ERROR :Closing Link: test", "alice", "Closing Link" },
        { "432", ":server 432 * alice :Erroneous", "alice,bob", "Erroneous" },
        { "432", ":server 432 * alice :Erroneous", "alice,bob", "trying" },
        { "432", ":server 432 * alice :Erroneous", "alice", "all declared" },
        { "433", ":server 433 * alice :In use", "alice,bob", "trying" },
        { "433", ":server 433 * alice :In use", "alice", "all declared" },
        { "437", ":server 437 * alice :Unavailable", "alice,bob",
          "Unavailable" },
        { "437", ":server 437 * alice :Unavailable", "alice,bob", "trying" },
        { "437", ":server 437 * alice :Unavailable", "alice", "all declared" },
        { "CAP", ":server CAP * LS :multi-prefix", "alice",
          "SASL not supported" },
        { "903", ":server 903 alice :SASL OK", "alice", "SASL OK" },
        { "904", ":server 904 alice :SASL failed", "alice", "SASL failed" },
        { NULL, "recv", "alice", "disconnecting from server" },
        { NULL, "lag", "alice", "lag is high" },
        { NULL, "connection", "alice", "connection timeout" },
        { NULL, "sasl", "alice", "SASL authentication timeout" },
        { NULL, NULL, NULL, NULL },
    };
    struct t_irc_server *server;
    struct t_hook *hook;
    int i, sock[2];

    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_NICKS_ALTERNATE],
                            "off", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_USERNAME],
                            "user", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                            "password", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_FAIL],
                            "reconnect", 1);

    for (i = 0; tests[i][1]; i++)
    {
        config_file_option_set (server->options[IRC_SERVER_OPTION_NICKS],
                                tests[i][2], 1);
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
        server->sock = sock[0];
        server->is_connected = 0;
        irc_server_set_nick (server, "alice");
        server->nick_first_tried = 0;
        server->nick_alternate_number = -1;

        test_irc_server_signal_reset ();
        hook = hook_print (NULL, NULL, NULL, tests[i][3], 1,
                           &test_irc_server_print_count_disconnect_cb,
                           server, NULL);
        CHECK(hook);
        record_start ();
        if (tests[i][0])
        {
            irc_protocol_recv_command (server, tests[i][1], tests[i][0],
                                       NULL, 0);
        }
        else if (strcmp (tests[i][1], "recv") == 0)
        {
            /* connection closed by peer */
            shutdown (sock[1], SHUT_RDWR);
            irc_server_recv_cb (server, NULL, server->sock);
        }
        else if (strcmp (tests[i][1], "lag") == 0)
        {
            server->is_connected = 1;
            server->lag_check_time.tv_sec = time (NULL) - 30;
            config_file_option_set (irc_config_network_lag_reconnect, "5", 1);
            irc_server_timer_cb (NULL, NULL, 0);
            config_file_option_reset (irc_config_network_lag_reconnect, 1);
        }
        else if (strcmp (tests[i][1], "connection") == 0)
        {
            irc_server_timer_connection_cb (server, NULL, 0);
        }
        else if (strcmp (tests[i][1], "sasl") == 0)
        {
            irc_server_timer_sasl_cb (server, NULL, 0);
        }
        record_stop ();
        unhook (hook);
        close (sock[1]);

        if ((strcmp (tests[i][3], "trying") != 0)
            && (strcmp (tests[i][3], "all declared") != 0))
        {
            /* another nick must not be searched once disconnected */
            POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                          "nickname"));
        }
        LONGS_EQUAL(1, test_irc_server_signal_count);
        LONGS_EQUAL(-1, server->sock);
        LONGS_EQUAL(0, server->is_connected);
        LONGS_EQUAL(0, server->reconnect_start);
        LONGS_EQUAL(IRC_SERVER_AUTH_METHOD_NONE,
                    server->authentication_method);
        POINTERS_EQUAL(NULL, server->nick);
    }

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_protocol_cb_001 (disconnection by signal or command)
 *
 * The next steps (signal "irc_server_connected", command, auto-join) must not
 * be done if the server is disconnected.
 */

TEST(IrcServer, DisconnectWhenConnected)
{
    /*
     * signal for which the callback disconnects (NULL if the command executed
     * after connection disconnects), number of signals "irc_server_connected"
     * expected
     */
    struct
    {
        const char *signal;
        int count_connected;
    } tests[] = {
        { "server1,irc_out_AWAY", 0 },
        { "irc_server_connected", 1 },
        { "server1,irc_out_MODE", 1 },
        { NULL, 1 },
    };
    struct t_irc_server *server;
    struct t_hook *hook, *hook_count;
    int i, sock[2];

    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTOJOIN],
                            "#test", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_USERMODE],
                            "+i", 1);

    hook_count = hook_signal (NULL, "irc_server_connected",
                              &test_irc_server_signal_cb, NULL, NULL);
    CHECK(hook_count);

    for (i = 0; i < 4; i++)
    {
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
        server->sock = sock[0];
        irc_server_set_nick (server, "alice");
        free (server->away_message);
        server->away_message = strdup ("away");
        hook = NULL;
        if (tests[i].signal)
        {
            hook = hook_signal (NULL, tests[i].signal,
                                &test_irc_server_signal_disconnect_cb,
                                server, NULL);
            CHECK(hook);
        }
        config_file_option_set (
            server->options[IRC_SERVER_OPTION_COMMAND],
            (tests[i].signal) ? "/print test command" : "/disconnect server1",
            1);
        test_irc_server_signal_reset ();
        record_start ();
        irc_protocol_recv_command (server, ":server 001 alice :Welcome",
                                   "001", NULL, 0);
        record_stop ();
        unhook (hook);
        close (sock[1]);

        POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                      "test command"));
        LONGS_EQUAL(tests[i].count_connected, test_irc_server_signal_count);
        LONGS_EQUAL(-1, server->sock);
        LONGS_EQUAL(0, server->is_connected);
        LONGS_EQUAL(0, server->command_time);
        LONGS_EQUAL(0, server->autojoin_done);
    }

    unhook (hook_count);
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_disconnect (disconnection by a callback)
 *
 * A callback disconnects without reconnection when the first message of a
 * disconnection with reconnection is displayed: the disconnection must be done
 * only once and there must be no reconnection.
 */

TEST(IrcServer, DisconnectNested)
{
    struct t_irc_server *server;
    struct t_hook *hook, *hook_count;
    int sock[2];

    server = irc_server_alloc ("server1");
    CHECK(server);
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
    server->sock = sock[0];
    server->is_connected = 1;
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test1", 0, 0));
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test2", 0, 0));

    hook_count = hook_signal (NULL, "irc_server_disconnected",
                              &test_irc_server_signal_cb, NULL, NULL);
    CHECK(hook_count);
    hook = hook_print (NULL, NULL, NULL, "disconnected from server", 1,
                       &test_irc_server_print_count_disconnect_cb,
                       server, NULL);
    CHECK(hook);
    test_irc_server_signal_reset ();
    record_start ();
    irc_server_disconnect (server, 0, 1);
    record_stop ();
    unhook (hook);
    unhook (hook_count);
    close (sock[1]);

    /* one call to the print callback and one signal received */
    LONGS_EQUAL(2, test_irc_server_signal_count);
    LONGS_EQUAL(-1, server->sock);
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(0, server->reconnect_start);

    while (server->channels)
    {
        gui_buffer_close (server->channels->buffer);
    }
    irc_server_free (server);
}

/*
 * Print callback: close the buffer.
 */

int
test_irc_server_print_close_buffer_cb (const void *pointer, void *data,
                                       struct t_gui_buffer *buffer,
                                       time_t date, int date_usec,
                                       int tags_count, const char **tags,
                                       int displayed, int highlight,
                                       const char *prefix, const char *message)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) date;
    (void) date_usec;
    (void) tags_count;
    (void) tags;
    (void) displayed;
    (void) highlight;
    (void) prefix;
    (void) message;

    gui_buffer_close (buffer);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_server_connect_cb (server buffer closed by a callback)
 *   irc_server_disconnect (server buffer closed by a callback)
 *   irc_server_reconnect_after_error (server buffer closed by a callback)
 *
 * There must be no reconnection if the server buffer is closed by a callback
 * when the error is displayed.
 */

TEST(IrcServer, NoReconnectBufferClosed)
{
    const char *messages[] = {
        "disconnected from server",
        "connection refused",
        "not enough memory",
    };
    struct t_irc_server *server;
    struct t_hook *hook;
    int i, close_buffer, sock[2];

    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ADDRESSES],
                            "127.0.0.1/1", 1);

    for (close_buffer = 0; close_buffer < 2; close_buffer++)
    {
        for (i = 0; i < 3; i++)
        {
            if (!server->buffer)
                irc_server_create_buffer (server);
            CHECK(server->buffer);
            server->reconnect_delay = 0;
            server->reconnect_start = 0;
            hook = (close_buffer) ?
                hook_print (NULL, server->buffer, NULL,
                            messages[i], 1,
                            &test_irc_server_print_close_buffer_cb,
                            NULL, NULL) : NULL;
            record_start ();
            switch (i)
            {
                case 0:  /* disconnection with reconnection */
                    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
                    server->sock = sock[0];
                    server->is_connected = 1;
                    irc_server_disconnect (server, 0, 1);
                    close (sock[1]);
                    break;
                case 1:  /* error with switch to next address */
                    irc_server_connect_cb (
                        server, NULL, WEECHAT_HOOK_CONNECT_CONNECTION_REFUSED,
                        0, -1, NULL, NULL);
                    break;
                case 2:  /* error without switch to next address */
                    irc_server_connect_cb (
                        server, NULL, WEECHAT_HOOK_CONNECT_MEMORY_ERROR,
                        0, -1, NULL, NULL);
                    break;
            }
            record_stop ();
            unhook (hook);

            LONGS_EQUAL(-1, server->sock);
            LONGS_EQUAL(0, server->is_connected);
            if (close_buffer)
            {
                POINTERS_EQUAL(NULL, server->buffer);
                LONGS_EQUAL(0, server->reconnect_start);
            }
            else
            {
                CHECK(server->buffer);
                CHECK(server->reconnect_start > 0);
            }
        }
    }

    irc_server_free (server);
}

/*
 * Signal callback: close the buffer received in signal data.
 */

int
test_irc_server_signal_close_buffer_cb (const void *pointer, void *data,
                                        const char *signal,
                                        const char *type_data,
                                        void *signal_data)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    gui_buffer_close ((struct t_gui_buffer *)signal_data);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_server_disconnect (disconnection by a callback, away on server)
 *
 * There must be no reconnection if a callback disconnects from the server or
 * closes the server buffer when the away status is removed from the server
 * buffer.
 */

TEST(IrcServer, NoReconnectAwayRemoved)
{
    struct t_irc_server *server;
    struct t_hook *hook;
    int i, sock[2];

    for (i = 0; i < 3; i++)
    {
        server = irc_server_alloc ("server1");
        CHECK(server);
        irc_server_create_buffer (server);
        CHECK(server->buffer);
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
        server->sock = sock[0];
        server->is_connected = 1;
        gui_buffer_set (server->buffer, "localvar_set_away", "test");
        hook = NULL;
        if (i > 0)
        {
            hook = hook_signal (NULL, "buffer_localvar_removed",
                                (i == 1) ?
                                &test_irc_server_signal_disconnect_cb :
                                &test_irc_server_signal_close_buffer_cb,
                                server, NULL);
            CHECK(hook);
        }
        record_start ();
        irc_server_disconnect (server, 0, 1);
        record_stop ();
        unhook (hook);
        close (sock[1]);

        LONGS_EQUAL(-1, server->sock);
        LONGS_EQUAL(0, server->is_connected);
        if (i == 0)
        {
            CHECK(server->reconnect_start > 0);
        }
        else
        {
            LONGS_EQUAL(0, server->reconnect_start);
        }
        if (i == 2)
        {
            POINTERS_EQUAL(NULL, server->buffer);
        }

        irc_server_free (server);
    }
}

/*
 * Signal callback: close the buffer of a server ("pointer").
 */

int
test_irc_server_close_server_buffer_cb (const void *pointer, void *data,
                                        const char *signal,
                                        const char *type_data,
                                        void *signal_data)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    if (((struct t_irc_server *)pointer)->buffer)
        gui_buffer_close (((struct t_irc_server *)pointer)->buffer);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_server_connect (stopped by a callback)
 *
 * A callback closes the server buffer or disconnects from the server before the
 * connection.
 */

TEST(IrcServer, ConnectStoppedByCallback)
{
    struct t_irc_server *server;
    struct t_hook *hook;
    int i;

    config_file_option_set (irc_config_look_buffer_open_before_autojoin,
                            "on", 1);

    for (i = 0; i < 4; i++)
    {
        server = irc_server_alloc ("server1");
        CHECK(server);
        config_file_option_set (server->options[IRC_SERVER_OPTION_ADDRESSES],
                                "fake:127.0.0.1", 1);
        LONGS_EQUAL(1, server->fake_server);
        config_file_option_set (server->options[IRC_SERVER_OPTION_AUTOJOIN],
                                "#test1", 1);
        irc_server_create_buffer (server);
        CHECK(server->buffer);
        hook = NULL;
        switch (i)
        {
            case 0:  /* no callback */
                break;
            case 1:  /* message displayed: close the server buffer */
                hook = hook_print (NULL, server->buffer, NULL,
                                   "connecting to server", 1,
                                   &test_irc_server_print_close_buffer_cb,
                                   NULL, NULL);
                CHECK(hook);
                break;
            case 2:  /* channel buffer opened: close the server buffer */
                hook = hook_signal (NULL, "buffer_opened",
                                    &test_irc_server_close_server_buffer_cb,
                                    server, NULL);
                CHECK(hook);
                break;
            case 3:  /* channel buffer opened: disconnect */
                hook = hook_signal (NULL, "buffer_opened",
                                    &test_irc_server_signal_disconnect_cb,
                                    server, NULL);
                CHECK(hook);
                break;
        }
        record_start ();
        LONGS_EQUAL(1, irc_server_connect (server));
        record_stop ();
        unhook (hook);

        /* the nick is set on login */
        LONGS_EQUAL((i == 0) ? 1 : 0, (server->nick) ? 1 : 0);
        LONGS_EQUAL((i == 0) ? 0 : 1, server->disconnected);
        LONGS_EQUAL(((i == 1) || (i == 2)) ? 0 : 1, (server->buffer) ? 1 : 0);
        LONGS_EQUAL(0, server->reconnect_start);

        irc_server_free (server);
    }

    config_file_option_reset (irc_config_look_buffer_open_before_autojoin, 1);
}

/*
 * Test functions:
 *   irc_server_autojoin_channels (disconnection by a callback)
 *   irc_server_disconnect (command and auto-join delayed)
 *   irc_server_timer_cb (disconnection by delayed command or by a callback)
 *
 * The delayed command and auto-join must not be done if the server is
 * disconnected, and the auto-join must be done on the next connection.
 */

TEST(IrcServer, DisconnectDelayedCommand)
{
    struct t_irc_server *server;
    struct t_hook *hook;
    char received[4096];
    int i, sock[2], num_read;

    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTOJOIN],
                            "#test", 1);

    for (i = 0; i < 3; i++)
    {
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
        server->sock = sock[0];
        server->is_connected = 1;
        irc_server_set_nick (server, "alice");
        server->command_time = 1;
        server->autojoin_time = 1;
        hook = NULL;
        if (i == 0)
        {
            /* disconnection by the command */
            server->lag_next_check = time (NULL) + 3600;
            config_file_option_set (
                server->options[IRC_SERVER_OPTION_COMMAND],
                "/disconnect server1", 1);
        }
        else if (i == 1)
        {
            /* disconnection by a callback, when checking the lag */
            server->lag_next_check = 0;
            hook = hook_signal (NULL, "server1,irc_out_PING",
                                &test_irc_server_signal_disconnect_cb,
                                server, NULL);
            CHECK(hook);
            config_file_option_set (
                server->options[IRC_SERVER_OPTION_COMMAND],
                "/print test command", 1);
        }
        else
        {
            /* disconnection by a callback, when joining channels */
            server->lag_next_check = time (NULL) + 3600;
            hook = hook_signal (NULL, "server1,irc_out_JOIN",
                                &test_irc_server_signal_disconnect_cb,
                                server, NULL);
            CHECK(hook);
            config_file_option_set (
                server->options[IRC_SERVER_OPTION_COMMAND], "", 1);
        }
        record_start ();
        irc_server_timer_cb (NULL, NULL, 0);
        record_stop ();
        unhook (hook);
        close (sock[1]);

        POINTERS_EQUAL(NULL, record_search_msg_regex (
                           "core.weechat", "test command|must be executed"));
        LONGS_EQUAL(-1, server->sock);
        LONGS_EQUAL(0, server->is_connected);
        LONGS_EQUAL(0, server->command_time);
        LONGS_EQUAL(0, server->autojoin_time);
        LONGS_EQUAL(0, server->autojoin_done);
    }

    /* next connection: auto-join is done */
    config_file_option_reset (server->options[IRC_SERVER_OPTION_COMMAND], 1);
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock));
    server->sock = sock[0];
    irc_server_set_nick (server, "alice");
    record_start ();
    irc_protocol_recv_command (server, ":server 001 alice :Welcome",
                               "001", NULL, 0);
    record_stop ();
    num_read = recv (sock[1], received, sizeof (received) - 1, MSG_DONTWAIT);
    received[(num_read > 0) ? num_read : 0] = '\0';
    STRCMP_EQUAL("JOIN #test\r\n", received);
    LONGS_EQUAL(1, server->autojoin_done);
    irc_server_disconnect (server, 0, 0);
    close (sock[1]);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_unlink
 *   irc_server_outqueue_free_msg
 *   irc_server_outqueue_send_first_msg
 *   irc_server_outqueue_send (messages sent by a callback)
 */

TEST(IrcServer, OutqueueSendInCallback)
{
    struct t_irc_server *server;
    struct t_hook *hook;
    struct t_irc_raw_message *ptr_last_raw_message, *ptr_raw_message;
    struct t_irc_redirect *redirect;
    int i;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);

    irc_server_outqueue_free_msg (NULL);

    /* empty queue: nothing sent */
    irc_server_outqueue_send_first_msg (server, 1);

    /*
     * messages B and C are sent by a callback called when A is sent:
     * each message is sent only once
     */
    hook = hook_signal (NULL, "server1,irc_out_A",
                        &test_irc_server_signal_send_cb, server, NULL);
    CHECK(hook);
    ptr_last_raw_message = last_irc_raw_message;
    irc_server_outqueue_add (server, 1, "A", NULL, "A\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 1, "B", NULL, "B\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 1, "C", NULL, "C\r\n", 0, NULL, NULL);
    irc_server_outqueue_send (server);
    unhook (hook);
    LONGS_EQUAL(1, irc_server_outqueue_all_empty (server));
    ptr_raw_message = (ptr_last_raw_message) ?
        ptr_last_raw_message->next_message : irc_raw_messages;
    for (i = 0; i < 3; i++)
    {
        CHECK(ptr_raw_message);
        BYTES_EQUAL('A' + i, ptr_raw_message->message[0]);
        ptr_raw_message = ptr_raw_message->next_message;
    }
    POINTERS_EQUAL(NULL, ptr_raw_message);

    /* message with a redirect: started when the message is sent */
    server->is_connected = 1;
    redirect = irc_redirect_new (server, "whois", "test", 1, NULL, 0, NULL);
    CHECK(redirect);
    irc_server_outqueue_add (server, 1, "WHOIS", NULL, "WHOIS bob\r\n", 0, NULL,
                             redirect);
    irc_server_outqueue_send_first_msg (server, 1);
    LONGS_EQUAL(1, redirect->assigned_to_command);
    STRCMP_EQUAL("WHOIS bob", redirect->command);
    irc_redirect_free_all (server);

    /* redirect removed by a callback called when the message is sent */
    hook = hook_signal (NULL, "server1,irc_out_WHOIS",
                        &test_irc_server_signal_free_redirects_cb, server,
                        NULL);
    CHECK(hook);
    redirect = irc_redirect_new (server, "whois", "test", 1, NULL, 0, NULL);
    CHECK(redirect);
    irc_server_outqueue_add (server, 1, "WHOIS", NULL, "WHOIS bob\r\n", 0, NULL,
                             redirect);
    irc_server_outqueue_send_first_msg (server, 1);
    unhook (hook);
    POINTERS_EQUAL(NULL, server->redirects);
    POINTERS_EQUAL(NULL, server->outqueue[1]);
    server->is_connected = 0;

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_remove_cr
 */

TEST(IrcServer, RemoveCr)
{
    char str_empty[] = "", str_no_cr[] = "abc\ndef", str_only_cr[] = "\r\r";
    char str_cr[] = "\rabc\r\n\r\rdef\r";

    irc_server_remove_cr (NULL);

    irc_server_remove_cr (str_empty);
    STRCMP_EQUAL("", str_empty);

    irc_server_remove_cr (str_no_cr);
    STRCMP_EQUAL("abc\ndef", str_no_cr);

    irc_server_remove_cr (str_only_cr);
    STRCMP_EQUAL("", str_only_cr);

    irc_server_remove_cr (str_cr);
    STRCMP_EQUAL("abc\ndef", str_cr);
}

/*
 * Test functions:
 *   irc_server_sendf
 */

TEST(IrcServer, Sendf)
{
    struct t_irc_server *server;
    struct t_hook *hook_out, *hook_mod;
    struct t_arraylist *list;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;

    hook_out = hook_signal (NULL, "server1,irc_out_*",
                            &test_irc_server_signal_cb, NULL, NULL);
    CHECK(hook_out);

    /* multiline not allowed: only the first line is sent */
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :line1\rline2");
    STRCMP_EQUAL("PRIVMSG #test :line1", test_irc_server_signal_data);

    /* multiline allowed: "\r" is removed */
    test_irc_server_signal_reset ();
    list = irc_server_sendf (server,
                             IRC_SERVER_SEND_MULTILINE
                             | IRC_SERVER_SEND_RETURN_LIST,
                             NULL, "PRIVMSG #test :line1\rQUIT\r\nline2\r");
    CHECK(list);
    LONGS_EQUAL(2, arraylist_size (list));
    STRCMP_EQUAL("line1QUIT", (const char *)arraylist_get (list, 0));
    STRCMP_EQUAL("line2", (const char *)arraylist_get (list, 1));
    arraylist_free (list);
    STRCMP_EQUAL("PRIVMSG #test :line2", test_irc_server_signal_data);

    /* "\r" added by modifier "irc_out1_xxx": removed */
    hook_mod = hook_modifier (NULL, "irc_out1_PRIVMSG",
                              &test_irc_server_modifier_cr_cb, NULL, NULL);
    CHECK(hook_mod);
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :hello");
    STRCMP_EQUAL("PRIVMSG #test :helloQUIT", test_irc_server_signal_data);
    unhook (hook_mod);

    unhook (hook_out);
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_msgq_add_msg
 */

TEST(IrcServer, MsgqAddMsg)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_msgq_add_unterminated
 */

TEST(IrcServer, MsgqAddUnterminated)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_msgq_add_buffer
 */

TEST(IrcServer, MsgqAddBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_msgq_flush
 */

TEST(IrcServer, MsgqFlush)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_recv_cb
 */

TEST(IrcServer, RecvCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_timer_connection_cb
 */

TEST(IrcServer, TimerConnectionCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_timer_sasl_cb
 */

TEST(IrcServer, TimerSaslCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_check_join_manual_cb
 */

TEST(IrcServer, CheckJoinManualCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_check_join_noswitch_cb
 */

TEST(IrcServer, CheckJoinNoswitchCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_check_join_smart_filtered_cb
 */

TEST(IrcServer, CheckJoinSmartFilteredCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_timer_cb
 */

TEST(IrcServer, TimerCb)
{
    struct t_irc_server *server;
    time_t old_time;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->is_connected = 1;
    server->lag_next_check = time (NULL) + 3600;

    /* purge of old data */
    old_time = time (NULL) - (60 * 60);
    hashtable_set (server->join_manual, "#old", &old_time);
    hashtable_set (server->join_channel_key, "#short", "k");
    hashtable_set (server->join_channel_key, "#long", "1234567é");
    server->last_data_purge = 0;
    irc_server_timer_cb (NULL, NULL, 0);
    LONGS_EQUAL(0, hashtable_has_key (server->join_manual, "#old"));
    /* keys of pending joins are not dates: they are kept */
    STRCMP_EQUAL("k", (const char *)hashtable_get (server->join_channel_key,
                                                   "#short"));
    STRCMP_EQUAL("1234567é",
                 (const char *)hashtable_get (server->join_channel_key,
                                              "#long"));
    CHECK(server->last_data_purge > 0);

    server->is_connected = 0;
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_close_connection
 */

TEST(IrcServer, CloseConnection)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* connection in progress with TLS: TLS session freed */
    server->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_irc_server_timer_cb, NULL, NULL);
    CHECK(server->hook_connect);
    server->tls_connected = 1;
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_init (&server->gnutls_sess, GNUTLS_CLIENT));
    CHECK(server->gnutls_sess);
    irc_server_close_connection (server);
    POINTERS_EQUAL(NULL, server->hook_connect);
    POINTERS_EQUAL(NULL, server->gnutls_sess);
    LONGS_EQUAL(0, server->tls_connected);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_reconnect_schedule
 */

TEST(IrcServer, ReconnectSchedule)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_login
 */

TEST(IrcServer, Login)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_switch_address
 */

TEST(IrcServer, SwitchAddress)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_connect_cb
 */

TEST(IrcServer, ConnectCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_set_buffer_title
 */

TEST(IrcServer, SetBufferTitle)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_create_buffer
 */

TEST(IrcServer, CreateBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_fingerprint_str_sizes
 */

TEST(IrcServer, FingerprintStrSizes)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_compare_fingerprints
 */

TEST(IrcServer, CompareFingerprints)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_check_certificate_fingerprint
 */

TEST(IrcServer, CheckCertificateFingerprint)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_gnutls_callback
 */

TEST(IrcServer, GnutlsCallback)
{
    struct t_irc_server *server;
    struct t_test_irc_tls *tls;
    gnutls_retr2_st answer;
    char *path, fingerprint[65], fingerprints[256];
    FILE *file;

    memset (&answer, 0, sizeof (answer));

    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    NULL, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));

    server = irc_server_alloc ("server1");
    CHECK(server);

    path = string_eval_path_home ("${weechat_config_dir}/test_tls_cert.pem",
                                  NULL, NULL, NULL);
    CHECK(path);

    /* set certificate: no certificate */
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* set certificate: file not found */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_CERT],
                            path, 1);
    unlink (path);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* set certificate: empty file */
    file = fopen (path, "w");
    CHECK(file);
    fclose (file);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* set certificate: invalid file (certificate without private key) */
    file = fopen (path, "w");
    CHECK(file);
    fputs (IRC_TEST_CERT, file);
    fclose (file);
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    LONGS_EQUAL(0, answer.ncerts);
    CHECK(server->tls_cert);
    CHECK(server->tls_cert_key);

    /*
     * same with TLS verification disabled: no error returned
     * (certificate and key of the previous call are freed)
     */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    LONGS_EQUAL(0, answer.ncerts);
    CHECK(server->tls_cert);
    CHECK(server->tls_cert_key);

    /* certificate and key are freed when the connection is closed */
    irc_server_close_connection (server);
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* certificate and key are freed with the server */
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    CHECK(server->tls_cert);
    CHECK(server->tls_cert_key);

    /*
     * verify certificate: invalid fingerprint is an error, even with TLS
     * verification disabled
     */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "abcd", 1);
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* verify certificate: TLS session without certificate (PSK) */
    tls = test_irc_server_tls_new (
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);

    /* no fingerprint, TLS verification enabled: error */
    config_file_option_reset (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                              1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "on", 1);
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* no fingerprint, TLS verification disabled: OK */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /*
     * fingerprint set, TLS verification disabled: error (no certificate
     * matching the fingerprint)
     */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            IRC_TEST_CERT_SHA256, 1);
    record_start ();
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "gnutls: certificate fingerprint does NOT match "
                     "(check value of option "
                     "irc.server.server1.tls_fingerprint)",
                     NULL);

    test_irc_server_tls_free (tls);

    /* verify certificate: TLS session with a self-signed certificate */
    tls = test_irc_server_tls_new_cert (
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    CHECK(test_irc_server_tls_cert_fingerprint (tls, fingerprint));
    snprintf (fingerprints, sizeof (fingerprints),
              "%s,%s", IRC_TEST_CERT_SHA256, fingerprint);
    free (server->current_address);
    server->current_address = strdup ("weechat.test");

    /* no fingerprint, TLS verification enabled: error (not trusted) */
    config_file_option_reset (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                              1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "on", 1);
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* no fingerprint, TLS verification disabled: OK */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* fingerprint of another certificate, TLS verification disabled: error */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            IRC_TEST_CERT_SHA256, 1);
    record_start ();
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "gnutls: certificate fingerprint does NOT match "
                     "(check value of option "
                     "irc.server.server1.tls_fingerprint)",
                     NULL);

    /*
     * fingerprint of the certificate, TLS verification enabled: OK (the
     * self-signed certificate is not verified)
     */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "on", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            fingerprint, 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* many fingerprints, including the one of the certificate: OK */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            fingerprints, 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    test_irc_server_tls_free (tls);

    unlink (path);
    free (path);
    irc_server_free (server);
}

/*
 * Callback for a print hook: delete the server given as pointer (only the
 * first time it is called).
 */

int
test_irc_server_print_free_cb (const void *pointer, void *data,
                               struct t_gui_buffer *buffer,
                               time_t date, int date_usec,
                               int tags_count, const char **tags,
                               int displayed, int highlight,
                               const char *prefix, const char *message)
{
    struct t_irc_server **ptr_server;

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

    ptr_server = (struct t_irc_server **)pointer;
    if (*ptr_server)
    {
        irc_server_free (*ptr_server);
        *ptr_server = NULL;
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for an info hook: delete the server given as pointer (only the
 * first time it is called).
 */

char *
test_irc_server_info_free_cb (const void *pointer, void *data,
                              const char *info_name, const char *arguments)
{
    struct t_irc_server **ptr_server;

    /* make C++ compiler happy */
    (void) data;
    (void) info_name;
    (void) arguments;

    ptr_server = (struct t_irc_server **)pointer;
    if (*ptr_server)
    {
        irc_server_free (*ptr_server);
        *ptr_server = NULL;
    }

    return NULL;
}

/*
 * Test functions:
 *   irc_server_gnutls_callback (server deleted by evaluation of options)
 */

TEST(IrcServer, GnutlsCallbackServerDeletedInEval)
{
    struct t_irc_server *server, *server_to_free;
    struct t_hook *ptr_hook;
    gnutls_retr2_st answer;
    char *path;
    FILE *file;

    memset (&answer, 0, sizeof (answer));
    server_to_free = NULL;

    ptr_hook = hook_info (NULL, "test_irc_server_free", "", "",
                          &test_irc_server_info_free_cb,
                          &server_to_free, NULL);
    CHECK(ptr_hook);

    /* server deleted by evaluation of the fingerprint: error */
    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "${info:test_irc_server_free}", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    server_to_free = server;
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));
    POINTERS_EQUAL(NULL, server_to_free);
    POINTERS_EQUAL(NULL, irc_server_search ("server1"));

    /* server deleted by evaluation of the certificate path: error */
    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_CERT],
                            "${info:test_irc_server_free}", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    server_to_free = server;
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server_to_free);
    POINTERS_EQUAL(NULL, irc_server_search ("server1"));
    LONGS_EQUAL(0, answer.ncerts);

    /* server deleted by evaluation of the key password: error */
    path = string_eval_path_home ("${weechat_config_dir}/test_tls_cert.pem",
                                  NULL, NULL, NULL);
    CHECK(path);
    file = fopen (path, "w");
    CHECK(file);
    fputs (IRC_TEST_CERT, file);
    fclose (file);
    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_CERT],
                            path, 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_PASSWORD],
                            "${info:test_irc_server_free}", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    server_to_free = server;
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server_to_free);
    POINTERS_EQUAL(NULL, irc_server_search ("server1"));
    LONGS_EQUAL(0, answer.ncerts);

    unhook (ptr_hook);
    unlink (path);
    free (path);
}

/*
 * Callback for a print hook: disconnect the server given as pointer (only
 * the first time it is called).
 */

int
test_irc_server_print_disconnect_cb (const void *pointer, void *data,
                                     struct t_gui_buffer *buffer,
                                     time_t date, int date_usec,
                                     int tags_count, const char **tags,
                                     int displayed, int highlight,
                                     const char *prefix, const char *message)
{
    struct t_irc_server **ptr_server, *ptr_server_to_disconnect;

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

    ptr_server = (struct t_irc_server **)pointer;
    if (*ptr_server)
    {
        ptr_server_to_disconnect = *ptr_server;
        *ptr_server = NULL;
        irc_server_disconnect (ptr_server_to_disconnect, 0, 0);
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_server_gnutls_callback (server disconnected by a print callback)
 */

TEST(IrcServer, GnutlsCallbackServerDisconnected)
{
    struct t_irc_server *server, *server_to_disconnect;
    struct t_test_irc_tls *tls;
    struct t_hook *ptr_hook;
    gnutls_retr2_st answer;
    char *path;
    FILE *file;

    memset (&answer, 0, sizeof (answer));
    server_to_disconnect = NULL;

    ptr_hook = hook_print (NULL, NULL, "tls", NULL, 0,
                           &test_irc_server_print_disconnect_cb,
                           &server_to_disconnect, NULL);
    CHECK(ptr_hook);

    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);

    /*
     * verify certificate: server disconnected on first message, TLS
     * verification disabled: error
     */
    tls = test_irc_server_tls_new_cert (
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    server->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_irc_server_timer_cb,
                                       NULL, NULL);
    CHECK(server->hook_connect);
    server_to_disconnect = server;
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));
    POINTERS_EQUAL(NULL, server_to_disconnect);
    POINTERS_EQUAL(NULL, server->hook_connect);
    test_irc_server_tls_free (tls);

    /*
     * set certificate: server disconnected on first message: error, and
     * certificate not loaded
     */
    path = string_eval_path_home ("${weechat_config_dir}/test_tls_cert.pem",
                                  NULL, NULL, NULL);
    CHECK(path);
    file = fopen (path, "w");
    CHECK(file);
    fputs (IRC_TEST_CERT, file);
    fclose (file);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_CERT],
                            path, 1);
    server->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_irc_server_timer_cb,
                                       NULL, NULL);
    CHECK(server->hook_connect);
    server_to_disconnect = server;
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server_to_disconnect);
    POINTERS_EQUAL(NULL, server->hook_connect);
    LONGS_EQUAL(0, answer.ncerts);
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    unhook (ptr_hook);
    unlink (path);
    free (path);
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_gnutls_callback (server deleted by a print callback)
 */

TEST(IrcServer, GnutlsCallbackServerDeleted)
{
    struct t_irc_server *server, *server_to_free;
    struct t_test_irc_tls *tls;
    struct t_hook *ptr_hook;
    gnutls_retr2_st answer;
    char *path;
    FILE *file;

    memset (&answer, 0, sizeof (answer));
    server_to_free = NULL;

    ptr_hook = hook_print (NULL, NULL, "tls", NULL, 0,
                           &test_irc_server_print_free_cb,
                           &server_to_free, NULL);
    CHECK(ptr_hook);

    /*
     * verify certificate: server deleted on first message, TLS verification
     * disabled: error
     */
    tls = test_irc_server_tls_new_cert (
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    server_to_free = server;
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));
    POINTERS_EQUAL(NULL, server_to_free);
    POINTERS_EQUAL(NULL, irc_server_search ("server1"));
    test_irc_server_tls_free (tls);

    /* set certificate: server deleted on first message: error */
    path = string_eval_path_home ("${weechat_config_dir}/test_tls_cert.pem",
                                  NULL, NULL, NULL);
    CHECK(path);
    file = fopen (path, "w");
    CHECK(file);
    fputs (IRC_TEST_CERT, file);
    fclose (file);
    server = irc_server_alloc ("server1");
    CHECK(server);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_CERT],
                            path, 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    server_to_free = server;
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server_to_free);
    LONGS_EQUAL(0, answer.ncerts);
    POINTERS_EQUAL(NULL, irc_server_search ("server1"));

    unhook (ptr_hook);
    unlink (path);
    free (path);
}

/*
 * Test functions:
 *   irc_server_connect
 */

TEST(IrcServer, Connect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_reconnect
 */

TEST(IrcServer, Reconnect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_auto_connect_timer_cb
 */

TEST(IrcServer, AutoConnectTimerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_auto_connect
 */

TEST(IrcServer, AutoConnect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_disconnect
 */

TEST(IrcServer, Disconnect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_disconnect_all
 */

TEST(IrcServer, DisconnectAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_execute_command
 */

TEST(IrcServer, ExecuteCommand)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_autojoin_create_buffers
 */

TEST(IrcServer, AutojoinCreateBuffers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_autojoin_channels
 */

TEST(IrcServer, AutojoinChannels)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_channel_count
 */

TEST(IrcServer, GetChannelCount)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_get_pv_count
 */

TEST(IrcServer, GetPvCount)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_remove_away
 */

TEST(IrcServer, RemoveAway)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_check_away
 */

TEST(IrcServer, CheckAway)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_set_away
 */

TEST(IrcServer, SetAway)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_xfer_send_ready_cb
 */

TEST(IrcServer, XferSendReadyCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_xfer_resume_ready_cb
 */

TEST(IrcServer, XferResumeReadyCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_xfer_send_accept_resume_cb
 */

TEST(IrcServer, XferSendAcceptResumeCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_hdata_server_cb
 */

TEST(IrcServer, HdataServerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_add_to_infolist
 */

TEST(IrcServer, AddToInfolist)
{
    struct t_irc_server *server;
    struct t_infolist *infolist;
    time_t time_now, time_after;

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, irc_server_add_to_infolist (NULL, NULL, 0));
    LONGS_EQUAL(0, irc_server_add_to_infolist (infolist, NULL, 0));
    POINTERS_EQUAL(NULL, infolist->items);
    infolist_free (infolist);

    server = irc_server_alloc ("test_infolist");
    CHECK(server);
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_AUTORECONNECT_DELAY], "42", 1);

    /*
     * server registering (socket opened, message 001 not received yet),
     * forced disconnected state (used by /upgrade): socket not saved
     */
    server->sock = 1000;
    server->tls_connected = 1;
    server->command_time = 1;
    server->autojoin_time = 1;
    infolist = infolist_new (NULL);
    CHECK(infolist);
    time_now = time (NULL);
    LONGS_EQUAL(1, irc_server_add_to_infolist (infolist, server, 1));
    time_after = time (NULL);
    server->sock = -1;
    server->tls_connected = 0;
    server->command_time = 0;
    server->autojoin_time = 0;
    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("test_infolist", infolist_string (infolist, "name"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "sock"));
    LONGS_EQUAL(0, infolist_integer (infolist, "is_connected"));
    LONGS_EQUAL(0, infolist_integer (infolist, "tls_connected"));
    LONGS_EQUAL(1, infolist_integer (infolist, "disconnected"));
    LONGS_EQUAL(42, infolist_integer (infolist, "reconnect_delay"));
    CHECK(infolist_time (infolist, "reconnect_start") >= time_now - 43);
    CHECK(infolist_time (infolist, "reconnect_start") <= time_after - 43);
    infolist_free (infolist);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_print_log
 */

TEST(IrcServer, PrintLog)
{
    /* TODO: write tests */
}

TEST_GROUP(IrcServerConnected)
{
    struct t_irc_server *ptr_server;

    void server_recv (const char *command)
    {
        char str_command[4096];

        snprintf (str_command, sizeof (str_command),
                  "/command -buffer irc.server." IRC_FAKE_SERVER " irc "
                  "/server fakerecv \"%s\"",
                  command);
        run_cmd_quiet (str_command);
    }

    void setup ()
    {
        /* create a fake server (no I/O) */
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=nick1,nick2,nick3");

        /* connect to the fake server */
        run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);

        /* get the server pointer */
        ptr_server = irc_server_search (IRC_FAKE_SERVER);
    }

    void teardown ()
    {
        /* disconnect and delete the fake server */
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        ptr_server = NULL;
    }
};

/*
 * Test functions:
 *   irc_server_build_autojoin
 */

TEST(IrcServerConnected, BuildAutojoin)
{
    char *str;

    server_recv (":server 001 alice");

    STRCMP_EQUAL(NULL, irc_server_build_autojoin (ptr_server));

    /* join one channel */
    server_recv (":alice!user@host JOIN #test1");
    WEE_TEST_STR("#test1", irc_server_build_autojoin (ptr_server));

    /* simulate a "parted" channel */
    ptr_server->channels->part = 1;
    STRCMP_EQUAL(NULL, irc_server_build_autojoin (ptr_server));

    /* restore "part" flag */
    ptr_server->channels->part = 0;
    WEE_TEST_STR("#test1", irc_server_build_autojoin (ptr_server));

    /* add a key on channel */
    server_recv (":alice!user@host MODE #test1 +k key1");
    WEE_TEST_STR("#test1 key1",
                 irc_server_build_autojoin (ptr_server));

    /* remove key */
    server_recv (":alice!user@host MODE #test1 -k");
    WEE_TEST_STR("#test1",
                 irc_server_build_autojoin (ptr_server));

    /* join a second channel */
    server_recv (":alice!user@host JOIN #test2");
    WEE_TEST_STR("#test1,#test2", irc_server_build_autojoin (ptr_server));

    /* join a third channel */
    server_recv (":alice!user@host JOIN #test3");
    WEE_TEST_STR("#test1,#test2,#test3",
                 irc_server_build_autojoin (ptr_server));

    /* add key on first channel */
    server_recv (":alice!user@host MODE #test1 +k key1");
    WEE_TEST_STR("#test1,#test2,#test3 key1",
                 irc_server_build_autojoin (ptr_server));

    /* add key on second channel */
    server_recv (":alice!user@host MODE #test2 +k key2");
    WEE_TEST_STR("#test1,#test2,#test3 key1,key2",
                 irc_server_build_autojoin (ptr_server));

    /* add key on third channel */
    server_recv (":alice!user@host MODE #test3 +k key3");
    WEE_TEST_STR("#test1,#test2,#test3 key1,key2,key3",
                 irc_server_build_autojoin (ptr_server));

    /* remove key from first channel */
    server_recv (":alice!user@host MODE #test1 -k");
    WEE_TEST_STR("#test2,#test3,#test1 key2,key3",
                 irc_server_build_autojoin (ptr_server));

    /* remove key from second channel */
    server_recv (":alice!user@host MODE #test2 -k");
    WEE_TEST_STR("#test3,#test1,#test2 key3",
                 irc_server_build_autojoin (ptr_server));

    /* remove key from third channel */
    server_recv (":alice!user@host MODE #test3 -k");
    WEE_TEST_STR("#test1,#test2,#test3",
                 irc_server_build_autojoin (ptr_server));
}
