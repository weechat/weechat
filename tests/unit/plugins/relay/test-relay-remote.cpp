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
 * along with WeeChat.  If not, see <http://www.gnu.org/licenses/>.
 */

/* Test relay remote functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-timer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-remote.h"

extern int relay_remote_parse_url (const char *url,
                                   int *tls, char **address, int *port);
extern int relay_config_remote_read_cb (const void *pointer, void *data,
                                        struct t_config_file *config_file,
                                        struct t_config_section *section,
                                        const char *option_name,
                                        const char *value);
extern void relay_config_use_temp_remotes (void);
}

#ifdef HAVE_CJSON
/*
 * Callback for a timer used as a fake connection in progress (never called).
 */

int
test_relay_remote_timer_cb (const void *pointer, void *data,
                            int remaining_calls)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

/*
 * Fake function hook_url of the plugin API: return a timer hook as a URL
 * transfer in progress (no transfer started).
 */

struct t_hook *
test_relay_remote_hook_url (struct t_weechat_plugin *plugin,
                            const char *url,
                            struct t_hashtable *options,
                            int timeout,
                            int (*callback)(const void *pointer,
                                            void *data,
                                            const char *url,
                                            struct t_hashtable *options,
                                            struct t_hashtable *output),
                            const void *callback_pointer,
                            void *callback_data)
{
    /* make C++ compiler happy */
    (void) plugin;
    (void) url;
    (void) options;
    (void) timeout;
    (void) callback;
    (void) callback_pointer;
    (void) callback_data;

    return hook_timer (NULL, 60000, 0, 1, &test_relay_remote_timer_cb,
                       NULL, NULL);
}
#endif /* HAVE_CJSON */

#define WEE_CHECK_PARSE_URL(__result, __result_tls, __result_address,   \
                            __result_port, __url)                       \
    tls = -1;                                                           \
    address = NULL;                                                     \
    port = -1;                                                          \
    relay_remote_parse_url (__url, &tls, &address, &port);              \
    LONGS_EQUAL(__result_tls, tls);                                     \
    STRCMP_EQUAL(__result_address, address);                            \
    LONGS_EQUAL(__result_port, port);                                   \
    free (address);

TEST_GROUP(RelayRemote)
{
};

/*
 * Test functions:
 *   relay_remote_search_option
 */

TEST(RelayRemote, SearchOption)
{
    LONGS_EQUAL(-1, relay_remote_search_option (NULL));
    LONGS_EQUAL(-1, relay_remote_search_option (""));
    LONGS_EQUAL(-1, relay_remote_search_option ("zzz"));

    LONGS_EQUAL(0, relay_remote_search_option ("url"));
}

/*
 * Test functions:
 *   relay_remote_valid
 */

TEST(RelayRemote, Valid)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_search
 */

TEST(RelayRemote, Search)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_search_by_number
 */

TEST(RelayRemote, SearchByNumber)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_name_valid
 */

TEST(RelayRemote, NameValid)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_parse_url
 */

