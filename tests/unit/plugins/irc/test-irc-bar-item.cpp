/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC bar item functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-util.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc.h"
#include "src/plugins/irc/irc-bar-item.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-nick.h"
#include "src/plugins/irc/irc-server.h"

extern char *irc_bar_item_buffer_plugin (const void *pointer, void *data,
                                         struct t_gui_bar_item *item,
                                         struct t_gui_window *window,
                                         struct t_gui_buffer *buffer,
                                         struct t_hashtable *extra_info);
extern char *irc_bar_item_buffer_name (const void *pointer, void *data,
                                       struct t_gui_bar_item *item,
                                       struct t_gui_window *window,
                                       struct t_gui_buffer *buffer,
                                       struct t_hashtable *extra_info);
extern char *irc_bar_item_buffer_short_name (const void *pointer, void *data,
                                             struct t_gui_bar_item *item,
                                             struct t_gui_window *window,
                                             struct t_gui_buffer *buffer,
                                             struct t_hashtable *extra_info);
extern char *irc_bar_item_channel (const void *pointer, void *data,
                                   struct t_gui_bar_item *item,
                                   struct t_gui_window *window,
                                   struct t_gui_buffer *buffer,
                                   struct t_hashtable *extra_info);
extern char *irc_bar_item_nick (const void *pointer, void *data,
                                struct t_gui_bar_item *item,
                                struct t_gui_window *window,
                                struct t_gui_buffer *buffer,
                                struct t_hashtable *extra_info);
extern char *irc_bar_item_host (const void *pointer, void *data,
                                struct t_gui_bar_item *item,
                                struct t_gui_window *window,
                                struct t_gui_buffer *buffer,
                                struct t_hashtable *extra_info);
extern char *irc_bar_item_nick_host (const void *pointer, void *data,
                                     struct t_gui_bar_item *item,
                                     struct t_gui_window *window,
                                     struct t_gui_buffer *buffer,
                                     struct t_hashtable *extra_info);
extern char *irc_bar_item_lag (const void *pointer, void *data,
                               struct t_gui_bar_item *item,
                               struct t_gui_window *window,
                               struct t_gui_buffer *buffer,
                               struct t_hashtable *extra_info);
extern char *irc_bar_item_tls_version (const void *pointer, void *data,
                                       struct t_gui_bar_item *item,
                                       struct t_gui_window *window,
                                       struct t_gui_buffer *buffer,
                                       struct t_hashtable *extra_info);
extern char *irc_bar_item_nick_modes (const void *pointer, void *data,
                                      struct t_gui_bar_item *item,
                                      struct t_gui_window *window,
                                      struct t_gui_buffer *buffer,
                                      struct t_hashtable *extra_info);
extern char *irc_bar_item_nick_prefix (const void *pointer, void *data,
                                       struct t_gui_bar_item *item,
                                       struct t_gui_window *window,
                                       struct t_gui_buffer *buffer,
                                       struct t_hashtable *extra_info);
extern struct t_hashtable *irc_bar_item_focus_buffer_nicklist (const void *pointer,
                                                              void *data,
                                                              struct t_hashtable *info);
extern struct t_hashtable *irc_bar_item_focus_buflist (const void *pointer,
                                                       void *data,
                                                       struct t_hashtable *info);
extern char *irc_bar_item_tls_group (const void *pointer, void *data,
                                     struct t_gui_bar_item *item,
                                     struct t_gui_window *window,
                                     struct t_gui_buffer *buffer,
                                     struct t_hashtable *extra_info);
extern char *irc_bar_item_tls_cipher (const void *pointer, void *data,
                                      struct t_gui_bar_item *item,
                                      struct t_gui_window *window,
                                      struct t_gui_buffer *buffer,
                                      struct t_hashtable *extra_info);
}

struct t_test_irc_tls;
extern struct t_test_irc_tls *test_irc_server_tls_connect (struct t_irc_server *server,
                                                           const char *priority);
extern void test_irc_server_tls_disconnect (struct t_irc_server *server,
                                            struct t_test_irc_tls *tls);

#define IRC_FAKE_SERVER "fake_bar"

/* Call a bar item callback with a buffer, return content without colors. */
#define ITEM(__function, __buffer)                                      \
    test_irc_bar_item_no_color (                                        \
        __function (NULL, NULL, NULL, NULL, __buffer, NULL))

