/*
 * SPDX-FileCopyrightText: 2021-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC SASL functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <gnutls/gnutls.h>
#include <gnutls/abstract.h>
#include "src/core/core-crypto.h"
#include "src/core/core-string.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-sasl.h"
#include "src/plugins/irc/irc-server.h"

extern char *irc_sasl_get_key_content (const char *sasl_key,
                                       char **sasl_error);
}

TEST_GROUP(IrcSasl)
{
};

/*
 * Test functions:
 *   irc_sasl_mechanism_is_scram
 */

TEST(IrcSasl, MechanismIsScram)
{
    LONGS_EQUAL(0, irc_sasl_mechanism_is_scram (-1));
    LONGS_EQUAL(0, irc_sasl_mechanism_is_scram (IRC_SASL_MECHANISM_PLAIN));
    LONGS_EQUAL(1, irc_sasl_mechanism_is_scram (IRC_SASL_MECHANISM_SCRAM_SHA_1));
    LONGS_EQUAL(1, irc_sasl_mechanism_is_scram (IRC_SASL_MECHANISM_SCRAM_SHA_256));
    LONGS_EQUAL(1, irc_sasl_mechanism_is_scram (IRC_SASL_MECHANISM_SCRAM_SHA_512));
    LONGS_EQUAL(0, irc_sasl_mechanism_is_scram (IRC_SASL_MECHANISM_ECDSA_NIST256P_CHALLENGE));
    LONGS_EQUAL(0, irc_sasl_mechanism_is_scram (IRC_SASL_MECHANISM_EXTERNAL));
    LONGS_EQUAL(0, irc_sasl_mechanism_is_scram (IRC_NUM_SASL_MECHANISMS));
}

/*
 * Test functions:
 *   irc_sasl_mechanism_plain
 */

TEST(IrcSasl, MechanismPlain)
{
    char *str;

    STRCMP_EQUAL(NULL, irc_sasl_mechanism_plain (NULL, NULL));
    STRCMP_EQUAL(NULL, irc_sasl_mechanism_plain (NULL, ""));
    STRCMP_EQUAL(NULL, irc_sasl_mechanism_plain ("", NULL));

    STRCMP_EQUAL("AAA=", irc_sasl_mechanism_plain ("", ""));

    /* "alice\0alice\0" */
    WEE_TEST_STR("YWxpY2UAYWxpY2UA",
                 irc_sasl_mechanism_plain ("alice", ""));

    /* "alice\0alice\0secret" */
    WEE_TEST_STR("YWxpY2UAYWxpY2UAc2VjcmV0",
                 irc_sasl_mechanism_plain ("alice", "secret"));

    /* "\0\0secret" */
    WEE_TEST_STR("AABzZWNyZXQ=",
                 irc_sasl_mechanism_plain ("", "secret"));
}

/*
 * Test functions:
 *   irc_sasl_mechanism_scram
 */