TEST(RelayRemote, ParseUrl)
{
    int tls, port;
    char *address;

    LONGS_EQUAL(0, relay_remote_parse_url (NULL, NULL, NULL, NULL));
    LONGS_EQUAL(0, relay_remote_parse_url ("", NULL, NULL, NULL));
    LONGS_EQUAL(0, relay_remote_parse_url ("zzz", NULL, NULL, NULL));
    LONGS_EQUAL(0, relay_remote_parse_url ("http://[::1", NULL, NULL, NULL));
    LONGS_EQUAL(0, relay_remote_parse_url ("https://[::1", NULL, NULL, NULL));

    LONGS_EQUAL(1, relay_remote_parse_url ("http://example.com", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com/", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com?option=1", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com/?option=1", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com:9876", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com:9876/", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com:9876?option=1", NULL, NULL, NULL));
    LONGS_EQUAL(1, relay_remote_parse_url ("https://example.com:9876/?option=1", NULL, NULL, NULL));

    WEE_CHECK_PARSE_URL(1, 0, "", RELAY_REMOTE_DEFAULT_PORT, "http://");
    WEE_CHECK_PARSE_URL(1, 1, "", RELAY_REMOTE_DEFAULT_PORT, "https://");

    WEE_CHECK_PARSE_URL(1, 0, "localhost", RELAY_REMOTE_DEFAULT_PORT, "http://localhost");
    WEE_CHECK_PARSE_URL(1, 1, "localhost", RELAY_REMOTE_DEFAULT_PORT, "https://localhost");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", RELAY_REMOTE_DEFAULT_PORT, "https://example.com");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", RELAY_REMOTE_DEFAULT_PORT, "https://example.com/");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", RELAY_REMOTE_DEFAULT_PORT, "https://example.com?option=1");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", RELAY_REMOTE_DEFAULT_PORT, "https://example.com/?option=1");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", 9876, "https://example.com:9876");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", 9876, "https://example.com:9876/");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", 9876, "https://example.com:9876?option=1");
    WEE_CHECK_PARSE_URL(1, 1, "example.com", 9876, "https://example.com:9876/?option=1");

    WEE_CHECK_PARSE_URL(1, 0, "::1", RELAY_REMOTE_DEFAULT_PORT, "http://[::1]");
    WEE_CHECK_PARSE_URL(1, 1, "::1", RELAY_REMOTE_DEFAULT_PORT, "https://[::1]");
    WEE_CHECK_PARSE_URL(1, 1, "::1", RELAY_REMOTE_DEFAULT_PORT, "https://[::1]/");
    WEE_CHECK_PARSE_URL(1, 1, "::1", RELAY_REMOTE_DEFAULT_PORT, "https://[::1]?option=1");
    WEE_CHECK_PARSE_URL(1, 1, "::1", RELAY_REMOTE_DEFAULT_PORT, "https://[::1]/?option=1");
    WEE_CHECK_PARSE_URL(1, 1, "::1", 9876, "https://[::1]:9876");
    WEE_CHECK_PARSE_URL(1, 1, "::1", 9876, "https://[::1]:9876/");
    WEE_CHECK_PARSE_URL(1, 1, "::1", 9876, "https://[::1]:9876?option=1");
    WEE_CHECK_PARSE_URL(1, 1, "::1", 9876, "https://[::1]:9876/?option=1");
}

/*
 * Test functions:
 *   relay_remote_url_valid
 */

TEST(RelayRemote, UrlValid)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_send_signal
 */

TEST(RelayRemote, SendSignal)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_alloc
 */

TEST(RelayRemote, Alloc)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_find_pos
 */

TEST(RelayRemote, FindPos)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_add
 */

TEST(RelayRemote, Add)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_new_with_options
 */

TEST(RelayRemote, NewWithOptions)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_new
 */

TEST(RelayRemote, New)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_new_with_infolist
 */

TEST(RelayRemote, NewWithInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_set_status
 */

TEST(RelayRemote, SetStatus)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_connect
 */

TEST(RelayRemote, Connect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_rename
 */

TEST(RelayRemote, Rename)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_disconnect
 */

TEST(RelayRemote, Disconnect)
{
#ifdef HAVE_CJSON
    struct t_relay_remote *remote;
#endif /* HAVE_CJSON */

    LONGS_EQUAL(0, relay_remote_disconnect (NULL));

#ifdef HAVE_CJSON
    remote = relay_remote_new ("test", "https://example.com",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);
    config_file_option_set (remote->options[RELAY_REMOTE_OPTION_AUTORECONNECT_DELAY],
                            "0", 1);

    /* connection in progress (URL handshake): connection cancelled */
    remote->status = RELAY_STATUS_CONNECTING;
    remote->hook_url_handshake = hook_timer (NULL, 60000, 0, 1,
                                             &test_relay_remote_timer_cb,
                                             NULL, NULL);
    CHECK(remote->hook_url_handshake);
    LONGS_EQUAL(1, relay_remote_disconnect (remote));
    POINTERS_EQUAL(NULL, remote->hook_url_handshake);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, remote->status);

    /* connection in progress (connection to remote): connection cancelled */
    remote->status = RELAY_STATUS_CONNECTING;
    remote->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_relay_remote_timer_cb,
                                       NULL, NULL);
    CHECK(remote->hook_connect);
    LONGS_EQUAL(1, relay_remote_disconnect (remote));
    POINTERS_EQUAL(NULL, remote->hook_connect);
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED, remote->status);

    relay_remote_free (remote);
#endif /* HAVE_CJSON */
}

/*
 * Test functions:
 *   relay_remote_reconnect_schedule
 */

TEST(RelayRemote, ReconnectSchedule)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_reconnect
 */

