/*
 * SPDX-FileCopyrightText: 2020-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC protocol functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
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
extern void irc_server_set_index_current_address (struct t_irc_server *server,
                                                  int index);
extern int irc_server_connect_cb (const void *pointer, void *data,
                                  int status, int gnutls_rc, int sock,
                                  const char *error, const char *ip_address);
extern int irc_server_compare_fingerprints (const char *fingerprint,
                                            const unsigned char *fingerprint_server,
                                            ssize_t fingerprint_size);
extern struct t_irc_server *last_irc_server;
extern int irc_server_get_nick_index (struct t_irc_server *server);
extern void irc_server_reconnect_schedule (struct t_irc_server *server);
extern void irc_server_reconnect (struct t_irc_server *server);
extern void irc_server_close_connection (struct t_irc_server *server);
extern void irc_server_check_channel_cb (void *data,
                                         struct t_hashtable *hashtable,
                                         const void *key, const void *value);
extern void irc_server_check_join_smart_filtered_cb (
    void *data, struct t_hashtable *hashtable,
    const void *key, const void *value);
extern void irc_server_check_echo_msg_recv_cb (void *data,
                                               struct t_hashtable *hashtable,
                                               const void *key,
                                               const void *value);
extern void irc_server_autojoin_create_buffers (struct t_irc_server *server);
extern int irc_server_send (struct t_irc_server *server, const char *buffer,
                            int size_buf);
extern char *irc_server_get_tags_to_send (const char *tags);
extern int irc_server_outqueue_all_empty (struct t_irc_server *server);
extern void irc_server_outqueue_add (struct t_irc_server *server,
                                     int priority, const char *command,
                                     const char *msg1, const char *msg2,
                                     int modified, const char *tags,
                                     struct t_irc_redirect *redirect);
extern void irc_server_outqueue_free (struct t_irc_server *server,
                                      int priority,
                                      struct t_irc_outqueue *outqueue);
extern int irc_server_outqueue_timer_cb (const void *pointer, void *data,
                                         int remaining_calls);
extern void irc_server_outqueue_send_one_msg (struct t_irc_server *server,
                                              struct t_irc_outqueue *message);
extern void irc_server_login (struct t_irc_server *server);
extern void irc_server_outqueue_free_msg (struct t_irc_outqueue *outqueue);
extern void irc_server_outqueue_send_first_msg (struct t_irc_server *server,
                                                int priority);
extern void irc_server_outqueue_send (struct t_irc_server *server);
extern void irc_server_remove_cr (char *message);
extern void irc_server_send_one_msg (struct t_irc_server *server, int flags,
                                     const char *message, const char *nick,
                                     const char *command, const char *channel,
                                     const char *tags);
extern void irc_server_msgq_add_msg (struct t_irc_server *server,
                                     const char *msg);
extern void irc_server_msgq_add_unterminated (struct t_irc_server *server,
                                              const char *string);
extern int irc_server_check_certificate_fingerprint (struct t_irc_server *server,
                                                     gnutls_x509_crt_t certificate,
                                                     const char *good_fingerprints);
extern void irc_server_free_tls_cert (struct t_irc_server *server);
extern int irc_server_gnutls_callback (const void *pointer, void *data,
                                       gnutls_session_t tls_session,
                                       const gnutls_datum_t *req_ca, int nreq,
                                       const gnutls_pk_algorithm_t *pk_algos,
                                       int pk_algos_len,
                                       gnutls_retr2_st *answer,
                                       int action);
}

#define IRC_FAKE_SERVER "fake"

/* self-signed certificate (EC P-256, CN=weechat.test), used for fingerprints */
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

/* fingerprints of the certificate above */
#define IRC_TEST_CERT_SHA1 "e2e262c92ffb004a4554b889864a0e6b1c99d6c5"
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

int test_irc_server_signal_count = 0;
char test_irc_server_signal[256];
char test_irc_server_signal_data[1024];
char test_irc_server_signal_commands[1024];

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
 * Callback for a timer used as a fake connection in progress (never called).
 */

int
test_irc_server_timer_cb (const void *pointer, void *data,
                          int remaining_calls)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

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

    /* Make C++ compiler happy. */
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
 * Callback for IRC modifiers: drop the message if it contains "drop",
 * return the same message if it contains "same", otherwise add
 * " (modified)" at the end.
 */

char *
test_irc_server_modifier_cb (const void *pointer, void *data,
                             const char *modifier, const char *modifier_data,
                             const char *string)
{
    char *result;

    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) modifier;
    (void) modifier_data;

    if (strstr (string, "drop"))
        return strdup ("");

    if (strstr (string, "same"))
        return strdup (string);

    string_asprintf (&result, "%s (modified)", string);
    return result;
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

    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) modifier;
    (void) modifier_data;

    string_asprintf (&result, "%s\rQUIT", string);
    return result;
}

/*
 * Search an option by its full name.
 */

struct t_config_option *
test_irc_server_search_option (const char *option_name)
{
    struct t_config_option *ptr_option;

    config_file_search_with_string (option_name, NULL, NULL, &ptr_option,
                                    NULL);
    return ptr_option;
}

/*
 * Free the queue of messages received.
 */

void
test_irc_server_msgq_free ()
{
    struct t_irc_message *next_message;

    while (irc_recv_msgq)
    {
        next_message = irc_recv_msgq->next_message;
        free (irc_recv_msgq->data);
        free (irc_recv_msgq);
        irc_recv_msgq = next_message;
    }
    irc_msgq_last_msg = NULL;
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

    /* A few round trips are enough, limit to 50 steps. */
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

    /* Generate a key and a self-signed certificate valid for one hour. */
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

/*
 * Connect a server with TLS in memory (see function test_irc_server_tls_new):
 * the client session of the TLS connection is used by the server.
 *
 * The server must be disconnected with test_irc_server_tls_disconnect.
 *
 * Return the TLS connection, NULL if error.
 */

struct t_test_irc_tls *
test_irc_server_tls_connect (struct t_irc_server *server, const char *priority)
{
    struct t_test_irc_tls *tls;

    tls = test_irc_server_tls_new (priority);
    if (!tls)
        return NULL;

    server->is_connected = 1;
    server->tls_connected = 1;
    server->gnutls_sess = tls->client.session;

    return tls;
}

/*
 * Disconnect a server connected with test_irc_server_tls_connect, and free
 * the TLS connection.
 */

void
test_irc_server_tls_disconnect (struct t_irc_server *server,
                                struct t_test_irc_tls *tls)
{
    server->gnutls_sess = NULL;
    server->tls_connected = 0;
    server->is_connected = 0;
    test_irc_server_tls_free (tls);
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
    int dummy;

    server = irc_server_alloc ("server1");

    LONGS_EQUAL(0, irc_server_valid (NULL));
    LONGS_EQUAL(0, irc_server_valid ((struct t_irc_server *)0x1));
    /* Stack address: it can never be a server (allocated on heap). */
    LONGS_EQUAL(0, irc_server_valid ((struct t_irc_server *)&dummy));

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

    /* Feed a lot of data with no end-of-line. */
    for (i = 0; i < 100; i++)
    {
        irc_server_msgq_add_buffer (server, chunk);
    }
    CHECK(server->unterminated_message);
    length1 = strlen (server->unterminated_message);

    /* The buffer must be bounded (not ~400 KB). */
    CHECK(length1 <= IRC_SERVER_RECV_MSG_MAX_LENGTH + sizeof (chunk));

    /* Feeding more data must not grow the buffer any further. */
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
 *   irc_server_string_tolower
 */

TEST(IrcServer, StringTolower)
{
    struct t_irc_server *server;
    char *str;

    server = irc_server_alloc ("server1");
    CHECK(server);

    WEE_TEST_STR(NULL, irc_server_string_tolower (NULL, NULL));
    WEE_TEST_STR("", irc_server_string_tolower (NULL, ""));

    /* No server: casemapping "rfc1459". */
    WEE_TEST_STR("nick{a}|~_", irc_server_string_tolower (NULL, "NICK[A]\\^_"));
    WEE_TEST_STR("\xc3\x89lan",
                 irc_server_string_tolower (NULL, "\xc3\x89lan"));

    WEE_TEST_STR("nick{a}|~_",
                 irc_server_string_tolower (server, "NICK[A]\\^_"));

    server->casemapping = IRC_SERVER_CASEMAPPING_STRICT_RFC1459;
    WEE_TEST_STR("nick{a}|^_",
                 irc_server_string_tolower (server, "NICK[A]\\^_"));

    server->casemapping = IRC_SERVER_CASEMAPPING_ASCII;
    WEE_TEST_STR("nick[a]\\^_",
                 irc_server_string_tolower (server, "NICK[A]\\^_"));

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

    /* Invalid: evaluated to empty string */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "${empty_value}", 1);
    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (server));

    /* Invalid fingerprint value */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "invalid", 1);
    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (server));

    /* Invalid fingerprint value (same length as SHA-1) */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "zzzz0aeb5ebce80ad5c201ebc358d616904czzzz", 1);
    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (server));

    /* Valid SHA-1 fingerprint */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "340b0aeb5ebce80ad5c201ebc358d616904ca84e", 1);
    WEE_TEST_STR("340b0aeb5ebce80ad5c201ebc358d616904ca84e",
                 irc_server_eval_fingerprint (server));

    /* Valid SHA-256 fingerprint */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9", 1);
    WEE_TEST_STR("6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9",
                 irc_server_eval_fingerprint (server));

    /* Valid SHA-256 fingerprint */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
        "738c7bb821afe25b6be60386883bd8edb3e972bee442f7d75c01aa65155b5887"
        "c3512362e1008eb71cdd343449440b0ea0559b1e11743009ddf62ab1d3618ace", 1);
    WEE_TEST_STR(
        "738c7bb821afe25b6be60386883bd8edb3e972bee442f7d75c01aa65155b5887"
        "c3512362e1008eb71cdd343449440b0ea0559b1e11743009ddf62ab1d3618ace",
        irc_server_eval_fingerprint (server));

    /* Valid SHA-1 + SHA-256 fingerprints */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
        "340b0aeb5ebce80ad5c201ebc358d616904ca84e,"
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9", 1);
    WEE_TEST_STR(
        "340b0aeb5ebce80ad5c201ebc358d616904ca84e,"
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9",
        irc_server_eval_fingerprint (server));

    /* Valid fingerprints, with spaces around the comma */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
        " 340b0aeb5ebce80ad5c201ebc358d616904ca84e , "
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9 ", 1);
    WEE_TEST_STR(
        " 340b0aeb5ebce80ad5c201ebc358d616904ca84e , "
        "6a52951b8c2541c82bf11c83534631447dbae36b6576fe79fa6a5d3467eb3af9 ",
        irc_server_eval_fingerprint (server));

    /* Invalid: space inside a fingerprint */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "340b0aeb5ebce80ad5c2 01ebc358d616904ca84e", 1);
    STRCMP_EQUAL(NULL, irc_server_eval_fingerprint (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_sasl_get_creds
 */

TEST(IrcServer, SaslGetCreds)
{
    struct t_irc_server *server;
    char *username, *password, *key;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* Options not set. */
    irc_server_sasl_get_creds (server, &username, &password, &key);
    STRCMP_EQUAL("", username);
    STRCMP_EQUAL("", password);
    STRCMP_EQUAL("", key);
    free (username);
    free (password);
    free (key);

    /* Options set and evaluated. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_USERNAME],
                            "user_${server}", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                            "pass_${server}", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_KEY],
                            "/path/key.pem", 1);
    irc_server_sasl_get_creds (server, &username, &password, &key);
    STRCMP_EQUAL("user_server1", username);
    STRCMP_EQUAL("pass_server1", password);
    STRCMP_EQUAL("/path/key.pem", key);
    free (username);
    free (password);
    free (key);

    /* Temporary username/password (set by /auth) take precedence. */
    server->sasl_temp_username = strdup ("temp_user");
    server->sasl_temp_password = strdup ("temp_pass");
    irc_server_sasl_get_creds (server, &username, &password, &key);
    STRCMP_EQUAL("temp_user", username);
    STRCMP_EQUAL("temp_pass", password);
    STRCMP_EQUAL("temp_pass", key);
    free (username);
    free (password);
    free (key);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_sasl_enabled
 */

TEST(IrcServer, SaslEnabled)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* Default mechanism (plain): username and password required. */
    LONGS_EQUAL(0, irc_server_sasl_enabled (server));
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_USERNAME],
                            "alice", 1);
    LONGS_EQUAL(0, irc_server_sasl_enabled (server));
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                            "secret", 1);
    LONGS_EQUAL(1, irc_server_sasl_enabled (server));
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_USERNAME],
                            "", 1);
    LONGS_EQUAL(0, irc_server_sasl_enabled (server));

    /* Mechanism "external": always enabled. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_MECHANISM],
                            "external", 1);
    LONGS_EQUAL(1, irc_server_sasl_enabled (server));

    /* Mechanism "ecdsa-nist256p-challenge": username and key required. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_MECHANISM],
                            "ecdsa-nist256p-challenge", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                            "", 1);
    LONGS_EQUAL(0, irc_server_sasl_enabled (server));
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_USERNAME],
                            "alice", 1);
    LONGS_EQUAL(0, irc_server_sasl_enabled (server));
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_KEY],
                            "/path/key.pem", 1);
    LONGS_EQUAL(1, irc_server_sasl_enabled (server));

    /* Mechanism "scram-sha-256": username and password required. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_MECHANISM],
                            "scram-sha-256", 1);
    LONGS_EQUAL(0, irc_server_sasl_enabled (server));
    server->sasl_temp_password = strdup ("temp");
    LONGS_EQUAL(1, irc_server_sasl_enabled (server));

    irc_server_free (server);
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
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS], "off", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ADDRESSES],
                            "host1/1001,host2/1002,host3", 1);

    irc_server_set_index_current_address (server, 1);
    LONGS_EQUAL(3, server->addresses_count);
    LONGS_EQUAL(1, server->index_current_address);
    STRCMP_EQUAL("host2", server->current_address);
    LONGS_EQUAL(1002, server->current_port);

    /* Current retry is saved for the previous address. */
    server->current_retry = 5;
    irc_server_set_index_current_address (server, 2);
    LONGS_EQUAL(2, server->index_current_address);
    STRCMP_EQUAL("host3", server->current_address);
    LONGS_EQUAL(6667, server->current_port);
    LONGS_EQUAL(0, server->current_retry);
    LONGS_EQUAL(5, server->retry_array[1]);

    /* Index modulo number of addresses, retry of the address is restored. */
    irc_server_set_index_current_address (server, 4);
    LONGS_EQUAL(1, server->index_current_address);
    STRCMP_EQUAL("host2", server->current_address);
    LONGS_EQUAL(5, server->current_retry);

    /* Retries of all addresses are kept when switching addresses. */
    server->current_retry = 7;
    irc_server_set_index_current_address (server, 0);
    LONGS_EQUAL(0, server->current_retry);
    irc_server_set_index_current_address (server, 2);
    irc_server_set_index_current_address (server, 1);
    LONGS_EQUAL(7, server->current_retry);

    /* TLS changed: ports are updated, retries are kept. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS], "on", 1);
    irc_server_set_index_current_address (server, 2);
    LONGS_EQUAL(6697, server->current_port);
    LONGS_EQUAL(7, server->retry_array[1]);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS], "off", 1);
    irc_server_set_index_current_address (server, 1);
    LONGS_EQUAL(1002, server->current_port);
    LONGS_EQUAL(7, server->current_retry);

    /* Evaluated addresses changed: index is reset to 0. */
    setenv ("WEECHAT_TEST_IRC_ADDRESSES", "host1,host2", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ADDRESSES],
                            "${env:WEECHAT_TEST_IRC_ADDRESSES}", 1);
    irc_server_set_index_current_address (server, 1);
    LONGS_EQUAL(2, server->addresses_count);
    LONGS_EQUAL(1, server->index_current_address);
    STRCMP_EQUAL("host2", server->current_address);
    setenv ("WEECHAT_TEST_IRC_ADDRESSES", "other1,other2,other3", 1);
    irc_server_set_index_current_address (server, 1);
    LONGS_EQUAL(3, server->addresses_count);
    LONGS_EQUAL(0, server->index_current_address);
    STRCMP_EQUAL("other1", server->current_address);
    LONGS_EQUAL(0, server->current_retry);
    unsetenv ("WEECHAT_TEST_IRC_ADDRESSES");

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_set_nicks
 */

TEST(IrcServer, SetNicks)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* NULL or empty value: default nicks. */
    irc_server_set_nicks (server, NULL);
    LONGS_EQUAL(5, server->nicks_count);
    STRCMP_EQUAL("weechat1", server->nicks_array[0]);
    STRCMP_EQUAL("weechat5", server->nicks_array[4]);

    irc_server_set_nicks (server, "alice");
    LONGS_EQUAL(1, server->nicks_count);
    STRCMP_EQUAL("alice", server->nicks_array[0]);

    /* Separators are stripped and collapsed, value is evaluated. */
    irc_server_set_nicks (server, ",alice,bob,,${server},");
    LONGS_EQUAL(3, server->nicks_count);
    STRCMP_EQUAL("alice", server->nicks_array[0]);
    STRCMP_EQUAL("bob", server->nicks_array[1]);
    STRCMP_EQUAL("server1", server->nicks_array[2]);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_set_nick
 */

TEST(IrcServer, SetNick)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;

    run_cmd_quiet ("/mute /server add test_nick fake:127.0.0.1");
    run_cmd_quiet ("/connect test_nick");
    server = irc_server_search ("test_nick");
    CHECK(server);
    CHECK(server->buffer);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);

    irc_server_set_nick (server, "alice");
    STRCMP_EQUAL("alice", server->nick);
    STRCMP_EQUAL("alice", gui_buffer_get_string (server->buffer, "localvar_nick"));
    STRCMP_EQUAL("alice", gui_buffer_get_string (channel->buffer, "localvar_nick"));

    /* Same nick: no change. */
    irc_server_set_nick (server, "alice");
    STRCMP_EQUAL("alice", server->nick);

    irc_server_set_nick (server, "bob");
    STRCMP_EQUAL("bob", server->nick);
    STRCMP_EQUAL("bob", gui_buffer_get_string (server->buffer, "localvar_nick"));
    STRCMP_EQUAL("bob", gui_buffer_get_string (channel->buffer, "localvar_nick"));

    /* No nick: local variable removed. */
    irc_server_set_nick (server, NULL);
    POINTERS_EQUAL(NULL, server->nick);
    POINTERS_EQUAL(NULL, gui_buffer_get_string (server->buffer, "localvar_nick"));
    POINTERS_EQUAL(NULL, gui_buffer_get_string (channel->buffer, "localvar_nick"));

    /* Local variable removed on disconnection. */
    irc_server_set_nick (server, "alice");
    STRCMP_EQUAL("alice", gui_buffer_get_string (server->buffer, "localvar_nick"));
    irc_server_disconnect (server, 0, 0);
    POINTERS_EQUAL(NULL, server->nick);
    POINTERS_EQUAL(NULL, gui_buffer_get_string (server->buffer, "localvar_nick"));
    POINTERS_EQUAL(NULL, gui_buffer_get_string (channel->buffer, "localvar_nick"));

    run_cmd_quiet ("/mute /server del test_nick");
}