/*
 * Remove colors from a bar item content (the content is freed).
 *
 * Note: result must be freed after use.
 */

char *
test_irc_bar_item_no_color (char *content)
{
    char *result;

    if (!content)
        return NULL;

    result = gui_color_decode (content, NULL);
    free (content);

    return result;
}

TEST_GROUP(IrcBarItem)
{
};

/*
 * Test functions:
 *   irc_bar_item_focus_buflist
 */

TEST(IrcBarItem, FocusBuflist)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;
    struct t_gui_buffer *buffer_chan;
    struct t_hashtable *info;
    char str_pointer[128];

    info = hashtable_new (32,
                          WEECHAT_HASHTABLE_STRING,
                          WEECHAT_HASHTABLE_STRING,
                          NULL, NULL);
    CHECK(info);

    /* No buffer pointer */
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buflist (NULL, NULL, info));

    /* Empty buffer pointer */
    hashtable_set (info, "pointer", "");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buflist (NULL, NULL, info));

    /* Invalid buffer pointer */
    hashtable_set (info, "pointer", "invalid");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buflist (NULL, NULL, info));

    /* NULL buffer pointer */
    hashtable_set (info, "pointer", "0x0");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buflist (NULL, NULL, info));

    /* Buffer not found */
    hashtable_set (info, "pointer", "0x1");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buflist (NULL, NULL, info));

    /* Core buffer */
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)gui_buffer_search_main ());
    hashtable_set (info, "pointer", str_pointer);
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buflist (NULL, NULL, info));
    POINTERS_EQUAL(NULL, hashtable_get (info, "irc_server"));
    POINTERS_EQUAL(NULL, hashtable_get (info, "irc_channel"));

    run_cmd_quiet ("/mute /server add test_bar_item fake:127.0.0.1");
    run_cmd_quiet ("/connect test_bar_item");

    server = irc_server_search ("test_bar_item");
    CHECK(server);
    CHECK(server->buffer);

    /* Server buffer */
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)server->buffer);
    hashtable_set (info, "pointer", str_pointer);
    POINTERS_EQUAL(info, irc_bar_item_focus_buflist (NULL, NULL, info));
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)server);
    STRCMP_EQUAL(str_pointer, (const char *)hashtable_get (info, "irc_server"));
    POINTERS_EQUAL(NULL, hashtable_get (info, "irc_channel"));

    /* Channel buffer */
    hashtable_remove_all (info);
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_CHANNEL, "#test",
                               0, 0);
    CHECK(channel);
    buffer_chan = channel->buffer;
    CHECK(buffer_chan);
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)buffer_chan);
    hashtable_set (info, "pointer", str_pointer);
    POINTERS_EQUAL(info, irc_bar_item_focus_buflist (NULL, NULL, info));
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)server);
    STRCMP_EQUAL(str_pointer, (const char *)hashtable_get (info, "irc_server"));
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)channel);
    STRCMP_EQUAL(str_pointer, (const char *)hashtable_get (info, "irc_channel"));

    gui_buffer_close (buffer_chan);

    run_cmd_quiet ("/mute /disconnect test_bar_item");
    run_cmd_quiet ("/mute /server del test_bar_item");

    hashtable_free (info);
}

/*
 * Test functions:
 *   irc_bar_item_hook_focus_buflist
 */

TEST(IrcBarItem, HookFocusBuflist)
{
    struct t_hook *ptr_hook;
    char *info;
    int count, count_hooks;

    info = hook_info_get (NULL, "buflist_bar_items_count", NULL);
    if (!info)
        return;
    CHECK(util_parse_int (info, 10, &count));
    CHECK(count > 0);
    free (info);

    /* Check that irc hooked focus on all buflist bar items. */
    count_hooks = 0;
    for (ptr_hook = weechat_hooks[HOOK_TYPE_FOCUS]; ptr_hook;
         ptr_hook = ptr_hook->next_hook)
    {
        if (!ptr_hook->deleted
            && (ptr_hook->plugin == weechat_irc_plugin)
            && (strncmp (HOOK_FOCUS(ptr_hook, area), "buflist", 7) == 0))
        {
            count_hooks++;
        }
    }
    LONGS_EQUAL(count, count_hooks);
}

/*
 * Test functions:
 *   irc_bar_item_tls_version
 *   irc_bar_item_tls_group
 *   irc_bar_item_tls_cipher
 */

