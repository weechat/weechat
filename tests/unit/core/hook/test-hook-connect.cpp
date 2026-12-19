/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test hook connect functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gnutls/gnutls.h>
#include "src/core/weechat.h"
#include "src/core/core-hook.h"
#include "src/plugins/weechat-plugin.h"
}

int test_hook_connect_cb_count = 0;
int test_hook_connect_cb_status = -1;
char test_hook_connect_cb_error[1024];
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
    /* make C compiler happy */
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

TEST_GROUP(HookConnect)
{
    void setup ()
    {
        test_hook_connect_cb_count = 0;
        test_hook_connect_cb_status = -1;
        test_hook_connect_cb_error[0] = '\0';
        test_hook_connect_unhook_last = 0;
    }
};

/*
 * Test functions:
 *   hook_connect_get_description
 */

TEST(HookConnect, GetDescription)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_connect
 */

TEST(HookConnect, Connect)
{
    struct t_hook *ptr_last_hook;
    gnutls_session_t tls_session;
    char *data;

    /* invalid arguments */
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, NULL, NULL, 1234, 0, 0,
                                 NULL, NULL, 0, NULL, NULL,
                                 &test_hook_connect_cb, NULL, NULL));
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, NULL, "127.0.0.1", 0, 0, 0,
                                 NULL, NULL, 0, NULL, NULL,
                                 &test_hook_connect_cb, NULL, NULL));
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, NULL, "127.0.0.1", 1234, 0, 0,
                                 NULL, NULL, 0, NULL, NULL,
                                 NULL, NULL, NULL));

    /*
     * invalid priorities: callback called with TLS init error, hook removed
     * and NULL returned; the callback data is not freed
     */
    tls_session = NULL;
    data = strdup ("data");
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, "unknown_proxy", "127.0.0.1", 1234,
                                 0, 0,
                                 &tls_session, NULL,
                                 2048, "invalid", NULL,
                                 &test_hook_connect_cb, NULL, data));
    STRCMP_EQUAL("data", data);
    free (data);
    LONGS_EQUAL(1, test_hook_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_INIT_ERROR,
                test_hook_connect_cb_status);
    STRCMP_EQUAL("invalid priorities", test_hook_connect_cb_error);
    gnutls_deinit (tls_session);

    /* same error, hook removed in the callback: callback data not freed */
    tls_session = NULL;
    test_hook_connect_cb_count = 0;
    test_hook_connect_unhook_last = 1;
    ptr_last_hook = last_weechat_hook[HOOK_TYPE_CONNECT];
    data = strdup ("data");
    POINTERS_EQUAL(NULL,
                   hook_connect (NULL, "unknown_proxy", "127.0.0.1", 1234,
                                 0, 0,
                                 &tls_session, NULL,
                                 2048, "invalid", NULL,
                                 &test_hook_connect_cb, NULL, data));
    STRCMP_EQUAL("data", data);
    free (data);
    LONGS_EQUAL(1, test_hook_connect_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_CONNECT_GNUTLS_INIT_ERROR,
                test_hook_connect_cb_status);
    POINTERS_EQUAL(ptr_last_hook, last_weechat_hook[HOOK_TYPE_CONNECT]);
    gnutls_deinit (tls_session);
}

/*
 * Test functions:
 *   hook_connect_gnutls_verify_certificates
 */

TEST(HookConnect, GnutlsVerifyCertificates)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_connect_gnutls_set_certificates
 */

TEST(HookConnect, GnutlsSetCertificates)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_connect_free_data
 */

TEST(HookConnect, FreeData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_connect_add_to_infolist
 */

TEST(HookConnect, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_connect_print_log
 */

TEST(HookConnect, PrintLog)
{
    /* TODO: write tests */
}