/*
 * Test functions:
 *   irc_server_set_host
 */

TEST(IrcServer, SetHost)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;

    run_cmd_quiet ("/mute /server add test_host fake:127.0.0.1");
    run_cmd_quiet ("/connect test_host");
    server = irc_server_search ("test_host");
    CHECK(server);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);

    irc_server_set_host (server, NULL);
    POINTERS_EQUAL(NULL, server->host);

    irc_server_set_host (server, "user@host");
    STRCMP_EQUAL("user@host", server->host);
    STRCMP_EQUAL("user@host",
                 gui_buffer_get_string (server->buffer, "localvar_host"));
    STRCMP_EQUAL("user@host",
                 gui_buffer_get_string (channel->buffer, "localvar_host"));

    /* Same host: no change. */
    irc_server_set_host (server, "user@host");
    STRCMP_EQUAL("user@host", server->host);

    /* No host: local variable removed. */
    irc_server_set_host (server, NULL);
    POINTERS_EQUAL(NULL, server->host);
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_host"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (channel->buffer, "localvar_host"));

    /* Local variable removed on disconnection. */
    irc_server_set_host (server, "user@host");
    STRCMP_EQUAL("user@host",
                 gui_buffer_get_string (server->buffer, "localvar_host"));
    irc_server_disconnect (server, 0, 0);
    POINTERS_EQUAL(NULL, server->host);
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_host"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (channel->buffer, "localvar_host"));

    run_cmd_quiet ("/mute /server del test_host");
}

/*
 * Test functions:
 *   irc_server_get_nick_index
 */