TEST(IrcBarItem, TlsVersionGroupCipher)
{
    struct t_irc_server *server;
    struct t_test_irc_tls *tls;
    char expected[128], *str;

    /* No buffer. */
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_tls_version, NULL));
    POINTERS_EQUAL(NULL,
                   irc_bar_item_tls_group (NULL, NULL, NULL, NULL, NULL, NULL));
    POINTERS_EQUAL(NULL,
                   irc_bar_item_tls_cipher (NULL, NULL, NULL, NULL, NULL, NULL));

    /* Core buffer (not IRC). */
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_tls_version, gui_buffers));
    POINTERS_EQUAL(NULL,
                   irc_bar_item_tls_group (NULL, NULL, NULL, NULL,
                                           gui_buffers, NULL));
    POINTERS_EQUAL(NULL,
                   irc_bar_item_tls_cipher (NULL, NULL, NULL, NULL,
                                            gui_buffers, NULL));

    run_cmd_quiet ("/mute /server add test_tls_item fake:127.0.0.1");
    run_cmd_quiet ("/connect test_tls_item");
    server = irc_server_search ("test_tls_item");
    CHECK(server);
    CHECK(server->buffer);

    /* Server not connected. */
    server->is_connected = 0;
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_tls_version, server->buffer));

    /* Server connected without TLS. */
    server->is_connected = 1;
    server->tls_connected = 0;
    WEE_TEST_STR("cleartext", ITEM(irc_bar_item_tls_version, server->buffer));
    POINTERS_EQUAL(NULL,
                   irc_bar_item_tls_group (NULL, NULL, NULL, NULL,
                                           server->buffer, NULL));
    POINTERS_EQUAL(NULL,
                   irc_bar_item_tls_cipher (NULL, NULL, NULL, NULL,
                                            server->buffer, NULL));

    /* Server connected with TLS 1.3, group SECP256R1 (not post-quantum). */
    tls = test_irc_server_tls_connect (
        server,
        "NORMAL:-VERS-ALL:+VERS-TLS1.3:-KX-ALL:+ECDHE-PSK:"
        "-CIPHER-ALL:+AES-128-GCM:-GROUP-ALL:+GROUP-SECP256R1");
    CHECK(tls);
    WEE_TEST_STR("TLS1.3", ITEM(irc_bar_item_tls_version, server->buffer));
    snprintf (expected, sizeof (expected), "%sSECP256R1",
              gui_color_get_custom ("yellow"));
    WEE_TEST_STR(expected,
                 irc_bar_item_tls_group (NULL, NULL, NULL, NULL,
                                         server->buffer, NULL));
    WEE_TEST_STR("AES-128-GCM",
                 irc_bar_item_tls_cipher (NULL, NULL, NULL, NULL,
                                          server->buffer, NULL));
    test_irc_server_tls_disconnect (server, tls);

    /* Server connected with TLS 1.2, no group (no forward secrecy). */
    tls = test_irc_server_tls_connect (
        server,
        "NORMAL:-VERS-ALL:+VERS-TLS1.2:-KX-ALL:+PSK:"
        "-CIPHER-ALL:+AES-256-GCM");
    CHECK(tls);
    WEE_TEST_STR("TLS1.2", ITEM(irc_bar_item_tls_version, server->buffer));
    snprintf (expected, sizeof (expected), "%sPSK",
              gui_color_get_custom ("red"));
    WEE_TEST_STR(expected,
                 irc_bar_item_tls_group (NULL, NULL, NULL, NULL,
                                         server->buffer, NULL));
    WEE_TEST_STR("AES-256-GCM",
                 irc_bar_item_tls_cipher (NULL, NULL, NULL, NULL,
                                          server->buffer, NULL));
    test_irc_server_tls_disconnect (server, tls);

    /* TLS connected without session. */
    server->is_connected = 1;
    server->tls_connected = 1;
    WEE_TEST_STR("?", ITEM(irc_bar_item_tls_version, server->buffer));
    server->tls_connected = 0;

    run_cmd_quiet ("/mute /disconnect test_tls_item");
    run_cmd_quiet ("/mute /server del test_tls_item");
}

