/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test hook connect functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gnutls/gnutls.h>
#include "src/core/weechat.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/plugins/weechat-plugin.h"
}

int test_hook_connect_cb_count = 0;
int test_hook_connect_cb_status = -1;
char test_hook_connect_cb_error[1024];
int test_hook_connect_gnutls_cb_count = 0;
int test_hook_connect_gnutls_cb_action = -1;
int test_hook_connect_gnutls_cb_nreq = -1;
int test_hook_connect_unhook_last = 0;

/*
 * Callback for the connect hook: save the status and error, and remove the
 * last connect hook if "test_hook_connect_unhook_last" is set.
 */

int
test_hook_connect_cb (const void *pointer, void *data,
                      int status, int gnutls_rc, int sock,
                      const char *error, const char *ip_address)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) gnutls_rc;
    (void) sock;
    (void) ip_address;

    test_hook_connect_cb_count++;
    test_hook_connect_cb_status = status;
    snprintf (test_hook_connect_cb_error, sizeof (test_hook_connect_cb_error),
              "%s", (error) ? error : "");

    if (test_hook_connect_unhook_last)
    {
        test_hook_connect_unhook_last = 0;
        unhook (last_weechat_hook[HOOK_TYPE_CONNECT]);
    }

    return WEECHAT_RC_OK;
}

/*
 * GnuTLS callback for the connect hook: save the action and return 42.
 */

int
test_hook_connect_gnutls_cb (const void *pointer, void *data,
                             gnutls_session_t tls_session,
                             const gnutls_datum_t *req_ca, int nreq,
                             const gnutls_pk_algorithm_t *pk_algos,
                             int pk_algos_len,
                             gnutls_retr2_st *answer,
                             int action)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) tls_session;
    (void) req_ca;
    (void) pk_algos;
    (void) pk_algos_len;
    (void) answer;

    test_hook_connect_gnutls_cb_count++;
    test_hook_connect_gnutls_cb_action = action;
    test_hook_connect_gnutls_cb_nreq = nreq;

    return 42;
}

/*
 * Callback for timers created in tests (never called).
 */

int
test_hook_connect_timer_cb (const void *pointer, void *data,
                            int remaining_calls)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

TEST_GROUP(HookConnect)
{
    void setup ()
    {
        test_hook_connect_cb_count = 0;
        test_hook_connect_cb_status = -1;
        test_hook_connect_cb_error[0] = '\0';
        test_hook_connect_gnutls_cb_count = 0;
        test_hook_connect_gnutls_cb_action = -1;
        test_hook_connect_gnutls_cb_nreq = -1;
        test_hook_connect_unhook_last = 0;
    }
};

/*
 * Test functions:
 *   hook_connect
 *   hook_connect_get_description
 *   hook_connect_add_to_infolist
 *   hook_connect_print_log
 *   hook_connect_free_data
 *
 * Note: an unknown proxy is used, so that the child process exits without
 * connecting anywhere; the hook is removed right after its creation.
 */