TEST(IrcServer, GetNickIndex)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    irc_server_set_nicks (server, "alice,bob,carol");

    LONGS_EQUAL(-1, irc_server_get_nick_index (server));
    server->nick = strdup ("bob");
    LONGS_EQUAL(1, irc_server_get_nick_index (server));
    free (server->nick);
    server->nick = strdup ("carol");
    LONGS_EQUAL(2, irc_server_get_nick_index (server));
    free (server->nick);
    server->nick = strdup ("Alice");
    LONGS_EQUAL(-1, irc_server_get_nick_index (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_alternate_nick
 */

TEST(IrcServer, GetAlternateNick)
{
    struct t_irc_server *server;
    const char *nick;
    char expected[64];
    int i;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* Simulate the login: first nick is the one tried first. */
    irc_server_set_nicks (server, "abcde,fghi,jkl");
    server->nick = strdup ("abcde");
    server->nick_first_tried = 0;
    server->nick_alternate_number = -1;

#define WEE_NEXT_NICK(__expected)                                       \
    nick = irc_server_get_alternate_nick (server);                      \
    STRCMP_EQUAL(__expected, nick);                                     \
    if (nick)                                                           \
    {                                                                   \
        free (server->nick);                                            \
        server->nick = strdup (nick);                                   \
    }

    /* Other nicks of the list. */
    WEE_NEXT_NICK("fghi");
    WEE_NEXT_NICK("jkl");

    /* Then "_" added to the first nick, until 9 chars. */
    WEE_NEXT_NICK("abcde_");
    WEE_NEXT_NICK("abcde__");
    WEE_NEXT_NICK("abcde___");
    WEE_NEXT_NICK("abcde____");

    /* Then a number at the end, from 1 to 99. */
    for (i = 1; i <= 99; i++)
    {
        snprintf (expected, sizeof (expected), "abcde%s%d",
                  (i < 10) ? "___" : "__", i);
        WEE_NEXT_NICK(expected);
    }

    /* No more nicks. */
    WEE_NEXT_NICK(NULL);

    /* Alternate nicks disabled: stop after the list of nicks. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_NICKS_ALTERNATE],
                            "off", 1);
    free (server->nick);
    server->nick = strdup ("abcde");
    server->nick_first_tried = 0;
    server->nick_alternate_number = -1;
    WEE_NEXT_NICK("fghi");
    WEE_NEXT_NICK("jkl");
    WEE_NEXT_NICK(NULL);

    /* Nick not in the list: all nicks of the list are tried. */
    config_file_option_reset (server->options[IRC_SERVER_OPTION_NICKS_ALTERNATE],
                              1);
    free (server->nick);
    server->nick = strdup ("other");
    server->nick_first_tried = -1;
    server->nick_alternate_number = -1;
    WEE_NEXT_NICK("abcde");
    WEE_NEXT_NICK("fghi");
    WEE_NEXT_NICK("jkl");
    WEE_NEXT_NICK("abcde_");

    /* First nick longer than 9 chars: truncated, with a number. */
    irc_server_set_nicks (server, "averylongnick");
    free (server->nick);
    server->nick = strdup ("averylongnick");
    server->nick_first_tried = 0;
    server->nick_alternate_number = -1;
    WEE_NEXT_NICK("averylon1");
    WEE_NEXT_NICK("averylon2");

#undef WEE_NEXT_NICK

    irc_server_free (server);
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

    /* Reset with default values already set: no change. */
    irc_server_set_prefix_modes_chars (server, NULL);
    STRCMP_EQUAL(NULL, server->prefix_modes);
    STRCMP_EQUAL(NULL, server->prefix_chars);
    STRCMP_EQUAL("@ ", nick->prefixes);

    /* More prefix chars: nick prefixes are extended. */
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    STRCMP_EQUAL("qaohv", server->prefix_modes);
    STRCMP_EQUAL("~&@%+", server->prefix_chars);
    STRCMP_EQUAL("@    ", nick->prefixes);

    /* Less prefix chars: nick prefixes are truncated. */
    irc_server_set_prefix_modes_chars (server, "(ov)@+");
    STRCMP_EQUAL("ov", server->prefix_modes);
    STRCMP_EQUAL("@+", server->prefix_chars);
    STRCMP_EQUAL("@ ", nick->prefixes);

    /* Missing prefix chars are replaced by spaces. */
    irc_server_set_prefix_modes_chars (server, "(ohv)@");
    STRCMP_EQUAL("ohv", server->prefix_modes);
    STRCMP_EQUAL("@  ", server->prefix_chars);
    STRCMP_EQUAL("@  ", nick->prefixes);

    /* Too many prefix modes: extra modes and chars are ignored. */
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

    /* No prefix at all. */
    irc_server_set_prefix_modes_chars (server, "()");
    STRCMP_EQUAL("", server->prefix_modes);
    STRCMP_EQUAL("", server->prefix_chars);
    STRCMP_EQUAL("", nick->prefixes);

    /* Reset: default values are used, nick prefixes are extended. */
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
 *   irc_server_multiline_enabled
 */

TEST(IrcServer, MultilineEnabled)
{
    struct t_irc_server *server;

    LONGS_EQUAL(0, irc_server_multiline_enabled (NULL));

    server = irc_server_alloc ("test_multiline");
    CHECK(server);

    LONGS_EQUAL(0, irc_server_multiline_enabled (server));
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    LONGS_EQUAL(0, irc_server_multiline_enabled (server));
    hashtable_set (server->cap_list, "batch", NULL);
    LONGS_EQUAL(1, irc_server_multiline_enabled (server));
    hashtable_remove (server->cap_list, "draft/multiline");
    LONGS_EQUAL(0, irc_server_multiline_enabled (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_caps
 */

TEST(IrcServer, GetCaps)
{
    struct t_irc_server *server;
    char *str;

    POINTERS_EQUAL(NULL, irc_server_get_caps (NULL));

    server = irc_server_alloc ("test_caps");
    CHECK(server);

    POINTERS_EQUAL(NULL, irc_server_get_caps (server));

    hashtable_set (server->cap_list, "server-time", NULL);
    WEE_TEST_STR("server-time", irc_server_get_caps (server));

    hashtable_set (server->cap_list, "sasl", "PLAIN");
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "message-tags", NULL);
    WEE_TEST_STR("batch,message-tags,sasl,server-time",
                 irc_server_get_caps (server));

    hashtable_remove_all (server->cap_list);
    POINTERS_EQUAL(NULL, irc_server_get_caps (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_set_buffer_localvar
 *   irc_server_set_buffer_caps
 *   irc_server_set_buffer_clienttagdeny
 */

TEST(IrcServer, SetBufferCapsClienttagdeny)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;

    /* Test NULL server (no crash). */
    irc_server_set_buffer_caps (NULL);
    irc_server_set_buffer_clienttagdeny (NULL);

    run_cmd_quiet ("/mute /server add test_caps fake:127.0.0.1");
    run_cmd_quiet ("/connect test_caps");
    server = irc_server_search ("test_caps");
    CHECK(server);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);

    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_irc_caps"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (channel->buffer, "localvar_irc_caps"));

    /* Capabilities. */
    hashtable_set (server->cap_list, "server-time", NULL);
    hashtable_set (server->cap_list, "message-tags", NULL);
    irc_server_set_buffer_caps (server);
    STRCMP_EQUAL("message-tags,server-time",
                 gui_buffer_get_string (server->buffer, "localvar_irc_caps"));
    STRCMP_EQUAL("message-tags,server-time",
                 gui_buffer_get_string (channel->buffer, "localvar_irc_caps"));

    /* CLIENTTAGDENY. */
    irc_server_set_clienttagdeny (server, "*,-draft/react");
    STRCMP_EQUAL("*,-draft/react",
                 gui_buffer_get_string (server->buffer,
                                        "localvar_irc_clienttagdeny"));
    STRCMP_EQUAL("*,-draft/react",
                 gui_buffer_get_string (channel->buffer,
                                        "localvar_irc_clienttagdeny"));
    irc_server_set_clienttagdeny (server, NULL);
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer,
                                          "localvar_irc_clienttagdeny"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (channel->buffer,
                                          "localvar_irc_clienttagdeny"));

    /* Local variables removed on disconnection. */
    irc_server_set_clienttagdeny (server, "*");
    STRCMP_EQUAL("*",
                 gui_buffer_get_string (channel->buffer,
                                        "localvar_irc_clienttagdeny"));
    irc_server_disconnect (server, 0, 0);
    POINTERS_EQUAL(NULL, server->clienttagdeny);
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_irc_caps"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (channel->buffer, "localvar_irc_caps"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer,
                                          "localvar_irc_clienttagdeny"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (channel->buffer,
                                          "localvar_irc_clienttagdeny"));

    run_cmd_quiet ("/mute /server del test_caps");
}

/*
 * Test functions:
 *   irc_server_set_lag
 */

TEST(IrcServer, SetLag)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;

    run_cmd_quiet ("/mute /server add test_lag fake:127.0.0.1");
    run_cmd_quiet ("/connect test_lag");
    server = irc_server_search ("test_lag");
    CHECK(server);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);

    /* Lag below the minimum to show (500 ms by default). */
    server->lag = 100;
    irc_server_set_lag (server);
    POINTERS_EQUAL(NULL, gui_buffer_get_string (server->buffer, "localvar_lag"));
    POINTERS_EQUAL(NULL, gui_buffer_get_string (channel->buffer, "localvar_lag"));

    /* Lag with milliseconds. */
    server->lag = 1234;
    server->lag_check_time.tv_sec = 0;
    irc_server_set_lag (server);
    STRCMP_EQUAL("1.234", gui_buffer_get_string (server->buffer, "localvar_lag"));
    STRCMP_EQUAL("1.234", gui_buffer_get_string (channel->buffer, "localvar_lag"));

    /* Lag check in progress: seconds only. */
    server->lag_check_time.tv_sec = 1;
    irc_server_set_lag (server);
    STRCMP_EQUAL("1", gui_buffer_get_string (server->buffer, "localvar_lag"));
    server->lag = 800;
    irc_server_set_lag (server);
    STRCMP_EQUAL("0.800", gui_buffer_get_string (server->buffer, "localvar_lag"));

    /* Back to no lag. */
    server->lag = 0;
    server->lag_check_time.tv_sec = 0;
    irc_server_set_lag (server);
    POINTERS_EQUAL(NULL, gui_buffer_get_string (server->buffer, "localvar_lag"));
    POINTERS_EQUAL(NULL, gui_buffer_get_string (channel->buffer, "localvar_lag"));

    run_cmd_quiet ("/mute /disconnect test_lag");
    run_cmd_quiet ("/mute /server del test_lag");
}

/*
 * Test functions:
 *   irc_server_tls_group_is_pq
 */

TEST(IrcServer, TlsGroupIsPq)
{
    LONGS_EQUAL(0, irc_server_tls_group_is_pq (NULL));
    LONGS_EQUAL(0, irc_server_tls_group_is_pq (""));
    LONGS_EQUAL(0, irc_server_tls_group_is_pq ("X25519"));
    LONGS_EQUAL(0, irc_server_tls_group_is_pq ("SECP256R1"));
    LONGS_EQUAL(0, irc_server_tls_group_is_pq ("ECDHE-RSA"));

    LONGS_EQUAL(1, irc_server_tls_group_is_pq ("X25519-MLKEM768"));
    LONGS_EQUAL(1, irc_server_tls_group_is_pq ("SECP256R1-MLKEM768"));
    LONGS_EQUAL(1, irc_server_tls_group_is_pq ("SECP384R1-MLKEM1024"));
    LONGS_EQUAL(1, irc_server_tls_group_is_pq ("MLKEM768"));
    LONGS_EQUAL(1, irc_server_tls_group_is_pq ("X25519-KYBER768"));
    LONGS_EQUAL(1, irc_server_tls_group_is_pq ("x25519-mlkem768"));
}

/*
 * Test functions:
 *   irc_server_tls_has_group
 *   irc_server_tls_group_name
 *   irc_server_tls_cipher_name
 */

TEST(IrcServer, TlsGroupCipherName)
{
    struct t_test_irc_tls *tls;

    LONGS_EQUAL(0, irc_server_tls_has_group (NULL));
    POINTERS_EQUAL(NULL, irc_server_tls_group_name (NULL));
    POINTERS_EQUAL(NULL, irc_server_tls_cipher_name (NULL));

    /* TLS 1.3 with (EC)DHE: group SECP256R1 */
    tls = test_irc_server_tls_new (
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    LONGS_EQUAL(1, irc_server_tls_has_group (tls->client.session));
    STRCMP_EQUAL("SECP256R1", irc_server_tls_group_name (tls->client.session));
    STRCMP_EQUAL("SECP256R1", irc_server_tls_group_name (tls->server.session));
    STRCMP_EQUAL("AES-128-GCM",
                 irc_server_tls_cipher_name (tls->client.session));
    test_irc_server_tls_free (tls);

    /* TLS 1.2 with ECDHE: group SECP384R1 */
    tls = test_irc_server_tls_new (
        "NORMAL:-VERS-ALL:+VERS-TLS1.2:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-256-CBC:-MAC-ALL:+SHA384:"
        "-GROUP-ALL:+GROUP-SECP384R1");
    CHECK(tls);
    LONGS_EQUAL(1, irc_server_tls_has_group (tls->client.session));
    STRCMP_EQUAL("SECP384R1", irc_server_tls_group_name (tls->client.session));
    STRCMP_EQUAL("AES-256-CBC",
                 irc_server_tls_cipher_name (tls->client.session));
    test_irc_server_tls_free (tls);

    /* TLS 1.2 without (EC)DHE: no group, name of key exchange algorithm */
    tls = test_irc_server_tls_new (
        "NORMAL:-VERS-ALL:+VERS-TLS1.2:-KX-ALL:+PSK:"
        "-CIPHER-ALL:+AES-256-GCM");
    CHECK(tls);
    LONGS_EQUAL(0, irc_server_tls_has_group (tls->client.session));
    STRCMP_EQUAL("PSK", irc_server_tls_group_name (tls->client.session));
    STRCMP_EQUAL("AES-256-GCM",
                 irc_server_tls_cipher_name (tls->client.session));
    test_irc_server_tls_free (tls);
}

/*
 * Test functions:
 *   irc_server_set_localvar
 *   irc_server_set_tls_version
 */

TEST(IrcServer, SetTlsVersion)
{
    struct t_irc_server *server;
    struct t_test_irc_tls *tls;

    run_cmd_quiet ("/mute /server add test_tls fake:127.0.0.1");
    run_cmd_quiet ("/connect test_tls");
    server = irc_server_search ("test_tls");
    CHECK(server);
    CHECK(server->buffer);

    /* Connected without TLS. */
    server->is_connected = 1;
    server->tls_connected = 0;
    irc_server_set_tls_version (server);
    STRCMP_EQUAL("cleartext",
                 gui_buffer_get_string (server->buffer, "localvar_tls_version"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_group"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_cipher"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_pq"));

    /* TLS connected, but no session. */
    server->tls_connected = 1;
    irc_server_set_tls_version (server);
    STRCMP_EQUAL("?",
                 gui_buffer_get_string (server->buffer, "localvar_tls_version"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_group"));
    server->tls_connected = 0;

    /* TLS 1.3 session. */
    tls = test_irc_server_tls_connect (
        server,
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    irc_server_set_tls_version (server);
    STRCMP_EQUAL("TLS1.3",
                 gui_buffer_get_string (server->buffer, "localvar_tls_version"));
    STRCMP_EQUAL("SECP256R1",
                 gui_buffer_get_string (server->buffer, "localvar_tls_group"));
    STRCMP_EQUAL("AES-128-GCM",
                 gui_buffer_get_string (server->buffer, "localvar_tls_cipher"));
    STRCMP_EQUAL("0",
                 gui_buffer_get_string (server->buffer, "localvar_tls_pq"));
    test_irc_server_tls_disconnect (server, tls);

    /* TLS 1.2 session without group. */
    tls = test_irc_server_tls_connect (
        server,
        "NORMAL:-VERS-ALL:+VERS-TLS1.2:-KX-ALL:+PSK:"
        "-CIPHER-ALL:+AES-256-GCM");
    CHECK(tls);
    irc_server_set_tls_version (server);
    STRCMP_EQUAL("TLS1.2",
                 gui_buffer_get_string (server->buffer, "localvar_tls_version"));
    STRCMP_EQUAL("PSK",
                 gui_buffer_get_string (server->buffer, "localvar_tls_group"));
    STRCMP_EQUAL("AES-256-GCM",
                 gui_buffer_get_string (server->buffer, "localvar_tls_cipher"));
    STRCMP_EQUAL("0",
                 gui_buffer_get_string (server->buffer, "localvar_tls_pq"));
    test_irc_server_tls_disconnect (server, tls);

    /* Disconnected: local variables are removed. */
    irc_server_set_tls_version (server);
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_version"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_group"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_cipher"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (server->buffer, "localvar_tls_pq"));

    run_cmd_quiet ("/mute /disconnect test_tls");
    run_cmd_quiet ("/mute /server del test_tls");
}

/*
 * Test functions:
 *   irc_server_get_prefix_modes
 */

TEST(IrcServer, GetPrefixModes)
{
    struct t_irc_server *server;

    STRCMP_EQUAL("ov", irc_server_get_prefix_modes (NULL));

    server = irc_server_alloc ("server1");
    CHECK(server);
    STRCMP_EQUAL("ov", irc_server_get_prefix_modes (server));
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    STRCMP_EQUAL("qaohv", irc_server_get_prefix_modes (server));
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_prefix_chars
 */

TEST(IrcServer, GetPrefixChars)
{
    struct t_irc_server *server;

    STRCMP_EQUAL("@+", irc_server_get_prefix_chars (NULL));

    server = irc_server_alloc ("server1");
    CHECK(server);
    STRCMP_EQUAL("@+", irc_server_get_prefix_chars (server));
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    STRCMP_EQUAL("~&@%+", irc_server_get_prefix_chars (server));
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_prefix_mode_index
 */

TEST(IrcServer, GetPrefixModeIndex)
{
    struct t_irc_server *server;

    LONGS_EQUAL(-1, irc_server_get_prefix_mode_index (NULL, 'o'));

    server = irc_server_alloc ("server1");
    CHECK(server);
    LONGS_EQUAL(0, irc_server_get_prefix_mode_index (server, 'o'));
    LONGS_EQUAL(1, irc_server_get_prefix_mode_index (server, 'v'));
    LONGS_EQUAL(-1, irc_server_get_prefix_mode_index (server, 'h'));
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    LONGS_EQUAL(0, irc_server_get_prefix_mode_index (server, 'q'));
    LONGS_EQUAL(3, irc_server_get_prefix_mode_index (server, 'h'));
    LONGS_EQUAL(4, irc_server_get_prefix_mode_index (server, 'v'));
    LONGS_EQUAL(-1, irc_server_get_prefix_mode_index (server, 'x'));
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_prefix_char_index
 */

TEST(IrcServer, GetPrefixCharIndex)
{
    struct t_irc_server *server;

    LONGS_EQUAL(-1, irc_server_get_prefix_char_index (NULL, '@'));

    server = irc_server_alloc ("server1");
    CHECK(server);
    LONGS_EQUAL(0, irc_server_get_prefix_char_index (server, '@'));
    LONGS_EQUAL(1, irc_server_get_prefix_char_index (server, '+'));
    LONGS_EQUAL(-1, irc_server_get_prefix_char_index (server, '%'));
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    LONGS_EQUAL(0, irc_server_get_prefix_char_index (server, '~'));
    LONGS_EQUAL(3, irc_server_get_prefix_char_index (server, '%'));
    LONGS_EQUAL(-1, irc_server_get_prefix_char_index (server, '!'));
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_prefix_mode_for_char
 */

TEST(IrcServer, GetPrefixModeForChar)
{
    struct t_irc_server *server;

    BYTES_EQUAL(' ', irc_server_get_prefix_mode_for_char (NULL, '@'));

    server = irc_server_alloc ("server1");
    CHECK(server);
    BYTES_EQUAL('o', irc_server_get_prefix_mode_for_char (server, '@'));
    BYTES_EQUAL('v', irc_server_get_prefix_mode_for_char (server, '+'));
    BYTES_EQUAL(' ', irc_server_get_prefix_mode_for_char (server, '%'));
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    BYTES_EQUAL('q', irc_server_get_prefix_mode_for_char (server, '~'));
    BYTES_EQUAL('h', irc_server_get_prefix_mode_for_char (server, '%'));
    BYTES_EQUAL(' ', irc_server_get_prefix_mode_for_char (server, '!'));
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_prefix_char_for_mode
 */

TEST(IrcServer, GetPrefixCharForMode)
{
    struct t_irc_server *server;

    BYTES_EQUAL(' ', irc_server_get_prefix_char_for_mode (NULL, 'o'));

    server = irc_server_alloc ("server1");
    CHECK(server);
    BYTES_EQUAL('@', irc_server_get_prefix_char_for_mode (server, 'o'));
    BYTES_EQUAL('+', irc_server_get_prefix_char_for_mode (server, 'v'));
    BYTES_EQUAL(' ', irc_server_get_prefix_char_for_mode (server, 'h'));
    irc_server_set_prefix_modes_chars (server, "(qaohv)~&@%+");
    BYTES_EQUAL('~', irc_server_get_prefix_char_for_mode (server, 'q'));
    BYTES_EQUAL('%', irc_server_get_prefix_char_for_mode (server, 'h'));
    BYTES_EQUAL(' ', irc_server_get_prefix_char_for_mode (server, 'x'));
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_cap_multi_prefix_enabled
 */

TEST(IrcServer, CapMultiPrefixEnabled)
{
    struct t_irc_server *server;

    LONGS_EQUAL(0, irc_server_cap_multi_prefix_enabled (NULL));

    server = irc_server_alloc ("server1");
    CHECK(server);

    LONGS_EQUAL(0, irc_server_cap_multi_prefix_enabled (server));

    hashtable_set (server->cap_list, "away-notify", NULL);
    LONGS_EQUAL(0, irc_server_cap_multi_prefix_enabled (server));

    hashtable_set (server->cap_list, "multi-prefix", NULL);
    LONGS_EQUAL(1, irc_server_cap_multi_prefix_enabled (server));

    hashtable_remove (server->cap_list, "multi-prefix");
    LONGS_EQUAL(0, irc_server_cap_multi_prefix_enabled (server));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_chanmodes
 */

TEST(IrcServer, GetChanmodes)
{
    struct t_irc_server *server;

    STRCMP_EQUAL("beI,k,l", irc_server_get_chanmodes (NULL));

    server = irc_server_alloc ("server1");
    CHECK(server);
    STRCMP_EQUAL("beI,k,l", irc_server_get_chanmodes (server));
    server->chanmodes = strdup ("eIbq,k,flj,CFLMPQScgimnprstuz");
    STRCMP_EQUAL("eIbq,k,flj,CFLMPQScgimnprstuz",
                 irc_server_get_chanmodes (server));
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_prefix_char_statusmsg
 */

TEST(IrcServer, PrefixCharStatusmsg)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* No STATUSMSG: prefix chars are used. */
    LONGS_EQUAL(1, irc_server_prefix_char_statusmsg (server, '@'));
    LONGS_EQUAL(1, irc_server_prefix_char_statusmsg (server, '+'));
    LONGS_EQUAL(0, irc_server_prefix_char_statusmsg (server, '%'));
    LONGS_EQUAL(0, irc_server_prefix_char_statusmsg (server, '#'));

    /* STATUSMSG is used if defined. */
    free (server->isupport);
    server->isupport = strdup ("CHANTYPES=# STATUSMSG=@% PREFIX=(ov)@+");
    LONGS_EQUAL(1, irc_server_prefix_char_statusmsg (server, '@'));
    LONGS_EQUAL(1, irc_server_prefix_char_statusmsg (server, '%'));
    LONGS_EQUAL(0, irc_server_prefix_char_statusmsg (server, '+'));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_max_modes
 */

TEST(IrcServer, GetMaxModes)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

#define WEE_CHECK_MAX_MODES(__expected, __isupport)                     \
    free (server->isupport);                                            \
    server->isupport = strdup (__isupport);                             \
    LONGS_EQUAL(__expected, irc_server_get_max_modes (server));

    /* Default is 4. */
    WEE_CHECK_MAX_MODES(4, "");
    WEE_CHECK_MAX_MODES(4, "MODES");
    WEE_CHECK_MAX_MODES(4, "MODES=");
    WEE_CHECK_MAX_MODES(4, "MODES=abc");

    WEE_CHECK_MAX_MODES(1, "MODES=1");
    WEE_CHECK_MAX_MODES(6, "CHANTYPES=# MODES=6 NETWORK=test");
    WEE_CHECK_MAX_MODES(128, "MODES=128");

    /* Min is 1, max is 128. */
    WEE_CHECK_MAX_MODES(1, "MODES=0");
    WEE_CHECK_MAX_MODES(1, "MODES=-5");
    WEE_CHECK_MAX_MODES(128, "MODES=129");
    WEE_CHECK_MAX_MODES(128, "MODES=99999");

#undef WEE_CHECK_MAX_MODES

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_get_default_msg
 */

TEST(IrcServer, GetDefaultMsg)
{
    struct t_irc_server *server;
    char *str, *version, expected[256];

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->nick = strdup ("alice");

    WEE_TEST_STR("", irc_server_get_default_msg ("", server, NULL, NULL));
    WEE_TEST_STR("bye", irc_server_get_default_msg ("bye", server, NULL, NULL));

    /* Deprecated "%v": replaced by WeeChat version. */
    version = hook_info_get (NULL, "version", "");
    CHECK(version);
    snprintf (expected, sizeof (expected), "WeeChat %s", version);
    WEE_TEST_STR(expected,
                 irc_server_get_default_msg ("WeeChat %v", server, NULL, NULL));
    free (version);

    /* "%v" not replaced if there is an expression. */
    WEE_TEST_STR("%v server1",
                 irc_server_get_default_msg ("%v ${server}", server,
                                             NULL, NULL));

    /* Variables: server, channel, nick, target. */
    WEE_TEST_STR("server1//alice/",
                 irc_server_get_default_msg (
                     "${server}/${channel}/${nick}/${target}", server,
                     NULL, NULL));
    WEE_TEST_STR("server1/#test/alice/bob",
                 irc_server_get_default_msg (
                     "${server}/${channel}/${nick}/${target}", server,
                     "#test", "bob"));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_has_channels
 */

TEST(IrcServer, HasChannels)
{
    struct t_irc_server *server;

    LONGS_EQUAL(0, irc_server_has_channels (NULL));

    run_cmd_quiet ("/mute /server add test_channels fake:127.0.0.1");
    run_cmd_quiet ("/connect test_channels");
    server = irc_server_search ("test_channels");
    CHECK(server);

    LONGS_EQUAL(0, irc_server_has_channels (server));

    /* A private buffer is not a channel. */
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0));
    LONGS_EQUAL(0, irc_server_has_channels (server));

    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0));
    LONGS_EQUAL(1, irc_server_has_channels (server));

    run_cmd_quiet ("/mute /disconnect test_channels");
    run_cmd_quiet ("/mute /server del test_channels");
}

/*
 * Test functions:
 *   irc_server_alloc
 */

TEST(IrcServer, Alloc)
{
    struct t_irc_server *server;
    int i;

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* Another server with same name is not allowed. */
    POINTERS_EQUAL(NULL, irc_server_alloc ("server1"));

    POINTERS_EQUAL(server, irc_server_search ("server1"));
    POINTERS_EQUAL(server, last_irc_server);
    STRCMP_EQUAL("server1", server->name);
    LONGS_EQUAL(0, server->fake_server);
    LONGS_EQUAL(-1, server->sock);
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(0, server->addresses_count);
    POINTERS_EQUAL(NULL, server->nick);
    LONGS_EQUAL(-1, server->nick_alternate_number);
    CHECK(server->cap_ls);
    CHECK(server->cap_list);
    LONGS_EQUAL(IRC_SERVER_CASEMAPPING_RFC1459, server->casemapping);
    POINTERS_EQUAL(NULL, server->buffer);
    POINTERS_EQUAL(NULL, server->channels);
    for (i = 0; i < IRC_SERVER_NUM_OUTQUEUES_PRIO; i++)
    {
        POINTERS_EQUAL(NULL, server->outqueue[i]);
    }

    /* Options are created, without value (inherited from defaults). */
    for (i = 0; i < IRC_SERVER_NUM_OPTIONS; i++)
    {
        CHECK(server->options[i]);
    }
    LONGS_EQUAL(1, config_file_option_is_null (
                    server->options[IRC_SERVER_OPTION_NICKS]));

    irc_server_free (server);
    POINTERS_EQUAL(NULL, irc_server_search ("server1"));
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

    /* Address */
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

    /* Address/port */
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

    /* Address/port, IPv6 */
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

    /* Address, TLS */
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

    /* Address, IPv6, TLS */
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

    /* Address/port, TLS */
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

    /* Address, nick */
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

    /* Address, nick, password */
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

    /* Address, nick, password, channels */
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

    /* "${" is escaped in options (they must not be evaluated). */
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
    struct t_irc_server *server;
    char *argv[] = { (char *)"-tls", (char *)"-noautoconnect",
                     (char *)"-nicks=alice,bob", (char *)"not_an_option",
                     (char *)"-unknown", (char *)"-nounknown",
                     (char *)"-autojoin_delay=invalid", NULL };

    server = irc_server_alloc ("server1");
    CHECK(server);

    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS], "off", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTOCONNECT],
                            "on", 1);

    irc_server_apply_command_line_options (server, 0, argv);
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));

    irc_server_apply_command_line_options (server, 7, argv);
    LONGS_EQUAL(1, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_TLS]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(server->options[IRC_SERVER_OPTION_AUTOCONNECT]));
    STRCMP_EQUAL("alice,bob",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_add
 */

TEST(IrcServer, OutqueueAdd)
{
    struct t_irc_server *server;
    struct t_irc_outqueue *ptr_outqueue;

    server = irc_server_alloc ("server1");
    CHECK(server);

    irc_server_outqueue_add (server, 1, "PRIVMSG", "PRIVMSG #a :1",
                             "PRIVMSG #a :1 (modified)\r\n", 1, "tag1", NULL);
    irc_server_outqueue_add (server, 1, NULL, NULL, "TEST\r\n", 0, NULL, NULL);

    ptr_outqueue = server->outqueue[1];
    CHECK(ptr_outqueue);
    STRCMP_EQUAL("PRIVMSG", ptr_outqueue->command);
    STRCMP_EQUAL("PRIVMSG #a :1", ptr_outqueue->message_before_mod);
    STRCMP_EQUAL("PRIVMSG #a :1 (modified)\r\n",
                 ptr_outqueue->message_after_mod);
    LONGS_EQUAL(1, ptr_outqueue->modified);
    STRCMP_EQUAL("tag1", ptr_outqueue->tags);
    POINTERS_EQUAL(NULL, ptr_outqueue->prev_outqueue);

    /* Unknown command. */
    ptr_outqueue = ptr_outqueue->next_outqueue;
    CHECK(ptr_outqueue);
    STRCMP_EQUAL("unknown", ptr_outqueue->command);
    POINTERS_EQUAL(NULL, ptr_outqueue->message_before_mod);
    POINTERS_EQUAL(NULL, ptr_outqueue->tags);
    POINTERS_EQUAL(ptr_outqueue, server->last_outqueue[1]);
    POINTERS_EQUAL(NULL, ptr_outqueue->next_outqueue);

    /* Other queues are empty. */
    POINTERS_EQUAL(NULL, server->outqueue[0]);
    POINTERS_EQUAL(NULL, server->outqueue[2]);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_free
 */

TEST(IrcServer, OutqueueFree)
{
    struct t_irc_server *server;
    struct t_irc_outqueue *msg1, *msg2, *msg3;

    server = irc_server_alloc ("server1");
    CHECK(server);

    irc_server_outqueue_free (NULL, 0, NULL);
    irc_server_outqueue_free (server, 0, NULL);

    irc_server_outqueue_add (server, 2, "A", NULL, "A\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 2, "B", NULL, "B\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 2, "C", NULL, "C\r\n", 0, NULL, NULL);
    msg1 = server->outqueue[2];
    msg2 = msg1->next_outqueue;
    msg3 = msg2->next_outqueue;

    /* Free message in the middle. */
    irc_server_outqueue_free (server, 2, msg2);
    POINTERS_EQUAL(msg1, server->outqueue[2]);
    POINTERS_EQUAL(msg3, msg1->next_outqueue);
    POINTERS_EQUAL(msg1, msg3->prev_outqueue);

    /* Free last message. */
    irc_server_outqueue_free (server, 2, msg3);
    POINTERS_EQUAL(msg1, server->last_outqueue[2]);
    POINTERS_EQUAL(NULL, msg1->next_outqueue);

    /* Free first (and only) message. */
    irc_server_outqueue_free (server, 2, msg1);
    POINTERS_EQUAL(NULL, server->outqueue[2]);
    POINTERS_EQUAL(NULL, server->last_outqueue[2]);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_free_all
 */

TEST(IrcServer, OutqueueFreeAll)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    irc_server_outqueue_free_all (server, 0);

    irc_server_outqueue_add (server, 0, "A", NULL, "A\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 0, "B", NULL, "B\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 1, "C", NULL, "C\r\n", 0, NULL, NULL);
    irc_server_outqueue_free_all (server, 0);
    POINTERS_EQUAL(NULL, server->outqueue[0]);
    POINTERS_EQUAL(NULL, server->last_outqueue[0]);
    CHECK(server->outqueue[1]);

    irc_server_free (server);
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

    /* No certificate. */
    irc_server_free_tls_cert (server);
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* Certificate and key. */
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

    /* Raw messages of the server are freed with the server. */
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
    struct t_irc_server *server, *server2;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;
    config_file_option_set (server->options[IRC_SERVER_OPTION_NICKS],
                            "alice,bob", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "500", 1);

    /* Copy to an existing server: not allowed. */
    POINTERS_EQUAL(NULL, irc_server_copy (server, "server1"));

    server2 = irc_server_copy (server, "server2");
    CHECK(server2);
    STRCMP_EQUAL("server2", server2->name);
    LONGS_EQUAL(1, server2->fake_server);
    STRCMP_EQUAL("alice,bob",
                 CONFIG_STRING(server2->options[IRC_SERVER_OPTION_NICKS]));
    LONGS_EQUAL(500, CONFIG_INTEGER(server2->options[IRC_SERVER_OPTION_ANTI_FLOOD]));

    /* Options not set are not copied (still inherited from defaults). */
    LONGS_EQUAL(1, config_file_option_is_null (
                    server2->options[IRC_SERVER_OPTION_PASSWORD]));

    /* Options are independent. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_NICKS],
                            "carol", 1);
    STRCMP_EQUAL("alice,bob",
                 CONFIG_STRING(server2->options[IRC_SERVER_OPTION_NICKS]));

    irc_server_free (server2);
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_rename
 */

TEST(IrcServer, Rename)
{
    struct t_irc_server *server, *server2;
    struct t_irc_channel *channel;

    server2 = irc_server_alloc ("test_rename2");
    CHECK(server2);

    run_cmd_quiet ("/mute /server add test_rename fake:127.0.0.1 "
                   "-nicks=alice");
    run_cmd_quiet ("/connect test_rename");
    server = irc_server_search ("test_rename");
    CHECK(server);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);

    /* Rename to an existing server: not allowed. */
    LONGS_EQUAL(0, irc_server_rename (server, "test_rename2"));
    STRCMP_EQUAL("test_rename", server->name);

    LONGS_EQUAL(1, irc_server_rename (server, "test_renamed"));
    STRCMP_EQUAL("test_renamed", server->name);
    POINTERS_EQUAL(server, irc_server_search ("test_renamed"));
    POINTERS_EQUAL(NULL, irc_server_search ("test_rename"));

    /* Options are renamed. */
    POINTERS_EQUAL(NULL, test_irc_server_search_option ("irc.server.test_rename.nicks"));
    POINTERS_EQUAL(server->options[IRC_SERVER_OPTION_NICKS],
                   test_irc_server_search_option ("irc.server.test_renamed.nicks"));
    STRCMP_EQUAL("alice",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));

    /* Buffers are renamed. */
    STRCMP_EQUAL("server.test_renamed",
                 gui_buffer_get_string (server->buffer, "name"));
    STRCMP_EQUAL("test_renamed",
                 gui_buffer_get_string (server->buffer, "short_name"));
    STRCMP_EQUAL("test_renamed",
                 gui_buffer_get_string (server->buffer, "localvar_server"));
    STRCMP_EQUAL("irc.test_renamed",
                 gui_buffer_get_string (server->buffer,
                                        "localvar_charset_modifier"));
    STRCMP_EQUAL("test_renamed.#test",
                 gui_buffer_get_string (channel->buffer, "name"));
    STRCMP_EQUAL("test_renamed",
                 gui_buffer_get_string (channel->buffer, "localvar_server"));

    run_cmd_quiet ("/mute /disconnect test_renamed");
    run_cmd_quiet ("/mute /server del test_renamed");
    irc_server_free (server2);
}

/*
 * Test functions:
 *   irc_server_reorder
 */

TEST(IrcServer, Reorder)
{
    struct t_irc_server *server1, *server2, *server3;
    const char *servers1[] = { "test_reorder3", "test_reorder1" };
    const char *servers2[] = { "unknown", "test_reorder2" };

    /* Servers added in the tests are freed, so the list is empty. */
    POINTERS_EQUAL(NULL, irc_servers);

    server1 = irc_server_alloc ("test_reorder1");
    server2 = irc_server_alloc ("test_reorder2");
    server3 = irc_server_alloc ("test_reorder3");
    CHECK(server1 && server2 && server3);

    LONGS_EQUAL(0, irc_server_reorder (NULL, 0));
    LONGS_EQUAL(0, irc_server_reorder (servers1, 0));

    /* Move server3 to first position, server1 is then the second one. */
    LONGS_EQUAL(1, irc_server_reorder (servers1, 2));
    POINTERS_EQUAL(server3, irc_servers);
    POINTERS_EQUAL(server1, server3->next_server);
    POINTERS_EQUAL(server2, server1->next_server);
    POINTERS_EQUAL(NULL, server2->next_server);
    POINTERS_EQUAL(server2, last_irc_server);
    POINTERS_EQUAL(NULL, server3->prev_server);
    POINTERS_EQUAL(server3, server1->prev_server);
    POINTERS_EQUAL(server1, server2->prev_server);

    /* Same order: nothing moved. */
    LONGS_EQUAL(0, irc_server_reorder (servers1, 2));

    /* Unknown server is ignored. */
    LONGS_EQUAL(1, irc_server_reorder (servers2, 2));
    POINTERS_EQUAL(server2, irc_servers);
    POINTERS_EQUAL(server3, server2->next_server);
    POINTERS_EQUAL(server1, server3->next_server);
    POINTERS_EQUAL(server1, last_irc_server);

    irc_server_free (server1);
    irc_server_free (server2);
    irc_server_free (server3);
}

/*
 * Test functions:
 *   irc_server_send_signal
 */

TEST(IrcServer, SendSignal)
{
    struct t_irc_server *server;
    struct t_hook *hook;

    server = irc_server_alloc ("server1");
    CHECK(server);

    hook = hook_signal (NULL, "server1,irc_*", &test_irc_server_signal_cb,
                        NULL, NULL);
    CHECK(hook);

    test_irc_server_signal_reset ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_send_signal (server, "irc_out", "PRIVMSG",
                                        "PRIVMSG #test :hello", NULL));
    STRCMP_EQUAL("server1,irc_out_PRIVMSG", test_irc_server_signal);
    STRCMP_EQUAL("PRIVMSG #test :hello", test_irc_server_signal_data);

    /* With tags. */
    test_irc_server_signal_reset ();
    irc_server_send_signal (server, "irc_outtags", "PRIVMSG",
                            "PRIVMSG #test :hello", "tag1,tag2");
    STRCMP_EQUAL("server1,irc_outtags_PRIVMSG", test_irc_server_signal);
    STRCMP_EQUAL("tag1,tag2;PRIVMSG #test :hello",
                 test_irc_server_signal_data);

    unhook (hook);
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_send
 */

TEST(IrcServer, Send)
{
    struct t_irc_server *server;

    LONGS_EQUAL(0, irc_server_send (NULL, "test", 4));

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* Fake server: data is not sent, but considered as sent. */
    server->fake_server = 1;
    LONGS_EQUAL(4, irc_server_send (server, "test", 4));

    /* Empty buffer: nothing sent. */
    server->fake_server = 0;
    LONGS_EQUAL(0, irc_server_send (server, "test", 0));
    LONGS_EQUAL(0, irc_server_send (server, "test", -1));

    /* Invalid socket: error. */
    LONGS_EQUAL(-1, irc_server_send (server, "test", 4));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_set_send_default_tags
 */

TEST(IrcServer, SetSendDefaultTags)
{
    char *str;

    POINTERS_EQUAL(NULL, irc_server_get_tags_to_send (NULL));

    irc_server_set_send_default_tags ("default1,default2");
    WEE_TEST_STR("default1,default2", irc_server_get_tags_to_send (NULL));
    irc_server_set_send_default_tags (NULL);
    POINTERS_EQUAL(NULL, irc_server_get_tags_to_send (NULL));
}

/*
 * Test functions:
 *   irc_server_get_tags_to_send
 */

TEST(IrcServer, GetTagsToSend)
{
    char *str;

    irc_server_set_send_default_tags (NULL);
    POINTERS_EQUAL(NULL, irc_server_get_tags_to_send (NULL));
    WEE_TEST_STR("", irc_server_get_tags_to_send (""));
    WEE_TEST_STR("tag1,tag2", irc_server_get_tags_to_send ("tag1,tag2"));

    irc_server_set_send_default_tags ("default");
    WEE_TEST_STR("default", irc_server_get_tags_to_send (NULL));
    WEE_TEST_STR("tag1,default", irc_server_get_tags_to_send ("tag1"));
    irc_server_set_send_default_tags (NULL);
}

/*
 * Test functions:
 *   irc_server_outqueue_all_empty
 */

TEST(IrcServer, OutqueueAllEmpty)
{
    struct t_irc_server *server;
    int i;

    server = irc_server_alloc ("server1");
    CHECK(server);

    LONGS_EQUAL(1, irc_server_outqueue_all_empty (server));
    for (i = 0; i < IRC_SERVER_NUM_OUTQUEUES_PRIO; i++)
    {
        irc_server_outqueue_add (server, i, "PING", NULL, "PING :x\r\n",
                                 0, NULL, NULL);
        LONGS_EQUAL(0, irc_server_outqueue_all_empty (server));
        irc_server_outqueue_free_all (server, i);
        LONGS_EQUAL(1, irc_server_outqueue_all_empty (server));
    }

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_timer_cb
 */

TEST(IrcServer, OutqueueTimerCb)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;

    irc_server_outqueue_add (server, 1, "A", NULL, "A\r\n", 0, NULL, NULL);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_outqueue_timer_cb (server, NULL, 0));
    POINTERS_EQUAL(NULL, server->outqueue[1]);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_timer_remove
 */

TEST(IrcServer, OutqueueTimerRemove)
{
    struct t_irc_server *server;

    irc_server_outqueue_timer_remove (NULL);

    server = irc_server_alloc ("server1");
    CHECK(server);

    irc_server_outqueue_timer_remove (server);
    POINTERS_EQUAL(NULL, server->hook_timer_anti_flood);

    irc_server_outqueue_timer_add (server);
    CHECK(server->hook_timer_anti_flood);
    irc_server_outqueue_timer_remove (server);
    POINTERS_EQUAL(NULL, server->hook_timer_anti_flood);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_timer_add
 */

TEST(IrcServer, OutqueueTimerAdd)
{
    struct t_irc_server *server;
    struct t_hook *ptr_hook;

    irc_server_outqueue_timer_add (NULL);

    server = irc_server_alloc ("server1");
    CHECK(server);

    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "1500", 1);
    irc_server_outqueue_timer_add (server);
    ptr_hook = server->hook_timer_anti_flood;
    CHECK(ptr_hook);
    LONGS_EQUAL(1500, HOOK_TIMER(ptr_hook, interval));

    /* Timer is replaced. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "300", 1);
    irc_server_outqueue_timer_add (server);
    CHECK(server->hook_timer_anti_flood);
    LONGS_EQUAL(300, HOOK_TIMER(server->hook_timer_anti_flood, interval));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_outqueue_send_one_msg
 */

TEST(IrcServer, OutqueueSendOneMsg)
{
    struct t_irc_server *server;
    struct t_hook *hook;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;

    hook = hook_signal (NULL, "server1,irc_out*", &test_irc_server_signal_cb,
                        NULL, NULL);
    CHECK(hook);

    irc_server_outqueue_send_one_msg (NULL, NULL);
    irc_server_outqueue_send_one_msg (server, NULL);

    irc_server_outqueue_add (server, 1, "PRIVMSG", "PRIVMSG #a :hi",
                             "PRIVMSG #a :hello\r\n", 1, "tag1", NULL);

    test_irc_server_signal_reset ();
    irc_server_outqueue_send_one_msg (server, server->outqueue[1]);
    LONGS_EQUAL(2, test_irc_server_signal_count);

    /* Signals are sent without the final "\r\n". */
    STRCMP_EQUAL("server1,irc_outtags_PRIVMSG", test_irc_server_signal);
    STRCMP_EQUAL("tag1;PRIVMSG #a :hello", test_irc_server_signal_data);

    /* Message is unchanged. */
    STRCMP_EQUAL("PRIVMSG #a :hello\r\n",
                 server->outqueue[1]->message_after_mod);

    /* Message without content after modifier: nothing sent. */
    irc_server_outqueue_add (server, 2, "PING", "PING :x", NULL,
                             1, NULL, NULL);
    test_irc_server_signal_reset ();
    irc_server_outqueue_send_one_msg (server, server->outqueue[2]);
    LONGS_EQUAL(0, test_irc_server_signal_count);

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
    /* Make C++ compiler happy. */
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
    /* Make C++ compiler happy. */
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
    /* Make C++ compiler happy. */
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
    /* Make C++ compiler happy. */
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
        /* Disconnected by the callback: no timer, nothing in queues. */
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

    /* Anti-flood disabled: the message of the callback is sent last. */
    test_irc_server_send_lines ("0", 0, &test_irc_server_signal_sendf_cb,
                                received, sizeof (received));
    STRCMP_EQUAL("PRIVMSG #chan :line1\r\n"
                 "PRIVMSG #chan :line2\r\n"
                 "PRIVMSG #chan :line3\r\n"
                 "PRIVMSG #log :callback\r\n",
                 received);

    /* Anti-flood enabled: first messages are sent in the right order. */
    test_irc_server_send_lines ("2000", 0, &test_irc_server_signal_sendf_cb,
                                received, sizeof (received));
    STRCMP_EQUAL("PRIVMSG #chan :line1\r\n"
                 "PRIVMSG #chan :line2\r\n",
                 received);

    /* Multiline message: the batch is opened, then lines, then closed. */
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

    /* Callback disconnects from the server: only first message is sent. */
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

    /* Make C++ compiler happy. */
    (void) data;
    (void) modifier;
    (void) modifier_data;
    (void) string;

    server = (struct t_irc_server *)pointer;

    /* Disconnect only once (on first message). */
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
            /* Multiline message. */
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

        /* Messages are not sent: there is nothing to display. */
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

    /* Login when already disconnected: nothing is done. */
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
    /* Make C++ compiler happy. */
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
     * Command and message received (or function called if the command is NULL),
     * nicks of server, message displayed for which the callback disconnects.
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
            /* Connection closed by peer. */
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
            /* Another nick must not be searched once disconnected. */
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
     * Signal for which the callback disconnects (NULL if the command executed
     * after connection disconnects), number of signals "irc_server_connected"
     * expected.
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

    /* One call to the print callback and one signal received. */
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
    /* Make C++ compiler happy. */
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
    /* Make C++ compiler happy. */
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
    /* Make C++ compiler happy. */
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

        /* The nick is set on login. */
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
            /* Disconnection by the command. */
            server->lag_next_check = time (NULL) + 3600;
            config_file_option_set (
                server->options[IRC_SERVER_OPTION_COMMAND],
                "/disconnect server1", 1);
        }
        else if (i == 1)
        {
            /* Disconnection by a callback, when checking the lag. */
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
            /* Disconnection by a callback, when joining channels. */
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

    /* Next connection: auto-join is done. */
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

    /* Empty queue: nothing sent. */
    irc_server_outqueue_send_first_msg (server, 1);

    /*
     * Messages B and C are sent by a callback called when A is sent:
     * each message is sent only once.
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

    /* Message with a redirect: started when the message is sent. */
    server->is_connected = 1;
    redirect = irc_redirect_new (server, "whois", "test", 1, NULL, 0, NULL);
    CHECK(redirect);
    irc_server_outqueue_add (server, 1, "WHOIS", NULL, "WHOIS bob\r\n", 0, NULL,
                             redirect);
    irc_server_outqueue_send_first_msg (server, 1);
    LONGS_EQUAL(1, redirect->assigned_to_command);
    STRCMP_EQUAL("WHOIS bob", redirect->command);
    irc_redirect_free_all (server);

    /* Redirect removed by a callback called when the message is sent. */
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
 *   irc_server_outqueue_send
 */

TEST(IrcServer, OutqueueSend)
{
    struct t_irc_server *server;
    struct t_hook *hook;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;

    hook = hook_signal (NULL, "server1,irc_out_*", &test_irc_server_signal_cb,
                        NULL, NULL);
    CHECK(hook);

    /* Empty queues: timer is removed. */
    irc_server_outqueue_timer_add (server);
    irc_server_outqueue_send (server);
    POINTERS_EQUAL(NULL, server->hook_timer_anti_flood);

    /*
     * Anti-flood enabled: one message with immediate priority, then one
     * message with high priority.
     */
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "2000", 1);
    irc_server_outqueue_add (server, 0, "A", NULL, "A\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 0, "B", NULL, "B\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 1, "C", NULL, "C\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 1, "D", NULL, "D\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 2, "E", NULL, "E\r\n", 0, NULL, NULL);
    test_irc_server_signal_reset ();
    irc_server_outqueue_send (server);
    STRCMP_EQUAL("A,C", test_irc_server_signal_commands);
    CHECK(server->hook_timer_anti_flood);

    /* Next call (from timer): next immediate and high priority messages. */
    test_irc_server_signal_reset ();
    irc_server_outqueue_send (server);
    STRCMP_EQUAL("B,D", test_irc_server_signal_commands);

    /* Then one message with low priority. */
    test_irc_server_signal_reset ();
    irc_server_outqueue_send (server);
    STRCMP_EQUAL("E", test_irc_server_signal_commands);
    CHECK(server->hook_timer_anti_flood);

    /* Queues empty: timer is removed. */
    irc_server_outqueue_send (server);
    POINTERS_EQUAL(NULL, server->hook_timer_anti_flood);

    /* Anti-flood disabled: all messages are sent, without timer. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);
    irc_server_outqueue_add (server, 2, "A", NULL, "A\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 1, "B", NULL, "B\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 2, "C", NULL, "C\r\n", 0, NULL, NULL);
    irc_server_outqueue_add (server, 0, "D", NULL, "D\r\n", 0, NULL, NULL);
    test_irc_server_signal_reset ();
    irc_server_outqueue_send (server);
    STRCMP_EQUAL("D,B,A,C", test_irc_server_signal_commands);
    LONGS_EQUAL(1, irc_server_outqueue_all_empty (server));
    POINTERS_EQUAL(NULL, server->hook_timer_anti_flood);

    unhook (hook);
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
 *   irc_server_send_one_msg
 */

TEST(IrcServer, SendOneMsg)
{
    struct t_irc_server *server;
    struct t_hook *hook;

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;

    /* Not connected: immediate priority. */
    irc_server_send_one_msg (server, 0, "PING :1", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[0]);
    STRCMP_EQUAL("PING", server->outqueue[0]->command);
    STRCMP_EQUAL("PING :1\r\n", server->outqueue[0]->message_after_mod);
    POINTERS_EQUAL(NULL, server->outqueue[0]->message_before_mod);
    LONGS_EQUAL(0, server->outqueue[0]->modified);

    /* Message not modified: displayed only once in raw buffer. */
    irc_server_outqueue_send_one_msg (server, server->outqueue[0]);
    CHECK(last_irc_raw_message);
    STRCMP_EQUAL("PING :1", last_irc_raw_message->message);
    LONGS_EQUAL(IRC_RAW_FLAG_SEND, last_irc_raw_message->flags);
    CHECK(!last_irc_raw_message->prev_message
          || (strcmp (last_irc_raw_message->prev_message->message,
                      "PING :1") != 0));
    irc_server_outqueue_free_all (server, 0);

    /* Connected: low priority by default. */
    server->is_connected = 1;
    irc_server_send_one_msg (server, 0, "PING :2", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[2]);
    irc_server_outqueue_free_all (server, 2);

    /* Priority given in flags. */
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_IMMEDIATE,
                             "PING :3", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[0]);
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                             "PING :4", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[1]);
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_LOW,
                             "PING :5", NULL, "PING", NULL, "tag1");
    CHECK(server->outqueue[2]);
    STRCMP_EQUAL("tag1", server->outqueue[2]->tags);
    irc_server_outqueue_free_all (server, 0);
    irc_server_outqueue_free_all (server, 1);
    irc_server_outqueue_free_all (server, 2);

    /* Multiple lines: one message queued per line. */
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                             "PING :a\nPING :b", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[1]);
    STRCMP_EQUAL("PING :a\r\n", server->outqueue[1]->message_after_mod);
    CHECK(server->outqueue[1]->next_outqueue);
    STRCMP_EQUAL("PING :b\r\n",
                 server->outqueue[1]->next_outqueue->message_after_mod);
    irc_server_outqueue_free_all (server, 1);

    /* Message modified by a modifier. */
    hook = hook_modifier (NULL, "irc_out_PING", &test_irc_server_modifier_cb,
                          NULL, NULL);
    CHECK(hook);
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                             "PING :x", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[1]);
    STRCMP_EQUAL("PING :x", server->outqueue[1]->message_before_mod);
    STRCMP_EQUAL("PING :x (modified)\r\n",
                 server->outqueue[1]->message_after_mod);
    LONGS_EQUAL(1, server->outqueue[1]->modified);
    irc_server_outqueue_free_all (server, 1);

    /* Modifier returning the same message: not modified. */
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                             "PING :same", NULL, "PING", NULL, NULL);
    CHECK(server->outqueue[1]);
    POINTERS_EQUAL(NULL, server->outqueue[1]->message_before_mod);
    STRCMP_EQUAL("PING :same\r\n", server->outqueue[1]->message_after_mod);
    LONGS_EQUAL(0, server->outqueue[1]->modified);
    irc_server_outqueue_free_all (server, 1);

    /* Message dropped by a modifier. */
    irc_server_send_one_msg (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                             "PING :drop", NULL, "PING", NULL, NULL);
    POINTERS_EQUAL(NULL, server->outqueue[1]);
    unhook (hook);

    /* "\r" added by a modifier: removed. */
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
 * Test functions:
 *   irc_server_sendf
 */

TEST(IrcServer, Sendf)
{
    struct t_irc_server *server;
    struct t_hook *hook_out1, *hook_out, *hook_mod;
    struct t_arraylist *list;
    char long_text[1024];

    POINTERS_EQUAL(NULL, irc_server_sendf (NULL, 0, NULL, "PING :x"));

    server = irc_server_alloc ("server1");
    CHECK(server);
    server->fake_server = 1;

    hook_out1 = hook_signal (NULL, "server1,irc_out1_*",
                             &test_irc_server_signal_cb, NULL, NULL);
    hook_out = hook_signal (NULL, "server1,irc_out_*",
                            &test_irc_server_signal_cb, NULL, NULL);
    CHECK(hook_out1 && hook_out);

    /* Not connected: message sent immediately. */
    test_irc_server_signal_reset ();
    POINTERS_EQUAL(NULL, irc_server_sendf (server, 0, NULL,
                                           "PRIVMSG %s :%s", "#test", "hello"));
    STRCMP_EQUAL("PRIVMSG,PRIVMSG", test_irc_server_signal_commands);
    STRCMP_EQUAL("PRIVMSG #test :hello", test_irc_server_signal_data);
    LONGS_EQUAL(1, irc_server_outqueue_all_empty (server));

    /* List of messages returned. */
    test_irc_server_signal_reset ();
    list = irc_server_sendf (server, IRC_SERVER_SEND_RETURN_LIST, NULL,
                             "PRIVMSG #test :hello");
    CHECK(list);
    LONGS_EQUAL(1, arraylist_size (list));
    STRCMP_EQUAL("hello", (const char *)arraylist_get (list, 0));
    arraylist_free (list);

    /* Multiline not allowed: only the first line is sent. */
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :line1\nline2");
    STRCMP_EQUAL("PRIVMSG,PRIVMSG", test_irc_server_signal_commands);
    STRCMP_EQUAL("PRIVMSG #test :line1", test_irc_server_signal_data);
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :line1\rline2");
    STRCMP_EQUAL("PRIVMSG #test :line1", test_irc_server_signal_data);

    /* Multiline allowed: "\r" is removed. */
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
    STRCMP_EQUAL("PRIVMSG,PRIVMSG,PRIVMSG", test_irc_server_signal_commands);
    STRCMP_EQUAL("PRIVMSG #test :line2", test_irc_server_signal_data);

    /* "\r" added by modifier "irc_out1_xxx": removed. */
    hook_mod = hook_modifier (NULL, "irc_out1_PRIVMSG",
                              &test_irc_server_modifier_cr_cb, NULL, NULL);
    CHECK(hook_mod);
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :hello");
    STRCMP_EQUAL("PRIVMSG #test :helloQUIT", test_irc_server_signal_data);
    unhook (hook_mod);

    /* Long message: split in multiple messages. */
    memset (long_text, 'a', 600);
    long_text[600] = '\0';
    test_irc_server_signal_reset ();
    list = irc_server_sendf (server, IRC_SERVER_SEND_RETURN_LIST, NULL,
                             "PRIVMSG #test :%s", long_text);
    CHECK(list);
    LONGS_EQUAL(2, arraylist_size (list));
    STRCMP_EQUAL("PRIVMSG,PRIVMSG,PRIVMSG", test_irc_server_signal_commands);
    arraylist_free (list);

    /* Message dropped by modifier "irc_out1_xxx". */
    hook_mod = hook_modifier (NULL, "irc_out1_PRIVMSG",
                              &test_irc_server_modifier_cb, NULL, NULL);
    CHECK(hook_mod);
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :drop");
    LONGS_EQUAL(0, test_irc_server_signal_count);

    /* Message modified by modifier "irc_out1_xxx". */
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :hello");
    STRCMP_EQUAL("PRIVMSG #test :hello (modified)",
                 test_irc_server_signal_data);
    unhook (hook_mod);

    /* Connected, with anti-flood: next messages are queued. */
    server->is_connected = 1;
    test_irc_server_signal_reset ();
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :msg1");
    irc_server_sendf (server, 0, NULL, "PRIVMSG #test :msg2");
    STRCMP_EQUAL("PRIVMSG,PRIVMSG,PRIVMSG", test_irc_server_signal_commands);
    CHECK(server->outqueue[2]);
    STRCMP_EQUAL("PRIVMSG #test :msg2\r\n",
                 server->outqueue[2]->message_after_mod);
    CHECK(server->hook_timer_anti_flood);

    /* Messages with immediate priority are sent anyway. */
    test_irc_server_signal_reset ();
    irc_server_sendf (server, IRC_SERVER_SEND_OUTQ_PRIO_IMMEDIATE, NULL,
                      "PING :now");
    STRCMP_EQUAL("PING,PING", test_irc_server_signal_commands);
    CHECK(server->outqueue[2]);

    unhook (hook_out);
    unhook (hook_out1);
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_msgq_add_msg
 */

TEST(IrcServer, MsgqAddMsg)
{
    struct t_irc_server *server;

    POINTERS_EQUAL(NULL, irc_recv_msgq);

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* Empty message: ignored. */
    irc_server_msgq_add_msg (server, "");
    POINTERS_EQUAL(NULL, irc_recv_msgq);

    irc_server_msgq_add_msg (server, "PING :1");
    irc_server_msgq_add_msg (server, "PING :2");
    CHECK(irc_recv_msgq);
    POINTERS_EQUAL(server, irc_recv_msgq->server);
    STRCMP_EQUAL("PING :1", irc_recv_msgq->data);
    CHECK(irc_recv_msgq->next_message);
    STRCMP_EQUAL("PING :2", irc_recv_msgq->next_message->data);
    POINTERS_EQUAL(irc_recv_msgq->next_message, irc_msgq_last_msg);

    /* Unterminated message is prepended (even if message is empty). */
    server->unterminated_message = strdup ("PING :");
    irc_server_msgq_add_msg (server, "3");
    STRCMP_EQUAL("PING :3", irc_msgq_last_msg->data);
    POINTERS_EQUAL(NULL, server->unterminated_message);
    server->unterminated_message = strdup ("PING :4");
    irc_server_msgq_add_msg (server, "");
    STRCMP_EQUAL("PING :4", irc_msgq_last_msg->data);

    test_irc_server_msgq_free ();
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_msgq_add_unterminated
 */

TEST(IrcServer, MsgqAddUnterminated)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("server1");
    CHECK(server);

    irc_server_msgq_add_unterminated (server, "");
    POINTERS_EQUAL(NULL, server->unterminated_message);

    irc_server_msgq_add_unterminated (server, "PING");
    STRCMP_EQUAL("PING", server->unterminated_message);
    irc_server_msgq_add_unterminated (server, "");
    STRCMP_EQUAL("PING", server->unterminated_message);
    irc_server_msgq_add_unterminated (server, " :test");
    STRCMP_EQUAL("PING :test", server->unterminated_message);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_server_msgq_add_buffer
 */

TEST(IrcServer, MsgqAddBuffer)
{
    struct t_irc_server *server;
    char buffer[256];

    POINTERS_EQUAL(NULL, irc_recv_msgq);

    server = irc_server_alloc ("server1");
    CHECK(server);

    /* "\r\n", "\n" and "\r" alone ("\r" is ignored). */
    snprintf (buffer, sizeof (buffer),
              "PING :1\r\nPING :2\nPI\rNG :3\r\n\r\nPING :4");
    irc_server_msgq_add_buffer (server, buffer);
    CHECK(irc_recv_msgq);
    STRCMP_EQUAL("PING :1", irc_recv_msgq->data);
    STRCMP_EQUAL("PING :2", irc_recv_msgq->next_message->data);
    STRCMP_EQUAL("PING :3", irc_recv_msgq->next_message->next_message->data);
    POINTERS_EQUAL(irc_recv_msgq->next_message->next_message,
                   irc_msgq_last_msg);
    STRCMP_EQUAL("PING :4", server->unterminated_message);

    /* End of unterminated message. */
    snprintf (buffer, sizeof (buffer), "2\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    STRCMP_EQUAL("PING :42", irc_msgq_last_msg->data);
    POINTERS_EQUAL(NULL, server->unterminated_message);

    test_irc_server_msgq_free ();
    irc_server_free (server);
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
 *   irc_server_login
 */

TEST(IrcServer, Login)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_server_connect_cb
 */

TEST(IrcServer, ConnectCb)
{
    struct t_irc_server *server;

    run_cmd_quiet ("/mute /server add test_connect "
                   "irc.example.org,irc2.example.org");

    server = irc_server_search ("test_connect");
    CHECK(server);

    /* local hostname error: switch to next address (#540) */
    irc_server_set_index_current_address (server, 1);
    LONGS_EQUAL(2, server->addresses_count);
    STRCMP_EQUAL("irc2.example.org", server->current_address);
    LONGS_EQUAL(0, server->retry_array[1]);
    LONGS_EQUAL(0, server->reconnect_start);
    irc_server_connect_cb (server, NULL,
                           WEECHAT_HOOK_CONNECT_LOCAL_HOSTNAME_ERROR,
                           0, -1, "test error", NULL);
    LONGS_EQUAL(0, server->index_current_address);
    STRCMP_EQUAL("irc.example.org", server->current_address);
    LONGS_EQUAL(1, server->retry_array[1]);
    CHECK(server->reconnect_start > 0);

    run_cmd_quiet ("/mute /server del test_connect");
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
    char *str;

    WEE_TEST_STR("128=SHA-512, 64=SHA-256, 40=SHA-1",
                 irc_server_fingerprint_str_sizes ());
}

/*
 * Test functions:
 *   irc_server_compare_fingerprints
 */

TEST(IrcServer, CompareFingerprints)
{
    const unsigned char fp[4] = { 0x01, 0xab, 0xcd, 0xef };

    /* size mismatch */
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("01abcd", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("01abcdef00", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("01abcdef", fp, 3));

    /* Invalid arguments. */
    LONGS_EQUAL(-1, irc_server_compare_fingerprints (NULL, fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("01abcdef", NULL, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("", fp, 0));

    /* invalid hexadecimal */
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("zzabcdef", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("01abcdzz", fp, 4));

    /* Only hexadecimal digits are allowed (no space, sign or prefix). */
    LONGS_EQUAL(-1, irc_server_compare_fingerprints (" 1abcdef", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("+1abcdef", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("01abcd-f", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("0xabcdef", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("0gabcdef", fp, 4));

    /* different fingerprint */
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("00abcdef", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("01abcdee", fp, 4));
    LONGS_EQUAL(-1, irc_server_compare_fingerprints ("efcdab01", fp, 4));

    /* same fingerprint */
    LONGS_EQUAL(0, irc_server_compare_fingerprints ("01abcdef", fp, 4));
    LONGS_EQUAL(0, irc_server_compare_fingerprints ("01ABCDEF", fp, 4));
    LONGS_EQUAL(0, irc_server_compare_fingerprints ("01AbCdEf", fp, 4));
}

/*
 * Test functions:
 *   irc_server_check_certificate_fingerprint
 */

TEST(IrcServer, CheckCertificateFingerprint)
{
    struct t_irc_server *server;
    gnutls_x509_crt_t cert;
    gnutls_datum_t data;

    server = irc_server_alloc ("server1");
    CHECK(server);

    LONGS_EQUAL(GNUTLS_E_SUCCESS, gnutls_x509_crt_init (&cert));
    data.data = (unsigned char *)IRC_TEST_CERT;
    data.size = strlen (IRC_TEST_CERT);
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_x509_crt_import (cert, &data, GNUTLS_X509_FMT_PEM));

    /* no fingerprint or invalid size */
    LONGS_EQUAL(0, irc_server_check_certificate_fingerprint (server, cert, ""));
    LONGS_EQUAL(0, irc_server_check_certificate_fingerprint (server, cert,
                                                             ","));
    LONGS_EQUAL(0, irc_server_check_certificate_fingerprint (server, cert,
                                                             "abcd"));
    LONGS_EQUAL(
        0,
        irc_server_check_certificate_fingerprint (
            server, cert, "e2e262c92ffb004a4554b889864a0e6b1c99d6"));

    /* wrong fingerprints */
    LONGS_EQUAL(
        0,
        irc_server_check_certificate_fingerprint (
            server, cert, "e2e262c92ffb004a4554b889864a0e6b1c99d6c6"));
    LONGS_EQUAL(
        0,
        irc_server_check_certificate_fingerprint (
            server, cert,
            "0000000000000000000000000000000000000000,"
            "214a2b3083b38dae6c305647958a6d7bca79b9819fb4b19d048f683ee32436e0"));

    /* good fingerprint: SHA-1, SHA-256, SHA-512 */
    LONGS_EQUAL(1, irc_server_check_certificate_fingerprint (
                    server, cert, IRC_TEST_CERT_SHA1));
    LONGS_EQUAL(1, irc_server_check_certificate_fingerprint (
                    server, cert, IRC_TEST_CERT_SHA256));
    LONGS_EQUAL(1, irc_server_check_certificate_fingerprint (
                    server, cert, IRC_TEST_CERT_SHA512));
    LONGS_EQUAL(1, irc_server_check_certificate_fingerprint (
                    server, cert, "E2E262C92FFB004A4554B889864A0E6B1C99D6C5"));

    /* good fingerprint among other ones */
    LONGS_EQUAL(
        1,
        irc_server_check_certificate_fingerprint (
            server, cert,
            "abcd,0000000000000000000000000000000000000000,"
            IRC_TEST_CERT_SHA256));
    LONGS_EQUAL(
        1,
        irc_server_check_certificate_fingerprint (
            server, cert,
            ",," IRC_TEST_CERT_SHA512 ",," IRC_TEST_CERT_SHA1 ","));

    /* Spaces around commas are ignored. */
    LONGS_EQUAL(
        1,
        irc_server_check_certificate_fingerprint (
            server, cert,
            " 0000000000000000000000000000000000000000 , "
            IRC_TEST_CERT_SHA256 " "));

    gnutls_x509_crt_deinit (cert);

    irc_server_free (server);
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

    /* Set certificate: no certificate. */
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* Set certificate: file not found. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_CERT],
                            path, 1);
    unlink (path);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* Set certificate: empty file. */
    file = fopen (path, "w");
    CHECK(file);
    fclose (file);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* Set certificate: invalid file (certificate without private key). */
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
     * Same with TLS verification disabled: no error returned
     * (certificate and key of the previous call are freed).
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

    /* Certificate and key are freed when the connection is closed. */
    irc_server_close_connection (server);
    POINTERS_EQUAL(NULL, server->tls_cert);
    POINTERS_EQUAL(NULL, server->tls_cert_key);

    /* Certificate and key are freed with the server. */
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT));
    CHECK(server->tls_cert);
    CHECK(server->tls_cert_key);

    /*
     * Verify certificate: invalid fingerprint is an error, even with TLS
     * verification disabled.
     */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            "abcd", 1);
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, NULL, NULL, 0, NULL, 0, &answer,
                    WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* Verify certificate: TLS session without certificate (PSK). */
    tls = test_irc_server_tls_new (
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);

    /* No fingerprint, TLS verification enabled: error. */
    config_file_option_reset (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                              1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "on", 1);
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* No fingerprint, TLS verification disabled: OK. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /*
     * Fingerprint set, TLS verification disabled: error (no certificate
     * matching the fingerprint).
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

    /* Verify certificate: TLS session with a self-signed certificate. */
    tls = test_irc_server_tls_new_cert (
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    CHECK(test_irc_server_tls_cert_fingerprint (tls, fingerprint));
    snprintf (fingerprints, sizeof (fingerprints),
              "%s,%s", IRC_TEST_CERT_SHA256, fingerprint);
    free (server->current_address);
    server->current_address = strdup ("weechat.test");

    /* No fingerprint, TLS verification enabled: error (not trusted). */
    config_file_option_reset (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                              1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "on", 1);
    LONGS_EQUAL(-1,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* No fingerprint, TLS verification disabled: OK. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "off", 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* Fingerprint of another certificate, TLS verification disabled: error. */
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
     * Fingerprint of the certificate, TLS verification enabled: OK (the
     * self-signed certificate is not verified).
     */
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_VERIFY],
                            "on", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_TLS_FINGERPRINT],
                            fingerprint, 1);
    LONGS_EQUAL(0,
                irc_server_gnutls_callback (
                    server, NULL, tls->client.session, NULL, 0, NULL, 0,
                    &answer, WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT));

    /* Many fingerprints, including the one of the certificate: OK. */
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

    /* Make C++ compiler happy. */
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

    /* Make C++ compiler happy. */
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

    /* Server deleted by evaluation of the fingerprint: error. */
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

    /* Server deleted by evaluation of the certificate path: error. */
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

    /* Server deleted by evaluation of the key password: error. */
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

    /* Make C++ compiler happy. */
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
     * Verify certificate: server disconnected on first message, TLS
     * verification disabled: error.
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
     * Set certificate: server disconnected on first message: error, and
     * certificate not loaded.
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
     * Verify certificate: server deleted on first message, TLS verification
     * disabled: error.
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

    /* Set certificate: server deleted on first message: error. */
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
 *   irc_server_get_channel_count
 */

TEST(IrcServer, GetChannelCount)
{
    struct t_irc_server *server;

    run_cmd_quiet ("/mute /server add test_count fake:127.0.0.1");
    run_cmd_quiet ("/connect test_count");
    server = irc_server_search ("test_count");
    CHECK(server);

    LONGS_EQUAL(0, irc_server_get_channel_count (server));
    LONGS_EQUAL(0, irc_server_get_pv_count (server));

    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test1", 0, 0));
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0));
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test2", 0, 0));
    LONGS_EQUAL(2, irc_server_get_channel_count (server));
    LONGS_EQUAL(1, irc_server_get_pv_count (server));

    run_cmd_quiet ("/mute /disconnect test_count");
    run_cmd_quiet ("/mute /server del test_count");
}

/*
 * Test functions:
 *   irc_server_get_pv_count
 */

TEST(IrcServer, GetPvCount)
{
    struct t_irc_server *server;

    run_cmd_quiet ("/mute /server add test_pv fake:127.0.0.1");
    run_cmd_quiet ("/connect test_pv");
    server = irc_server_search ("test_pv");
    CHECK(server);

    LONGS_EQUAL(0, irc_server_get_pv_count (server));
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0));
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0));
    CHECK(irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "carol", 0, 0));
    LONGS_EQUAL(2, irc_server_get_pv_count (server));

    run_cmd_quiet ("/mute /disconnect test_pv");
    run_cmd_quiet ("/mute /server del test_pv");
}

/*
 * Test functions:
 *   irc_server_remove_away
 */

TEST(IrcServer, RemoveAway)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;
    struct t_irc_nick *nick;

    run_cmd_quiet ("/mute /server add test_away fake:127.0.0.1");
    run_cmd_quiet ("/connect test_away");
    server = irc_server_search ("test_away");
    CHECK(server);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);
    nick = irc_nick_new (server, channel, "bob", "user@host", NULL, 1,
                         NULL, NULL);
    CHECK(nick);
    LONGS_EQUAL(1, nick->away);

    /* Not connected: nothing done. */
    server->last_away_check = 123;
    irc_server_remove_away (server);
    LONGS_EQUAL(1, nick->away);
    LONGS_EQUAL(123, server->last_away_check);

    server->is_connected = 1;
    irc_server_remove_away (server);
    LONGS_EQUAL(0, nick->away);
    LONGS_EQUAL(0, server->last_away_check);

    server->is_connected = 0;
    run_cmd_quiet ("/mute /disconnect test_away");
    run_cmd_quiet ("/mute /server del test_away");
}

/*
 * Test functions:
 *   irc_server_check_away
 */

TEST(IrcServer, CheckAway)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;
    struct t_hook *hook;

    run_cmd_quiet ("/mute /server add test_away fake:127.0.0.1");
    run_cmd_quiet ("/connect test_away");
    server = irc_server_search ("test_away");
    CHECK(server);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);
    CHECK(irc_nick_new (server, channel, "bob", "user@host", NULL, 0,
                        NULL, NULL));

    hook = hook_signal (NULL, "test_away,irc_out_*",
                        &test_irc_server_signal_cb, NULL, NULL);
    CHECK(hook);
    config_file_option_set (server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_AWAY_CHECK],
                            "5", 1);

    /* Not connected: nothing done. */
    test_irc_server_signal_reset ();
    irc_server_check_away (server);
    LONGS_EQUAL(0, test_irc_server_signal_count);
    LONGS_EQUAL(0, server->last_away_check);

    /* Connected: WHO sent on channels. */
    server->is_connected = 1;
    irc_server_check_away (server);
    STRCMP_EQUAL("WHO #test", test_irc_server_signal_data);
    CHECK(server->last_away_check > 0);
    LONGS_EQUAL(1, channel->checking_whox);

    /* WHOX supported. */
    free (server->isupport);
    server->isupport = strdup ("WHOX");
    test_irc_server_signal_reset ();
    irc_server_check_away (server);
    STRCMP_EQUAL("WHO #test %cuhsnfdar", test_irc_server_signal_data);

    unhook (hook);
    server->is_connected = 0;
    run_cmd_quiet ("/mute /disconnect test_away");
    run_cmd_quiet ("/mute /server del test_away");
}

