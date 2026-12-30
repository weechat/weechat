/*
 * SPDX-FileCopyrightText: 2021-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test network functions */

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
#include <signal.h>
#include <sys/uio.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>
#include "src/core/weechat.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-network.h"
#include "src/core/core-proxy.h"
#include "src/core/core-string.h"
#include "src/gui/gui-chat.h"
#include "src/plugins/weechat-plugin.h"

extern gnutls_certificate_credentials_t gnutls_xcred;

extern void network_allocate_credentials (void);
extern int network_is_ip_address (const char *address);
extern int network_addrinfo_has_family (struct addrinfo *addrinfo,
                                        int family);
extern int network_send_with_retry (int sock, const void *buffer, int length,
                                    int flags);
extern int network_recv_with_retry (int sock, void *buffer, int length,
                                    int flags);
extern int network_pass_httpproxy (struct t_proxy *proxy, int sock,
                                   const char *address, int port);
extern int network_resolve (const char *hostname, char *ip, int *version);
extern int network_pass_socks4proxy (struct t_proxy *proxy, int sock,
                                     const char *address, int port);
extern int network_pass_socks5proxy (struct t_proxy *proxy, int sock,
                                     const char *address, int port);
extern int network_connect (int sock, const struct sockaddr *addr,
                            socklen_t addrlen);
extern int network_load_system_ca_file (int force_display);
extern int network_load_user_ca_files (int force_display);
extern void network_connect_child (struct t_hook *hook_connect);
extern int network_connect_child_timer_cb (const void *pointer, void *data,
                                           int remaining_calls);
extern int network_connect_gnutls_handshake_fd_cb (const void *pointer,
                                                   void *data, int fd);
extern int network_connect_gnutls_handshake_timer_cb (const void *pointer,
                                                      void *data,
                                                      int remaining_calls);
extern int network_connect_child_read_cb (const void *pointer, void *data,
                                          int fd);
}

/* Certificate authority (self-signed) loaded in tests. */
#define TEST_NETWORK_CA_PEM                                             \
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

/* Key of the certificate authority. */
#define TEST_NETWORK_KEY_PEM                                            \
    "-----BEGIN PRIVATE KEY-----\n"                                     \
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgPSwgHHbciMM2Gbhr\n" \
    "w+idMryIinb30cSBaPsZlxrOVhqhRANCAATeyBk2GzkC7hIrDOBKYT9Vd8Rg+6+b\n" \
    "qk0I3ODE+6Ug8rD4qRALQnyrjQ3PGuFWSwy/MykRESbKbfwnQGQsOMAJ\n"         \
    "-----END PRIVATE KEY-----\n"

/* Pre-shared key used for TLS connections in tests (no certificate). */
#define TEST_NETWORK_TLS_PSK "0123456789abcdef0123456789abcdef"
#define TEST_NETWORK_TLS_PSK_SIZE 32
#define TEST_NETWORK_TLS_PRIORITY                                       \
    "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"                 \
    "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1"

int test_network_connect_cb_count = 0;
int test_network_connect_cb_status = -1;
int test_network_connect_cb_gnutls_rc = 0;
int test_network_connect_cb_sock = -1;
char test_network_connect_cb_error[1024];
char test_network_connect_cb_ip_address[1024];
struct t_hook *test_network_hook_to_remove = NULL;

/*
 * Callback for connect hooks created in tests: save the arguments.
 */

int
test_network_connect_cb (const void *pointer, void *data,
                         int status, int gnutls_rc, int sock,
                         const char *error, const char *ip_address)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    test_network_connect_cb_count++;
    test_network_connect_cb_status = status;
    test_network_connect_cb_gnutls_rc = gnutls_rc;
    test_network_connect_cb_sock = sock;
    snprintf (test_network_connect_cb_error,
              sizeof (test_network_connect_cb_error),
              "%s", (error) ? error : "(null)");
    snprintf (test_network_connect_cb_ip_address,
              sizeof (test_network_connect_cb_ip_address),
              "%s", (ip_address) ? ip_address : "(null)");

    return WEECHAT_RC_OK;
}

/*
 * Callback for timers created in tests (never called).
 */

int
test_network_timer_cb (const void *pointer, void *data, int remaining_calls)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

/*
 * Remove the connect hook during the TLS handshake (GnuTLS handshake hook
 * function), like a plugin or script disconnecting in a callback called
 * during the handshake.
 */

int
test_network_handshake_unhook_cb (gnutls_session_t session,
                                  unsigned int htype, unsigned int when,
                                  unsigned int incoming,
                                  const gnutls_datum_t *msg)
{
    /* Make C++ compiler happy. */
    (void) session;
    (void) htype;
    (void) when;
    (void) incoming;
    (void) msg;

    unhook (test_network_hook_to_remove);
    test_network_hook_to_remove = NULL;

    return 0;
}

/*
 * Give the pre-shared key to the TLS test server (callback for GnuTLS).
 */

int
test_network_tls_psk_cb (gnutls_session_t session, const char *username,
                         gnutls_datum_t *key)
{
    /* Make C compiler happy. */
    (void) session;
    (void) username;

    key->data = (unsigned char *)gnutls_malloc (TEST_NETWORK_TLS_PSK_SIZE);
    if (!key->data)
        return -1;
    memcpy (key->data, TEST_NETWORK_TLS_PSK, TEST_NETWORK_TLS_PSK_SIZE);
    key->size = TEST_NETWORK_TLS_PSK_SIZE;

    return 0;
}

TEST_GROUP(CoreNetwork)
{
};

/*
 * Test functions:
 *   network_init_gcrypt
 */

TEST(CoreNetwork, InitGcrypt)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_load_system_ca_file
 *   network_load_user_ca_files
 *   network_load_ca_files
 *   network_reload_ca_files
 *
 * Note: options are changed without their callback, so that the
 * certificates are not reloaded (loading the system certificates is slow);
 * the test certificate authority stays in the credentials.
 */

TEST(CoreNetwork, LoadCaFiles)
{
    char *path, *path_missing, *path_invalid, *value, message[4096];
    FILE *file;
    int old_no_gnutls, old_num_certs, old_num_certs_system;
    int old_num_certs_user;

    old_num_certs = network_num_certs;
    old_num_certs_system = network_num_certs_system;
    old_num_certs_user = network_num_certs_user;

    path = string_eval_path_home ("${weechat_config_dir}/test_ca.pem",
                                  NULL, NULL, NULL);
    CHECK(path);
    file = fopen (path, "w");
    CHECK(file);
    fputs (TEST_NETWORK_CA_PEM, file);
    fclose (file);
    path_missing = string_eval_path_home (
        "${weechat_config_dir}/test_ca_missing.pem", NULL, NULL, NULL);
    CHECK(path_missing);
    path_invalid = string_eval_path_home (
        "${weechat_config_dir}/test_ca_invalid.pem", NULL, NULL, NULL);
    CHECK(path_invalid);

    /* GnuTLS disabled: nothing is loaded. */
    old_no_gnutls = weechat_no_gnutls;
    weechat_no_gnutls = 1;
    LONGS_EQUAL(0, network_load_system_ca_file (1));
    LONGS_EQUAL(0, network_load_user_ca_files (1));
    network_load_ca_files (1);
    network_reload_ca_files (1);
    LONGS_EQUAL(old_num_certs, network_num_certs);
    weechat_no_gnutls = old_no_gnutls;

    config_file_option_set (config_network_gnutls_ca_system, "off", 0);
    string_asprintf (&value, "%s:%s:", path, path_missing);
    config_file_option_set (config_network_gnutls_ca_user, value, 0);
    free (value);

    record_start ();

    /* System certificates disabled. */
    LONGS_EQUAL(0, network_load_system_ca_file (1));
    RECORD_CHECK_NO_MSG();

    /* User certificates: one valid file, one missing file. */
    LONGS_EQUAL(1, network_load_user_ca_files (1));
    LONGS_EQUAL(1, network_num_certs_user);
    snprintf (message, sizeof (message),
              "1 certificate loaded (file: %s)", path);
    RECORD_CHECK_MSG("core.weechat", "", message, "tls");
    snprintf (message, sizeof (message),
              "Warning: failed to load certificate authorities from file %s "
              "(file not found)", path_missing);
    RECORD_CHECK_MSG("core.weechat", GUI_CHAT_PREFIX_ERROR_DEFAULT, message,
                     "tls");

    /* Invalid file. */
    file = fopen (path_invalid, "w");
    CHECK(file);
    fputs ("-----BEGIN CERTIFICATE-----\ninvalid\n"
           "-----END CERTIFICATE-----\n", file);
    fclose (file);
    config_file_option_set (config_network_gnutls_ca_user, path_invalid, 0);
    record_stop ();
    record_start ();
    LONGS_EQUAL(0, network_load_user_ca_files (0));
    LONGS_EQUAL(0, network_num_certs_user);
    snprintf (message, sizeof (message),
              "Warning: failed to load certificate authorities from file %s",
              path_invalid);
    RECORD_CHECK_MSG("core.weechat", GUI_CHAT_PREFIX_ERROR_DEFAULT, message,
                     "tls");

    record_stop ();

    /* Restore options and counters. */
    config_file_option_reset (config_network_gnutls_ca_user, 0);
    config_file_option_reset (config_network_gnutls_ca_system, 0);
    network_num_certs = old_num_certs;
    network_num_certs_system = old_num_certs_system;
    network_num_certs_user = old_num_certs_user;

    unlink (path);
    unlink (path_invalid);
    free (path);
    free (path_missing);
    free (path_invalid);
}

/*
 * Test functions:
 *   network_reload_ca_files
 */