TEST(IrcSasl, MechanismScram)
{
    struct t_irc_server *server;
    char *str, str_decoded[1024], *error, nonce_client[256], msg[1024];
    char msg_base64[2048], server_final_base64[2048];
    char *client_first, *salted_pwd, *auth_message;
    char server_key[512 / 8], server_signature[512 / 8];
    char server_signature_base64[((512 / 8) * 4) + 1];
    int server_key_size, server_signature_size;

    STRCMP_EQUAL(NULL, irc_sasl_mechanism_scram (NULL, NULL, NULL, NULL,
                                                 NULL, NULL));

    server = irc_server_alloc ("my_ircd");

    /* Exchange not started by the client: "+" is refused. */
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, server->sasl_scram_status);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256", "+",
                                                   "user1", "secret",
                                                   &error));
    STRCMP_EQUAL("protocol error", error);
    free (error);
    POINTERS_EQUAL(NULL, server->sasl_scram_client_first);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, server->sasl_scram_status);

    /* Decoded returned value is like: "n,,n=user,r=rOprNGfwEbeRWgbNEkqO". */
    server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    error = NULL;
    str = irc_sasl_mechanism_scram (server, "sha256", "+",
                                    "user1", "secret", &error);
    STRCMP_EQUAL(NULL, error);
    CHECK(string_base64_decode (0, str, str_decoded) > 0);
    CHECK(strncmp (str_decoded, "n,,n=user1,r=", 13) == 0);
    CHECK(strlen (str_decoded + 13) < sizeof (nonce_client));
    snprintf (nonce_client, sizeof (nonce_client), "%.*s",
              (int)sizeof (nonce_client) - 1, str_decoded + 13);
    free (str);

    /* Exchange already started: "+" is refused. */
    client_first = server->sasl_scram_client_first;
    CHECK(client_first);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256", "+",
                                                   "user1", "secret",
                                                   &error));
    STRCMP_EQUAL("protocol error", error);
    free (error);
    POINTERS_EQUAL(client_first, server->sasl_scram_client_first);

    /* Server-first message with an invalid server nonce. */
    snprintf (msg, sizeof (msg), "r=invalid,s=c2FsdA==,i=4096");
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid server nonce", error);
    free (error);
    snprintf (msg, sizeof (msg), "r=%.10s,s=c2FsdA==,i=4096", nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid server nonce", error);
    free (error);
    snprintf (msg, sizeof (msg), "r=%s,s=c2FsdA==,i=4096", nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid server nonce", error);
    free (error);

    /* Server-first message with an iteration count too low. */
    snprintf (msg, sizeof (msg), "r=%sserver,s=c2FsdA==,i=1", nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid iteration count: 1 (must be between 4096 "
                 "and 1000000)", error);
    free (error);
    snprintf (msg, sizeof (msg), "r=%sserver,s=c2FsdA==,i=4095",
              nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid iteration count: 4095 (must be between 4096 "
                 "and 1000000)", error);
    free (error);

    /* Server-first message with an iteration count too high. */
    snprintf (msg, sizeof (msg), "r=%sserver,s=c2FsdA==,i=1000001",
              nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid iteration count: 1000001 (must be between 4096 "
                 "and 1000000)", error);
    free (error);
    snprintf (msg, sizeof (msg), "r=%sserver,s=c2FsdA==,i=2147483647",
              nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid iteration count: 2147483647 (must be between 4096 "
                 "and 1000000)", error);
    free (error);
    POINTERS_EQUAL(NULL, server->sasl_scram_salted_pwd);
    POINTERS_EQUAL(NULL, server->sasl_scram_auth_message);

    /* Server-first message with a valid iteration count. */
    snprintf (msg, sizeof (msg), "r=%sserver,s=c2FsdA==,i=4096",
              nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    str = irc_sasl_mechanism_scram (server, "sha256", msg_base64,
                                    "user1", "secret", &error);
    STRCMP_EQUAL(NULL, error);
    CHECK(str);
    CHECK(string_base64_decode (0, str, str_decoded) > 0);
    snprintf (msg, sizeof (msg), "c=biws,r=%sserver,p=", nonce_client);
    CHECK(strncmp (str_decoded, msg, strlen (msg)) == 0);
    free (str);
    CHECK(server->sasl_scram_salted_pwd);
    LONGS_EQUAL(256 / 8, server->sasl_scram_salted_pwd_size);
    CHECK(server->sasl_scram_auth_message);

    /* Server-first message received again in the same exchange. */
    salted_pwd = server->sasl_scram_salted_pwd;
    auth_message = server->sasl_scram_auth_message;
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("protocol error", error);
    free (error);
    POINTERS_EQUAL(salted_pwd, server->sasl_scram_salted_pwd);
    LONGS_EQUAL(256 / 8, server->sasl_scram_salted_pwd_size);
    POINTERS_EQUAL(auth_message, server->sasl_scram_auth_message);

    /* Server-final message with an invalid server signature. */
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_PENDING, server->sasl_scram_status);
    snprintf (msg, sizeof (msg),
              "v=AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=");
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    WEE_TEST_STR("*", irc_sasl_mechanism_scram (server, "sha256",
                                                msg_base64, "user1",
                                                "secret", &error));
    STRCMP_EQUAL("unable to validate server signature", error);
    free (error);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_PENDING, server->sasl_scram_status);

    /* Server-final message with a valid server signature. */
    CHECK(weecrypto_hmac (server->sasl_scram_salted_pwd,
                          server->sasl_scram_salted_pwd_size,
                          "Server Key", 10,
                          weecrypto_get_hash_algo ("sha256"),
                          server_key, &server_key_size));
    CHECK(weecrypto_hmac (server_key, server_key_size,
                          server->sasl_scram_auth_message,
                          strlen (server->sasl_scram_auth_message),
                          weecrypto_get_hash_algo ("sha256"),
                          server_signature, &server_signature_size));
    string_base64_encode (0, server_signature, server_signature_size,
                          server_signature_base64);
    snprintf (msg, sizeof (msg), "v=%s", server_signature_base64);
    string_base64_encode (0, msg, strlen (msg), server_final_base64);
    error = NULL;
    WEE_TEST_STR("+", irc_sasl_mechanism_scram (server, "sha256",
                                                server_final_base64, "user1",
                                                "secret", &error));
    STRCMP_EQUAL(NULL, error);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_VERIFIED, server->sasl_scram_status);

    /* Error sent by the server. */
    snprintf (msg, sizeof (msg), "e=invalid-proof");
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("invalid-proof", error);
    free (error);

    /* Exchange completed: "+" is refused. */
    client_first = server->sasl_scram_client_first;
    salted_pwd = server->sasl_scram_salted_pwd;
    auth_message = server->sasl_scram_auth_message;
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256", "+",
                                                   "user1", "secret",
                                                   &error));
    STRCMP_EQUAL("protocol error", error);
    free (error);
    POINTERS_EQUAL(client_first, server->sasl_scram_client_first);
    POINTERS_EQUAL(salted_pwd, server->sasl_scram_salted_pwd);
    POINTERS_EQUAL(auth_message, server->sasl_scram_auth_message);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_VERIFIED, server->sasl_scram_status);

    /* New exchange started by the client ("AUTHENTICATE <mechanism>"). */
    irc_server_free_sasl_scram_data (server);
    server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    error = NULL;
    str = irc_sasl_mechanism_scram (server, "sha256", "+",
                                    "user1", "secret", &error);
    STRCMP_EQUAL(NULL, error);
    CHECK(str);
    free (str);
    CHECK(server->sasl_scram_client_first);
    POINTERS_EQUAL(NULL, server->sasl_scram_salted_pwd);
    LONGS_EQUAL(0, server->sasl_scram_salted_pwd_size);
    POINTERS_EQUAL(NULL, server->sasl_scram_auth_message);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_PENDING, server->sasl_scram_status);

    /* Server-final message of previous exchange is refused. */
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   server_final_base64,
                                                   "user1", "secret",
                                                   &error));
    STRCMP_EQUAL("protocol error", error);
    free (error);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_PENDING, server->sasl_scram_status);

    /*
     * SCRAM data freed without a new authentication started by the client
     * (for example on "900"): "+" is refused.
     */
    irc_server_free_sasl_scram_data (server);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256", "+",
                                                   "user1", "secret",
                                                   &error));
    STRCMP_EQUAL("protocol error", error);
    free (error);
    POINTERS_EQUAL(NULL, server->sasl_scram_client_first);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_PENDING, server->sasl_scram_status);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_sasl_mechanism_scram (errors)
 */