/*
 * Test functions:
 *   irc_server_set_away
 */

TEST(IrcServer, SetAway)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel, *channel_pv;
    struct t_irc_nick *nick;

    run_cmd_quiet ("/mute /server add test_away fake:127.0.0.1");
    run_cmd_quiet ("/connect test_away");
    server = irc_server_search ("test_away");
    CHECK(server);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0);
    CHECK(channel);
    channel_pv = irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0);
    CHECK(channel_pv);
    nick = irc_nick_new (server, channel, "alice", "user@host", NULL, 0,
                         NULL, NULL);
    CHECK(nick);
    server->away_message = strdup ("gone");

    /* Not connected: nothing done. */
    irc_server_set_away (server, "alice", 1);
    LONGS_EQUAL(0, nick->away);
    POINTERS_EQUAL(NULL, gui_buffer_get_string (server->buffer, "localvar_away"));

    server->is_connected = 1;
    irc_server_set_away (server, "alice", 1);
    LONGS_EQUAL(1, nick->away);
    STRCMP_EQUAL("gone", gui_buffer_get_string (server->buffer, "localvar_away"));
    STRCMP_EQUAL("gone", gui_buffer_get_string (channel->buffer, "localvar_away"));
    STRCMP_EQUAL("gone",
                 gui_buffer_get_string (channel_pv->buffer, "localvar_away"));

    /* Unknown nick: only local variables are set. */
    irc_server_set_away (server, "unknown", 0);
    LONGS_EQUAL(1, nick->away);
    POINTERS_EQUAL(NULL, gui_buffer_get_string (server->buffer, "localvar_away"));

    irc_server_set_away (server, "alice", 0);
    LONGS_EQUAL(0, nick->away);
    POINTERS_EQUAL(NULL, gui_buffer_get_string (channel->buffer, "localvar_away"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (channel_pv->buffer, "localvar_away"));

    server->is_connected = 0;
    run_cmd_quiet ("/mute /disconnect test_away");
    run_cmd_quiet ("/mute /server del test_away");
}