TEST(CoreNetwork, ReloadCaFiles)
{
    gnutls_certificate_credentials_t old_xcred;
    gnutls_x509_trust_list_t trust_list;
    gnutls_x509_trust_list_iter_t iter;
    gnutls_x509_crt_t crt;
    gnutls_datum_t cert, key;
    char *path;
    FILE *file;
    int i, count, old_num_certs, old_num_certs_system, old_num_certs_user;

    old_num_certs = network_num_certs;
    old_num_certs_system = network_num_certs_system;
    old_num_certs_user = network_num_certs_user;

    path = string_eval_path_home ("${weechat_config_dir}/test_ca_reload.pem",
                                  NULL, NULL, NULL);
    CHECK(path);
    file = fopen (path, "w");
    CHECK(file);
    fputs (TEST_NETWORK_CA_PEM, file);
    fclose (file);

    /* Options are changed without their callback. */
    config_file_option_set (config_network_gnutls_ca_system, "off", 0);
    config_file_option_set (config_network_gnutls_ca_user, path, 0);

    /* Use other credentials for this test, with a certificate and a key. */
    old_xcred = gnutls_xcred;
    network_allocate_credentials ();
    cert.data = (unsigned char *)TEST_NETWORK_CA_PEM;
    cert.size = strlen (TEST_NETWORK_CA_PEM);
    key.data = (unsigned char *)TEST_NETWORK_KEY_PEM;
    key.size = strlen (TEST_NETWORK_KEY_PEM);
    LONGS_EQUAL(0, gnutls_certificate_set_x509_key_mem (
                    gnutls_xcred, &cert, &key, GNUTLS_X509_FMT_PEM));

    for (i = 0; i < 2; i++)
    {
        network_reload_ca_files (0);
        LONGS_EQUAL(1, network_num_certs);

        /* Same credentials: the certificate and key are still there. */
        LONGS_EQUAL(0, gnutls_certificate_get_crt_raw (gnutls_xcred, 0, 0,
                                                       &cert));

        /* The list of trusted certificates has been replaced. */
        gnutls_certificate_get_trust_list (gnutls_xcred, &trust_list);
        count = 0;
        iter = NULL;
        while (gnutls_x509_trust_list_iter_get_ca (trust_list, &iter,
                                                   &crt) == 0)
        {
            gnutls_x509_crt_deinit (crt);
            count++;
        }
        LONGS_EQUAL(1, count);
    }

    /* Restore credentials, options and counters. */
    gnutls_certificate_free_credentials (gnutls_xcred);
    gnutls_xcred = old_xcred;
    config_file_option_reset (config_network_gnutls_ca_user, 0);
    config_file_option_reset (config_network_gnutls_ca_system, 0);
    network_num_certs = old_num_certs;
    network_num_certs_system = old_num_certs_system;
    network_num_certs_user = old_num_certs_user;

    unlink (path);
    free (path);
}

/*
 * Test functions:
 *   network_init_gnutls
 */

TEST(CoreNetwork, InitGnutls)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_end
 */

TEST(CoreNetwork, End)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_is_ip_address
 */

TEST(CoreNetwork, IsIpAddress)
{
    /* Invalid address */
    LONGS_EQUAL(0, network_is_ip_address (NULL));
    LONGS_EQUAL(0, network_is_ip_address (""));
    LONGS_EQUAL(0, network_is_ip_address ("abc"));
    LONGS_EQUAL(0, network_is_ip_address ("1"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2.3"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2.3.a"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2.3.4.5"));
#ifndef __APPLE__
    /* inet_pton on macOS accepts leading zeros. */
    LONGS_EQUAL(0, network_is_ip_address ("001.002.003.004"));
#endif

    /* Valid IPv4 */
    LONGS_EQUAL(1, network_is_ip_address ("127.0.0.1"));
    LONGS_EQUAL(1, network_is_ip_address ("1.2.3.4"));

    /* Valid IPv6 */
    LONGS_EQUAL(1, network_is_ip_address ("::1"));
    LONGS_EQUAL(1, network_is_ip_address ("2001:0db8:0000:85a3:0000:0000:ac1f:8001"));
    LONGS_EQUAL(1, network_is_ip_address ("2001:db8:0:85a3:0:0:ac1f:8001"));
    LONGS_EQUAL(1, network_is_ip_address ("2001:db8:0:85a3::ac1f:8001"));
}

/*
 * Test functions:
 *   network_addrinfo_has_family
 */

TEST(CoreNetwork, AddrinfoHasFamily)
{
    struct addrinfo addr1, addr2;

    memset (&addr1, 0, sizeof (addr1));
    memset (&addr2, 0, sizeof (addr2));

    /* Empty list */
    LONGS_EQUAL(0, network_addrinfo_has_family (NULL, AF_INET));
    LONGS_EQUAL(0, network_addrinfo_has_family (NULL, AF_INET6));

    /* One IPv4 address */
    addr1.ai_family = AF_INET;
    LONGS_EQUAL(1, network_addrinfo_has_family (&addr1, AF_INET));
    LONGS_EQUAL(0, network_addrinfo_has_family (&addr1, AF_INET6));

    /* IPv4 + IPv6 addresses */
    addr2.ai_family = AF_INET6;
    addr1.ai_next = &addr2;
    LONGS_EQUAL(1, network_addrinfo_has_family (&addr1, AF_INET));
    LONGS_EQUAL(1, network_addrinfo_has_family (&addr1, AF_INET6));
    LONGS_EQUAL(0, network_addrinfo_has_family (&addr1, AF_UNSPEC));
}

/*
 * Test functions:
 *   network_connect_with_fork
 */

TEST(CoreNetwork, ConnectWithFork)
{
    /* TODO: write tests */
}

TEST_GROUP(CoreNetworkWithSocket)
{
    int sock;
    int sock_peer;
    unsigned char data_sent[8192];
    int data_sent_size;
    struct t_proxy *proxy;

    /*
     * Write the reply of the peer (fake proxy) in advance, then shut down the
     * peer for writing: the function tested gets the data then end of file,
     * so it can never block.
     */

    void peer_reply (const void *data, int size)
    {
        if (size > 0)
            LONGS_EQUAL(size, send (sock_peer, data, size, 0));
        LONGS_EQUAL(0, shutdown (sock_peer, SHUT_WR));
    }

    /*
     * Read all data sent to the peer.
     */

    void peer_read ()
    {
        int num_read;

        data_sent_size = 0;
        while (data_sent_size < (int)sizeof (data_sent))
        {
            num_read = recv (sock_peer, data_sent + data_sent_size,
                             sizeof (data_sent) - data_sent_size,
                             MSG_DONTWAIT);
            if (num_read <= 0)
                break;
            data_sent_size += num_read;
        }
    }

    /*
     * Replace the sockets by a socketpair of type SOCK_SEQPACKET: each call
     * to recv() returns at most one message sent by the peer, so the data
     * can be received in many parts (like on a real network).
     *
     * Return 1 if OK, 0 if SOCK_SEQPACKET is not supported (for example on
     * macOS): then the test must be skipped.
     */

    int use_seqpacket ()
    {
        int sv[2];

        if (socketpair (AF_UNIX, SOCK_SEQPACKET, 0, sv) != 0)
            return 0;
        close (sock);
        close (sock_peer);
        sock = sv[0];
        sock_peer = sv[1];
        return 1;
    }

    /*
     * Send data to the peer in many parts (one byte per message), then shut
     * down the peer for writing.
     */

    void peer_reply_parts (const void *data, int size)
    {
        int i;

        for (i = 0; i < size; i++)
        {
            LONGS_EQUAL(1, send (sock_peer, (const char *)data + i, 1, 0));
        }
        LONGS_EQUAL(0, shutdown (sock_peer, SHUT_WR));
    }

    void new_proxy (const char *type, const char *username,
                    const char *password)
    {
        proxy_free (proxy);
        proxy = proxy_new ("test_proxy", type, "off", "127.0.0.1", "1080",
                           username, password);
        CHECK(proxy);
    }

    void setup ()
    {
        int sv[2];

        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
        sock = sv[0];
        sock_peer = sv[1];
        data_sent_size = 0;
        proxy = NULL;
    }

    void teardown ()
    {
        close (sock);
        close (sock_peer);
        proxy_free (proxy);
    }
};

/*
 * Test functions:
 *   network_send_with_retry
 */

TEST(CoreNetworkWithSocket, SendWithRetry)
{
    LONGS_EQUAL(4, network_send_with_retry (sock, "test", 4, 0));
    peer_read ();
    LONGS_EQUAL(4, data_sent_size);
    MEMCMP_EQUAL("test", data_sent, 4);

    /* Peer closed: error, nothing sent. */
    close (sock_peer);
    sock_peer = socket (AF_UNIX, SOCK_STREAM, 0);
    LONGS_EQUAL(0, network_send_with_retry (sock, "test", 4, 0));
}

/*
 * Test functions:
 *   network_recv_with_retry
 */

TEST(CoreNetworkWithSocket, RecvWithRetry)
{
    char buffer[16];

    peer_reply ("hello", 5);

    /* Data available: returned (up to the size asked). */
    LONGS_EQUAL(2, network_recv_with_retry (sock, buffer, 2, 0));
    MEMCMP_EQUAL("he", buffer, 2);
    LONGS_EQUAL(3, network_recv_with_retry (sock, buffer, sizeof (buffer), 0));
    MEMCMP_EQUAL("llo", buffer, 3);

    /* End of file. */
    LONGS_EQUAL(0, network_recv_with_retry (sock, buffer, sizeof (buffer), 0));
}

TEST(CoreNetworkWithSocket, RecvWithRetryParts)
{
    char buffer[16];

    /* Data received in many parts: all parts are read. */
    if (!use_seqpacket ())
        return;
    peer_reply_parts ("hello", 5);
    LONGS_EQUAL(5, network_recv_with_retry (sock, buffer, 5, 0));
    MEMCMP_EQUAL("hello", buffer, 5);

    /* End of file. */
    LONGS_EQUAL(0, network_recv_with_retry (sock, buffer, sizeof (buffer), 0));
}

/*
 * Test functions:
 *   network_pass_httpproxy
 */

TEST(CoreNetworkWithSocket, PassHttpproxy)
{
    const char *reply_ok = "HTTP/1.1 200 Connection established\r\n\r\n";

    /* Without authentication. */
    new_proxy ("http", "", "");
    peer_reply (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "irc.example.org",
                                           6697));
    peer_read ();
    data_sent[data_sent_size] = '\0';
    STRCMP_EQUAL("CONNECT irc.example.org:6697 HTTP/1.0\r\n\r\n",
                 (char *)data_sent);
}

TEST(CoreNetworkWithSocket, PassHttpproxyDataAfterHeaders)
{
    const char *reply_ok = "HTTP/1.1 200 Connection established\r\n"
        "Proxy-Agent: test\r\n"
        "\r\n"
        ":irc.example.org NOTICE * :*** Looking up your hostname...\r\n";
    char buffer[256];
    int length;

    /* Data sent by the server after the headers is not read. */
    new_proxy ("http", "", "");
    peer_reply (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "irc.example.org",
                                           6697));
    length = recv (sock, buffer, sizeof (buffer) - 1, 0);
    CHECK(length > 0);
    buffer[length] = '\0';
    STRCMP_EQUAL(":irc.example.org NOTICE * :*** Looking up your hostname...\r\n",
                 buffer);
}