TEST(HookConnect, Connect)
{
    struct t_hook *ptr_hook;
    struct t_infolist *infolist;
    struct t_infolist_item *ptr_item;
    char *str, str_desc[256];
    int i, old_socketpair_ok;

    /* Invalid arguments. */
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, NULL, NULL, 1234, 0, 0,
                                 NULL, NULL, 0, NULL, NULL,
                                 &test_hook_connect_cb, NULL, NULL));
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, NULL, "127.0.0.1", 0, 0, 0,
                                 NULL, NULL, 0, NULL, NULL,
                                 &test_hook_connect_cb, NULL, NULL));
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, NULL, "127.0.0.1", -1, 0, 0,
                                 NULL, NULL, 0, NULL, NULL,
                                 &test_hook_connect_cb, NULL, NULL));
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, NULL, "127.0.0.1", 1234, 0, 0,
                                 NULL, NULL, 0, NULL, NULL,
                                 NULL, NULL, NULL));

    ptr_hook = hook_connect (NULL, "unknown_proxy", "127.0.0.1", 1234, 1, 2,
                             NULL, NULL, 1024, "NORMAL", "localhost",
                             &test_hook_connect_cb, NULL, NULL);
    CHECK(ptr_hook);
    LONGS_EQUAL(HOOK_TYPE_CONNECT, ptr_hook->type);
    POINTERS_EQUAL(&test_hook_connect_cb, HOOK_CONNECT(ptr_hook, callback));
    STRCMP_EQUAL("unknown_proxy", HOOK_CONNECT(ptr_hook, proxy));
    STRCMP_EQUAL("127.0.0.1", HOOK_CONNECT(ptr_hook, address));
    LONGS_EQUAL(1234, HOOK_CONNECT(ptr_hook, port));
    LONGS_EQUAL(-1, HOOK_CONNECT(ptr_hook, sock));
    LONGS_EQUAL(1, HOOK_CONNECT(ptr_hook, ipv6));
    LONGS_EQUAL(2, HOOK_CONNECT(ptr_hook, retry));
    POINTERS_EQUAL(NULL, HOOK_CONNECT(ptr_hook, gnutls_sess));
    POINTERS_EQUAL(NULL, HOOK_CONNECT(ptr_hook, gnutls_cb));
    LONGS_EQUAL(1024, HOOK_CONNECT(ptr_hook, gnutls_dhkey_size));
    STRCMP_EQUAL("NORMAL", HOOK_CONNECT(ptr_hook, gnutls_priorities));
    STRCMP_EQUAL("localhost", HOOK_CONNECT(ptr_hook, local_hostname));
    CHECK(HOOK_CONNECT(ptr_hook, child_read) >= 0);
    LONGS_EQUAL(-1, HOOK_CONNECT(ptr_hook, child_write));
    if (hook_socketpair_ok)
        CHECK(HOOK_CONNECT(ptr_hook, child_recv) >= 0);
    LONGS_EQUAL(-1, HOOK_CONNECT(ptr_hook, child_send));
    CHECK(HOOK_CONNECT(ptr_hook, child_pid) > 0);
    CHECK(HOOK_CONNECT(ptr_hook, hook_child_timer));
    CHECK(HOOK_CONNECT(ptr_hook, hook_fd));
    POINTERS_EQUAL(NULL, HOOK_CONNECT(ptr_hook, handshake_hook_fd));
    POINTERS_EQUAL(NULL, HOOK_CONNECT(ptr_hook, handshake_hook_timer));
    LONGS_EQUAL(0, HOOK_CONNECT(ptr_hook, handshake_fd_flags));
    POINTERS_EQUAL(NULL, HOOK_CONNECT(ptr_hook, handshake_ip_address));
    LONGS_EQUAL(0, HOOK_CONNECT(ptr_hook, handshake_running));

    /* Description. */
    snprintf (str_desc, sizeof (str_desc),
              "socket: -1, address: 127.0.0.1, port: 1234, child pid: %d",
              HOOK_CONNECT(ptr_hook, child_pid));
    WEE_TEST_STR(str_desc, hook_connect_get_description (ptr_hook));

    /* Infolist. */
    LONGS_EQUAL(0, hook_connect_add_to_infolist (NULL, NULL));
    infolist = infolist_new (NULL);
    CHECK(infolist);
    ptr_item = infolist_new_item (infolist);
    CHECK(ptr_item);
    LONGS_EQUAL(0, hook_connect_add_to_infolist (ptr_item, NULL));
    LONGS_EQUAL(0, hook_connect_add_to_infolist (NULL, ptr_hook));
    LONGS_EQUAL(1, hook_connect_add_to_infolist (ptr_item, ptr_hook));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(&test_hook_connect_cb,
                   infolist_pointer (infolist, "callback"));
    STRCMP_EQUAL("unknown_proxy", infolist_string (infolist, "proxy"));
    STRCMP_EQUAL("127.0.0.1", infolist_string (infolist, "address"));
    LONGS_EQUAL(1234, infolist_integer (infolist, "port"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "sock"));
    LONGS_EQUAL(1, infolist_integer (infolist, "ipv6"));
    LONGS_EQUAL(2, infolist_integer (infolist, "retry"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "gnutls_sess"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "gnutls_cb"));
    LONGS_EQUAL(1024, infolist_integer (infolist, "gnutls_dhkey_size"));
    STRCMP_EQUAL("NORMAL", infolist_string (infolist, "gnutls_priorities"));
    STRCMP_EQUAL("localhost", infolist_string (infolist, "local_hostname"));
    LONGS_EQUAL(HOOK_CONNECT(ptr_hook, child_read),
                infolist_integer (infolist, "child_read"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_write"));
    LONGS_EQUAL(HOOK_CONNECT(ptr_hook, child_recv),
                infolist_integer (infolist, "child_recv"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_send"));
    LONGS_EQUAL(HOOK_CONNECT(ptr_hook, child_pid),
                infolist_integer (infolist, "child_pid"));
    POINTERS_EQUAL(HOOK_CONNECT(ptr_hook, hook_child_timer),
                   infolist_pointer (infolist, "hook_child_timer"));
    POINTERS_EQUAL(HOOK_CONNECT(ptr_hook, hook_fd),
                   infolist_pointer (infolist, "hook_fd"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "handshake_hook_fd"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "handshake_hook_timer"));
    LONGS_EQUAL(0, infolist_integer (infolist, "handshake_fd_flags"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "handshake_ip_address"));
    LONGS_EQUAL(0, infolist_integer (infolist, "handshake_running"));
    infolist_free (infolist);

    /* Log. */
    hook_connect_print_log (NULL);
    hook_connect_print_log (ptr_hook);

    /*
     * Free data: the child process is killed, the hooks are removed and
     * the strings freed (including handshake data).
     */
    HOOK_CONNECT(ptr_hook, handshake_hook_fd) = hook_timer (
        NULL, 60000, 0, 1, &test_hook_connect_timer_cb, NULL, NULL);
    HOOK_CONNECT(ptr_hook, handshake_hook_timer) = hook_timer (
        NULL, 60000, 0, 1, &test_hook_connect_timer_cb, NULL, NULL);
    HOOK_CONNECT(ptr_hook, handshake_ip_address) = strdup ("1.2.3.4");
    hook_connect_free_data (NULL);
    unhook (ptr_hook);

    /* Without socketpair: sockets created before the fork. */
    old_socketpair_ok = hook_socketpair_ok;
    hook_socketpair_ok = 0;
    ptr_hook = hook_connect (NULL, "unknown_proxy", "127.0.0.1", 1234, 0, 0,
                             NULL, NULL, 0, NULL, NULL,
                             &test_hook_connect_cb, NULL, NULL);
    CHECK(ptr_hook);
    LONGS_EQUAL(-1, HOOK_CONNECT(ptr_hook, child_recv));
    for (i = 0; i < HOOK_CONNECT_MAX_SOCKETS; i++)
    {
        CHECK(HOOK_CONNECT(ptr_hook, sock_v4[i]) >= 0);
        CHECK(HOOK_CONNECT(ptr_hook, sock_v6[i]) >= 0);
    }
    hook_connect_print_log (ptr_hook);
    unhook (ptr_hook);
    hook_socketpair_ok = old_socketpair_ok;

    /* Callback is never called: the hooks were removed. */
    LONGS_EQUAL(0, test_hook_connect_cb_count);
}

/*
 * Test functions:
 *   hook_connect_hdata_hook_connect_cb
 */

TEST(HookConnect, HdataHookConnectCb)
{
    struct t_hdata *hdata;

    hdata = hook_connect_hdata_hook_connect_cb (NULL, NULL,
                                                "test_hook_connect");
    CHECK(hdata);
    POINTERS_EQUAL(hdata, hashtable_get (weechat_hdata, "test_hook_connect"));

    LONGS_EQUAL(offsetof (struct t_hook_connect, address),
                hdata_get_var_offset (hdata, "address"));
    LONGS_EQUAL(WEECHAT_HDATA_POINTER, hdata_get_var_type (hdata, "callback"));
    LONGS_EQUAL(WEECHAT_HDATA_STRING, hdata_get_var_type (hdata, "proxy"));
    LONGS_EQUAL(WEECHAT_HDATA_STRING, hdata_get_var_type (hdata, "address"));
    LONGS_EQUAL(WEECHAT_HDATA_INTEGER, hdata_get_var_type (hdata, "port"));
    LONGS_EQUAL(WEECHAT_HDATA_STRING,
                hdata_get_var_type (hdata, "gnutls_priorities"));
    LONGS_EQUAL(WEECHAT_HDATA_INTEGER, hdata_get_var_type (hdata, "child_pid"));
    LONGS_EQUAL(WEECHAT_HDATA_POINTER,
                hdata_get_var_type (hdata, "hook_child_timer"));
    STRCMP_EQUAL("hook", hdata_get_var_hdata (hdata, "hook_child_timer"));
    STRCMP_EQUAL("hook", hdata_get_var_hdata (hdata, "hook_fd"));
    STRCMP_EQUAL("hook", hdata_get_var_hdata (hdata, "handshake_hook_fd"));
    STRCMP_EQUAL("hook", hdata_get_var_hdata (hdata, "handshake_hook_timer"));
    LONGS_EQUAL(WEECHAT_HDATA_STRING,
                hdata_get_var_type (hdata, "handshake_ip_address"));
    LONGS_EQUAL(WEECHAT_HDATA_INTEGER,
                hdata_get_var_type (hdata, "handshake_running"));
    LONGS_EQUAL(WEECHAT_HDATA_INTEGER, hdata_get_var_type (hdata, "sock_v4"));
    STRCMP_EQUAL("4", hdata_get_var_array_size_string (hdata, NULL, "sock_v4"));
    STRCMP_EQUAL("4", hdata_get_var_array_size_string (hdata, NULL, "sock_v6"));
    LONGS_EQUAL(-1, hdata_get_var_type (hdata, "zzz"));

    hashtable_remove (weechat_hdata, "test_hook_connect");
}

/*
 * Test functions:
 *   hook_connect (with TLS)
 *   hook_connect_gnutls_verify_certificates
 *   hook_connect_gnutls_set_certificates
 */

TEST(HookConnect, Gnutls)
{
    struct t_hook *ptr_hook, *ptr_last_hook;
    gnutls_session_t tls_session, other_session;
    char *data;

    /*
     * Invalid priorities: callback called with TLS init error, hook removed
     * and NULL returned; the callback data is not freed.
     */
    tls_session = NULL;
    data = strdup ("data");
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, "unknown_proxy", "127.0.0.1", 1234,
                                 0, 0,
                                 &tls_session,
                                 (void *)&test_hook_connect_gnutls_cb,
                                 2048, "invalid", NULL,
                                 &test_hook_connect_cb, NULL, data));
    STRCMP_EQUAL("data", data);
    free (data);
    LONGS_EQUAL(1, test_hook_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_INIT_ERROR,
                test_hook_connect_cb_status);
    STRCMP_EQUAL("invalid priorities", test_hook_connect_cb_error);
    gnutls_deinit (tls_session);

    /* Same error, hook removed in the callback: callback data not freed. */
    tls_session = NULL;
    test_hook_connect_cb_count = 0;
    test_hook_connect_unhook_last = 1;
    ptr_last_hook = last_weechat_hook[HOOK_TYPE_CONNECT];
    data = strdup ("data");
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, "unknown_proxy", "127.0.0.1", 1234,
                                 0, 0,
                                 &tls_session,
                                 (void *)&test_hook_connect_gnutls_cb,
                                 2048, "invalid", NULL,
                                 &test_hook_connect_cb, NULL, data));
    STRCMP_EQUAL("data", data);
    free (data);
    LONGS_EQUAL(1, test_hook_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_INIT_ERROR,
                test_hook_connect_cb_status);
    POINTERS_EQUAL(ptr_last_hook, last_weechat_hook[HOOK_TYPE_CONNECT]);
    gnutls_deinit (tls_session);

    /* No connect hook with this session. */
    gnutls_init (&other_session, GNUTLS_CLIENT);
    LONGS_EQUAL(-1, hook_connect_gnutls_verify_certificates (other_session));
    LONGS_EQUAL(-1, hook_connect_gnutls_set_certificates (other_session,
                                                          NULL, 0, NULL, 0,
                                                          NULL));

    tls_session = NULL;
    test_hook_connect_cb_count = 0;
    ptr_hook = hook_connect (NULL, "unknown_proxy", "127.0.0.1", 1234, 0, 0,
                             &tls_session,
                             (void *)&test_hook_connect_gnutls_cb,
                             2048, "NORMAL", NULL,
                             &test_hook_connect_cb, NULL, NULL);
    CHECK(ptr_hook);
    CHECK(tls_session);
    LONGS_EQUAL(0, test_hook_connect_cb_count);
    POINTERS_EQUAL(&tls_session, HOOK_CONNECT(ptr_hook, gnutls_sess));

    /* Other session: GnuTLS callback not called. */
    LONGS_EQUAL(-1, hook_connect_gnutls_verify_certificates (other_session));
    LONGS_EQUAL(0, test_hook_connect_gnutls_cb_count);

    /* Session of the hook: GnuTLS callback called. */
    LONGS_EQUAL(42, hook_connect_gnutls_verify_certificates (tls_session));
    LONGS_EQUAL(1, test_hook_connect_gnutls_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_CB_VERIFY_CERT,
                test_hook_connect_gnutls_cb_action);
    LONGS_EQUAL(42, hook_connect_gnutls_set_certificates (tls_session,
                                                          NULL, 3, NULL, 0,
                                                          NULL));
    LONGS_EQUAL(2, test_hook_connect_gnutls_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_CB_SET_CERT,
                test_hook_connect_gnutls_cb_action);
    LONGS_EQUAL(3, test_hook_connect_gnutls_cb_nreq);

    /* Deleted hook: GnuTLS callback not called. */
    ptr_hook->deleted = 1;
    LONGS_EQUAL(-1, hook_connect_gnutls_verify_certificates (tls_session));
    LONGS_EQUAL(-1, hook_connect_gnutls_set_certificates (tls_session,
                                                          NULL, 0, NULL, 0,
                                                          NULL));
    LONGS_EQUAL(2, test_hook_connect_gnutls_cb_count);
    ptr_hook->deleted = 0;

    unhook (ptr_hook);
    gnutls_deinit (tls_session);
    gnutls_deinit (other_session);
}