/*
 * Test functions:
 *   irc_server_away_whois_hsignal_cb
 */

TEST(IrcServer, AwayWhoisHsignalCb)
{
    struct t_irc_server *server;
    struct t_hashtable *hashtable;

    server = irc_server_alloc ("srv_away");
    CHECK(server);
    server->nick = strdup ("alice");
    server->is_connected = 1;
    server->is_away = 1;

    hashtable = hashtable_new (32,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    CHECK(hashtable);

    /* Missing server and output */
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL(NULL, server->away_message);

    /* Error on redirection */
    hashtable_set (hashtable, "error", "timeout");
    hashtable_set (hashtable, "server", "srv_away");
    hashtable_set (hashtable, "output",
                   ":server 301 alice alice :gone for lunch");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL(NULL, server->away_message);
    hashtable_remove (hashtable, "error");

    /* Unknown server */
    hashtable_set (hashtable, "server", "srv_unknown");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL(NULL, server->away_message);
    hashtable_set (hashtable, "server", "srv_away");

    /* No reply 301 */
    hashtable_set (hashtable, "output",
                   ":server 311 alice alice user host * :real name\n"
                   ":server 318 alice alice :End of /WHOIS list.");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL(NULL, server->away_message);

    /* Reply 301 for another nick */
    hashtable_set (hashtable, "output",
                   ":server 301 alice bob :gone for lunch");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL(NULL, server->away_message);

    /* Not away any more */
    server->is_away = 0;
    hashtable_set (hashtable, "output",
                   ":server 301 alice alice :gone for lunch");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL(NULL, server->away_message);
    server->is_away = 1;

    /* Away message received */
    hashtable_set (hashtable, "output",
                   ":server 311 alice alice user host * :real name\n"
                   ":server 301 alice ALICE :gone for lunch\n"
                   ":server 318 alice alice :End of /WHOIS list.");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL("gone for lunch", server->away_message);

    /* Away message already known: not changed */
    hashtable_set (hashtable, "output",
                   ":server 301 alice alice :another message");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_server_away_whois_hsignal_cb (NULL, NULL, NULL, hashtable));
    STRCMP_EQUAL("gone for lunch", server->away_message);

    hashtable_free (hashtable);

    server->is_connected = 0;
    irc_server_free (server);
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

    run_cmd_quiet ("/mute /server add test_infolist fake:127.0.0.1/7000 "
                   "-nicks=nick1,nick2 -username=user -realname=RealName "
                   "-autojoin=#chan1,#chan2 -autoreconnect_delay=42 "
                   "-msg_quit=bye -notls");
    server = irc_server_search ("test_infolist");
    CHECK(server);

    /* Server not connected. */
    LONGS_EQUAL(1, irc_server_add_to_infolist (infolist, server, 0));
    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("test_infolist", infolist_string (infolist, "name"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "buffer"));
    STRCMP_EQUAL("", infolist_string (infolist, "buffer_name"));
    STRCMP_EQUAL("", infolist_string (infolist, "buffer_short_name"));
    STRCMP_EQUAL("fake:127.0.0.1/7000", infolist_string (infolist, "addresses"));
    LONGS_EQUAL(0, infolist_integer (infolist, "tls"));
    STRCMP_EQUAL("nick1,nick2", infolist_string (infolist, "nicks"));
    STRCMP_EQUAL("user", infolist_string (infolist, "username"));
    STRCMP_EQUAL("RealName", infolist_string (infolist, "realname"));
    STRCMP_EQUAL("#chan1,#chan2", infolist_string (infolist, "autojoin"));
    LONGS_EQUAL(42, infolist_integer (infolist, "autoreconnect_delay"));
    STRCMP_EQUAL("bye", infolist_string (infolist, "msg_quit"));
    LONGS_EQUAL(1, infolist_integer (infolist, "fake_server"));
    LONGS_EQUAL(0, infolist_integer (infolist, "is_connected"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "sock"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "nick"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "retry_00000"));
    infolist_free (infolist);

    /*
     * Server registering (socket opened, message 001 not received yet),
     * forced disconnected state (used by /upgrade): socket not saved.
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
    LONGS_EQUAL(-1, infolist_integer (infolist, "sock"));
    LONGS_EQUAL(0, infolist_integer (infolist, "is_connected"));
    LONGS_EQUAL(0, infolist_integer (infolist, "tls_connected"));
    LONGS_EQUAL(1, infolist_integer (infolist, "disconnected"));
    LONGS_EQUAL(0, infolist_time (infolist, "command_time"));
    LONGS_EQUAL(0, infolist_time (infolist, "autojoin_time"));
    LONGS_EQUAL(42, infolist_integer (infolist, "reconnect_delay"));
    CHECK(infolist_time (infolist, "reconnect_start") >= time_now - 43);
    CHECK(infolist_time (infolist, "reconnect_start") <= time_after - 43);
    infolist_free (infolist);

    /* Server connected. */
    run_cmd_quiet ("/connect test_infolist");
    run_cmd_quiet ("/command -buffer irc.server.test_infolist irc "
                   "/server fakerecv "
                   "\":server 001 nick1 :Welcome on this server, nick1!\"");
    run_cmd_quiet ("/command -buffer irc.server.test_infolist irc "
                   "/server fakerecv "
                   "\":server 005 nick1 CHANTYPES=#& PREFIX=(ohv)@%+ "
                   "NICKLEN=25 CASEMAPPING=ascii "
                   ":are supported by this server\"");
    run_cmd_quiet ("/command -buffer irc.server.test_infolist irc "
                   "/server fakerecv \":nick1 MODE nick1 :+i\"");
    CHECK(server->is_connected);

    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(1, irc_server_add_to_infolist (infolist, server, 0));
    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(server->buffer, infolist_pointer (infolist, "buffer"));
    STRCMP_EQUAL("server.test_infolist",
                 infolist_string (infolist, "buffer_name"));
    STRCMP_EQUAL("test_infolist",
                 infolist_string (infolist, "buffer_short_name"));
    LONGS_EQUAL(0, infolist_integer (infolist, "index_current_address"));
    STRCMP_EQUAL("127.0.0.1", infolist_string (infolist, "current_address"));
    LONGS_EQUAL(7000, infolist_integer (infolist, "current_port"));
    LONGS_EQUAL(server->retry_array[0],
                infolist_integer (infolist, "retry_00000"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "retry_00001"));
    LONGS_EQUAL(1, infolist_integer (infolist, "is_connected"));
    LONGS_EQUAL(0, infolist_integer (infolist, "disconnected"));
    STRCMP_EQUAL("nick1", infolist_string (infolist, "nick"));
    STRCMP_EQUAL("i", infolist_string (infolist, "nick_modes"));
    STRCMP_EQUAL(server->isupport, infolist_string (infolist, "isupport"));
    STRCMP_EQUAL("ohv", infolist_string (infolist, "prefix_modes"));
    STRCMP_EQUAL("@%+", infolist_string (infolist, "prefix_chars"));
    LONGS_EQUAL(25, infolist_integer (infolist, "nick_max_length"));
    LONGS_EQUAL(IRC_SERVER_CASEMAPPING_ASCII,
                infolist_integer (infolist, "casemapping"));
    STRCMP_EQUAL("ascii", infolist_string (infolist, "casemapping_string"));
    LONGS_EQUAL(IRC_SERVER_UTF8MAPPING_NONE,
                infolist_integer (infolist, "utf8mapping"));
    STRCMP_EQUAL("none", infolist_string (infolist, "utf8mapping_string"));
    STRCMP_EQUAL("#&", infolist_string (infolist, "chantypes"));
    LONGS_EQUAL(server->lag_displayed,
                infolist_integer (infolist, "lag_displayed"));
    LONGS_EQUAL(server->multiline_max_bytes,
                infolist_integer (infolist, "multiline_max_bytes"));
    infolist_free (infolist);

    /* Server connected, forced disconnected state (used by /upgrade). */
    infolist = infolist_new (NULL);
    CHECK(infolist);
    time_now = time (NULL);
    LONGS_EQUAL(1, irc_server_add_to_infolist (infolist, server, 1));
    time_after = time (NULL);
    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("test_infolist", infolist_string (infolist, "name"));
    POINTERS_EQUAL(server->buffer, infolist_pointer (infolist, "buffer"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "current_address"));
    LONGS_EQUAL(0, infolist_integer (infolist, "current_port"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "retry_00000"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "sock"));
    LONGS_EQUAL(0, infolist_integer (infolist, "is_connected"));
    LONGS_EQUAL(1, infolist_integer (infolist, "disconnected"));
    LONGS_EQUAL(42, infolist_integer (infolist, "reconnect_delay"));
    CHECK(infolist_time (infolist, "reconnect_start") >= time_now - 43);
    CHECK(infolist_time (infolist, "reconnect_start") <= time_after - 43);
    POINTERS_EQUAL(NULL, infolist_string (infolist, "nick"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "nick_modes"));
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES,
                infolist_integer (infolist, "multiline_max_bytes"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "lag_displayed"));
    CHECK(infolist_time (infolist, "lag_next_check") >= time_now);
    /* These variables are kept in the disconnected state. */
    STRCMP_EQUAL(server->isupport, infolist_string (infolist, "isupport"));
    STRCMP_EQUAL("#&", infolist_string (infolist, "chantypes"));
    infolist_free (infolist);

    run_cmd_quiet ("/mute /disconnect test_infolist");
    run_cmd_quiet ("/mute /server del test_infolist");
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
        /* Create a fake server (no I/O). */
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=nick1,nick2,nick3");

        /* Connect to the fake server. */
        run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);

        /* Get the server pointer. */
        ptr_server = irc_server_search (IRC_FAKE_SERVER);
    }

    void teardown ()
    {
        /* Disconnect and delete the fake server. */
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

    /* Join one channel. */
    server_recv (":alice!user@host JOIN #test1");
    WEE_TEST_STR("#test1", irc_server_build_autojoin (ptr_server));

    /* Simulate a "parted" channel. */
    ptr_server->channels->part = 1;
    STRCMP_EQUAL(NULL, irc_server_build_autojoin (ptr_server));

    /* Restore "part" flag. */
    ptr_server->channels->part = 0;
    WEE_TEST_STR("#test1", irc_server_build_autojoin (ptr_server));

    /* Add a key on channel. */
    server_recv (":alice!user@host MODE #test1 +k key1");
    WEE_TEST_STR("#test1 key1",
                 irc_server_build_autojoin (ptr_server));

    /* Remove key. */
    server_recv (":alice!user@host MODE #test1 -k");
    WEE_TEST_STR("#test1",
                 irc_server_build_autojoin (ptr_server));

    /* Join a second channel. */
    server_recv (":alice!user@host JOIN #test2");
    WEE_TEST_STR("#test1,#test2", irc_server_build_autojoin (ptr_server));

    /* Join a third channel. */
    server_recv (":alice!user@host JOIN #test3");
    WEE_TEST_STR("#test1,#test2,#test3",
                 irc_server_build_autojoin (ptr_server));

    /* Add key on first channel. */
    server_recv (":alice!user@host MODE #test1 +k key1");
    WEE_TEST_STR("#test1,#test2,#test3 key1",
                 irc_server_build_autojoin (ptr_server));

    /* Add key on second channel. */
    server_recv (":alice!user@host MODE #test2 +k key2");
    WEE_TEST_STR("#test1,#test2,#test3 key1,key2",
                 irc_server_build_autojoin (ptr_server));

    /* Add key on third channel. */
    server_recv (":alice!user@host MODE #test3 +k key3");
    WEE_TEST_STR("#test1,#test2,#test3 key1,key2,key3",
                 irc_server_build_autojoin (ptr_server));

    /* Remove key from first channel. */
    server_recv (":alice!user@host MODE #test1 -k");
    WEE_TEST_STR("#test2,#test3,#test1 key2,key3",
                 irc_server_build_autojoin (ptr_server));

    /* Remove key from second channel. */
    server_recv (":alice!user@host MODE #test2 -k");
    WEE_TEST_STR("#test3,#test1,#test2 key3",
                 irc_server_build_autojoin (ptr_server));

    /* Remove key from third channel. */
    server_recv (":alice!user@host MODE #test3 -k");
    WEE_TEST_STR("#test1,#test2,#test3",
                 irc_server_build_autojoin (ptr_server));
}