TEST_GROUP(IrcBarItemWithServer)
{
    struct t_irc_server *server = NULL;
    struct t_irc_channel *channel = NULL;
    struct t_irc_channel *pv = NULL;

    void server_recv (const char *message)
    {
        char str_command[4096];

        snprintf (str_command, sizeof (str_command),
                  "/command -buffer irc.server." IRC_FAKE_SERVER " irc "
                  "/server fakerecv \"%s\"",
                  message);
        run_cmd_quiet (str_command);
    }

    void setup ()
    {
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=alice");
        run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);
        server = irc_server_search (IRC_FAKE_SERVER);
        CHECK(server);
        server_recv (":server 001 alice :Welcome");
        server_recv (":server 005 alice PREFIX=(ov)@+ CHANTYPES=# "
                     ":are supported");
        server_recv (":alice!user_a@host_a JOIN #test");
        server_recv (":server 353 alice = #test :@alice +carol");
        server_recv (":server 366 alice #test :End of /NAMES list");
        server_recv (":bob!user_b@host_b JOIN #test");
        server_recv (":bob!user_b@host_b PRIVMSG alice :hello");
        channel = irc_channel_search (server, "#test");
        CHECK(channel);
        pv = irc_channel_search (server, "bob");
        CHECK(pv);
    }

    void teardown ()
    {
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        server = NULL;
        channel = NULL;
        pv = NULL;
    }
};

/*
 * Test functions:
 *   irc_bar_item_buffer_plugin
 */

TEST(IrcBarItemWithServer, BufferPlugin)
{
    char *str;

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_buffer_plugin, NULL));

    WEE_TEST_STR("core", ITEM(irc_bar_item_buffer_plugin, gui_buffers));
    WEE_TEST_STR("irc/" IRC_FAKE_SERVER,
                 ITEM(irc_bar_item_buffer_plugin, server->buffer));
    WEE_TEST_STR("irc/" IRC_FAKE_SERVER,
                 ITEM(irc_bar_item_buffer_plugin, channel->buffer));
    WEE_TEST_STR("irc/" IRC_FAKE_SERVER,
                 ITEM(irc_bar_item_buffer_plugin, pv->buffer));

    /* Server displayed in bar item "buffer_name". */
    config_file_option_set (irc_config_look_item_display_server,
                            "buffer_name", 1);
    WEE_TEST_STR("irc", ITEM(irc_bar_item_buffer_plugin, server->buffer));
    WEE_TEST_STR("irc", ITEM(irc_bar_item_buffer_plugin, channel->buffer));
    config_file_option_reset (irc_config_look_item_display_server, 1);
}

/*
 * Test functions:
 *   irc_bar_item_buffer_name_content
 *   irc_bar_item_buffer_name
 *   irc_bar_item_buffer_short_name
 */

TEST(IrcBarItemWithServer, BufferName)
{
    struct t_gui_buffer *ptr_buffer;
    char *str;

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_buffer_name, NULL));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_buffer_short_name, NULL));

    /* Core buffer. */
    WEE_TEST_STR("weechat", ITEM(irc_bar_item_buffer_name, gui_buffers));
    WEE_TEST_STR("weechat", ITEM(irc_bar_item_buffer_short_name, gui_buffers));

    /* Server buffer. */
    WEE_TEST_STR("server[" IRC_FAKE_SERVER "]",
                 ITEM(irc_bar_item_buffer_name, server->buffer));
    WEE_TEST_STR("server[" IRC_FAKE_SERVER "]",
                 ITEM(irc_bar_item_buffer_short_name, server->buffer));

    /* Channel and private buffers. */
    WEE_TEST_STR("#test", ITEM(irc_bar_item_buffer_name, channel->buffer));
    WEE_TEST_STR("bob", ITEM(irc_bar_item_buffer_name, pv->buffer));
    gui_buffer_set (channel->buffer, "short_name", "short");
    WEE_TEST_STR("#test", ITEM(irc_bar_item_buffer_name, channel->buffer));
    WEE_TEST_STR("short",
                 ITEM(irc_bar_item_buffer_short_name, channel->buffer));

    /* Server displayed in bar item "buffer_name". */
    config_file_option_set (irc_config_look_item_display_server,
                            "buffer_name", 1);
    WEE_TEST_STR(IRC_FAKE_SERVER "/#test",
                 ITEM(irc_bar_item_buffer_name, channel->buffer));
    WEE_TEST_STR(IRC_FAKE_SERVER "/short",
                 ITEM(irc_bar_item_buffer_short_name, channel->buffer));
    config_file_option_reset (irc_config_look_item_display_server, 1);

    /* Parted channel. */
    server_recv (":alice!user_a@host_a PART #test");
    WEE_TEST_STR("(#test)", ITEM(irc_bar_item_buffer_name, channel->buffer));

    /* Non-IRC buffer with a channel. */
    ptr_buffer = gui_buffer_new (NULL, "test_item", NULL, NULL, NULL,
                                 NULL, NULL, NULL);
    CHECK(ptr_buffer);
    WEE_TEST_STR("test_item", ITEM(irc_bar_item_buffer_name, ptr_buffer));
    gui_buffer_set (ptr_buffer, "localvar_set_type", "channel");
    gui_buffer_set (ptr_buffer, "localvar_set_channel", "#chan");
    WEE_TEST_STR("(#chan)", ITEM(irc_bar_item_buffer_name, ptr_buffer));
    gui_buffer_close (ptr_buffer);
}

