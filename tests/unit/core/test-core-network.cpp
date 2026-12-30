/*
 * SPDX-FileCopyrightText: 2021-2026 Sébastien Helleu <flashcode@flashtux.org>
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
 * along with WeeChat.  If not, see <https://www.gnu.org/licenses/>.
 */

/* Test network functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <gnutls/gnutls.h>
#include <gnutls/x509.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-network.h"
#include "src/core/core-proxy.h"
#include "src/core/core-string.h"

extern int network_is_ip_address (const char *address);
extern int network_pass_httpproxy (struct t_proxy *proxy, int sock,
                                   const char *address, int port);
extern int network_recv_with_retry (int sock, void *buffer, int length,
                                    int flags);
extern int network_pass_socks4proxy (struct t_proxy *proxy, int sock,
                                     const char *address, int port);
extern int network_pass_socks5proxy (struct t_proxy *proxy, int sock,
                                     const char *address, int port);

extern gnutls_certificate_credentials_t gnutls_xcred;

extern void network_allocate_credentials (void);
}

/* certificate authority (self-signed) loaded in tests */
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

/* key of the certificate authority */
#define TEST_NETWORK_KEY_PEM                                            \
    "-----BEGIN PRIVATE KEY-----\n"                                     \
    "MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgPSwgHHbciMM2Gbhr\n" \
    "w+idMryIinb30cSBaPsZlxrOVhqhRANCAATeyBk2GzkC7hIrDOBKYT9Vd8Rg+6+b\n" \
    "qk0I3ODE+6Ug8rD4qRALQnyrjQ3PGuFWSwy/MykRESbKbfwnQGQsOMAJ\n"         \
    "-----END PRIVATE KEY-----\n"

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
 */

TEST(CoreNetwork, LoadSystemCaFile)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_load_user_ca_files
 */

TEST(CoreNetwork, LoadUserCaFiles)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_load_ca_files
 */

TEST(CoreNetwork, LoadCaFiles)
{
    /* TODO: write tests */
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

    /* options are changed without their callback */
    config_file_option_set (config_network_gnutls_ca_system, "off", 0);
    config_file_option_set (config_network_gnutls_ca_user, path, 0);

    /* use other credentials for this test, with a certificate and a key */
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

        /* same credentials: the certificate and key are still there */
        LONGS_EQUAL(0, gnutls_certificate_get_crt_raw (gnutls_xcred, 0, 0,
                                                       &cert));

        /* the list of trusted certificates has been replaced */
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

    /* restore credentials, options and counters */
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
    /* invalid address */
    LONGS_EQUAL(0, network_is_ip_address (NULL));
    LONGS_EQUAL(0, network_is_ip_address (""));
    LONGS_EQUAL(0, network_is_ip_address ("abc"));
    LONGS_EQUAL(0, network_is_ip_address ("1"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2.3"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2.3.a"));
    LONGS_EQUAL(0, network_is_ip_address ("1.2.3.4.5"));
    LONGS_EQUAL(0, network_is_ip_address ("001.002.003.004"));

    /* valid IPv4 */
    LONGS_EQUAL(1, network_is_ip_address ("127.0.0.1"));
    LONGS_EQUAL(1, network_is_ip_address ("1.2.3.4"));

    /* valid IPv6 */
    LONGS_EQUAL(1, network_is_ip_address ("::1"));
    LONGS_EQUAL(1, network_is_ip_address ("2001:0db8:0000:85a3:0000:0000:ac1f:8001"));
    LONGS_EQUAL(1, network_is_ip_address ("2001:db8:0:85a3:0:0:ac1f:8001"));
    LONGS_EQUAL(1, network_is_ip_address ("2001:db8:0:85a3::ac1f:8001"));
}

/*
 * Test functions:
 *   network_send_with_retry
 */

TEST(CoreNetwork, SendWithRetry)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_recv_with_retry
 */

TEST(CoreNetwork, RecvWithRetry)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_pass_httpproxy
 */

TEST(CoreNetwork, PassHttpproxy)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_resolve
 */

TEST(CoreNetwork, Resolve)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_pass_socks4proxy
 */

TEST(CoreNetwork, PassSock4proxy)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_pass_socks5proxy
 */

TEST(CoreNetwork, PassSocks5proxy)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_pass_proxy
 */

TEST(CoreNetwork, PassProxy)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_connect
 */