TEST(CoreNetworkWithSocket, PassHttpproxyParts)
{
    const char *reply_ok = "HTTP/1.1 200 Connection established\r\n\r\n";

    /* Reply received in many parts. */
    if (!use_seqpacket ())
        return;
    new_proxy ("http", "", "");
    peer_reply_parts (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyLfOnly)
{
    /* Headers ending with "\n\n" (without "\r"). */
    new_proxy ("http", "", "");
    peer_reply ("HTTP/1.0 200 OK\n\n", 17);
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyHeadersTooLong)
{
    char reply[5000];

    /* No end of headers in the first 4096 bytes. */
    memset (reply, 'a', sizeof (reply));
    memcpy (reply, "HTTP/1.0 200 OK\r\n", 17);
    new_proxy ("http", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyAuth)
{
    const char *reply_ok = "HTTP/1.0 200 OK\r\n\r\n";

    /* With authentication (username and password are evaluated). */
    new_proxy ("http", "alice", "${env:WEECHAT_TEST_PROXY_PASSWORD}");
    setenv ("WEECHAT_TEST_PROXY_PASSWORD", "secret", 1);
    peer_reply (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
    unsetenv ("WEECHAT_TEST_PROXY_PASSWORD");
    peer_read ();
    data_sent[data_sent_size] = '\0';
    /* "alice:secret" in base64 */
    STRCMP_EQUAL("CONNECT 127.0.0.1:6667 HTTP/1.0\r\n"
                 "Proxy-Authorization: Basic YWxpY2U6c2VjcmV0\r\n\r\n",
                 (char *)data_sent);
}

TEST(CoreNetworkWithSocket, PassHttpproxyAuthLong)
{
    const char *reply_ok = "HTTP/1.0 200 OK\r\n\r\n";
    char username[201], password[201], expected[402], decoded[1024];
    char *pos_auth, *pos_end;

    /* Long username and password: not truncated. */
    memset (username, 'u', sizeof (username) - 1);
    username[sizeof (username) - 1] = '\0';
    memset (password, 'p', sizeof (password) - 1);
    password[sizeof (password) - 1] = '\0';
    snprintf (expected, sizeof (expected), "%s:%s", username, password);
    new_proxy ("http", username, password);
    peer_reply (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
    peer_read ();
    data_sent[data_sent_size] = '\0';
    pos_auth = strstr ((char *)data_sent, "Proxy-Authorization: Basic ");
    CHECK(pos_auth);
    pos_auth += strlen ("Proxy-Authorization: Basic ");
    pos_end = strstr (pos_auth, "\r\n\r\n");
    CHECK(pos_end);
    pos_end[0] = '\0';
    LONGS_EQUAL(401, string_base64_decode (0, pos_auth, decoded));
    STRCMP_EQUAL(expected, decoded);
}

TEST(CoreNetworkWithSocket, PassHttpproxyErrors)
{
    const char *reply_denied = "HTTP/1.1 407 Proxy Authentication Required\r\n\r\n";

    new_proxy ("http", "", "");

    /* Connection refused by proxy. */
    peer_reply (reply_denied, strlen (reply_denied));
    LONGS_EQUAL(0, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyShortReply)
{
    new_proxy ("http", "", "");

    /* Reply too short, then not HTTP. */
    peer_reply ("HTTP/1.1 20", 11);
    LONGS_EQUAL(0, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyNotHttp)
{
    new_proxy ("http", "", "");

    peer_reply ("SSH-2.0-OpenSSH_9.9\r\n", 21);
    LONGS_EQUAL(0, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxySendError)
{
    new_proxy ("http", "", "");

    /* Peer closed: request not sent. */
    close (sock_peer);
    sock_peer = socket (AF_UNIX, SOCK_STREAM, 0);
    LONGS_EQUAL(0, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyNoReply)
{
    new_proxy ("http", "", "");

    /* Connection closed by proxy. */
    peer_reply (NULL, 0);
    LONGS_EQUAL(0, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

/*
 * Test functions:
 *   network_pass_socks4proxy
 */

TEST(CoreNetworkWithSocket, PassSocks4proxy)
{
    const unsigned char reply_ok[8] = { 0, 90, 0, 0, 0, 0, 0, 0 };

    new_proxy ("socks4", "alice", "");
    peer_reply (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks4proxy (proxy, sock, "192.168.1.2",
                                             6667));

    /* Request: version, command, port, IPv4 address, user + '\0'. */
    peer_read ();
    LONGS_EQUAL(8 + 6, data_sent_size);
    BYTES_EQUAL(4, data_sent[0]);
    BYTES_EQUAL(1, data_sent[1]);
    BYTES_EQUAL(0x1A, data_sent[2]);
    BYTES_EQUAL(0x0B, data_sent[3]);
    BYTES_EQUAL(192, data_sent[4]);
    BYTES_EQUAL(168, data_sent[5]);
    BYTES_EQUAL(1, data_sent[6]);
    BYTES_EQUAL(2, data_sent[7]);
    MEMCMP_EQUAL("alice", data_sent + 8, 6);
}

TEST(CoreNetworkWithSocket, PassSocks4proxyErrors)
{
    const unsigned char reply_rejected[8] = { 0, 91, 0, 0, 0, 0, 0, 0 };

    new_proxy ("socks4", "", "");

    /* Request rejected by proxy. */
    peer_reply (reply_rejected, sizeof (reply_rejected));
    LONGS_EQUAL(0, network_pass_socks4proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks4proxyParts)
{
    const unsigned char reply_ok[8] = { 0, 90, 0, 0, 0, 0, 0, 0 };

    /* Reply received in many parts. */
    if (!use_seqpacket ())
        return;
    new_proxy ("socks4", "", "");
    peer_reply_parts (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks4proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks4proxyShortReply)
{
    const unsigned char reply_short[1] = { 0 };

    new_proxy ("socks4", "", "");

    peer_reply (reply_short, sizeof (reply_short));
    LONGS_EQUAL(0, network_pass_socks4proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks4proxyIpv6)
{
    new_proxy ("socks4", "", "");

    /* IPv6 address: not supported by socks4, nothing sent. */
    peer_reply (NULL, 0);
    LONGS_EQUAL(0, network_pass_socks4proxy (proxy, sock, "::1", 6667));
    peer_read ();
    LONGS_EQUAL(0, data_sent_size);
}

TEST(CoreNetworkWithSocket, PassSocks4proxyUsernameMaxLength)
{
    const unsigned char reply_ok[8] = { 0, 90, 0, 0, 0, 0, 0, 0 };
    char username[256];

    /* Username with 127 chars: OK (max length). */
    memset (username, 'a', 127);
    username[127] = '\0';
    new_proxy ("socks4", username, "");
    peer_reply (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks4proxy (proxy, sock, "127.0.0.1", 6667));
    peer_read ();
    LONGS_EQUAL(8 + 127 + 1, data_sent_size);
    MEMCMP_EQUAL(username, data_sent + 8, 128);
}

TEST(CoreNetworkWithSocket, PassSocks4proxyUsernameTooLong)
{
    char username[256];

    /* Username with 128 chars: too long, nothing sent. */
    memset (username, 'a', 128);
    username[128] = '\0';
    new_proxy ("socks4", username, "");
    peer_reply (NULL, 0);
    LONGS_EQUAL(0, network_pass_socks4proxy (proxy, sock, "127.0.0.1", 6667));
    peer_read ();
    LONGS_EQUAL(0, data_sent_size);
}

TEST(CoreNetworkWithSocket, PassSocks4proxyResolveError)
{
    new_proxy ("socks4", "", "");

    /* Address can not be resolved: nothing sent. */
    peer_reply (NULL, 0);
    LONGS_EQUAL(0, network_pass_socks4proxy (proxy, sock, "", 6667));
    peer_read ();
    LONGS_EQUAL(0, data_sent_size);
}

/*
 * Test functions:
 *   network_pass_socks5proxy
 */

TEST(CoreNetworkWithSocket, PassSocks5proxy)
{
    /* Method "no authentication", then success with IPv4 bound address. */
    const unsigned char reply_ok[] = {
        5, 0,
        5, 0, 0, 1, 10, 0, 0, 1, 0x1A, 0x0B,
    };

    new_proxy ("socks5", "", "");
    peer_reply (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks5proxy (proxy, sock, "irc.example.org",
                                             6697));

    /* Greeting (3 bytes), then connect request with domain name. */
    peer_read ();
    LONGS_EQUAL(3 + 4 + 1 + 15 + 2, data_sent_size);
    BYTES_EQUAL(5, data_sent[0]);
    BYTES_EQUAL(1, data_sent[1]);
    BYTES_EQUAL(0, data_sent[2]);
    BYTES_EQUAL(5, data_sent[3]);
    BYTES_EQUAL(1, data_sent[4]);
    BYTES_EQUAL(0, data_sent[5]);
    BYTES_EQUAL(3, data_sent[6]);
    BYTES_EQUAL(15, data_sent[7]);
    MEMCMP_EQUAL("irc.example.org", data_sent + 8, 15);
    BYTES_EQUAL(0x1A, data_sent[23]);
    BYTES_EQUAL(0x29, data_sent[24]);
}

TEST(CoreNetworkWithSocket, PassSocks5proxyParts)
{
    /* Same reply as in test PassSocks5proxyAuth, received in many parts. */
    const unsigned char reply_ok[] = {
        5, 2,
        1, 0,
        5, 0, 0, 3, 4, 'h', 'o', 's', 't', 0x1A, 0x0B,
    };

    if (!use_seqpacket ())
        return;
    new_proxy ("socks5", "alice", "secret");
    peer_reply_parts (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyAuth)
{
    /*
     * Method "username/password", authentication OK, then success with
     * domain name and IPv6 bound addresses.
     */
    const unsigned char reply_ok[] = {
        5, 2,
        1, 0,
        5, 0, 0, 3, 4, 'h', 'o', 's', 't', 0x1A, 0x0B,
    };

    new_proxy ("socks5", "alice", "secret");
    peer_reply (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));

    /* Greeting, then authentication (RFC 1929), then connect request. */
    peer_read ();
    BYTES_EQUAL(5, data_sent[0]);
    BYTES_EQUAL(1, data_sent[1]);
    BYTES_EQUAL(2, data_sent[2]);
    BYTES_EQUAL(1, data_sent[3]);
    BYTES_EQUAL(5, data_sent[4]);
    MEMCMP_EQUAL("alice", data_sent + 5, 5);
    BYTES_EQUAL(6, data_sent[10]);
    MEMCMP_EQUAL("secret", data_sent + 11, 6);
    BYTES_EQUAL(5, data_sent[17]);
}

TEST(CoreNetworkWithSocket, PassSocks5proxyIpv6Bound)
{
    unsigned char reply_ok[2 + 4 + 18];

    memset (reply_ok, 0, sizeof (reply_ok));
    reply_ok[0] = 5;
    reply_ok[1] = 0;
    reply_ok[2] = 5;
    reply_ok[3] = 0;
    reply_ok[5] = 4;

    new_proxy ("socks5", "", "");
    peer_reply (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyWrongMethod)
{
    /* Proxy asks for authentication, no username set. */
    const unsigned char reply[] = { 5, 2 };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyAuthFailed)
{
    const unsigned char reply[] = { 5, 2, 1, 1 };

    new_proxy ("socks5", "alice", "wrong");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyCredentialsTooLong)
{
    const unsigned char reply[] = { 5, 2 };
    char username[300];

    /* Username longer than 255 bytes (RFC 1929): refused. */
    memset (username, 'a', sizeof (username) - 1);
    username[sizeof (username) - 1] = '\0';
    new_proxy ("socks5", username, "secret");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyConnectFailed)
{
    /* Connection refused by destination host (reply code 5). */
    const unsigned char reply[] = { 5, 0, 5, 5, 0, 1 };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyInvalidAddressType)
{
    const unsigned char reply[] = { 5, 0, 5, 0, 0, 9 };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyTruncatedReply)
{
    /* IPv4 bound address truncated. */
    const unsigned char reply[] = { 5, 0, 5, 0, 0, 1, 10, 0 };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxySendError)
{
    new_proxy ("socks5", "", "");

    /* Peer closed: greeting not sent. */
    close (sock_peer);
    sock_peer = socket (AF_UNIX, SOCK_STREAM, 0);
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyNoReply)
{
    new_proxy ("socks5", "", "");

    /* No reply to greeting. */
    peer_reply (NULL, 0);
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyAuthNoReply)
{
    const unsigned char reply[] = { 5, 2 };

    /* No reply to authentication. */
    new_proxy ("socks5", "alice", "secret");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyConnectShortReply)
{
    /* Reply to connect request shorter than 4 bytes. */
    const unsigned char reply[] = { 5, 0, 5, 0 };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyDomainNoLength)
{
    /* Domain name bound address without length. */
    const unsigned char reply[] = { 5, 0, 5, 0, 0, 3 };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyDomainTruncated)
{
    /* Domain name bound address truncated (4 bytes + port expected). */
    const unsigned char reply[] = { 5, 0, 5, 0, 0, 3, 4, 'h', 'o' };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassSocks5proxyIpv6Truncated)
{
    /* IPv6 bound address truncated (16 bytes + port expected). */
    const unsigned char reply[] = { 5, 0, 5, 0, 0, 4, 1, 2, 3 };

    new_proxy ("socks5", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_socks5proxy (proxy, sock, "127.0.0.1", 6667));
}

/*
 * Test functions:
 *   network_pass_proxy
 */

TEST(CoreNetworkWithSocket, PassProxy)
{
    const char *reply_ok = "HTTP/1.1 200 OK\r\n\r\n";

    /* Unknown proxy. */
    LONGS_EQUAL(0, network_pass_proxy ("unknown_proxy", sock, "127.0.0.1",
                                       6667));

    new_proxy ("http", "", "");
    peer_reply (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_proxy ("test_proxy", sock, "127.0.0.1",
                                       6667));
}

TEST(CoreNetworkWithSocket, PassProxySocks5)
{
    const unsigned char reply_ok[] = { 5, 0, 5, 0, 0, 1, 1, 2, 3, 4, 0, 1 };

    new_proxy ("socks5", "", "");
    peer_reply (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_proxy ("test_proxy", sock, "127.0.0.1",
                                       6667));
}

TEST(CoreNetworkWithSocket, PassProxySocks4)
{
    const unsigned char reply_ok[8] = { 0, 90, 0, 0, 0, 0, 0, 0 };

    new_proxy ("socks4", "", "");
    peer_reply (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_proxy ("test_proxy", sock, "127.0.0.1",
                                       6667));
}

/*
 * Test functions:
 *   network_resolve
 */

TEST(CoreNetwork, Resolve)
{
    char ip[NI_MAXHOST];
    int version;
    struct addrinfo *res;

    /* Numeric addresses only (no DNS query). */
    ip[0] = '\0';
    LONGS_EQUAL(1, network_resolve ("127.0.0.1", ip, &version));
    STRCMP_EQUAL("127.0.0.1", ip);
    LONGS_EQUAL(4, version);

    /*
     * IPv6 address: checked only if the system can resolve it (without hints,
     * getaddrinfo ignores IPv6 addresses if no IPv6 address is configured).
     */
    res = NULL;
    if (getaddrinfo ("::1", NULL, NULL, &res) == 0)
    {
        freeaddrinfo (res);
        LONGS_EQUAL(1, network_resolve ("::1", ip, &version));
        STRCMP_EQUAL("::1", ip);
        LONGS_EQUAL(6, version);
    }
    else
    {
        LONGS_EQUAL(0, network_resolve ("::1", ip, &version));
    }

    LONGS_EQUAL(1, network_resolve ("10.1.2.3", ip, NULL));
    STRCMP_EQUAL("10.1.2.3", ip);
}

/*
 * Test functions:
 *   network_connect
 *   network_connect_to
 */

TEST(CoreNetwork, Connect)
{
    struct sockaddr_in addr, addr_closed;
    socklen_t addr_len;
    int sock_listen, sock_closed, sock, flags;
    char str_port[16];
    struct t_proxy *proxy;

    /* Listening socket on a random port. */
    sock_listen = socket (AF_INET, SOCK_STREAM, 0);
    CHECK(sock_listen >= 0);
    memset (&addr, 0, sizeof (addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    addr.sin_port = 0;
    LONGS_EQUAL(0, bind (sock_listen, (struct sockaddr *)&addr, sizeof (addr)));
    LONGS_EQUAL(0, listen (sock_listen, 5));
    addr_len = sizeof (addr);
    LONGS_EQUAL(0, getsockname (sock_listen, (struct sockaddr *)&addr,
                                &addr_len));

    /* Port with nothing listening (socket bound then closed). */
    sock_closed = socket (AF_INET, SOCK_STREAM, 0);
    CHECK(sock_closed >= 0);
    memset (&addr_closed, 0, sizeof (addr_closed));
    addr_closed.sin_family = AF_INET;
    addr_closed.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    LONGS_EQUAL(0, bind (sock_closed, (struct sockaddr *)&addr_closed,
                         sizeof (addr_closed)));
    addr_len = sizeof (addr_closed);
    LONGS_EQUAL(0, getsockname (sock_closed, (struct sockaddr *)&addr_closed,
                                &addr_len));
    close (sock_closed);

    /* Blocking socket. */
    sock = socket (AF_INET, SOCK_STREAM, 0);
    LONGS_EQUAL(1, network_connect (sock, (struct sockaddr *)&addr,
                                    sizeof (addr)));
    close (sock);
    sock = socket (AF_INET, SOCK_STREAM, 0);
    LONGS_EQUAL(0, network_connect (sock, (struct sockaddr *)&addr_closed,
                                    sizeof (addr_closed)));
    close (sock);

    /* Non-blocking socket. */
    sock = socket (AF_INET, SOCK_STREAM, 0);
    flags = fcntl (sock, F_GETFL);
    fcntl (sock, F_SETFL, flags | O_NONBLOCK);
    LONGS_EQUAL(1, network_connect (sock, (struct sockaddr *)&addr,
                                    sizeof (addr)));
    close (sock);
    sock = socket (AF_INET, SOCK_STREAM, 0);
    fcntl (sock, F_SETFL, flags | O_NONBLOCK);
    LONGS_EQUAL(0, network_connect (sock, (struct sockaddr *)&addr_closed,
                                    sizeof (addr_closed)));
    close (sock);

    /* Connect without proxy. */
    LONGS_EQUAL(-1, network_connect_to (NULL, NULL, 0));
    LONGS_EQUAL(-1, network_connect_to (NULL, (struct sockaddr *)&addr, 0));
    sock = network_connect_to (NULL, (struct sockaddr *)&addr, sizeof (addr));
    CHECK(sock >= 0);
    close (sock);
    sock = network_connect_to ("", (struct sockaddr *)&addr, sizeof (addr));
    CHECK(sock >= 0);
    close (sock);
    LONGS_EQUAL(-1, network_connect_to (NULL, (struct sockaddr *)&addr_closed,
                                        sizeof (addr_closed)));

    /* Unknown proxy. */
    LONGS_EQUAL(-1, network_connect_to ("unknown_proxy",
                                        (struct sockaddr *)&addr,
                                        sizeof (addr)));

    /* Proxy not reachable (nothing listening on its port). */
    snprintf (str_port, sizeof (str_port), "%d", ntohs (addr_closed.sin_port));
    proxy = proxy_new ("test_proxy", "http", "off", "127.0.0.1", str_port,
                       "", "");
    CHECK(proxy);
    LONGS_EQUAL(-1, network_connect_to ("test_proxy",
                                        (struct sockaddr *)&addr,
                                        sizeof (addr)));
    proxy_free (proxy);

    close (sock_listen);
}

TEST_GROUP(CoreNetworkConnect)
{
    struct t_hook *hook;
    int pipe_write;
    int sock_send;
    gnutls_session_t client_session;
    gnutls_session_t server_session;
    gnutls_psk_client_credentials_t client_cred;
    gnutls_psk_server_credentials_t server_cred;
    int sock_server;
    int sock_client;
    int old_socketpair_ok;

    /*
     * Create a connect hook without child process: the data from the child
     * is written in a pipe and the socket sent with a socketpair by the
     * test itself.
     */

    void new_hook (gnutls_session_t *tls_session)
    {
        struct t_hook_connect *new_hook_connect;
        int fd_pipe[2], fd_sock[2], i, flags;

        /* Close fds of the previous hook created. */
        if (pipe_write >= 0)
            close (pipe_write);
        if (sock_send >= 0)
            close (sock_send);

        hook = (struct t_hook *)calloc (1, sizeof (*hook));
        CHECK(hook);
        new_hook_connect = (struct t_hook_connect *)calloc (
            1, sizeof (*new_hook_connect));
        CHECK(new_hook_connect);
        hook_init_data (hook, NULL, HOOK_TYPE_CONNECT, HOOK_PRIORITY_DEFAULT,
                        NULL, NULL);
        hook->hook_data = new_hook_connect;
        new_hook_connect->callback = &test_network_connect_cb;
        new_hook_connect->address = strdup ("127.0.0.1");
        new_hook_connect->port = 1234;
        new_hook_connect->sock = -1;
        new_hook_connect->ipv6 = WEECHAT_HOOK_CONNECT_IPV6_AUTO;
        new_hook_connect->gnutls_sess = tls_session;
        new_hook_connect->gnutls_dhkey_size = 2048;
        new_hook_connect->child_write = -1;
        new_hook_connect->child_send = -1;
        for (i = 0; i < HOOK_CONNECT_MAX_SOCKETS; i++)
        {
            /* Pool of sockets used without socketpair (like on macOS). */
            new_hook_connect->sock_v4[i] = (hook_socketpair_ok) ?
                -1 : socket (AF_INET, SOCK_STREAM, 0);
            new_hook_connect->sock_v6[i] = (hook_socketpair_ok) ?
                -1 : socket (AF_INET6, SOCK_STREAM, 0);
        }

        LONGS_EQUAL(0, pipe (fd_pipe));
        new_hook_connect->child_read = fd_pipe[0];
        pipe_write = fd_pipe[1];

        /* Non-blocking: receiving no socket must not block. */
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_DGRAM, 0, fd_sock));
        flags = fcntl (fd_sock[0], F_GETFL);
        fcntl (fd_sock[0], F_SETFL, flags | O_NONBLOCK);
        new_hook_connect->child_recv = fd_sock[0];
        sock_send = fd_sock[1];

        hook_add_to_list (hook);
    }

    /*
     * Write data of the child process.
     */

    void child_write (const void *data, int size)
    {
        if (size > 0)
            LONGS_EQUAL(size, write (pipe_write, data, size));
    }

    /*
     * End the child process: close the pipe, so that the read in the parent
     * never blocks.
     */

    void child_end ()
    {
        close (pipe_write);
        pipe_write = -1;
    }

    /*
     * Send a socket to the parent, like the child process does: with the
     * socketpair, or with the pipe (after the IP address) if socketpair is
     * not used (like on macOS).
     *
     * The socket received by the parent is a copy: the caller still owns
     * the socket.
     */

    void child_send_sock (int sock)
    {
        struct msghdr msg;
        struct cmsghdr *cmsg;
        char msg_buf[CMSG_SPACE(sizeof (sock))];
        struct iovec iov[1];
        char iov_data[1] = { 0 };
        int sock_copy;

        if (!hook_socketpair_ok)
        {
            sock_copy = dup (sock);
            CHECK(sock_copy >= 0);
            child_write (&sock_copy, sizeof (sock_copy));
            return;
        }

        memset (&msg, 0, sizeof (msg));
        memset (msg_buf, 0, sizeof (msg_buf));
        msg.msg_control = msg_buf;
        msg.msg_controllen = sizeof (msg_buf);
        iov[0].iov_base = iov_data;
        iov[0].iov_len = 1;
        msg.msg_iov = iov;
        msg.msg_iovlen = 1;
        cmsg = CMSG_FIRSTHDR(&msg);
        cmsg->cmsg_level = SOL_SOCKET;
        cmsg->cmsg_type = SCM_RIGHTS;
        cmsg->cmsg_len = CMSG_LEN(sizeof (sock));
        memcpy (CMSG_DATA(cmsg), &sock, sizeof (sock));
        msg.msg_controllen = cmsg->cmsg_len;
        CHECK(sendmsg (sock_send, &msg, 0) > 0);
    }

    /*
     * Create a TLS client session (used by the hook) and a TLS server
     * session on a socket, authenticated with a pre-shared key.
     */

    void tls_new ()
    {
        gnutls_datum_t key;
        int sv[2], flags;

        key.data = (unsigned char *)TEST_NETWORK_TLS_PSK;
        key.size = TEST_NETWORK_TLS_PSK_SIZE;
        LONGS_EQUAL(0, gnutls_psk_allocate_client_credentials (&client_cred));
        LONGS_EQUAL(0, gnutls_psk_set_client_credentials (
                        client_cred, "weechat", &key, GNUTLS_PSK_KEY_RAW));
        LONGS_EQUAL(0, gnutls_psk_allocate_server_credentials (&server_cred));
        gnutls_psk_set_server_credentials_function (server_cred,
                                                    &test_network_tls_psk_cb);

        LONGS_EQUAL(0, gnutls_init (&client_session, GNUTLS_CLIENT));
        LONGS_EQUAL(0, gnutls_priority_set_direct (
                        client_session, TEST_NETWORK_TLS_PRIORITY, NULL));
        LONGS_EQUAL(0, gnutls_credentials_set (client_session, GNUTLS_CRD_PSK,
                                               client_cred));
        LONGS_EQUAL(0, gnutls_init (&server_session, GNUTLS_SERVER));
        LONGS_EQUAL(0, gnutls_priority_set_direct (
                        server_session, TEST_NETWORK_TLS_PRIORITY, NULL));
        LONGS_EQUAL(0, gnutls_credentials_set (server_session, GNUTLS_CRD_PSK,
                                               server_cred));

        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
        sock_server = sv[1];
        flags = fcntl (sock_server, F_GETFL);
        fcntl (sock_server, F_SETFL, flags | O_NONBLOCK);
        gnutls_transport_set_int (server_session, sock_server);

        new_hook (&client_session);
        sock_client = sv[0];
    }

    /*
     * Read data received by the TLS test server until the connection is
     * closed or no more data is available (non-blocking socket).
     *
     * Return the last value returned by recv: 0 if the connection is closed.
     */

    int tls_server_read_until_closed ()
    {
        char buffer[4096];
        int i, num_read;

        num_read = -1;
        for (i = 0; i < 10; i++)
        {
            num_read = recv (sock_server, buffer, sizeof (buffer), 0);
            if (num_read <= 0)
                break;
        }
        return num_read;
    }

    /*
     * Remove the hook and free the TLS sessions, credentials and sockets.
     */

    void tls_free ()
    {
        if (hook_valid (hook))
            unhook (hook);
        hook = NULL;
        if (client_session)
        {
            gnutls_deinit (client_session);
            client_session = NULL;
        }
        if (server_session)
        {
            gnutls_deinit (server_session);
            server_session = NULL;
        }
        if (client_cred)
        {
            gnutls_psk_free_client_credentials (client_cred);
            client_cred = NULL;
        }
        if (server_cred)
        {
            gnutls_psk_free_server_credentials (server_cred);
            server_cred = NULL;
        }
        if (sock_server >= 0)
        {
            close (sock_server);
            sock_server = -1;
        }
        if (sock_client >= 0)
        {
            close (sock_client);
            sock_client = -1;
        }
    }

    /*
     * Send the IP address and the client socket to the parent, like the
     * child process does when the connection is OK.
     */

    void tls_child_connected ()
    {
        child_write ("0000071.2.3.4", 13);
        child_send_sock (sock_client);
        child_end ();
        close (sock_client);
        sock_client = -1;
    }

    void setup ()
    {
        hook = NULL;
        pipe_write = -1;
        sock_send = -1;
        client_session = NULL;
        server_session = NULL;
        client_cred = NULL;
        server_cred = NULL;
        sock_server = -1;
        sock_client = -1;
        old_socketpair_ok = hook_socketpair_ok;
        test_network_connect_cb_count = 0;
        test_network_connect_cb_status = -1;
        test_network_connect_cb_gnutls_rc = 0;
        test_network_connect_cb_sock = -1;
        test_network_connect_cb_error[0] = '\0';
        test_network_connect_cb_ip_address[0] = '\0';
        test_network_hook_to_remove = NULL;
    }

    void teardown ()
    {
        tls_free ();
        if (pipe_write >= 0)
            close (pipe_write);
        if (sock_send >= 0)
            close (sock_send);
        if (test_network_connect_cb_sock >= 0)
            close (test_network_connect_cb_sock);
        hook_socketpair_ok = old_socketpair_ok;
    }
};

/*
 * Test functions:
 *   network_connect_child_read_cb (errors)
 */

TEST(CoreNetworkConnect, ChildReadCbErrors)
{
    /* Nothing received from the child process. */
    new_hook (NULL);
    child_end ();
    LONGS_EQUAL(WEECHAT_RC_OK, network_connect_child_read_cb (hook, NULL, 0));
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_MEMORY_ERROR,
                test_network_connect_cb_status);
    LONGS_EQUAL(-1, test_network_connect_cb_sock);
    STRCMP_EQUAL("child_read_cb", test_network_connect_cb_error);
    CHECK(!hook_valid (hook));

    /* Error without message. */
    new_hook (NULL);
    child_write ("300000", 6);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(2, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_CONNECTION_REFUSED,
                test_network_connect_cb_status);
    STRCMP_EQUAL("(null)", test_network_connect_cb_error);
    STRCMP_EQUAL("(null)", test_network_connect_cb_ip_address);
    CHECK(!hook_valid (hook));

    /* Error with message (status 10 is sent as ':'). */
    new_hook (NULL);
    child_write (":00012socket error", 18);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_SOCKET_ERROR,
                test_network_connect_cb_status);
    STRCMP_EQUAL("socket error", test_network_connect_cb_error);

    /* Size of message truncated. */
    new_hook (NULL);
    child_write ("1001", 4);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_ADDRESS_NOT_FOUND,
                test_network_connect_cb_status);
    STRCMP_EQUAL("(null)", test_network_connect_cb_error);

    /* Invalid size of message. */
    new_hook (NULL);
    child_write ("1abcdeerror", 11);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_ADDRESS_NOT_FOUND,
                test_network_connect_cb_status);
    STRCMP_EQUAL("(null)", test_network_connect_cb_error);

    /* Message shorter than its size. */
    new_hook (NULL);
    child_write ("100010error", 11);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_ADDRESS_NOT_FOUND,
                test_network_connect_cb_status);
    STRCMP_EQUAL("(null)", test_network_connect_cb_error);

    LONGS_EQUAL(6, test_network_connect_cb_count);
}

/*
 * Test functions:
 *   network_connect_child_read_cb (connection OK, without TLS)
 */

TEST(CoreNetworkConnect, ChildReadCbOk)
{
    int sv[2], sock, old_socketpair_ok;

    /* Socket received with the socketpair. */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    new_hook (NULL);
    child_write ("0000071.2.3.4", 13);
    child_send_sock (sv[0]);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    CHECK(test_network_connect_cb_sock >= 0);
    CHECK(test_network_connect_cb_sock != sv[0]);
    STRCMP_EQUAL("(null)", test_network_connect_cb_error);
    STRCMP_EQUAL("1.2.3.4", test_network_connect_cb_ip_address);
    CHECK(!hook_valid (hook));
    /* The socket received is connected to the peer. */
    LONGS_EQUAL(4, write (test_network_connect_cb_sock, "test", 4));
    close (test_network_connect_cb_sock);
    test_network_connect_cb_sock = -1;
    close (sv[0]);
    close (sv[1]);

    /* No IP address and no socket received. */
    new_hook (NULL);
    child_write ("000000", 6);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    LONGS_EQUAL(-1, test_network_connect_cb_sock);
    STRCMP_EQUAL("(null)", test_network_connect_cb_ip_address);

    /* IP address truncated. */
    new_hook (NULL);
    child_write ("0000101.2.3", 11);
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    STRCMP_EQUAL("(null)", test_network_connect_cb_ip_address);

    /*
     * Without socketpair: socket received with the pipe; it is removed
     * from the pool of sockets, so that it is not closed with the hook.
     */
    old_socketpair_ok = hook_socketpair_ok;
    hook_socketpair_ok = 0;
    new_hook (NULL);
    sock = HOOK_CONNECT(hook, sock_v4[1]);
    CHECK(sock >= 0);
    child_write ("000000", 6);
    child_write (&sock, sizeof (sock));
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    hook_socketpair_ok = old_socketpair_ok;
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    LONGS_EQUAL(sock, test_network_connect_cb_sock);
    CHECK(fcntl (sock, F_GETFD) != -1);

    LONGS_EQUAL(4, test_network_connect_cb_count);
}

/*
 * Test functions:
 *   network_connect_child_timer_cb
 */

TEST(CoreNetworkConnect, ChildTimerCb)
{
    struct t_hook *ptr_timer;

    new_hook (NULL);
    ptr_timer = hook_timer (NULL, 60000, 0, 1, &test_network_timer_cb,
                            NULL, NULL);
    CHECK(ptr_timer);
    HOOK_CONNECT(hook, hook_child_timer) = ptr_timer;
    LONGS_EQUAL(WEECHAT_RC_OK, network_connect_child_timer_cb (hook, NULL, 0));
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_TIMEOUT, test_network_connect_cb_status);
    LONGS_EQUAL(-1, test_network_connect_cb_sock);
    CHECK(!hook_valid (hook));
    /* The timer is not removed: it is the timer being executed. */
    CHECK(hook_valid (ptr_timer));
    unhook (ptr_timer);
}

/*
 * Test functions:
 *   network_connect_child_read_cb (TLS)
 *   network_connect_gnutls_handshake_fd_cb
 */

TEST(CoreNetworkConnect, TlsHandshake)
{
    int i, sock, flags;

    tls_new ();
    tls_child_connected ();

    /* Handshake started: waiting for the server (non-blocking socket). */
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    CHECK(hook_valid (hook));
    sock = HOOK_CONNECT(hook, sock);
    CHECK(sock >= 0);
    CHECK(fcntl (sock, F_GETFL) & O_NONBLOCK);
    POINTERS_EQUAL(NULL, HOOK_CONNECT(hook, hook_fd));
    CHECK(HOOK_CONNECT(hook, handshake_hook_fd));
    CHECK(HOOK_CONNECT(hook, handshake_hook_timer));
    STRCMP_EQUAL("1.2.3.4", HOOK_CONNECT(hook, handshake_ip_address));
    LONGS_EQUAL(HOOK_FD_FLAG_READ,
                HOOK_FD(HOOK_CONNECT(hook, handshake_hook_fd), flags));

    /* Still waiting for the server: flags of the fd hook are updated. */
    HOOK_FD(HOOK_CONNECT(hook, handshake_hook_fd), flags) = HOOK_FD_FLAG_WRITE;
    network_connect_gnutls_handshake_fd_cb (hook, NULL, sock);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    LONGS_EQUAL(HOOK_FD_FLAG_READ,
                HOOK_FD(HOOK_CONNECT(hook, handshake_hook_fd), flags));

    /* Handshake with the server until the client has finished. */
    for (i = 0; (i < 20) && (test_network_connect_cb_count == 0); i++)
    {
        gnutls_handshake (server_session);
        network_connect_gnutls_handshake_fd_cb (hook, NULL, sock);
    }
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    LONGS_EQUAL(sock, test_network_connect_cb_sock);
    STRCMP_EQUAL("(null)", test_network_connect_cb_error);
    STRCMP_EQUAL("1.2.3.4", test_network_connect_cb_ip_address);
    CHECK(!hook_valid (hook));

    /* Flags of the socket restored (blocking). */
    flags = fcntl (sock, F_GETFL);
    CHECK(flags != -1);
    LONGS_EQUAL(0, flags & O_NONBLOCK);
}

/*
 * Test functions:
 *   network_connect_child_read_cb (TLS handshake error)
 */

TEST(CoreNetworkConnect, TlsHandshakeErrorChildReadCb)
{
    /* The server sends data which is not TLS. */
    tls_new ();
    LONGS_EQUAL(14, write (sock_server, "garbage data\r\n", 14));
    tls_child_connected ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_HANDSHAKE_ERROR,
                test_network_connect_cb_status);
    CHECK(test_network_connect_cb_gnutls_rc < 0);
    CHECK(test_network_connect_cb_sock >= 0);
    STRCMP_EQUAL(gnutls_strerror (test_network_connect_cb_gnutls_rc),
                 test_network_connect_cb_error);
    STRCMP_EQUAL("1.2.3.4", test_network_connect_cb_ip_address);
    CHECK(!hook_valid (hook));
    /* Socket given to the callback: not closed by the hook. */
    CHECK(fcntl (test_network_connect_cb_sock, F_GETFD) != -1);
}

/*
 * Test functions:
 *   network_connect_gnutls_handshake_fd_cb (TLS handshake error)
 */

TEST(CoreNetworkConnect, TlsHandshakeErrorFdCb)
{
    int sock;

    tls_new ();
    tls_child_connected ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    sock = HOOK_CONNECT(hook, sock);

    /* The server sends data which is not TLS. */
    LONGS_EQUAL(14, write (sock_server, "garbage data\r\n", 14));
    network_connect_gnutls_handshake_fd_cb (hook, NULL, sock);
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_HANDSHAKE_ERROR,
                test_network_connect_cb_status);
    CHECK(test_network_connect_cb_gnutls_rc < 0);
    LONGS_EQUAL(sock, test_network_connect_cb_sock);
    STRCMP_EQUAL(gnutls_strerror (test_network_connect_cb_gnutls_rc),
                 test_network_connect_cb_error);
    STRCMP_EQUAL("1.2.3.4", test_network_connect_cb_ip_address);
    CHECK(!hook_valid (hook));
    /* Socket given to the callback: not closed by the hook. */
    CHECK(fcntl (sock, F_GETFD) != -1);
}

/*
 * Test functions:
 *   network_connect_gnutls_handshake_timer_cb
 */

TEST(CoreNetworkConnect, TlsHandshakeTimerCb)
{
    struct t_hook *ptr_timer;
    int sock;

    tls_new ();
    tls_child_connected ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    sock = HOOK_CONNECT(hook, sock);
    ptr_timer = HOOK_CONNECT(hook, handshake_hook_timer);
    CHECK(ptr_timer);

    LONGS_EQUAL(WEECHAT_RC_OK,
                network_connect_gnutls_handshake_timer_cb (hook, NULL, 0));
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_HANDSHAKE_ERROR,
                test_network_connect_cb_status);
    LONGS_EQUAL(GNUTLS_E_EXPIRED, test_network_connect_cb_gnutls_rc);
    LONGS_EQUAL(sock, test_network_connect_cb_sock);
    STRCMP_EQUAL(gnutls_strerror (GNUTLS_E_EXPIRED),
                 test_network_connect_cb_error);
    STRCMP_EQUAL("1.2.3.4", test_network_connect_cb_ip_address);
    CHECK(!hook_valid (hook));
    /* Socket given to the callback: not closed by the hook. */
    CHECK(fcntl (sock, F_GETFD) != -1);
    /* The timer is not removed: it is the timer being executed. */
    CHECK(hook_valid (ptr_timer));
    unhook (ptr_timer);
}

/*
 * Test functions:
 *   hook_connect_free_data (hook removed during TLS handshake)
 */

TEST(CoreNetworkConnect, TlsHandshakeUnhook)
{
    int socketpair_ok;

    /* With socketpair, then without (pool of sockets, like on macOS). */
    for (socketpair_ok = 1; socketpair_ok >= 0; socketpair_ok--)
    {
        hook_socketpair_ok = socketpair_ok;
        tls_new ();
        tls_child_connected ();
        network_connect_child_read_cb (hook, NULL, 0);
        LONGS_EQUAL(0, test_network_connect_cb_count);
        CHECK(HOOK_CONNECT(hook, sock) >= 0);

        /* Hook removed during handshake: socket closed. */
        unhook (hook);
        LONGS_EQUAL(0, test_network_connect_cb_count);
        LONGS_EQUAL(0, tls_server_read_until_closed ());
        tls_free ();
    }
}

/*
 * Test functions:
 *   network_connect_gnutls_handshake (hook removed in first step)
 */

TEST(CoreNetworkConnect, TlsHandshakeUnhookInFirstStep)
{
    tls_new ();
    gnutls_handshake_set_hook_function (client_session,
                                        GNUTLS_HANDSHAKE_CLIENT_HELLO,
                                        GNUTLS_HOOK_POST,
                                        &test_network_handshake_unhook_cb);
    test_network_hook_to_remove = hook;
    tls_child_connected ();

    /* Hook removed after "client hello" sent: session and socket freed. */
    network_connect_child_read_cb (hook, NULL, 0);
    POINTERS_EQUAL(NULL, test_network_hook_to_remove);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    CHECK(!hook_valid (hook));
    POINTERS_EQUAL(NULL, client_session);
    LONGS_EQUAL(0, tls_server_read_until_closed ());
}

/*
 * Test functions:
 *   network_connect_gnutls_handshake (hook removed in a later step)
 */

TEST(CoreNetworkConnect, TlsHandshakeUnhookInLaterStep)
{
    int sock;

    tls_new ();
    tls_child_connected ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    sock = HOOK_CONNECT(hook, sock);
    CHECK(sock >= 0);

    /* Hook removed when the "server hello" is received. */
    gnutls_handshake_set_hook_function (client_session,
                                        GNUTLS_HANDSHAKE_SERVER_HELLO,
                                        GNUTLS_HOOK_POST,
                                        &test_network_handshake_unhook_cb);
    test_network_hook_to_remove = hook;
    gnutls_handshake (server_session);
    network_connect_gnutls_handshake_fd_cb (hook, NULL, sock);
    POINTERS_EQUAL(NULL, test_network_hook_to_remove);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    CHECK(!hook_valid (hook));
    POINTERS_EQUAL(NULL, client_session);
    LONGS_EQUAL(0, tls_server_read_until_closed ());
}

/*
 * Test functions:
 *   network_connect_child_timer_cb (timeout during TLS handshake)
 */

TEST(CoreNetworkConnect, TlsHandshakeChildTimerCb)
{
    tls_new ();
    tls_child_connected ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(0, test_network_connect_cb_count);
    CHECK(HOOK_CONNECT(hook, sock) >= 0);

    /* Connection timeout during handshake: no socket given, socket closed. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                network_connect_child_timer_cb (hook, NULL, 0));
    LONGS_EQUAL(1, test_network_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_TIMEOUT, test_network_connect_cb_status);
    LONGS_EQUAL(-1, test_network_connect_cb_sock);
    CHECK(!hook_valid (hook));
    LONGS_EQUAL(0, tls_server_read_until_closed ());
}

/*
 * Test functions:
 *   network_connect_child
 *
 * Note: the function is called in the test process (instead of the child
 * process), it connects to a listening socket on the loopback interface.
 */

TEST(CoreNetworkConnect, ConnectChild)
{
    struct sockaddr_in addr, addr_closed;
    struct addrinfo hints, *res;
    socklen_t addr_len;
    int sock_listen, sock_closed, rc;
    char str_port[16], buffer[256];
    struct t_proxy *proxy;

    /* Unknown proxy. */
    new_hook (NULL);
    HOOK_CONNECT(hook, child_write) = pipe_write;
    HOOK_CONNECT(hook, proxy) = strdup ("unknown_proxy");
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    child_end ();
    memset (buffer, 0, sizeof (buffer));
    LONGS_EQUAL(6, read (HOOK_CONNECT(hook, child_read), buffer,
                         sizeof (buffer) - 1));
    STRCMP_EQUAL("400000", buffer);
    unhook (hook);

    /*
     * The connection tests below require that "127.0.0.1" is resolved with
     * flag AI_ADDRCONFIG, which may fail if the system has no IPv4 address
     * other than loopback (for example in a build without network).
     */
    memset (&hints, 0, sizeof (hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
#ifdef AI_ADDRCONFIG
    hints.ai_flags = AI_ADDRCONFIG;
#endif
    res = NULL;
    rc = getaddrinfo ("127.0.0.1", "1234", &hints, &res);
    if (res)
        freeaddrinfo (res);
    if (rc != 0)
        return;

    /* Listening socket on a random port. */
    sock_listen = socket (AF_INET, SOCK_STREAM, 0);
    CHECK(sock_listen >= 0);
    memset (&addr, 0, sizeof (addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    LONGS_EQUAL(0, bind (sock_listen, (struct sockaddr *)&addr, sizeof (addr)));
    LONGS_EQUAL(0, listen (sock_listen, 5));
    addr_len = sizeof (addr);
    LONGS_EQUAL(0, getsockname (sock_listen, (struct sockaddr *)&addr,
                                &addr_len));

    /* Port with nothing listening (socket bound then closed). */
    sock_closed = socket (AF_INET, SOCK_STREAM, 0);
    CHECK(sock_closed >= 0);
    memset (&addr_closed, 0, sizeof (addr_closed));
    addr_closed.sin_family = AF_INET;
    addr_closed.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    LONGS_EQUAL(0, bind (sock_closed, (struct sockaddr *)&addr_closed,
                         sizeof (addr_closed)));
    addr_len = sizeof (addr_closed);
    LONGS_EQUAL(0, getsockname (sock_closed, (struct sockaddr *)&addr_closed,
                                &addr_len));
    close (sock_closed);

    /* Connection OK: IP address and socket sent to the parent. */
    new_hook (NULL);
    HOOK_CONNECT(hook, port) = ntohs (addr.sin_port);
    HOOK_CONNECT(hook, ipv6) = WEECHAT_HOOK_CONNECT_IPV6_DISABLE;
    HOOK_CONNECT(hook, child_write) = pipe_write;
    HOOK_CONNECT(hook, child_send) = sock_send;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    HOOK_CONNECT(hook, child_send) = -1;
    /*
     * Socket of the "child" (in the test process): closed here if it was
     * sent with the socketpair (the parent receives a copy); without
     * socketpair, it is the socket received by the parent.
     */
    CHECK(HOOK_CONNECT(hook, sock) >= 0);
    if (hook_socketpair_ok)
        close (HOOK_CONNECT(hook, sock));
    HOOK_CONNECT(hook, sock) = -1;
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    STRCMP_EQUAL("127.0.0.1", test_network_connect_cb_ip_address);
    CHECK(test_network_connect_cb_sock >= 0);
    close (test_network_connect_cb_sock);
    test_network_connect_cb_sock = -1;

    /* Connection refused. */
    new_hook (NULL);
    HOOK_CONNECT(hook, port) = ntohs (addr_closed.sin_port);
    HOOK_CONNECT(hook, ipv6) = WEECHAT_HOOK_CONNECT_IPV6_DISABLE;
    HOOK_CONNECT(hook, child_write) = pipe_write;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    LONGS_EQUAL(-1, HOOK_CONNECT(hook, sock));
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_CONNECTION_REFUSED,
                test_network_connect_cb_status);

    /* Local hostname of another family (IPv6 for an IPv4 address). */
    new_hook (NULL);
    HOOK_CONNECT(hook, port) = ntohs (addr.sin_port);
    HOOK_CONNECT(hook, ipv6) = WEECHAT_HOOK_CONNECT_IPV6_DISABLE;
    HOOK_CONNECT(hook, local_hostname) = strdup ("::1");
    HOOK_CONNECT(hook, child_write) = pipe_write;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    /*
     * The error is EAFNOSUPPORT, or the error of getaddrinfo if "::1" is not
     * resolved with flag AI_ADDRCONFIG (no IPv6 address); the message of
     * getaddrinfo depends on the system.
     */
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_LOCAL_HOSTNAME_ERROR,
                test_network_connect_cb_status);
    CHECK(test_network_connect_cb_error[0]);
    CHECK(strcmp (test_network_connect_cb_error, "(null)") != 0);

    /* Local hostname bound (IPv4 loopback). */
    new_hook (NULL);
    HOOK_CONNECT(hook, port) = ntohs (addr.sin_port);
    HOOK_CONNECT(hook, ipv6) = WEECHAT_HOOK_CONNECT_IPV6_DISABLE;
    HOOK_CONNECT(hook, local_hostname) = strdup ("127.0.0.1");
    HOOK_CONNECT(hook, child_write) = pipe_write;
    HOOK_CONNECT(hook, child_send) = sock_send;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    HOOK_CONNECT(hook, child_send) = -1;
    CHECK(HOOK_CONNECT(hook, sock) >= 0);
    if (hook_socketpair_ok)
        close (HOOK_CONNECT(hook, sock));
    HOOK_CONNECT(hook, sock) = -1;
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    close (test_network_connect_cb_sock);
    test_network_connect_cb_sock = -1;

    /* Proxy not reachable: connection refused. */
    snprintf (str_port, sizeof (str_port), "%d", ntohs (addr_closed.sin_port));
    proxy = proxy_new ("test_proxy", "http", "off", "127.0.0.1", str_port,
                       "", "");
    CHECK(proxy);
    new_hook (NULL);
    HOOK_CONNECT(hook, proxy) = strdup ("test_proxy");
    HOOK_CONNECT(hook, child_write) = pipe_write;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_CONNECTION_REFUSED,
                test_network_connect_cb_status);
    proxy_free (proxy);

    LONGS_EQUAL(5, test_network_connect_cb_count);

    close (sock_listen);
}

/*
 * Start a fake proxy in a child process: it accepts one connection on the
 * listening socket, reads the request and sends the reply.
 *
 * The child process exits after 5 seconds if no client connects, and the
 * client gets end of file if the reply is not sent: a test can never block.
 *
 * Return the pid of the child process.
 */

pid_t
test_network_fake_proxy (int sock_listen, const char *reply)
{
    pid_t pid;
    int sock;
    char buffer[1024];

    pid = fork ();
    if (pid == 0)
    {
        alarm (5);
        sock = accept (sock_listen, NULL, NULL);
        if (sock >= 0)
        {
            (void) recv (sock, buffer, sizeof (buffer), 0);
            (void) send (sock, reply, strlen (reply), 0);
            close (sock);
        }
        _exit (0);
    }
    return pid;
}

/*
 * Test functions:
 *   network_connect_child (with IPv6 "auto" and HTTP proxy)
 */

TEST(CoreNetworkConnect, ConnectChildProxy)
{
    struct sockaddr_in addr;
    struct sigaction sa_default, sa_old;
    struct addrinfo hints, *res;
    socklen_t addr_len;
    int sock_listen, rc, status;
    char str_port[16];
    struct t_proxy *proxy;
    pid_t pid;

    /* Same requirement as in test ConnectChild (see comment there). */
    memset (&hints, 0, sizeof (hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
#ifdef AI_ADDRCONFIG
    hints.ai_flags = AI_ADDRCONFIG;
#endif
    res = NULL;
    rc = getaddrinfo ("127.0.0.1", "1234", &hints, &res);
    if (res)
        freeaddrinfo (res);
    if (rc != 0)
        return;

    /* Listening socket on a random port (fake proxy). */
    sock_listen = socket (AF_INET, SOCK_STREAM, 0);
    CHECK(sock_listen >= 0);
    memset (&addr, 0, sizeof (addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    LONGS_EQUAL(0, bind (sock_listen, (struct sockaddr *)&addr, sizeof (addr)));
    LONGS_EQUAL(0, listen (sock_listen, 5));
    addr_len = sizeof (addr);
    LONGS_EQUAL(0, getsockname (sock_listen, (struct sockaddr *)&addr,
                                &addr_len));
    snprintf (str_port, sizeof (str_port), "%d", ntohs (addr.sin_port));

    /* Default action for SIGCHLD, to wait for the fake proxy. */
    memset (&sa_default, 0, sizeof (sa_default));
    sa_default.sa_handler = SIG_DFL;
    sigemptyset (&sa_default.sa_mask);
    LONGS_EQUAL(0, sigaction (SIGCHLD, &sa_default, &sa_old));

    /* Without proxy, IPv6 "auto": connection OK. */
    new_hook (NULL);
    HOOK_CONNECT(hook, port) = ntohs (addr.sin_port);
    HOOK_CONNECT(hook, ipv6) = WEECHAT_HOOK_CONNECT_IPV6_AUTO;
    HOOK_CONNECT(hook, child_write) = pipe_write;
    HOOK_CONNECT(hook, child_send) = sock_send;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    HOOK_CONNECT(hook, child_send) = -1;
    CHECK(HOOK_CONNECT(hook, sock) >= 0);
    if (hook_socketpair_ok)
        close (HOOK_CONNECT(hook, sock));
    HOOK_CONNECT(hook, sock) = -1;
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    STRCMP_EQUAL("127.0.0.1", test_network_connect_cb_ip_address);
    close (test_network_connect_cb_sock);
    test_network_connect_cb_sock = -1;
    /* Remove the connection from the listening socket. */
    close (accept (sock_listen, NULL, NULL));

    /* HTTP proxy, IPv6 "auto": connection OK through the proxy. */
    proxy = proxy_new ("test_proxy", "http", "auto", "127.0.0.1", str_port,
                       "", "");
    CHECK(proxy);
    pid = test_network_fake_proxy (sock_listen,
                                   "HTTP/1.0 200 Connection established\r\n"
                                   "\r\n");
    CHECK(pid > 0);
    new_hook (NULL);
    HOOK_CONNECT(hook, proxy) = strdup ("test_proxy");
    HOOK_CONNECT(hook, child_write) = pipe_write;
    HOOK_CONNECT(hook, child_send) = sock_send;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    HOOK_CONNECT(hook, child_send) = -1;
    CHECK(HOOK_CONNECT(hook, sock) >= 0);
    if (hook_socketpair_ok)
        close (HOOK_CONNECT(hook, sock));
    HOOK_CONNECT(hook, sock) = -1;
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_OK, test_network_connect_cb_status);
    STRCMP_EQUAL("127.0.0.1", test_network_connect_cb_ip_address);
    close (test_network_connect_cb_sock);
    test_network_connect_cb_sock = -1;
    LONGS_EQUAL(pid, waitpid (pid, &status, 0));

    /* HTTP proxy refusing the connection: proxy error. */
    pid = test_network_fake_proxy (sock_listen,
                                   "HTTP/1.0 403 Forbidden\r\n\r\n");
    CHECK(pid > 0);
    new_hook (NULL);
    HOOK_CONNECT(hook, proxy) = strdup ("test_proxy");
    HOOK_CONNECT(hook, child_write) = pipe_write;
    network_connect_child (hook);
    HOOK_CONNECT(hook, child_write) = -1;
    if (HOOK_CONNECT(hook, sock) >= 0)
        close (HOOK_CONNECT(hook, sock));
    HOOK_CONNECT(hook, sock) = -1;
    child_end ();
    network_connect_child_read_cb (hook, NULL, 0);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_PROXY_ERROR,
                test_network_connect_cb_status);
    LONGS_EQUAL(pid, waitpid (pid, &status, 0));

    proxy_free (proxy);
    sigaction (SIGCHLD, &sa_old, NULL);
    close (sock_listen);
}