#define IRC_CB_SERVER "fake_cb"
#define IRC_CB_BUFFER "irc.server." IRC_CB_SERVER

/* Check a message displayed in the server buffer. */
#define CHECK_CB_MSG(__prefix, __message)                               \
    if (!record_search (IRC_CB_BUFFER, __prefix, __message, NULL))      \
    {                                                                   \
        char **msg = string_dyn_alloc (256);                            \
        string_dyn_concat (msg, "Message not displayed: ", -1);         \
        string_dyn_concat (msg, __message, -1);                         \
        string_dyn_concat (msg, "\nAll messages displayed:\n", -1);     \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

TEST_GROUP(IrcServerCallbacks)
{
    struct t_irc_server *server = NULL;
    struct t_hook *hook_irc_out = NULL;
    char **sent = NULL;

    /* Save messages sent to the server (separated by "\n"). */
    static int irc_out_cb (const void *pointer, void *data,
                           const char *signal, const char *type_data,
                           void *signal_data)
    {
        char **ptr_sent;

        (void) data;
        (void) signal;
        (void) type_data;

        ptr_sent = (char **)pointer;
        if ((*ptr_sent)[0])
            string_dyn_concat (ptr_sent, "\n", -1);
        string_dyn_concat (ptr_sent, (const char *)signal_data, -1);
        return WEECHAT_RC_OK;
    }

    void setup ()
    {
        sent = string_dyn_alloc (256);
        /* Fake server (no I/O) with two addresses, not connected. */
        run_cmd_quiet ("/mute /server add " IRC_CB_SERVER " "
                       "fake:host1/6667,host2/6668 -nicks=alice");
        server = irc_server_search (IRC_CB_SERVER);
        CHECK(server);
        CHECK(irc_server_create_buffer (server));
        irc_server_set_index_current_address (server, 0);
        hook_irc_out = hook_signal (NULL, IRC_CB_SERVER ",irc_out1_*",
                                    &irc_out_cb, sent, NULL);
    }

    void teardown ()
    {
        record_stop ();
        unhook (hook_irc_out);
        hook_irc_out = NULL;
        run_cmd_quiet ("/mute /disconnect " IRC_CB_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_CB_SERVER);
        server = NULL;
        string_dyn_free (sent, 1);
        sent = NULL;
        config_file_option_reset (irc_config_network_lag_check, 1);
        config_file_option_reset (irc_config_network_lag_reconnect, 1);
        config_file_option_reset (irc_config_network_lag_max, 1);
        config_file_option_reset (
            irc_config_network_autoreconnect_delay_growing, 1);
        config_file_option_reset (
            irc_config_network_autoreconnect_delay_max, 1);
    }

    /* Connect to the fake server and receive message 001. */
    void connect ()
    {
        char str_command[256];

        run_cmd_quiet ("/mute /connect " IRC_CB_SERVER);
        snprintf (str_command, sizeof (str_command),
                  "/command -buffer " IRC_CB_BUFFER " irc "
                  "/server fakerecv \":server 001 alice :Welcome\"");
        run_cmd_quiet (str_command);
        LONGS_EQUAL(1, server->is_connected);
        string_dyn_copy (sent, NULL);
    }

    /* Call the connect callback with a status and return the retries. */
    void connect_cb (int status, int gnutls_rc, const char *error)
    {
        server->reconnect_delay = 0;
        server->reconnect_start = 0;
        record_start ();
        LONGS_EQUAL(WEECHAT_RC_OK,
                    irc_server_connect_cb (server, NULL, status, gnutls_rc,
                                           -1, error, NULL));
        record_stop ();
    }
};

/*
 * Test functions:
 *   irc_server_connect_cb (connection errors)
 */

TEST(IrcServerCallbacks, ConnectCbErrors)
{
    const struct
    {
        int status;
        const char *message;
        int retry;
    } errors[] = {
        { WEECHAT_HOOK_CONNECT_ADDRESS_NOT_FOUND,
          "irc: address \"host1\" not found", 0 },
        { WEECHAT_HOOK_CONNECT_IP_ADDRESS_NOT_FOUND,
          "irc: IP address not found", 0 },
        { WEECHAT_HOOK_CONNECT_CONNECTION_REFUSED,
          "irc: connection refused", 1 },
        { WEECHAT_HOOK_CONNECT_PROXY_ERROR,
          "irc: proxy fails to establish connection to server (check "
          "username/password if used and if server address/port is allowed "
          "by proxy)", 0 },
        { WEECHAT_HOOK_CONNECT_LOCAL_HOSTNAME_ERROR,
          "irc: unable to set local hostname/IP", 1 },
        { WEECHAT_HOOK_CONNECT_GNUTLS_INIT_ERROR,
          "irc: TLS init error", 1 },
        { WEECHAT_HOOK_CONNECT_GNUTLS_HANDSHAKE_ERROR,
          "irc: TLS handshake failed", 1 },
        { WEECHAT_HOOK_CONNECT_MEMORY_ERROR,
          "irc: not enough memory", 0 },
        { WEECHAT_HOOK_CONNECT_TIMEOUT,
          "irc: timeout", 1 },
        { WEECHAT_HOOK_CONNECT_SOCKET_ERROR,
          "irc: unable to create socket", 1 },
        { -1, NULL, 0 },
    };
    int i, retry;

    /* One address only: a reconnection is scheduled (no new connection). */
    config_file_option_set (server->options[IRC_SERVER_OPTION_ADDRESSES],
                            "fake:host1/6667", 1);
    irc_server_set_index_current_address (server, 0);

    for (i = 0; errors[i].message; i++)
    {
        retry = server->current_retry;
        connect_cb (errors[i].status, 0, "some details");
        CHECK_CB_MSG("=!=", errors[i].message);
        CHECK_CB_MSG("=!=", "irc: error: some details");
        LONGS_EQUAL(retry + errors[i].retry, server->current_retry);
        LONGS_EQUAL(-1, server->sock);
        CHECK(server->reconnect_start > 0);
        CHECK_CB_MSG("--", "irc: reconnecting to server in 10 seconds");
    }

    /* TLS handshake error with DH prime unacceptable: hint displayed. */
    connect_cb (WEECHAT_HOOK_CONNECT_GNUTLS_HANDSHAKE_ERROR,
                GNUTLS_E_DH_PRIME_UNACCEPTABLE, NULL);
    CHECK_CB_MSG("=!=",
                 "irc: you should play with option "
                 "irc.server." IRC_CB_SERVER ".tls_dhkey_size (current value "
                 "is 2048, try a lower value like 1024 or 512)");

    /* Errors with a proxy. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_PROXY],
                            "myproxy", 1);
    connect_cb (WEECHAT_HOOK_CONNECT_ADDRESS_NOT_FOUND, 0, NULL);
    CHECK_CB_MSG("=!=", "irc: proxy address \"host1\" not found");
    connect_cb (WEECHAT_HOOK_CONNECT_IP_ADDRESS_NOT_FOUND, 0, NULL);
    CHECK_CB_MSG("=!=", "irc: proxy IP address not found");
    connect_cb (WEECHAT_HOOK_CONNECT_CONNECTION_REFUSED, 0, NULL);
    CHECK_CB_MSG("=!=", "irc: proxy connection refused");
    config_file_option_reset (server->options[IRC_SERVER_OPTION_PROXY], 1);

    /* Auto-reconnection disabled: no reconnection scheduled. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTORECONNECT],
                            "off", 1);
    connect_cb (WEECHAT_HOOK_CONNECT_TIMEOUT, 0, NULL);
    LONGS_EQUAL(0, server->reconnect_start);
    LONGS_EQUAL(0, server->reconnect_delay);
}

/*
 * Test functions:
 *   irc_server_connect_cb (connection OK)
 */

TEST(IrcServerCallbacks, ConnectCbOk)
{
    connect_cb (WEECHAT_HOOK_CONNECT_OK, 0, NULL);
    CHECK_CB_MSG("--", "irc: connected to host1/6667 (?)");
    POINTERS_EQUAL(NULL, server->current_ip);

    /* Login is sent to the server. */
    CHECK(strstr (*sent, "NICK alice"));
    CHECK(strstr (*sent, "USER "));

    string_dyn_copy (sent, NULL);
    record_start ();
    irc_server_connect_cb (server, NULL, WEECHAT_HOOK_CONNECT_OK, 0, -1,
                           NULL, "1.2.3.4");
    record_stop ();
    STRCMP_EQUAL("1.2.3.4", server->current_ip);
    CHECK_CB_MSG("--", "irc: connected to host1/6667 (1.2.3.4)");
}

/*
 * Test functions:
 *   irc_server_switch_address
 */

TEST(IrcServerCallbacks, SwitchAddress)
{
    /* Without connection. */
    record_start ();
    irc_server_switch_address (server, 0);
    record_stop ();
    LONGS_EQUAL(1, server->index_current_address);
    STRCMP_EQUAL("host2", server->current_address);
    LONGS_EQUAL(6668, server->current_port);
    CHECK_CB_MSG("--", "irc: switching address to host2/6668");

    record_start ();
    irc_server_switch_address (server, 0);
    record_stop ();
    LONGS_EQUAL(0, server->index_current_address);
    CHECK_CB_MSG("--", "irc: switching address to host1/6667");

    /* With connection: next address is connected. */
    record_start ();
    irc_server_switch_address (server, 1);
    record_stop ();
    LONGS_EQUAL(1, server->index_current_address);
    CHECK_CB_MSG("--", "irc: connected to host2/6668 (1.2.3.4)");
    run_cmd_quiet ("/mute /disconnect " IRC_CB_SERVER);

    /* With connection, back to first address: reconnection scheduled. */
    server->reconnect_delay = 0;
    record_start ();
    irc_server_switch_address (server, 1);
    record_stop ();
    LONGS_EQUAL(0, server->index_current_address);
    CHECK(server->reconnect_start > 0);
    CHECK_CB_MSG("--", "irc: reconnecting to server in 10 seconds");

    /* One address only: address not changed. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_ADDRESSES],
                            "fake:host3/6669", 1);
    irc_server_set_index_current_address (server, 0);
    record_start ();
    irc_server_switch_address (server, 0);
    record_stop ();
    STRCMP_EQUAL("host3", server->current_address);
    LONGS_EQUAL(0, record_count_messages ());
}

/*
 * Test functions:
 *   irc_server_reconnect_schedule
 *   irc_server_reconnect
 */

TEST(IrcServerCallbacks, Reconnect)
{
    /* Growing delay. */
    server->reconnect_delay = 0;
    record_start ();
    irc_server_reconnect_schedule (server);
    record_stop ();
    LONGS_EQUAL(10, server->reconnect_delay);
    CHECK_CB_MSG("--", "irc: reconnecting to server in 10 seconds");
    record_start ();
    irc_server_reconnect_schedule (server);
    record_stop ();
    LONGS_EQUAL(20, server->reconnect_delay);

    config_file_option_set (irc_config_network_autoreconnect_delay_growing,
                            "3", 1);
    record_start ();
    irc_server_reconnect_schedule (server);
    record_stop ();
    LONGS_EQUAL(60, server->reconnect_delay);
    CHECK_CB_MSG("--", "irc: reconnecting to server in 1 minute");

    /* Max delay. */
    config_file_option_set (irc_config_network_autoreconnect_delay_max,
                            "90", 1);
    record_start ();
    irc_server_reconnect_schedule (server);
    record_stop ();
    LONGS_EQUAL(90, server->reconnect_delay);
    CHECK_CB_MSG("--", "irc: reconnecting to server in 1 minute, 30 seconds");

    /* Auto-reconnection disabled. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTORECONNECT],
                            "off", 1);
    irc_server_reconnect_schedule (server);
    LONGS_EQUAL(0, server->reconnect_delay);
    LONGS_EQUAL(0, server->reconnect_start);

    /* Reconnect now. */
    server->reconnect_start = 1;
    record_start ();
    irc_server_reconnect (server);
    record_stop ();
    LONGS_EQUAL(0, server->reconnect_start);
    CHECK_CB_MSG("--", "irc: reconnecting to server...");
    CHECK_CB_MSG("--", "irc: connected to host1/6667 (1.2.3.4)");
}

/*
 * Test functions:
 *   irc_server_timer_cb
 */

TEST(IrcServerCallbacks, TimerCb)
{
    struct timeval tv;
    time_t old_time;

    /* Reconnection pending and delay reached: reconnect. */
    server->reconnect_start = time (NULL) - 100;
    server->reconnect_delay = 10;
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_timer_cb (NULL, NULL, 0));
    record_stop ();
    CHECK_CB_MSG("--", "irc: connected to host1/6667 (1.2.3.4)");
    run_cmd_quiet ("/mute /disconnect " IRC_CB_SERVER);

    connect ();

    /* Lag check: PING sent. */
    config_file_option_set (irc_config_network_lag_check, "60", 1);
    server->lag_check_time.tv_sec = 0;
    server->lag_next_check = 0;
    irc_server_timer_cb (NULL, NULL, 0);
    CHECK(strstr (*sent, "PING host1"));
    CHECK(server->lag_check_time.tv_sec > 0);

    /* Max lag reached: next lag check scheduled. */
    config_file_option_set (irc_config_network_lag_reconnect, "0", 1);
    config_file_option_set (irc_config_network_lag_max, "10", 1);
    gettimeofday (&tv, NULL);
    server->lag_check_time.tv_sec = tv.tv_sec - 20;
    server->lag_check_time.tv_usec = tv.tv_usec;
    irc_server_timer_cb (NULL, NULL, 0);
    CHECK(server->lag >= 20000);
    LONGS_EQUAL(0, server->lag_check_time.tv_sec);
    CHECK(server->lag_next_check > time (NULL));

    /* Auto-join and command after their delay. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTOJOIN],
                            "#test1,#test2", 1);
    string_dyn_copy (sent, NULL);
    server->autojoin_done = 0;
    server->autojoin_time = 1;
    server->command_time = 1;
    irc_server_timer_cb (NULL, NULL, 0);
    CHECK(strstr (*sent, "JOIN #test1,#test2"));
    LONGS_EQUAL(0, server->autojoin_time);
    LONGS_EQUAL(0, server->command_time);
    LONGS_EQUAL(1, server->autojoin_done);

    /* Purge of old data. */
    old_time = time (NULL) - (60 * 60);
    hashtable_set (server->join_manual, "#old", &old_time);
    hashtable_set (server->echo_msg_recv, "old message", &old_time);
    hashtable_set (server->join_channel_key, "#short", "k");
    hashtable_set (server->join_channel_key, "#long", "1234567é");
    server->last_data_purge = 0;
    irc_server_timer_cb (NULL, NULL, 0);
    LONGS_EQUAL(0, hashtable_has_key (server->join_manual, "#old"));
    LONGS_EQUAL(0, hashtable_has_key (server->echo_msg_recv, "old message"));
    /* Keys of pending joins are not dates: they are kept. */
    STRCMP_EQUAL("k", (const char *)hashtable_get (server->join_channel_key,
                                                   "#short"));
    STRCMP_EQUAL("1234567é",
                 (const char *)hashtable_get (server->join_channel_key,
                                              "#long"));
    CHECK(server->last_data_purge > 0);

    /* High lag: disconnection. */
    config_file_option_set (irc_config_network_lag_reconnect, "5", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTORECONNECT],
                            "off", 1);
    gettimeofday (&tv, NULL);
    server->lag_check_time.tv_sec = tv.tv_sec - 20;
    server->lag_check_time.tv_usec = tv.tv_usec;
    record_start ();
    irc_server_timer_cb (NULL, NULL, 0);
    record_stop ();
    CHECK_CB_MSG("--", "irc: lag is high, disconnecting from server "
                 IRC_CB_SERVER);
    LONGS_EQUAL(0, server->is_connected);
}

/*
 * Test functions:
 *   irc_server_check_channel_cb
 *   irc_server_check_join_smart_filtered_cb
 *   irc_server_check_echo_msg_recv_cb
 */

TEST(IrcServerCallbacks, CheckCb)
{
    struct t_hashtable *hashtable;
    time_t time_old, time_recent;

    hashtable = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_TIME, NULL, NULL);
    CHECK(hashtable);
    time_old = time (NULL) - (60 * 60);
    time_recent = time (NULL);

    /* Entries older than 10 minutes are removed. */
    hashtable_set (hashtable, "old", &time_old);
    hashtable_set (hashtable, "recent", &time_recent);
    hashtable_map (hashtable, &irc_server_check_channel_cb, NULL);
    LONGS_EQUAL(0, hashtable_has_key (hashtable, "old"));
    LONGS_EQUAL(1, hashtable_has_key (hashtable, "recent"));

    /* Entries older than 5 minutes are removed. */
    hashtable_set (hashtable, "old", &time_old);
    hashtable_map (hashtable, &irc_server_check_echo_msg_recv_cb, NULL);
    LONGS_EQUAL(0, hashtable_has_key (hashtable, "old"));
    LONGS_EQUAL(1, hashtable_has_key (hashtable, "recent"));

    /*
     * Smart filtered joins: entries older than the unmask delay are removed,
     * all entries if the delay is 0.
     */
    hashtable_set (hashtable, "old", &time_old);
    hashtable_map (hashtable, &irc_server_check_join_smart_filtered_cb, NULL);
    LONGS_EQUAL(0, hashtable_has_key (hashtable, "old"));
    LONGS_EQUAL(1, hashtable_has_key (hashtable, "recent"));
    config_file_option_set (irc_config_look_smart_filter_join_unmask, "0", 1);
    hashtable_map (hashtable, &irc_server_check_join_smart_filtered_cb, NULL);
    LONGS_EQUAL(0, hashtable_has_key (hashtable, "recent"));
    config_file_option_reset (irc_config_look_smart_filter_join_unmask, 1);

    hashtable_free (hashtable);
}