TEST(CoreNetwork, Connect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_connect_to
 */

TEST(CoreNetwork, ConnectTo)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_connect_child
 */

TEST(CoreNetwork, ConnectChild)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_connect_child_timer_cb
 */

TEST(CoreNetwork, ConnectChildTimerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_connect_gnutls_handshake_fd_cb
 */

TEST(CoreNetwork, ConnectGnutlsHandshakeFdCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_connect_gnutls_handshake_timer_cb
 */

TEST(CoreNetwork, ConnectGnutlsHandshakeTimerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   network_connect_child_read_cb
 */

TEST(CoreNetwork, ConnectChildReadCb)
{
    /* TODO: write tests */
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
     * write the reply of the peer (fake proxy) in advance, then shut down the
     * peer for writing: the function tested gets the data then end of file,
     * so it can never block
     */

    void peer_reply (const void *data, int size)
    {
        if (size > 0)
            LONGS_EQUAL(size, send (sock_peer, data, size, 0));
        LONGS_EQUAL(0, shutdown (sock_peer, SHUT_WR));
    }

    /*
     * read all data sent to the peer
     */

    void peer_read ()
    {
        int num_read;

        data_sent_size = 0;
        while (data_sent_size < (int)sizeof (data_sent) - 1)
        {
            num_read = recv (sock_peer, data_sent + data_sent_size,
                             sizeof (data_sent) - 1 - data_sent_size,
                             MSG_DONTWAIT);
            if (num_read <= 0)
                break;
            data_sent_size += num_read;
        }
        data_sent[data_sent_size] = '\0';
    }

    /*
     * replace the sockets by a socketpair of type SOCK_SEQPACKET: each call
     * to recv() returns at most one message sent by the peer, so the data
     * can be received in many parts (like on a real network)
     *
     * return 1 if OK, 0 if SOCK_SEQPACKET is not supported (for example on
     * macOS): then the test must be skipped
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
     * send data to the peer in many parts (one byte per message), then shut
     * down the peer for writing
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
 *   network_recv_with_retry
 */

TEST(CoreNetworkWithSocket, RecvWithRetryParts)
{
    char buffer[16];

    /* data received in many parts: all parts are read */
    if (!use_seqpacket ())
        return;
    peer_reply_parts ("hello", 5);
    LONGS_EQUAL(5, network_recv_with_retry (sock, buffer, 5, 0));
    MEMCMP_EQUAL("hello", buffer, 5);

    /* end of file */
    LONGS_EQUAL(0, network_recv_with_retry (sock, buffer, sizeof (buffer), 0));
}

/*
 * Test functions:
 *   network_pass_httpproxy
 */

TEST(CoreNetworkWithSocket, PassHttpproxyDataAfterHeaders)
{
    const char *reply_ok = "HTTP/1.1 200 Connection established\r\n"
        "Proxy-Agent: test\r\n"
        "\r\n"
        ":irc.example.org NOTICE * :*** Looking up your hostname...\r\n";
    char buffer[256];
    int length;

    /* data sent by the server after the headers is not read */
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

    /* reply received in many parts */
    if (!use_seqpacket ())
        return;
    new_proxy ("http", "", "");
    peer_reply_parts (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyLfOnly)
{
    /* headers ending with "\n\n" (without "\r") */
    new_proxy ("http", "", "");
    peer_reply ("HTTP/1.0 200 OK\n\n", 17);
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyHeadersTooLong)
{
    char reply[5000];

    /* no end of headers in the first 4096 bytes */
    memset (reply, 'a', sizeof (reply));
    memcpy (reply, "HTTP/1.0 200 OK\r\n", 17);
    new_proxy ("http", "", "");
    peer_reply (reply, sizeof (reply));
    LONGS_EQUAL(0, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
}

TEST(CoreNetworkWithSocket, PassHttpproxyAuth)
{
    const char *reply_ok = "HTTP/1.0 200 OK\r\n\r\n";

    new_proxy ("http", "alice", "secret");
    peer_reply (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
    peer_read ();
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

    /* long username and password: not truncated */
    memset (username, 'u', sizeof (username) - 1);
    username[sizeof (username) - 1] = '\0';
    memset (password, 'p', sizeof (password) - 1);
    password[sizeof (password) - 1] = '\0';
    snprintf (expected, sizeof (expected), "%s:%s", username, password);
    new_proxy ("http", username, password);
    peer_reply (reply_ok, strlen (reply_ok));
    LONGS_EQUAL(1, network_pass_httpproxy (proxy, sock, "127.0.0.1", 6667));
    peer_read ();
    pos_auth = strstr ((char *)data_sent, "Proxy-Authorization: Basic ");
    CHECK(pos_auth);
    pos_auth += strlen ("Proxy-Authorization: Basic ");
    pos_end = strstr (pos_auth, "\r\n\r\n");
    CHECK(pos_end);
    pos_end[0] = '\0';
    LONGS_EQUAL(401, string_base64_decode (0, pos_auth, decoded));
    STRCMP_EQUAL(expected, decoded);
}

/*
 * Test functions:
 *   network_pass_socks4proxy
 */

TEST(CoreNetworkWithSocket, PassSocks4proxyParts)
{
    const unsigned char reply_ok[8] = { 0, 90, 0, 0, 0, 0, 0, 0 };

    /* reply received in many parts */
    if (!use_seqpacket ())
        return;
    new_proxy ("socks4", "", "");
    peer_reply_parts (reply_ok, sizeof (reply_ok));
    LONGS_EQUAL(1, network_pass_socks4proxy (proxy, sock, "127.0.0.1", 6667));
}

/*
 * Test functions:
 *   network_pass_socks5proxy
 */

TEST(CoreNetworkWithSocket, PassSocks5proxyParts)
{
    /*
     * method "username/password", authentication OK, then success with
     * domain name bound address, received in many parts
     */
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