/*
 * Test functions:
 *   irc_bar_item_channel
 */

TEST(IrcBarItemWithServer, Channel)
{
    char *str;

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_channel, NULL));

    WEE_TEST_STR("weechat", ITEM(irc_bar_item_channel, gui_buffers));
    WEE_TEST_STR("server[" IRC_FAKE_SERVER "]",
                 ITEM(irc_bar_item_channel, server->buffer));
    WEE_TEST_STR("#test", ITEM(irc_bar_item_channel, channel->buffer));
    WEE_TEST_STR("bob", ITEM(irc_bar_item_channel, pv->buffer));

    /* Server displayed in bar item "buffer_name". */
    config_file_option_set (irc_config_look_item_display_server,
                            "buffer_name", 1);
    WEE_TEST_STR(IRC_FAKE_SERVER "/#test",
                 ITEM(irc_bar_item_channel, channel->buffer));
    config_file_option_reset (irc_config_look_item_display_server, 1);

    /* Parted channel. */
    server_recv (":alice!user_a@host_a PART #test");
    WEE_TEST_STR("(#test)", ITEM(irc_bar_item_channel, channel->buffer));
}

/*
 * Test functions:
 *   irc_bar_item_nick
 *   irc_bar_item_host
 *   irc_bar_item_nick_host
 */

TEST(IrcBarItemWithServer, NickHost)
{
    char *str;

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick, NULL));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_host, NULL));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_host, NULL));

    /* Core buffer. */
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick, gui_buffers));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_host, gui_buffers));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_host, gui_buffers));

    /* Nick with host. */
    WEE_TEST_STR("alice", ITEM(irc_bar_item_nick, server->buffer));
    WEE_TEST_STR("alice", ITEM(irc_bar_item_nick, channel->buffer));
    WEE_TEST_STR("user_a@host_a", ITEM(irc_bar_item_host, server->buffer));
    WEE_TEST_STR("user_a@host_a", ITEM(irc_bar_item_host, pv->buffer));
    WEE_TEST_STR("alice!user_a@host_a",
                 ITEM(irc_bar_item_nick_host, channel->buffer));

    /* Nick without host. */
    irc_server_set_host (server, NULL);
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_host, server->buffer));
    WEE_TEST_STR("alice", ITEM(irc_bar_item_nick_host, server->buffer));

    /* No nick. */
    irc_server_set_nick (server, NULL);
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick, server->buffer));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_host, server->buffer));
    irc_server_set_nick (server, "alice");
}

/*
 * Test functions:
 *   irc_bar_item_lag
 */

TEST(IrcBarItemWithServer, Lag)
{
    char *str;

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_lag, NULL));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_lag, gui_buffers));

    /* Lag lower than option irc.network.lag_min_show (500 ms). */
    server->lag = 499;
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_lag, server->buffer));

    /* Lag check finished. */
    server->lag = 500;
    server->lag_check_time.tv_sec = 0;
    WEE_TEST_STR("Lag: 0.500", ITEM(irc_bar_item_lag, server->buffer));
    server->lag = 12345;
    WEE_TEST_STR("Lag: 12.345", ITEM(irc_bar_item_lag, channel->buffer));

    /* Lag check in progress: seconds only if lag is at least one second. */
    server->lag_check_time.tv_sec = 1;
    server->lag = 999;
    WEE_TEST_STR("Lag: 0.999", ITEM(irc_bar_item_lag, server->buffer));
    server->lag = 12600;
    WEE_TEST_STR("Lag: 13", ITEM(irc_bar_item_lag, pv->buffer));

    server->lag = 0;
    server->lag_check_time.tv_sec = 0;
}