TEST(IrcSasl, MechanismScramErrors)
{
    struct t_irc_server *server;
    char *str, str_decoded[1024], *error, nonce_client[256], msg[1024];
    char msg_base64[2048];
    int i;
    const char *msg_proto_error[] = {
        ",",
        "x=unknown",
        "s=c2FsdA==,i=4096",
        "r=%sserver,i=4096",
        "r=%sserver,s=c2FsdA==",
        "r=%sserver,s=c2FsdA==,i=abc",
        "r=%sserver,s=c2FsdA==,i=-4096",
        NULL,
    };

    server = irc_server_alloc ("my_ircd");

    /* Characters "=" and "," are escaped in username. */
    server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    error = NULL;
    str = irc_sasl_mechanism_scram (server, "sha256", "+",
                                    "user=a,b", "secret", &error);
    STRCMP_EQUAL(NULL, error);
    CHECK(string_base64_decode (0, str, str_decoded) > 0);
    CHECK(strncmp (str_decoded, "n,,n=user=3Da=2Cb,r=", 20) == 0);
    free (str);

    /* Start a new exchange. */
    irc_server_free_sasl_scram_data (server);
    server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    error = NULL;
    str = irc_sasl_mechanism_scram (server, "sha256", "+",
                                    "user1", "secret", &error);
    STRCMP_EQUAL(NULL, error);
    CHECK(string_base64_decode (0, str, str_decoded) > 0);
    CHECK(strncmp (str_decoded, "n,,n=user1,r=", 13) == 0);
    CHECK(strlen (str_decoded + 13) < sizeof (nonce_client));
    snprintf (nonce_client, sizeof (nonce_client), "%.*s",
              (int)sizeof (nonce_client) - 1, str_decoded + 13);
    free (str);

    /* Invalid base64 sent by the server. */
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   "abc!", "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("base64 decode error", error);
    free (error);

    /* No crash if sasl_error is NULL. */
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   "abc!", "user1",
                                                   "secret", NULL));

    /* Server-first message with missing or invalid attributes. */
    for (i = 0; msg_proto_error[i]; i++)
    {
        snprintf (msg, sizeof (msg), msg_proto_error[i], nonce_client);
        string_base64_encode (0, msg, strlen (msg), msg_base64);
        error = NULL;
        POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                       msg_base64, "user1",
                                                       "secret", &error));
        STRCMP_EQUAL_TEXT("protocol error", error, msg);
        free (error);
    }

    /* Server-first message with an invalid salt. */
    snprintf (msg, sizeof (msg), "r=%sserver,s=!!!!,i=4096", nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha256",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("base64 decode error", error);
    free (error);
    POINTERS_EQUAL(NULL, server->sasl_scram_salted_pwd);

    /* Valid server-first message (hash algorithm SHA-512). */
    snprintf (msg, sizeof (msg), "r=%sserver,s=c2FsdA==,i=4096",
              nonce_client);
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    str = irc_sasl_mechanism_scram (server, "sha512", msg_base64,
                                    "user1", "secret", &error);
    STRCMP_EQUAL(NULL, error);
    CHECK(str);
    free (str);
    LONGS_EQUAL(512 / 8, server->sasl_scram_salted_pwd_size);

    /* Server-final message with an invalid base64 signature. */
    snprintf (msg, sizeof (msg), "v=!!!!");
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha512",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("base64 decode error", error);
    free (error);

    /* Server-final message with a signature of wrong size. */
    snprintf (msg, sizeof (msg), "v=YWJjZA==");
    string_base64_encode (0, msg, strlen (msg), msg_base64);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_mechanism_scram (server, "sha512",
                                                   msg_base64, "user1",
                                                   "secret", &error));
    STRCMP_EQUAL("cryptography error", error);
    free (error);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_PENDING, server->sasl_scram_status);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_sasl_get_key_content
 */