/*
 * Test functions:
 *   irc_server_close_connection
 */

TEST(IrcServerCallbacks, CloseConnection)
{
    int i;

    connect ();
    server->unterminated_message = strdup ("partial message");
    irc_server_outqueue_add (server, 2, NULL, NULL,
                             "PRIVMSG #test :msg\r\n", 0, NULL, NULL);
    CHECK(server->outqueue[2]);

    irc_server_close_connection (server);
    LONGS_EQUAL(-1, server->sock);
    POINTERS_EQUAL(NULL, server->unterminated_message);
    for (i = 0; i < IRC_SERVER_NUM_OUTQUEUES_PRIO; i++)
    {
        POINTERS_EQUAL(NULL, server->outqueue[i]);
    }
    POINTERS_EQUAL(NULL, server->hook_timer_connection);
    POINTERS_EQUAL(NULL, server->hook_fd);

    /* Connection in progress with TLS: TLS session freed. */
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
}

/*
 * Test functions:
 *   irc_server_autojoin_create_buffers
 *   irc_server_autojoin_channels
 */

TEST(IrcServerCallbacks, Autojoin)
{
    connect ();

    /* Buffers created for channels of option autojoin. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_AUTOJOIN],
                            "#test1,#test2 key1", 1);
    irc_server_autojoin_create_buffers (server);
    CHECK(gui_buffer_search ("irc", IRC_CB_SERVER ".#test1"));
    CHECK(gui_buffer_search ("irc", IRC_CB_SERVER ".#test2"));

    /* Auto-join disabled once. */
    server->disable_autojoin = 1;
    irc_server_autojoin_channels (server);
    STRCMP_EQUAL("", *sent);
    LONGS_EQUAL(0, server->disable_autojoin);

    /* First auto-join: channels of option autojoin. */
    server->autojoin_done = 0;
    irc_server_autojoin_channels (server);
    CHECK(strstr (*sent, "JOIN #test1,#test2 key1"));
    LONGS_EQUAL(1, server->autojoin_done);

    /* Auto-join with channels opened: they are joined again. */
    string_dyn_copy (sent, NULL);
    run_cmd_quiet ("/command -buffer " IRC_CB_BUFFER " irc /server fakerecv "
                   "\":alice!user@host JOIN #test3\"");
    irc_server_autojoin_channels (server);
    CHECK(strstr (*sent, "JOIN #test3"));
}

/*
 * Test functions:
 *   irc_server_xfer_send_ready_cb
 *   irc_server_xfer_resume_ready_cb
 *   irc_server_xfer_send_accept_resume_cb
 */