/*
 * Test functions:
 *   irc_bar_item_nick_modes
 */

TEST(IrcBarItemWithServer, NickModes)
{
    char *str;

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_modes, NULL));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_modes, gui_buffers));

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_modes, server->buffer));

    server_recv (":alice MODE alice :+iw");
    WEE_TEST_STR("iw", ITEM(irc_bar_item_nick_modes, server->buffer));
    WEE_TEST_STR("iw", ITEM(irc_bar_item_nick_modes, channel->buffer));

    server_recv (":alice MODE alice :-iw");
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_modes, server->buffer));
}

/*
 * Test functions:
 *   irc_bar_item_nick_prefix
 */

TEST(IrcBarItemWithServer, NickPrefix)
{
    char *str;

    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_prefix, NULL));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_prefix, gui_buffers));

    /* Not a channel. */
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_prefix, server->buffer));
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_prefix, pv->buffer));

    /* Op, voice. */
    WEE_TEST_STR("@", ITEM(irc_bar_item_nick_prefix, channel->buffer));
    server_recv (":bob!user_b@host_b MODE #test -o+v alice alice");
    WEE_TEST_STR("+", ITEM(irc_bar_item_nick_prefix, channel->buffer));

    /* No mode: displayed only if option irc.look.nick_mode_empty is on. */
    server_recv (":bob!user_b@host_b MODE #test -v alice");
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_prefix, channel->buffer));
    config_file_option_set (irc_config_look_nick_mode_empty, "on", 1);
    WEE_TEST_STR(" ", ITEM(irc_bar_item_nick_prefix, channel->buffer));
    config_file_option_reset (irc_config_look_nick_mode_empty, 1);

    /* Parted channel. */
    server_recv (":alice!user_a@host_a PART #test");
    POINTERS_EQUAL(NULL, ITEM(irc_bar_item_nick_prefix, channel->buffer));
}

/*
 * Test functions:
 *   irc_bar_item_focus_buffer_nicklist
 */

TEST(IrcBarItemWithServer, FocusBufferNicklist)
{
    struct t_hashtable *info;
    struct t_irc_nick *ptr_nick;
    char str_pointer[128];

    info = hashtable_new (32,
                          WEECHAT_HASHTABLE_STRING,
                          WEECHAT_HASHTABLE_STRING,
                          NULL, NULL);
    CHECK(info);

    /* No buffer pointer, empty or invalid pointer. */
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));
    hashtable_set (info, "_buffer", "");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));
    hashtable_set (info, "_buffer", "invalid");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));

    /* Not a channel. */
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)server->buffer);
    hashtable_set (info, "_buffer", str_pointer);
    hashtable_set (info, "nick", "bob");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));

    /* Channel buffer, without nick or with a nick not found. */
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)channel->buffer);
    hashtable_set (info, "_buffer", str_pointer);
    hashtable_remove (info, "nick");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));
    hashtable_set (info, "nick", "xxx");
    POINTERS_EQUAL(NULL, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));
    POINTERS_EQUAL(NULL, hashtable_get (info, "irc_nick"));

    /* Nick with host. */
    hashtable_set (info, "nick", "bob");
    POINTERS_EQUAL(info, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));
    ptr_nick = irc_nick_search (server, channel, "bob");
    CHECK(ptr_nick);
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)ptr_nick);
    STRCMP_EQUAL(str_pointer, (const char *)hashtable_get (info, "irc_nick"));
    STRCMP_EQUAL("user_b@host_b",
                 (const char *)hashtable_get (info, "irc_host"));

    /* Nick without host. */
    hashtable_remove (info, "irc_nick");
    hashtable_remove (info, "irc_host");
    hashtable_set (info, "nick", "carol");
    POINTERS_EQUAL(info, irc_bar_item_focus_buffer_nicklist (NULL, NULL, info));
    ptr_nick = irc_nick_search (server, channel, "carol");
    CHECK(ptr_nick);
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)ptr_nick);
    STRCMP_EQUAL(str_pointer, (const char *)hashtable_get (info, "irc_nick"));
    POINTERS_EQUAL(NULL, hashtable_get (info, "irc_host"));

    hashtable_free (info);
}