TEST(IrcSasl, GetKeyContent)
{
    const char *key = "-----BEGIN EC PRIVATE KEY-----\n"
        "not a real key\n"
        "-----END EC PRIVATE KEY-----\n";
    const char *sasl_key = "${weechat_config_dir}/test_sasl_key.pem";
    char *path, *content, *error, str_error[4096];
    FILE *file;

    /* No key: no content and no error */
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_get_key_content (NULL, &error));
    STRCMP_EQUAL(NULL, error);
    POINTERS_EQUAL(NULL, irc_sasl_get_key_content (NULL, NULL));

    path = string_eval_path_home (sasl_key, NULL, NULL, NULL);
    CHECK(path);
    unlink (path);

    snprintf (str_error, sizeof (str_error),
              "unable to read private key in file \"%s\"", path);

    /* Missing file: the error mentions the evaluated path. */
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_get_key_content (sasl_key, &error));
    STRCMP_EQUAL(str_error, error);
    free (error);

    /* No crash if sasl_error is NULL. */
    POINTERS_EQUAL(NULL, irc_sasl_get_key_content (sasl_key, NULL));

    /* Empty file: read as an error. */
    file = fopen (path, "w");
    CHECK(file);
    fclose (file);
    error = NULL;
    POINTERS_EQUAL(NULL, irc_sasl_get_key_content (sasl_key, &error));
    STRCMP_EQUAL(str_error, error);
    free (error);

    /* Existing file: content is returned and no error is set. */
    file = fopen (path, "w");
    CHECK(file);
    fwrite (key, 1, strlen (key), file);
    fclose (file);
    error = NULL;
    content = irc_sasl_get_key_content (sasl_key, &error);
    STRCMP_EQUAL(NULL, error);
    STRCMP_EQUAL(key, content);
    free (content);

    /* Same file, reached with the deprecated "%h" prefix. */
    error = NULL;
    content = irc_sasl_get_key_content ("%h/test_sasl_key.pem", &error);
    STRCMP_EQUAL(NULL, error);
    STRCMP_EQUAL(key, content);
    free (content);

    unlink (path);
    free (path);
}