TEST(IrcServerCallbacks, XferCb)
{
    struct t_infolist *infolist;
    struct t_infolist_item *ptr_item;
    struct addrinfo *ainfo;
    int ipv6_ok;

    /*
     * Address "::1" is resolved only if the system has an IPv6 address
     * (flag AI_ADDRCONFIG used by default), which is not the case in some
     * containers: then no DCC message is sent.
     */
    ainfo = NULL;
    ipv6_ok = (getaddrinfo ("::1", NULL, NULL, &ainfo) == 0);
    if (ainfo)
        freeaddrinfo (ainfo);

    connect ();

    infolist = infolist_new (NULL);
    CHECK(infolist);
    ptr_item = infolist_new_item (infolist);
    CHECK(ptr_item);
    infolist_new_var_string (ptr_item, "plugin_name", "irc");
    infolist_new_var_string (ptr_item, "plugin_id", IRC_CB_SERVER);
    infolist_new_var_string (ptr_item, "type_string", "file_send_passive");
    infolist_new_var_string (ptr_item, "remote_nick", "bob");
    infolist_new_var_string (ptr_item, "local_address", "127.0.0.1");
    infolist_new_var_string (ptr_item, "filename", "my file.txt");
    infolist_new_var_integer (ptr_item, "port", 5000);
    infolist_new_var_string (ptr_item, "size", "1234");
    infolist_new_var_string (ptr_item, "start_resume", "100");
    infolist_new_var_string (ptr_item, "token", "42");

    /* DCC SEND (IPv4 address converted to integer). */
    irc_server_xfer_send_ready_cb (NULL, NULL, "xfer_send_ready",
                                   WEECHAT_HOOK_SIGNAL_POINTER, infolist);
    STRCMP_EQUAL("PRIVMSG bob :\001DCC SEND \"my file.txt\" 2130706433 "
                 "5000 1234\001",
                 *sent);

    /* DCC RESUME and ACCEPT. */
    string_dyn_copy (sent, NULL);
    irc_server_xfer_resume_ready_cb (NULL, NULL, "xfer_resume_ready",
                                     WEECHAT_HOOK_SIGNAL_POINTER, infolist);
    STRCMP_EQUAL("PRIVMSG bob :\001DCC RESUME \"my file.txt\" 5000 100\001",
                 *sent);
    string_dyn_copy (sent, NULL);
    irc_server_xfer_send_accept_resume_cb (NULL, NULL,
                                           "xfer_send_accept_resume",
                                           WEECHAT_HOOK_SIGNAL_POINTER,
                                           infolist);
    STRCMP_EQUAL("PRIVMSG bob :\001DCC ACCEPT \"my file.txt\" 5000 100\001",
                 *sent);
    infolist_free (infolist);

    /* DCC SEND for a passive receive (with token), DCC CHAT, IPv6. */
    infolist = infolist_new (NULL);
    CHECK(infolist);
    ptr_item = infolist_new_item (infolist);
    CHECK(ptr_item);
    infolist_new_var_string (ptr_item, "plugin_name", "irc");
    infolist_new_var_string (ptr_item, "plugin_id", IRC_CB_SERVER);
    infolist_new_var_string (ptr_item, "type_string", "file_recv_passive");
    infolist_new_var_string (ptr_item, "remote_nick", "bob");
    infolist_new_var_string (ptr_item, "local_address", "::1");
    infolist_new_var_string (ptr_item, "filename", "file.txt");
    infolist_new_var_integer (ptr_item, "port", 0);
    infolist_new_var_string (ptr_item, "size", "1234");
    infolist_new_var_string (ptr_item, "start_resume", "100");
    infolist_new_var_string (ptr_item, "token", "42");
    string_dyn_copy (sent, NULL);
    irc_server_xfer_send_ready_cb (NULL, NULL, "xfer_send_ready",
                                   WEECHAT_HOOK_SIGNAL_POINTER, infolist);
    STRCMP_EQUAL((ipv6_ok) ?
                 "PRIVMSG bob :\001DCC SEND file.txt ::1 0 1234 42\001" : "",
                 *sent);
    string_dyn_copy (sent, NULL);
    irc_server_xfer_resume_ready_cb (NULL, NULL, "xfer_resume_ready",
                                     WEECHAT_HOOK_SIGNAL_POINTER, infolist);
    STRCMP_EQUAL("PRIVMSG bob :\001DCC RESUME file.txt 0 100 42\001", *sent);
    infolist_free (infolist);

    infolist = infolist_new (NULL);
    CHECK(infolist);
    ptr_item = infolist_new_item (infolist);
    CHECK(ptr_item);
    infolist_new_var_string (ptr_item, "plugin_name", "irc");
    infolist_new_var_string (ptr_item, "plugin_id", IRC_CB_SERVER);
    infolist_new_var_string (ptr_item, "type_string", "chat_send");
    infolist_new_var_string (ptr_item, "remote_nick", "bob");
    infolist_new_var_string (ptr_item, "local_address", "127.0.0.1");
    infolist_new_var_integer (ptr_item, "port", 5001);
    string_dyn_copy (sent, NULL);
    irc_server_xfer_send_ready_cb (NULL, NULL, "xfer_send_ready",
                                   WEECHAT_HOOK_SIGNAL_POINTER, infolist);
    STRCMP_EQUAL("PRIVMSG bob :\001DCC CHAT chat 2130706433 5001\001", *sent);
    infolist_free (infolist);

    /* Other plugin or unknown server: ignored. */
    infolist = infolist_new (NULL);
    CHECK(infolist);
    ptr_item = infolist_new_item (infolist);
    CHECK(ptr_item);
    infolist_new_var_string (ptr_item, "plugin_name", "other");
    infolist_new_var_string (ptr_item, "plugin_id", IRC_CB_SERVER);
    string_dyn_copy (sent, NULL);
    irc_server_xfer_send_ready_cb (NULL, NULL, "xfer_send_ready",
                                   WEECHAT_HOOK_SIGNAL_POINTER, infolist);
    irc_server_xfer_resume_ready_cb (NULL, NULL, "xfer_resume_ready",
                                     WEECHAT_HOOK_SIGNAL_POINTER, infolist);
    irc_server_xfer_send_accept_resume_cb (NULL, NULL,
                                           "xfer_send_accept_resume",
                                           WEECHAT_HOOK_SIGNAL_POINTER,
                                           infolist);
    STRCMP_EQUAL("", *sent);
    infolist_free (infolist);
}

/*
 * Callback for IRC modifiers "irc_in_xxx" and "irc_in2_xxx": return the
 * string given in pointer (NULL = no change).
 */

char *
test_irc_server_modifier_string_cb (const void *pointer, void *data,
                                    const char *modifier,
                                    const char *modifier_data,
                                    const char *string)
{
    /* Make C compiler happy. */
    (void) data;
    (void) modifier;
    (void) modifier_data;
    (void) string;

    return (pointer) ? strdup ((const char *)pointer) : NULL;
}

/*
 * Test functions:
 *   irc_server_msgq_flush
 */

TEST(IrcServerCallbacks, MsgqFlush)
{
    struct t_hook *ptr_hook;
    char buffer[1024];

    connect ();

    /* Leading spaces are ignored. */
    snprintf (buffer, sizeof (buffer), "   PING :spaces\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :spaces", *sent);
    POINTERS_EQUAL(NULL, irc_recv_msgq);
    POINTERS_EQUAL(NULL, irc_msgq_last_msg);
    string_dyn_copy (sent, NULL);

    /* Only spaces: ignored. */
    snprintf (buffer, sizeof (buffer), "   \r\n");
    irc_server_msgq_add_buffer (server, buffer);
    CHECK(irc_recv_msgq);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("", *sent);
    POINTERS_EQUAL(NULL, irc_recv_msgq);

    /* Connection lost (real server without socket): message ignored. */
    server->fake_server = 0;
    snprintf (buffer, sizeof (buffer), "PING :lost\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    server->fake_server = 1;
    STRCMP_EQUAL("", *sent);
    POINTERS_EQUAL(NULL, irc_recv_msgq);

    /* Several messages in the queue. */
    snprintf (buffer, sizeof (buffer), "PING :1\r\nPING :2\r\nPING :3\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :1\nPONG :2\nPONG :3", *sent);
    string_dyn_copy (sent, NULL);

    /* Modifier "irc_in_ping": message changed. */
    ptr_hook = hook_modifier (NULL, "irc_in_ping",
                              &test_irc_server_modifier_string_cb,
                              "PING :modified", NULL);
    snprintf (buffer, sizeof (buffer), "PING :orig\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :modified", *sent);
    LONGS_EQUAL(IRC_RAW_FLAG_SEND, last_irc_raw_message->flags);
    STRCMP_EQUAL("PONG :modified", last_irc_raw_message->message);
    LONGS_EQUAL(IRC_RAW_FLAG_RECV | IRC_RAW_FLAG_MODIFIED,
                last_irc_raw_message->prev_message->flags);
    STRCMP_EQUAL("PING :modified",
                 last_irc_raw_message->prev_message->message);
    string_dyn_copy (sent, NULL);
    unhook (ptr_hook);

    /* Modifier "irc_in_ping": message split in two messages. */
    ptr_hook = hook_modifier (NULL, "irc_in_ping",
                              &test_irc_server_modifier_string_cb,
                              "PING :a\nPING :b", NULL);
    snprintf (buffer, sizeof (buffer), "PING :orig\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :a\nPONG :b", *sent);
    string_dyn_copy (sent, NULL);
    unhook (ptr_hook);

    /* Modifier "irc_in_ping": same message (no change). */
    ptr_hook = hook_modifier (NULL, "irc_in_ping",
                              &test_irc_server_modifier_string_cb,
                              "PING :orig", NULL);
    snprintf (buffer, sizeof (buffer), "PING :orig\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :orig", *sent);
    LONGS_EQUAL(IRC_RAW_FLAG_RECV,
                last_irc_raw_message->prev_message->flags);
    STRCMP_EQUAL("PING :orig", last_irc_raw_message->prev_message->message);
    string_dyn_copy (sent, NULL);
    unhook (ptr_hook);

    /* Modifier "irc_in_ping": message dropped. */
    ptr_hook = hook_modifier (NULL, "irc_in_ping",
                              &test_irc_server_modifier_string_cb,
                              "", NULL);
    snprintf (buffer, sizeof (buffer), "PING :orig\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("", *sent);
    LONGS_EQUAL(IRC_RAW_FLAG_RECV | IRC_RAW_FLAG_MODIFIED,
                last_irc_raw_message->flags);
    STRCMP_EQUAL("(message dropped)", last_irc_raw_message->message);
    unhook (ptr_hook);

    /* Modifier "irc_in2_ping": message changed. */
    ptr_hook = hook_modifier (NULL, "irc_in2_ping",
                              &test_irc_server_modifier_string_cb,
                              "PING :modified2", NULL);
    snprintf (buffer, sizeof (buffer), "PING :orig\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :modified2", *sent);
    string_dyn_copy (sent, NULL);
    unhook (ptr_hook);

    /* Modifier "irc_in2_ping": message dropped. */
    ptr_hook = hook_modifier (NULL, "irc_in2_ping",
                              &test_irc_server_modifier_string_cb,
                              "", NULL);
    snprintf (buffer, sizeof (buffer), "PING :orig\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("", *sent);
    unhook (ptr_hook);

    /* WeeChat color codes are replaced by "?". */
    snprintf (buffer, sizeof (buffer), "PING :a\x19" "01b\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :a?b", *sent);
    string_dyn_copy (sent, NULL);

    /* Charset decoding on channel name or text, and with UTF8ONLY. */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_CHARSET_MESSAGE], "channel", 1);
    snprintf (buffer, sizeof (buffer),
              ":bob!user@host NOTICE #test :hello\r\n"
              ":bob!user@host NOTICE alice :hello\r\n"
              ":bob NOTICE alice :hello\r\n"
              "PING :channel\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :channel", *sent);
    string_dyn_copy (sent, NULL);
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_CHARSET_MESSAGE], "text", 1);
    snprintf (buffer, sizeof (buffer), "PING :text\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :text", *sent);
    string_dyn_copy (sent, NULL);
    server->utf8only = 1;
    snprintf (buffer, sizeof (buffer), "PING :utf8only\r\n");
    irc_server_msgq_add_buffer (server, buffer);
    irc_server_msgq_flush ();
    STRCMP_EQUAL("PONG :utf8only", *sent);
    string_dyn_copy (sent, NULL);
    server->utf8only = 0;
}

/*
 * Test functions:
 *   irc_server_recv_cb (without TLS)
 */

TEST(IrcServerCallbacks, RecvCb)
{
    int sv[2], fd_pipe[2], i;
    char buffer[4096];
    size_t length;

    LONGS_EQUAL(WEECHAT_RC_ERROR, irc_server_recv_cb (NULL, NULL, -1));

    connect ();

    /* Fake server: error. */
    LONGS_EQUAL(WEECHAT_RC_ERROR, irc_server_recv_cb (server, NULL, -1));

    /* Use a socket pair: one end for WeeChat, the other for the server. */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    LONGS_EQUAL(0, fcntl (sv[0], F_SETFL,
                          fcntl (sv[0], F_GETFL) | O_NONBLOCK));
    LONGS_EQUAL(0, fcntl (sv[1], F_SETFL,
                          fcntl (sv[1], F_GETFL) | O_NONBLOCK));
    server->fake_server = 0;
    server->tls_connected = 0;
    server->sock = sv[0];

    /* No data available: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("", *sent);
    LONGS_EQUAL(1, server->is_connected);

    /* Two messages. */
    snprintf (buffer, sizeof (buffer), "PING :1\r\nPING :2\r\n");
    LONGS_EQUAL(strlen (buffer), send (sv[1], buffer, strlen (buffer), 0));
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("PONG :1\nPONG :2", *sent);
    string_dyn_copy (sent, NULL);
    /* Messages sent by WeeChat are received by the server. */
    snprintf (buffer, sizeof (buffer), "PONG :1\r\nPONG :2\r\n");
    length = strlen (buffer);
    memset (buffer, 0, sizeof (buffer));
    LONGS_EQUAL(length, recv (sv[1], buffer, sizeof (buffer) - 1, 0));
    STRCMP_EQUAL("PONG :1\r\nPONG :2\r\n", buffer);

    /* Message received in two parts. */
    snprintf (buffer, sizeof (buffer), "PING :par");
    LONGS_EQUAL(strlen (buffer), send (sv[1], buffer, strlen (buffer), 0));
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("", *sent);
    STRCMP_EQUAL("PING :par", server->unterminated_message);
    snprintf (buffer, sizeof (buffer), "t\r\n");
    LONGS_EQUAL(strlen (buffer), send (sv[1], buffer, strlen (buffer), 0));
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("PONG :part", *sent);
    POINTERS_EQUAL(NULL, server->unterminated_message);
    string_dyn_copy (sent, NULL);
    (void) recv (sv[1], buffer, sizeof (buffer), 0);

    /* Data longer than the receive buffer: read in two calls. */
    memset (buffer, 'a', 4000);
    buffer[4000] = '\0';
    LONGS_EQUAL(4000, send (sv[1], buffer, 4000, 0));
    LONGS_EQUAL(500, send (sv[1], buffer, 500, 0));
    snprintf (buffer, sizeof (buffer), "\r\nPING :long\r\n");
    LONGS_EQUAL(strlen (buffer), send (sv[1], buffer, strlen (buffer), 0));
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("", *sent);
    CHECK(server->unterminated_message);
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("PONG :long", *sent);
    POINTERS_EQUAL(NULL, server->unterminated_message);
    string_dyn_copy (sent, NULL);
    (void) recv (sv[1], buffer, sizeof (buffer), 0);

    /*
     * Very long line without end of line: the unterminated message is
     * limited (data received after the limit is ignored).
     */
    memset (buffer, 'b', 4000);
    for (i = 0; i < 20; i++)
    {
        LONGS_EQUAL(4000, send (sv[1], buffer, 4000, 0));
        LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    }
    CHECK(server->unterminated_message);
    length = strlen (server->unterminated_message);
    CHECK(length >= IRC_SERVER_RECV_MSG_MAX_LENGTH);
    CHECK(length < IRC_SERVER_RECV_MSG_MAX_LENGTH + 4096);
    snprintf (buffer, sizeof (buffer), "\r\nPING :after\r\n");
    LONGS_EQUAL(strlen (buffer), send (sv[1], buffer, strlen (buffer), 0));
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    POINTERS_EQUAL(NULL, server->unterminated_message);
    STRCMP_EQUAL("PONG :after", *sent);
    string_dyn_copy (sent, NULL);

    /*
     * Connection closed by peer: disconnected (data sent by WeeChat is read
     * first, otherwise the connection is reset instead of closed).
     */
    while (recv (sv[1], buffer, sizeof (buffer), 0) > 0)
    {
    }
    close (sv[1]);
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    record_stop ();
    CHECK_CB_MSG("=!=",
                 "irc: reading data on socket: error 0 "
                 "(connection closed by peer)");
    CHECK_CB_MSG("--", "irc: disconnecting from server...");
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(-1, server->sock);

    /* Error on socket (not a socket): disconnected. */
    connect ();
    LONGS_EQUAL(0, pipe (fd_pipe));
    server->fake_server = 0;
    server->tls_connected = 0;
    server->sock = fd_pipe[0];
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, fd_pipe[0]));
    record_stop ();
    RECORD_CHECK_MSG_REGEX(IRC_CB_BUFFER,
                           "^irc: reading data on socket: error [0-9]+ ");
    CHECK_CB_MSG("--", "irc: disconnecting from server...");
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(-1, server->sock);
    close (fd_pipe[1]);

    server->fake_server = 1;
}

/*
 * Test functions:
 *   irc_server_recv_cb (with TLS)
 */

TEST(IrcServerCallbacks, RecvCbTls)
{
    struct t_test_irc_tls *tls;
    int sv[2];
    char buffer[8192];
    const char *str_ping = "PING :tls\r\n";

    connect ();

    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    server->fake_server = 0;
    server->sock = sv[0];

    /* TLS connected without session: error. */
    server->tls_connected = 1;
    LONGS_EQUAL(WEECHAT_RC_ERROR, irc_server_recv_cb (server, NULL, sv[0]));
    server->tls_connected = 0;

    tls = test_irc_server_tls_connect (
        server,
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);

    /* No data available: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("", *sent);
    LONGS_EQUAL(1, server->is_connected);

    /* One message, the answer is received by the server. */
    LONGS_EQUAL(strlen (str_ping),
                gnutls_record_send (tls->server.session, str_ping,
                                    strlen (str_ping)));
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("PONG :tls", *sent);
    string_dyn_copy (sent, NULL);
    memset (buffer, 0, sizeof (buffer));
    LONGS_EQUAL(strlen ("PONG :tls\r\n"),
                gnutls_record_recv (tls->server.session, buffer,
                                    sizeof (buffer) - 1));
    STRCMP_EQUAL("PONG :tls\r\n", buffer);

    /*
     * TLS record longer than the receive buffer: all data is read in a
     * single call (data pending in GnuTLS buffers).
     */
    memset (buffer, 0, sizeof (buffer));
    memset (buffer, 'a', 6000);
    strcat (buffer, "\r\nPING :long\r\n");
    LONGS_EQUAL(strlen (buffer),
                gnutls_record_send (tls->server.session, buffer,
                                    strlen (buffer)));
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    STRCMP_EQUAL("PONG :long", *sent);
    POINTERS_EQUAL(NULL, server->unterminated_message);
    string_dyn_copy (sent, NULL);
    (void) gnutls_record_recv (tls->server.session, buffer, sizeof (buffer));

    /* Connection closed by peer: disconnected. */
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_bye (tls->server.session, GNUTLS_SHUT_WR));
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    record_stop ();
    CHECK_CB_MSG("=!=",
                 "irc: reading data on socket: error 0 "
                 "(connection closed by peer)");
    CHECK_CB_MSG("--", "irc: disconnecting from server...");
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(0, server->tls_connected);
    LONGS_EQUAL(-1, server->sock);
    /* The client session has been freed by WeeChat. */
    tls->client.session = NULL;
    test_irc_server_tls_disconnect (server, tls);
    close (sv[1]);

    /* Invalid data received: disconnected. */
    connect ();
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    server->fake_server = 0;
    server->sock = sv[0];
    tls = test_irc_server_tls_connect (
        server,
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    memset (tls->pipe_server_to_client.data, 0x42, 64);
    tls->pipe_server_to_client.size = 64;
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, irc_server_recv_cb (server, NULL, sv[0]));
    record_stop ();
    RECORD_CHECK_MSG_REGEX(IRC_CB_BUFFER,
                           "^irc: reading data on socket: error -[0-9]+ ");
    CHECK_CB_MSG("--", "irc: disconnecting from server...");
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(-1, server->sock);
    tls->client.session = NULL;
    test_irc_server_tls_disconnect (server, tls);
    close (sv[1]);

    server->fake_server = 1;
}