TEST(RelayRemote, Reconnect)
{
#ifdef HAVE_CJSON
    struct t_relay_remote *remote;
    struct t_hook *(*old_hook_url) (struct t_weechat_plugin *plugin,
                                    const char *url,
                                    struct t_hashtable *options,
                                    int timeout,
                                    int (*callback)(const void *pointer,
                                                    void *data,
                                                    const char *url,
                                                    struct t_hashtable *options,
                                                    struct t_hashtable *output),
                                    const void *callback_pointer,
                                    void *callback_data);
#endif /* HAVE_CJSON */

    LONGS_EQUAL(0, relay_remote_reconnect (NULL));

#ifdef HAVE_CJSON
    remote = relay_remote_new ("test", "https://example.com",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);
    config_file_option_set (remote->options[RELAY_REMOTE_OPTION_AUTORECONNECT_DELAY],
                            "10", 1);

    /*
     * connection in progress: cancelled, new connection started, and no
     * reconnection scheduled (and no message about it)
     */
    remote->status = RELAY_STATUS_CONNECTING;
    remote->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_relay_remote_timer_cb,
                                       NULL, NULL);
    CHECK(remote->hook_connect);
    old_hook_url = weechat_relay_plugin->hook_url;
    weechat_relay_plugin->hook_url = &test_relay_remote_hook_url;
    record_start ();
    LONGS_EQUAL(1, relay_remote_reconnect (remote));
    record_stop ();
    weechat_relay_plugin->hook_url = old_hook_url;
    POINTERS_EQUAL(NULL, remote->hook_connect);
    CHECK(remote->hook_url_handshake);
    LONGS_EQUAL(RELAY_STATUS_CONNECTING, remote->status);
    LONGS_EQUAL(0, remote->reconnect_start);
    LONGS_EQUAL(0, remote->reconnect_delay);
    RECORD_CHECK_MSG("core.weechat", "", "remote[test]: disconnected", NULL);
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "reconnecting to remote"));

    relay_remote_free (remote);
#endif /* HAVE_CJSON */
}

/*
 * Test functions:
 *   relay_remote_timer
 */

TEST(RelayRemote, Timer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_disconnect_all
 */

TEST(RelayRemote, DisconnectAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_free
 */

TEST(RelayRemote, Free)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_free_all
 */

TEST(RelayRemote, FreeAll)
{
    struct t_relay_remote *remote;
#ifdef HAVE_CJSON
    char buffer[16];
    int sv[2];
#endif /* HAVE_CJSON */

    relay_remote_free_all ();

    CHECK(relay_remote_new ("test1", "https://example.com",
                            NULL, NULL, NULL, NULL, NULL, NULL));
    remote = relay_remote_new ("test2", "https://example.com",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(remote);

#ifdef HAVE_CJSON
    /* remote connected: connection closed when the remote is freed */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sv));
    remote->sock = sv[0];
#endif /* HAVE_CJSON */

    relay_remote_free_all ();
    POINTERS_EQUAL(NULL, relay_remotes);
    POINTERS_EQUAL(NULL, last_relay_remote);
    LONGS_EQUAL(0, relay_remotes_count);

#ifdef HAVE_CJSON
    /* the other end of the socket sees the connection closed */
    LONGS_EQUAL(0, recv (sv[1], buffer, sizeof (buffer), MSG_DONTWAIT));
    close (sv[1]);
#endif /* HAVE_CJSON */
}

/*
 * Test functions:
 *   relay_remote_add_to_infolist
 */

TEST(RelayRemote, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_remote_print_log
 */

TEST(RelayRemote, PrintLog)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_config_remote_read_cb (in relay-config.c)
 *   relay_config_use_temp_remotes (in relay-config.c)
 */

TEST(RelayRemote, ConfigReadInvalidUrl)
{
    struct t_relay_remote *ptr_remote;

    POINTERS_EQUAL(NULL, relay_remotes_temp);

    /* remote with invalid URL: error, remote is not created */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                relay_config_remote_read_cb (NULL, NULL, relay_config_file,
                                             NULL, "test.url", "invalid"));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                relay_config_remote_read_cb (NULL, NULL, relay_config_file,
                                             NULL, "test.password", "secret"));
    CHECK(relay_remotes_temp);
    record_start ();
    relay_config_use_temp_remotes ();
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "relay: invalid remote relay URL: \"invalid\"",
                     NULL);
    POINTERS_EQUAL(NULL, relay_remotes_temp);
    POINTERS_EQUAL(NULL, relay_remote_search ("test"));

    /* options of the remote have been removed */
    POINTERS_EQUAL(NULL, config_file_search_option (relay_config_file, NULL,
                                                    "test.url"));
    POINTERS_EQUAL(NULL, config_file_search_option (relay_config_file, NULL,
                                                    "test.password"));

    /* the remote can be added */
    ptr_remote = relay_remote_new ("test", "https://localhost:9000", "off",
                                   "10", "", "on", "", "");
    CHECK(ptr_remote);
    relay_remote_free (ptr_remote);
}