/*
 * Test functions:
 *   irc_sasl_mechanism_ecdsa_nist256p_challenge
 */

TEST(IrcSasl, MechanismEcdsaNist256pChallenge)
{
    struct t_irc_server *server;
    char *str, *error;

    server = irc_server_alloc ("test_ecdsa");

    /* First answer: "alice\0alice" */
    error = NULL;
    str = irc_sasl_mechanism_ecdsa_nist256p_challenge (
        server, "+", "alice", "/does/not/exist.pem", &error);
    STRCMP_EQUAL(NULL, error);
    STRCMP_EQUAL("YWxpY2UAYWxpY2U=", str);
    free (str);

    /* Empty challenge */
    error = NULL;
    str = irc_sasl_mechanism_ecdsa_nist256p_challenge (
        server, "", "alice", "/does/not/exist.pem", &error);
    STRCMP_EQUAL(NULL, str);
    STRCMP_EQUAL("base64 decode error", error);
    free (error);

    /* Challenge with an invalid base64 char */
    error = NULL;
    str = irc_sasl_mechanism_ecdsa_nist256p_challenge (
        server, "abcd!efgh", "alice", "/does/not/exist.pem", &error);
    STRCMP_EQUAL(NULL, str);
    STRCMP_EQUAL("base64 decode error", error);
    free (error);

    /* Challenge with a truncated group of base64 chars */
    error = NULL;
    str = irc_sasl_mechanism_ecdsa_nist256p_challenge (
        server, "abcde", "alice", "/does/not/exist.pem", &error);
    STRCMP_EQUAL(NULL, str);
    STRCMP_EQUAL("base64 decode error", error);
    free (error);

    /* Valid challenge, but the private key can not be read */
    error = NULL;
    str = irc_sasl_mechanism_ecdsa_nist256p_challenge (
        server, "YWJjZA==", "alice", "/does/not/exist.pem", &error);
    STRCMP_EQUAL(NULL, str);
    STRCMP_EQUAL("unable to read private key in file \"/does/not/exist.pem\"",
                 error);
    free (error);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_sasl_mechanism_ecdsa_nist256p_challenge (signature)
 */

TEST(IrcSasl, MechanismEcdsaNist256pChallengeSign)
{
    /* Private key generated for this test only. */
    const char *key_ec = "-----BEGIN EC PRIVATE KEY-----\n"
        "MHcCAQEEIC3cUM/nPetBwvUFoED/xpgRbhq8478V0YiIWvcmWE8BoAoGCCqGSM49\n"
        "AwEHoUQDQgAEOE+7hBFx3xQ6MyJGSPgE+5hB9LPs9Wp6b2o8fcbZIBUTudWkFcPa\n"
        "JuFZkfd/ZzWJu/aC/f04OWDMeQC8y5h+QA==\n"
        "-----END EC PRIVATE KEY-----\n";
    const char *key_ed25519 = "-----BEGIN PRIVATE KEY-----\n"
        "MC4CAQAwBQYDK2VwBCIEILv9ZuacHiqeQO3oawhNAZ2e2GPHAH91DpGC4kdcQ3cJ\n"
        "-----END PRIVATE KEY-----\n";
    const char *key_invalid = "-----BEGIN EC PRIVATE KEY-----\n"
        "not a real key\n"
        "-----END EC PRIVATE KEY-----\n";
    const char *sasl_key = "${weechat_config_dir}/test_sasl_ecdsa.pem";
    const char *challenge = "0123456789abcdef0123456789abcdef";
    struct t_irc_server *server;
    char *path, *str, *error, challenge_base64[256], signature[1024];
    int signature_size;
    FILE *file;
    gnutls_x509_privkey_t x509_privkey;
    gnutls_privkey_t privkey;
    gnutls_pubkey_t pubkey;
    gnutls_datum_t datum_key, datum_hash, datum_sig;

    server = irc_server_alloc ("test_ecdsa");

    path = string_eval_path_home (sasl_key, NULL, NULL, NULL);
    CHECK(path);

    string_base64_encode (0, challenge, strlen (challenge), challenge_base64);

    /* Invalid private key. */
    file = fopen (path, "w");
    CHECK(file);
    fwrite (key_invalid, 1, strlen (key_invalid), file);
    fclose (file);
    error = NULL;
    POINTERS_EQUAL(NULL,
                   irc_sasl_mechanism_ecdsa_nist256p_challenge (
                       server, challenge_base64, "alice", sasl_key, &error));
    CHECK(error);
    CHECK(strncmp (error, "invalid private key file: error ", 32) == 0);
    free (error);

    /* No crash if sasl_error is NULL. */
    POINTERS_EQUAL(NULL,
                   irc_sasl_mechanism_ecdsa_nist256p_challenge (
                       server, challenge_base64, "alice", sasl_key, NULL));

    /* Ed25519 key: not a NIST P-256 key, the challenge is not signed. */
    file = fopen (path, "w");
    CHECK(file);
    fwrite (key_ed25519, 1, strlen (key_ed25519), file);
    fclose (file);
    error = NULL;
    record_start ();
    POINTERS_EQUAL(NULL,
                   irc_sasl_mechanism_ecdsa_nist256p_challenge (
                       server, challenge_base64, "alice", sasl_key, &error));
    record_stop ();
    CHECK(error);
    CHECK(strncmp (error, "unable to sign the hashed data: error ", 38) == 0);
    free (error);
    RECORD_CHECK_NO_MSG();

    /* Valid private key: the challenge is signed. */
    file = fopen (path, "w");
    CHECK(file);
    fwrite (key_ec, 1, strlen (key_ec), file);
    fclose (file);
    error = NULL;
    record_start ();
    str = irc_sasl_mechanism_ecdsa_nist256p_challenge (
        server, challenge_base64, "alice", sasl_key, &error);
    record_stop ();
    STRCMP_EQUAL(NULL, error);
    CHECK(str);
    RECORD_CHECK_MSG("core.weechat", "--",
                     "irc: signing the challenge with ECC public key: "
                     "AjhPu4QRcd8UOjMiRkj4BPuYQfSz7PVqem9qPH3G2SAV",
                     NULL);

    /* Verify the signature with the public key. */
    signature_size = string_base64_decode (0, str, signature);
    CHECK(signature_size > 0);
    free (str);
    gnutls_x509_privkey_init (&x509_privkey);
    gnutls_privkey_init (&privkey);
    gnutls_pubkey_init (&pubkey);
    datum_key.data = (unsigned char *)key_ec;
    datum_key.size = strlen (key_ec);
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_x509_privkey_import (x509_privkey, &datum_key,
                                            GNUTLS_X509_FMT_PEM));
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_privkey_import_x509 (privkey, x509_privkey, 0));
    LONGS_EQUAL(GNUTLS_E_SUCCESS,
                gnutls_pubkey_import_privkey (pubkey, privkey, 0, 0));
    datum_hash.data = (unsigned char *)challenge;
    datum_hash.size = strlen (challenge);
    datum_sig.data = (unsigned char *)signature;
    datum_sig.size = signature_size;
    CHECK(gnutls_pubkey_verify_hash2 (pubkey, GNUTLS_SIGN_ECDSA_SHA256, 0,
                                      &datum_hash, &datum_sig) >= 0);
    /* Signature of another challenge is refused. */
    datum_hash.data = (unsigned char *)"0123456789abcdef0123456789abcdeX";
    CHECK(gnutls_pubkey_verify_hash2 (pubkey, GNUTLS_SIGN_ECDSA_SHA256, 0,
                                      &datum_hash, &datum_sig) < 0);
    gnutls_pubkey_deinit (pubkey);
    gnutls_privkey_deinit (privkey);
    gnutls_x509_privkey_deinit (x509_privkey);

    unlink (path);
    free (path);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_sasl_mechanism_external
 */

TEST(IrcSasl, MechanismExternal)
{
    char *str;

    WEE_TEST_STR("+", irc_sasl_mechanism_external (NULL));
    WEE_TEST_STR("+", irc_sasl_mechanism_external (""));

    WEE_TEST_STR("YWxpY2U=", irc_sasl_mechanism_external ("alice"));
}
