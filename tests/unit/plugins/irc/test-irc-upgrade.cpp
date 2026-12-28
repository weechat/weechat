/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC upgrade functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <gnutls/gnutls.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-list.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-timer.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-modelist.h"
#include "src/plugins/irc/irc-nick.h"
#include "src/plugins/irc/irc-notify.h"
#include "src/plugins/irc/irc-raw.h"
#include "src/plugins/irc/irc-redirect.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/irc/irc-upgrade.h"
#include "src/plugins/logger/logger-config.h"

extern struct t_irc_server *irc_upgrade_current_server;
extern struct t_irc_channel *irc_upgrade_current_channel;
extern struct t_irc_modelist *irc_upgrade_current_modelist;
extern struct t_irc_redirect_pattern *irc_redirect_pattern_search (const char *name);
extern void irc_redirect_pattern_free (struct t_irc_redirect_pattern *redirect_pattern);
extern void irc_raw_message_free_all (void);
extern int irc_upgrade_read_cb (const void *pointer, void *data,
                                struct t_upgrade_file *upgrade_file,
                                int object_id,
                                struct t_infolist *infolist);
extern int irc_signal_upgrade_cb (const void *pointer, void *data,
                                  const char *signal, const char *type_data,
                                  void *signal_data);
}

#define IRC_FAKE_SERVER "fake_upgrade"
#define SRV_BUFFER "irc.server." IRC_FAKE_SERVER
#define SERVER_ADD_COMMAND                                              \
    "/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "             \
    "-nicks=alice -anti_flood=0 -notify=dave"

#define RECV(__irc_msg)                                                 \
    server_recv (__irc_msg);

/* Pre-shared key used for TLS connections on a socketpair. */
#define IRC_TEST_UPGRADE_TLS_PSK "0123456789abcdef0123456789abcdef"
#define IRC_TEST_UPGRADE_TLS_PSK_SIZE 32

/*
 * Callback for timers created in tests (never called).
 */

int
test_irc_upgrade_timer_cb (const void *pointer, void *data,
                           int remaining_calls)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

/*
 * Give the pre-shared key of a user to the TLS test server (callback for
 * GnuTLS).
 */

int
test_irc_upgrade_tls_psk_cb (gnutls_session_t session, const char *username,
                             gnutls_datum_t *key)
{
    (void) session;
    (void) username;

    key->data = (unsigned char *)gnutls_malloc (IRC_TEST_UPGRADE_TLS_PSK_SIZE);
    if (!key->data)
        return -1;
    memcpy (key->data, IRC_TEST_UPGRADE_TLS_PSK, IRC_TEST_UPGRADE_TLS_PSK_SIZE);
    key->size = IRC_TEST_UPGRADE_TLS_PSK_SIZE;

    return 0;
}

TEST_GROUP(IrcUpgrade)
{
    struct t_irc_server *server = NULL;
    char *upgrade_filename = NULL;
    int sock_pair[2] = { -1, -1 };
    int tls_sock[2] = { -1, -1 };
    gnutls_session_t tls_client = NULL;
    gnutls_session_t tls_server = NULL;
    gnutls_psk_client_credentials_t tls_client_cred = NULL;
    gnutls_psk_server_credentials_t tls_server_cred = NULL;

    void server_recv (const char *command)
    {
        char str_command[8192];

        snprintf (str_command, sizeof (str_command),
                  "/command -buffer " SRV_BUFFER " irc "
                  "/server fakerecv \"%s\"",
                  command);
        run_cmd_quiet (str_command);
    }

    void setup ()
    {
        config_file_option_set (logger_config_look_backlog, "0", 1);
        run_cmd_quiet (SERVER_ADD_COMMAND);
        server = irc_server_search (IRC_FAKE_SERVER);
        CHECK(server);
        /* Server buffer (needed to close channel buffers with the server). */
        CHECK(irc_server_create_buffer (server));
        upgrade_filename = string_eval_path_home (
            "${weechat_data_dir}/" IRC_UPGRADE_FILENAME ".upgrade",
            NULL, NULL, NULL);
        unlink (upgrade_filename);
        irc_upgrade_current_server = NULL;
        irc_upgrade_current_channel = NULL;
        irc_upgrade_current_modelist = NULL;
    }

    void teardown ()
    {
        struct t_irc_redirect_pattern *ptr_pattern;

        tls_free ();
        sock_pair_free ();
        delete_server ();
        ptr_pattern = irc_redirect_pattern_search ("test_upgrade");
        if (ptr_pattern)
            irc_redirect_pattern_free (ptr_pattern);
        irc_upgrade_current_server = NULL;
        irc_upgrade_current_channel = NULL;
        irc_upgrade_current_modelist = NULL;
        unlink (upgrade_filename);
        free (upgrade_filename);
        config_file_option_reset (logger_config_look_backlog, 1);
    }

    /*
     * Create a TLS connection on a socketpair (authenticated with a
     * pre-shared key) and perform the handshake: tls_sock[0] and tls_client
     * are the socket and the session of the client.
     *
     * Return 1 if OK, 0 if error.
     */
    int tls_new ()
    {
        gnutls_datum_t key;
        const char *priority;
        int i, rc, client_done, server_done;

        priority = "NORMAL:-VERS-ALL:+VERS-TLS1.2:-KX-ALL:+PSK:"
            "-CIPHER-ALL:+AES-256-GCM";
        key.data = (unsigned char *)IRC_TEST_UPGRADE_TLS_PSK;
        key.size = IRC_TEST_UPGRADE_TLS_PSK_SIZE;

        if ((socketpair (AF_UNIX, SOCK_STREAM, 0, tls_sock) != 0)
            || (fcntl (tls_sock[0], F_SETFL, O_NONBLOCK) != 0)
            || (fcntl (tls_sock[1], F_SETFL, O_NONBLOCK) != 0))
        {
            return 0;
        }
        if ((gnutls_psk_allocate_client_credentials (
                 &tls_client_cred) != GNUTLS_E_SUCCESS)
            || (gnutls_psk_set_client_credentials (
                    tls_client_cred, "weechat", &key,
                    GNUTLS_PSK_KEY_RAW) != GNUTLS_E_SUCCESS)
            || (gnutls_psk_allocate_server_credentials (
                    &tls_server_cred) != GNUTLS_E_SUCCESS))
        {
            return 0;
        }
        gnutls_psk_set_server_credentials_function (
            tls_server_cred, &test_irc_upgrade_tls_psk_cb);
        if ((gnutls_init (&tls_client,
                          GNUTLS_CLIENT | GNUTLS_NONBLOCK) != GNUTLS_E_SUCCESS)
            || (gnutls_init (&tls_server,
                             GNUTLS_SERVER | GNUTLS_NONBLOCK) != GNUTLS_E_SUCCESS)
            || (gnutls_priority_set_direct (tls_client, priority,
                                            NULL) != GNUTLS_E_SUCCESS)
            || (gnutls_priority_set_direct (tls_server, priority,
                                            NULL) != GNUTLS_E_SUCCESS)
            || (gnutls_credentials_set (tls_client, GNUTLS_CRD_PSK,
                                        tls_client_cred) != GNUTLS_E_SUCCESS)
            || (gnutls_credentials_set (tls_server, GNUTLS_CRD_PSK,
                                        tls_server_cred) != GNUTLS_E_SUCCESS))
        {
            return 0;
        }
        gnutls_transport_set_int (tls_client, tls_sock[0]);
        gnutls_transport_set_int (tls_server, tls_sock[1]);

        /* Handshake: a few round trips are enough, limit to 50 steps. */
        client_done = 0;
        server_done = 0;
        for (i = 0; (i < 50) && (!client_done || !server_done); i++)
        {
            if (!client_done)
            {
                rc = gnutls_handshake (tls_client);
                if (rc == GNUTLS_E_SUCCESS)
                    client_done = 1;
                else if (gnutls_error_is_fatal (rc))
                    return 0;
            }
            if (!server_done)
            {
                rc = gnutls_handshake (tls_server);
                if (rc == GNUTLS_E_SUCCESS)
                    server_done = 1;
                else if (gnutls_error_is_fatal (rc))
                    return 0;
            }
        }

        return (client_done && server_done) ? 1 : 0;
    }

    /*
     * Free the TLS connection created by tls_new (the client socket and
     * session are freed by the IRC server if it uses them).
     */
    void tls_free ()
    {
        if (server && tls_client && (server->gnutls_sess == tls_client))
        {
            server->gnutls_sess = NULL;
            server->tls_connected = 0;
            server->sock = -1;
        }
        if (tls_client)
            gnutls_deinit (tls_client);
        if (tls_server)
            gnutls_deinit (tls_server);
        if (tls_client_cred)
            gnutls_psk_free_client_credentials (tls_client_cred);
        if (tls_server_cred)
            gnutls_psk_free_server_credentials (tls_server_cred);
        if (tls_sock[0] >= 0)
            close (tls_sock[0]);
        if (tls_sock[1] >= 0)
            close (tls_sock[1]);
        tls_client = NULL;
        tls_server = NULL;
        tls_client_cred = NULL;
        tls_server_cred = NULL;
        tls_sock[0] = -1;
        tls_sock[1] = -1;
    }

    /*
     * Close the socketpair "sock_pair" (if the IRC server uses it, it is
     * removed from the server first).
     */
    void sock_pair_free ()
    {
        int i;

        if (server && (sock_pair[0] >= 0) && (server->sock == sock_pair[0]))
        {
            if (server->hook_fd)
            {
                unhook (server->hook_fd);
                server->hook_fd = NULL;
            }
            server->sock = -1;
        }
        for (i = 0; i < 2; i++)
        {
            if (sock_pair[i] >= 0)
            {
                close (sock_pair[i]);
                sock_pair[i] = -1;
            }
        }
    }

    /* Delete the fake server (and its buffers). */
    void delete_server ()
    {
        if (irc_server_search (IRC_FAKE_SERVER))
        {
            run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
            run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        }
        server = NULL;
    }

    /*
     * Simulate an upgrade: the server is deleted then created again from
     * configuration (not connected, without channels), with its buffer (on
     * upgrade, buffers are kept).
     */
    void recreate_server ()
    {
        delete_server ();
        run_cmd_quiet (SERVER_ADD_COMMAND);
        server = irc_server_search (IRC_FAKE_SERVER);
        CHECK(server);
        CHECK(irc_server_create_buffer (server));
        server->buffer = NULL;
        LONGS_EQUAL(0, server->is_connected);
        POINTERS_EQUAL(NULL, server->channels);
    }

    /* Connect to the fake server and join channel #test with some nicks. */
    void connect_and_join ()
    {
        run_cmd_quiet ("/connect " IRC_FAKE_SERVER);
        RECV(":server 001 alice :Welcome");
        RECV(":server 005 alice PREFIX=(ohv)@%+ CHANTYPES=#& "
             "CHANMODES=beI,k,l,imnst MONITOR=100 LINELEN=4096 USERLEN=10 "
             "HOSTLEN=64 UTF8MAPPING=rfc8265 UTF8ONLY CLIENTTAGDENY=*,-a "
             ":are supported");
        RECV(":alice!user@host JOIN #test");
        RECV(":server 332 alice #test :the topic");
        RECV(":server 353 alice = #test :@alice +bob carol");
        RECV(":server 366 alice #test :End of /NAMES list");
        RECV(":server 324 alice #test +ntk secret");
        RECV(":server 367 alice #test *!*@spam setter!u@h 1700000000");
        RECV(":server 368 alice #test :End of channel ban list");
        RECV(":bob!user_b@host_b PRIVMSG #test :hello");
        RECV(":server 306 alice :You have been marked as being away");
    }
};

/*
 * Test functions:
 *   irc_upgrade_save
 *   irc_upgrade_save_all_data
 *   irc_upgrade_load
 *   irc_upgrade_read_cb
 *   irc_upgrade_set_buffer_callbacks
 *   irc_upgrade_set_buffer_properties
 */

TEST(IrcUpgrade, SaveLoad)
{
    struct t_irc_channel *ptr_channel;
    struct t_irc_nick *ptr_nick;
    struct t_irc_modelist *ptr_modelist;
    struct t_irc_notify *ptr_notify;
    struct t_irc_redirect *ptr_redirect;
    struct t_irc_redirect_pattern *ptr_pattern;
    struct t_gui_buffer *ptr_buffer;
    int raw_count;
    time_t monitor_time;

    connect_and_join ();
    RECV(":server CAP alice LS :batch draft/multiline=max-bytes=8192,max-lines=50");
    LONGS_EQUAL(8192, server->multiline_max_bytes);
    LONGS_EQUAL(50, server->multiline_max_lines);
    RECV(":server CAP alice ACK :server-time message-tags batch draft/multiline");
    ptr_channel = irc_channel_search (server, "#test");
    CHECK(ptr_channel);
    /*
     * Remove local variables "irc_caps" and "irc_clienttagdeny", like an
     * upgrade from WeeChat < 5.0.0: they must be set after upgrade.
     */
    gui_buffer_local_var_remove (server->buffer, "irc_caps");
    gui_buffer_local_var_remove (server->buffer, "irc_clienttagdeny");
    gui_buffer_local_var_remove (ptr_channel->buffer, "irc_caps");
    gui_buffer_local_var_remove (ptr_channel->buffer, "irc_clienttagdeny");
    gui_buffer_local_var_remove (ptr_channel->buffer, "multiline_max_bytes");
    gui_buffer_local_var_remove (ptr_channel->buffer, "multiline_max_lines");
    ptr_notify = irc_notify_search (server, "dave");
    CHECK(ptr_notify);
    ptr_notify->is_on_server = 1;
    ptr_notify->away_message = strdup ("gone");
    CHECK(irc_redirect_new (server, "whois", "test", 1, "bob", 30, NULL));
    CHECK(irc_redirect_pattern_new ("test_upgrade", 1, 30,
                                    "311", "318", "319"));
    raw_count = irc_raw_messages_count;
    CHECK(raw_count > 0);
    /* MONITOR is sent 5 seconds after message 001. */
    monitor_time = server->monitor_time;
    CHECK(monitor_time > 0);
    /* Retry counts. */
    LONGS_EQUAL(1, server->addresses_count);
    CHECK(server->retry_array);
    server->current_retry = 3;
    server->retry_array[0] = 2;

    LONGS_EQUAL(1, irc_upgrade_save (0));
    CHECK(access (upgrade_filename, F_OK) == 0);

    /* Simulate the upgrade. */
    recreate_server ();
    irc_raw_message_free_all ();
    LONGS_EQUAL(0, irc_raw_messages_count);
    irc_redirect_pattern_free (irc_redirect_pattern_search ("test_upgrade"));

    LONGS_EQUAL(1, irc_upgrade_load ());
    LONGS_EQUAL(0, irc_upgrading);

    /* Server (buffer found by its name). */
    CHECK(server->buffer);
    POINTERS_EQUAL(gui_buffer_search_by_full_name (SRV_BUFFER), server->buffer);
    LONGS_EQUAL(1, server->fake_server);
    LONGS_EQUAL(1, server->is_connected);
    STRCMP_EQUAL("alice", server->nick);
    STRCMP_EQUAL("ohv", server->prefix_modes);
    STRCMP_EQUAL("@%+", server->prefix_chars);
    STRCMP_EQUAL("#&", server->chantypes);
    STRCMP_EQUAL("beI,k,l,imnst", server->chanmodes);
    LONGS_EQUAL(100, server->monitor);
    LONGS_EQUAL(4096, server->msg_max_length);
    LONGS_EQUAL(10, server->user_max_length);
    LONGS_EQUAL(64, server->host_max_length);
    LONGS_EQUAL(1, server->utf8only);
    LONGS_EQUAL(1, server->is_away);
    CHECK(server->isupport);
    CHECK(strstr (server->isupport, "MONITOR=100"));
    STRCMP_EQUAL("127.0.0.1", server->current_address);
    LONGS_EQUAL(8192, server->multiline_max_bytes);
    LONGS_EQUAL(50, server->multiline_max_lines);
    LONGS_EQUAL(monitor_time, server->monitor_time);
    LONGS_EQUAL(3, server->current_retry);
    CHECK(server->retry_array);
    LONGS_EQUAL(2, server->retry_array[0]);

    /* Channel. */
    ptr_channel = irc_channel_search (server, "#test");
    CHECK(ptr_channel);
    CHECK(ptr_channel->buffer);
    STRCMP_EQUAL("the topic", ptr_channel->topic);
    STRCMP_EQUAL("+ntk secret", ptr_channel->modes);
    STRCMP_EQUAL("secret", ptr_channel->key);
    LONGS_EQUAL(3, ptr_channel->nicks_count);
    CHECK(ptr_channel->nicks_speaking[0]);
    CHECK(weelist_search (ptr_channel->nicks_speaking[0], "bob"));
    CHECK(ptr_channel->nicks_speaking_time);
    STRCMP_EQUAL("bob", ptr_channel->nicks_speaking_time->nick);

    /* Nicks. */
    ptr_nick = irc_nick_search (server, ptr_channel, "alice");
    CHECK(ptr_nick);
    STRCMP_EQUAL("@  ", ptr_nick->prefixes);
    ptr_nick = irc_nick_search (server, ptr_channel, "bob");
    CHECK(ptr_nick);
    STRCMP_EQUAL("  +", ptr_nick->prefixes);
    STRCMP_EQUAL("user_b@host_b", ptr_nick->host);
    CHECK(irc_nick_search (server, ptr_channel, "carol"));

    /* Modelist "b" (bans). */
    ptr_modelist = irc_modelist_search (ptr_channel, 'b');
    CHECK(ptr_modelist);
    CHECK(ptr_modelist->items);
    STRCMP_EQUAL("*!*@spam", ptr_modelist->items->mask);
    STRCMP_EQUAL("setter!u@h", ptr_modelist->items->setter);
    LONGS_EQUAL(1700000000, ptr_modelist->items->datetime);

    /* Notify, redirect, redirect pattern, raw messages. */
    ptr_notify = irc_notify_search (server, "dave");
    CHECK(ptr_notify);
    LONGS_EQUAL(1, ptr_notify->is_on_server);
    STRCMP_EQUAL("gone", ptr_notify->away_message);
    for (ptr_redirect = server->redirects; ptr_redirect;
         ptr_redirect = ptr_redirect->next_redirect)
    {
        if (strcmp (ptr_redirect->signal, "test") == 0)
            break;
    }
    CHECK(ptr_redirect);
    STRCMP_EQUAL("whois", ptr_redirect->pattern);
    STRCMP_EQUAL("bob", ptr_redirect->string);
    LONGS_EQUAL(30, ptr_redirect->timeout);
    ptr_pattern = irc_redirect_pattern_search ("test_upgrade");
    CHECK(ptr_pattern);
    LONGS_EQUAL(1, ptr_pattern->temp_pattern);
    STRCMP_EQUAL("311", ptr_pattern->cmd_start);
    LONGS_EQUAL(raw_count, irc_raw_messages_count);

    /* Local variables set after upgrade. */
    STRCMP_EQUAL("batch,draft/multiline,message-tags,server-time",
                 gui_buffer_get_string (server->buffer, "localvar_irc_caps"));
    STRCMP_EQUAL("batch,draft/multiline,message-tags,server-time",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_caps"));
    STRCMP_EQUAL("8192",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_multiline_max_bytes"));
    STRCMP_EQUAL("50",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_multiline_max_lines"));
    STRCMP_EQUAL("*,-a",
                 gui_buffer_get_string (server->buffer,
                                        "localvar_irc_clienttagdeny"));
    STRCMP_EQUAL("*,-a",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_clienttagdeny"));

    /* Buffer callbacks restored on channel buffer. */
    ptr_buffer = ptr_channel->buffer;
    CHECK(ptr_buffer->close_callback);
    CHECK(ptr_buffer->input_callback);
    CHECK(ptr_buffer->nickcmp_callback);
    POINTERS_EQUAL(server, ptr_buffer->nickcmp_callback_pointer);
}

TEST(IrcUpgrade, SaveLoadDisconnected)
{
    struct t_irc_channel *ptr_channel;

    connect_and_join ();

    /* Save in disconnected state: nicks and modelists are not saved. */
    LONGS_EQUAL(1, irc_upgrade_save (1));

    recreate_server ();
    LONGS_EQUAL(1, irc_upgrade_load ());

    CHECK(server->buffer);
    LONGS_EQUAL(0, server->is_connected);
    ptr_channel = irc_channel_search (server, "#test");
    CHECK(ptr_channel);
    LONGS_EQUAL(0, ptr_channel->nicks_count);
    POINTERS_EQUAL(NULL, irc_modelist_search (ptr_channel, 'b')->items);
}

TEST(IrcUpgrade, SaveLoadAddressesChanged)
{
    connect_and_join ();
    LONGS_EQUAL(1, server->addresses_count);
    CHECK(server->retry_array);
    server->current_retry = 3;
    server->retry_array[0] = 2;

    LONGS_EQUAL(1, irc_upgrade_save (0));

    /*
     * Addresses changed in configuration: index of current address and
     * retry counts are reset.
     */
    recreate_server ();
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".addresses "
                   "\"fake:127.0.0.2\"");
    LONGS_EQUAL(1, irc_upgrade_load ());

    LONGS_EQUAL(0, server->index_current_address);
    LONGS_EQUAL(0, server->current_retry);
    CHECK(server->retry_array);
    LONGS_EQUAL(0, server->retry_array[0]);
}

TEST(IrcUpgrade, ReadIndexCurrentAddressOutOfRange)
{
    struct t_infolist *infolist;
    struct t_infolist_item *item;

    /* Index of current address out of range: reset to 0. */
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "fake_server", 1);
    infolist_new_var_string (item, "addresses", "fake:127.0.0.1");
    infolist_new_var_integer (item, "index_current_address", 5);
    infolist_new_var_integer (item, "current_retry", 3);
    infolist_new_var_integer (item, "retry_00000", 2);
    infolist_new_var_integer (item, "sock", -1);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    infolist_free (infolist);
    POINTERS_EQUAL(server, irc_upgrade_current_server);
    LONGS_EQUAL(0, server->index_current_address);
    LONGS_EQUAL(0, server->current_retry);
    CHECK(server->retry_array);
    LONGS_EQUAL(0, server->retry_array[0]);
}

TEST(IrcUpgrade, ReadInvalidMultilineLimits)
{
    struct t_infolist *infolist;
    struct t_infolist_item *item;

    /* Invalid multiline limits (accepted by WeeChat < 5.0.0): defaults. */
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "fake_server", 1);
    infolist_new_var_integer (item, "sock", -1);
    infolist_new_var_integer (item, "multiline_max_bytes", 0);
    infolist_new_var_integer (item, "multiline_max_lines", -1);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    infolist_free (infolist);
    POINTERS_EQUAL(server, irc_upgrade_current_server);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES,
                server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                server->multiline_max_lines);
}

TEST(IrcUpgrade, ReadInvalidLagCheckTime)
{
    struct t_infolist *infolist;
    struct t_infolist_item *item;
    struct timeval lag_check_time;

    /* Size of lag check time not matching "struct timeval": ignored. */
    lag_check_time.tv_sec = 1700000000;
    lag_check_time.tv_usec = 123456;
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "fake_server", 1);
    infolist_new_var_integer (item, "sock", -1);
    infolist_new_var_buffer (item, "lag_check_time", &lag_check_time,
                             sizeof (lag_check_time) - 1);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    infolist_free (infolist);
    POINTERS_EQUAL(server, irc_upgrade_current_server);
    LONGS_EQUAL(0, server->lag_check_time.tv_sec);
    LONGS_EQUAL(0, server->lag_check_time.tv_usec);
}

/*
 * Test functions:
 *   irc_upgrade_read_cb (server with a socket, without TLS)
 */

TEST(IrcUpgrade, ReadSocketWithoutTls)
{
    struct t_infolist *infolist;
    struct t_infolist_item *item;

    /*
     * Socket opened without TLS (server registering): socket restored, and
     * connection timer created again.
     */
    recreate_server ();
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock_pair));
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "sock", sock_pair[0]);
    infolist_new_var_integer (item, "is_connected", 0);
    infolist_new_var_integer (item, "tls_connected", 0);
    infolist_new_var_integer (item, "disconnected", 0);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    infolist_free (infolist);
    POINTERS_EQUAL(server, irc_upgrade_current_server);
    LONGS_EQUAL(sock_pair[0], server->sock);
    CHECK(server->hook_fd);
    LONGS_EQUAL(0, server->tls_connected);
    LONGS_EQUAL(0, server->disconnected);
    /* Default value of option irc.server_default.connection_timeout. */
    CHECK(server->hook_timer_connection);
    LONGS_EQUAL(60 * 1000,
                HOOK_TIMER(server->hook_timer_connection, interval));
    sock_pair_free ();

    /* Socket opened without TLS (server registered): no connection timer. */
    recreate_server ();
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock_pair));
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "sock", sock_pair[0]);
    infolist_new_var_integer (item, "is_connected", 1);
    infolist_new_var_integer (item, "tls_connected", 0);
    infolist_new_var_integer (item, "disconnected", 0);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    infolist_free (infolist);
    LONGS_EQUAL(sock_pair[0], server->sock);
    CHECK(server->hook_fd);
    POINTERS_EQUAL(NULL, server->hook_timer_connection);
    server->is_connected = 0;
    sock_pair_free ();

    /*
     * Connection in progress with TLS (no socket yet, saved by WeeChat
     * < 5.0.0): server disconnected with a reconnection scheduled.
     */
    recreate_server ();
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "sock", -1);
    infolist_new_var_integer (item, "is_connected", 0);
    infolist_new_var_integer (item, "tls_connected", 1);
    infolist_new_var_integer (item, "disconnected", 0);
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    record_stop ();
    infolist_free (infolist);
    LONGS_EQUAL(-1, server->sock);
    POINTERS_EQUAL(NULL, server->hook_fd);
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(0, server->tls_connected);
    POINTERS_EQUAL(NULL, server->gnutls_sess);
    LONGS_EQUAL(1, server->disconnected);
    CHECK(server->reconnect_start > 0);

    /*
     * Fake server connecting with TLS (no socket, not connected): TLS flag
     * restored, server not disconnected.
     */
    recreate_server ();
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "fake_server", 1);
    infolist_new_var_integer (item, "sock", -1);
    infolist_new_var_integer (item, "is_connected", 0);
    infolist_new_var_integer (item, "tls_connected", 1);
    infolist_new_var_integer (item, "disconnected", 0);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    infolist_free (infolist);
    LONGS_EQUAL(1, server->tls_connected);
    LONGS_EQUAL(0, server->disconnected);
    server->fake_server = 0;

    /* TLS flag and socket without TLS session: the server can be disconnected. */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock_pair));
    server->sock = sock_pair[0];
    server->tls_connected = 1;
    record_start ();
    irc_server_disconnect (server, 0, 0);
    record_stop ();
    LONGS_EQUAL(-1, server->sock);
    LONGS_EQUAL(0, server->tls_connected);
    POINTERS_EQUAL(NULL, server->gnutls_sess);
    /* Socket closed by the IRC server. */
    sock_pair[0] = -1;
}

/*
 * Test functions:
 *   irc_upgrade_read_cb (server with a socket and TLS)
 */

TEST(IrcUpgrade, ReadSocketWithTls)
{
    struct t_infolist *infolist;
    struct t_infolist_item *item;
    int tls_var;
    const char *tls_vars[2] = { "tls_connected", "ssl_connected" };

    /*
     * Socket opened with TLS (saved by WeeChat < 5.0.0 for a server not yet
     * registered): socket not used and not closed, server disconnected
     * with a reconnection scheduled.
     */
    for (tls_var = 0; tls_var < 2; tls_var++)
    {
        recreate_server ();
        LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock_pair));
        infolist = infolist_new (NULL);
        item = infolist_new_item (infolist);
        infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
        infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
        infolist_new_var_integer (item, "sock", sock_pair[0]);
        infolist_new_var_integer (item, "is_connected", 0);
        infolist_new_var_integer (item, tls_vars[tls_var], 1);
        infolist_new_var_integer (item, "disconnected", 0);
        infolist_new_var_string (item, "nick", "alice");
        infolist_new_var_string (item, "cap_ls_name_00000", "sasl");
        infolist_new_var_string (item, "cap_ls_value_00000", "PLAIN");
        record_start ();
        LONGS_EQUAL(WEECHAT_RC_OK,
                    irc_upgrade_read_cb (NULL, NULL, NULL,
                                         IRC_UPGRADE_TYPE_SERVER, infolist));
        record_stop ();
        infolist_free (infolist);
        RECORD_CHECK_MSG_REGEX(SRV_BUFFER,
                               "disconnecting from server because upgrade "
                               "can't work for servers connected via TLS");
        POINTERS_EQUAL(server, irc_upgrade_current_server);
        LONGS_EQUAL(-1, server->sock);
        POINTERS_EQUAL(NULL, server->hook_fd);
        LONGS_EQUAL(0, server->is_connected);
        LONGS_EQUAL(0, server->tls_connected);
        LONGS_EQUAL(1, server->disconnected);
        POINTERS_EQUAL(NULL, server->nick);
        LONGS_EQUAL(0, hashtable_get_integer (server->cap_ls, "items_count"));
        LONGS_EQUAL(0, server->index_current_address);
        /* Default value of option irc.server_default.autoreconnect_delay. */
        LONGS_EQUAL(10, server->reconnect_delay);
        CHECK(server->reconnect_start > 0);
        CHECK(time (NULL) >= server->reconnect_start + server->reconnect_delay);
        /* Socket not closed. */
        CHECK(fcntl (sock_pair[0], F_GETFD) >= 0);
        sock_pair_free ();
    }
}

/*
 * Test functions:
 *   irc_signal_upgrade_cb (server registering: socket opened, message 001
 *                          not received yet)
 */

TEST(IrcUpgrade, SignalUpgradeServerRegistering)
{
    /* Server registering with TLS, upgrade: disconnected. */
    LONGS_EQUAL(1, tls_new ());
    server->sock = tls_sock[0];
    server->tls_connected = 1;
    server->gnutls_sess = tls_client;
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_signal_upgrade_cb (NULL, NULL, "upgrade",
                                       WEECHAT_HOOK_SIGNAL_STRING, NULL));
    record_stop ();
    RECORD_CHECK_MSG_REGEX(SRV_BUFFER,
                           "disconnecting from server because upgrade "
                           "can't work for servers connected via TLS");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "disconnected from 1 server \\(TLS connection "
                           "not supported with upgrade\\)");
    LONGS_EQUAL(-1, server->sock);
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(0, server->tls_connected);
    POINTERS_EQUAL(NULL, server->gnutls_sess);
    /* Socket and session of client have been freed by the IRC server. */
    tls_sock[0] = -1;
    tls_client = NULL;
    tls_free ();

    /* Server registering without TLS, upgrade: connection kept. */
    LONGS_EQUAL(0, socketpair (AF_UNIX, SOCK_STREAM, 0, sock_pair));
    server->sock = sock_pair[0];
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_signal_upgrade_cb (NULL, NULL, "upgrade",
                                       WEECHAT_HOOK_SIGNAL_STRING, NULL));
    record_stop ();
    LONGS_EQUAL(sock_pair[0], server->sock);

    /* Server registering without TLS, upgrade with quit: disconnected. */
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_signal_upgrade_cb (NULL, NULL, "upgrade",
                                       WEECHAT_HOOK_SIGNAL_STRING,
                                       (void *)"quit"));
    record_stop ();
    LONGS_EQUAL(-1, server->sock);
    LONGS_EQUAL(0, server->is_connected);
    /* Socket closed by the IRC server. */
    sock_pair[0] = -1;
    sock_pair_free ();

    /* Restored disconnected, without socket. */
    recreate_server ();
    LONGS_EQUAL(1, irc_upgrade_load ());
    LONGS_EQUAL(-1, server->sock);
    LONGS_EQUAL(0, server->is_connected);
    LONGS_EQUAL(0, server->tls_connected);
}

/*
 * Test functions:
 *   irc_server_add_to_infolist (connection in progress)
 *   irc_signal_upgrade_cb (connection in progress)
 */

TEST(IrcUpgrade, SignalUpgradeServerConnecting)
{
    struct t_infolist *infolist;

    /*
     * Connection in progress (a timer is used instead of the connect hook),
     * saved with /upgrade -save: saved disconnected.
     */
    server->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_irc_upgrade_timer_cb,
                                       NULL, NULL);
    CHECK(server->hook_connect);
    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(1, irc_server_add_to_infolist (infolist, server, 1));
    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(-1, infolist_integer (infolist, "sock"));
    LONGS_EQUAL(0, infolist_integer (infolist, "is_connected"));
    LONGS_EQUAL(1, infolist_integer (infolist, "disconnected"));
    CHECK(infolist_time (infolist, "reconnect_start") > 0);
    infolist_free (infolist);
    CHECK(server->hook_connect);

    /* Connection in progress without TLS, upgrade: disconnected. */
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_signal_upgrade_cb (NULL, NULL, "upgrade",
                                       WEECHAT_HOOK_SIGNAL_STRING, NULL));
    record_stop ();
    POINTERS_EQUAL(NULL,
                   record_search_msg_regex (SRV_BUFFER, "connected via TLS"));
    POINTERS_EQUAL(NULL, server->hook_connect);
    LONGS_EQUAL(1, server->disconnected);
    CHECK(server->reconnect_start > 0);

    /* Connection in progress with TLS, upgrade: disconnected. */
    server->hook_connect = hook_timer (NULL, 60000, 0, 1,
                                       &test_irc_upgrade_timer_cb,
                                       NULL, NULL);
    CHECK(server->hook_connect);
    server->tls_connected = 1;
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_signal_upgrade_cb (NULL, NULL, "upgrade",
                                       WEECHAT_HOOK_SIGNAL_STRING, NULL));
    record_stop ();
    RECORD_CHECK_MSG_REGEX(SRV_BUFFER,
                           "disconnecting from server because upgrade "
                           "can't work for servers connected via TLS");
    POINTERS_EQUAL(NULL, server->hook_connect);
    LONGS_EQUAL(0, server->tls_connected);
    LONGS_EQUAL(1, server->disconnected);
    CHECK(server->reconnect_start > 0);
}

TEST(IrcUpgrade, LoadNoFile)
{
    /* No upgrade file: error. */
    LONGS_EQUAL(0, irc_upgrade_load ());
}

/*
 * Test functions:
 *   irc_upgrade_read_cb (data saved by old WeeChat versions)
 */

TEST(IrcUpgrade, ReadOldVersion)
{
    struct t_infolist *infolist;
    struct t_infolist_item *item;
    struct t_irc_channel *ptr_channel;
    struct t_irc_nick *ptr_nick;
    struct t_irc_modelist *ptr_modelist;

    /* Server: old variables, values read from "isupport". */
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", IRC_FAKE_SERVER);
    infolist_new_var_string (item, "buffer_name", "server." IRC_FAKE_SERVER);
    infolist_new_var_integer (item, "fake_server", 1);
    infolist_new_var_integer (item, "index_current_address", 0);
    infolist_new_var_integer (item, "sock", -1);
    infolist_new_var_integer (item, "is_connected", 1);
    infolist_new_var_integer (item, "ssl_connected", 1);
    infolist_new_var_string (item, "nick", "alice");
    infolist_new_var_integer (item, "cap_away_notify", 1);
    infolist_new_var_integer (item, "cap_account_notify", 1);
    infolist_new_var_integer (item, "cap_extended_join", 1);
    infolist_new_var_string (item, "prefix", "(ov)@+");
    /* No multiline limits: read from capability "draft/multiline". */
    infolist_new_var_string (item, "cap_ls_name_00000", "draft/multiline");
    infolist_new_var_string (item, "cap_ls_value_00000", "max-bytes=2048,max-lines=10");
    infolist_new_var_string (item, "isupport",
                             "LINELEN=1024 USERLEN=12 HOSTLEN=70 "
                             "UTF8MAPPING=rfc8265 UTF8ONLY CHANMODES=b,k,l,nt "
                             "MONITOR=50 CLIENTTAGDENY=*");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    infolist_free (infolist);
    POINTERS_EQUAL(server, irc_upgrade_current_server);
    POINTERS_EQUAL(gui_buffer_search_by_full_name (SRV_BUFFER), server->buffer);
    LONGS_EQUAL(1, server->is_connected);
    LONGS_EQUAL(1, server->tls_connected);
    LONGS_EQUAL(IRC_SERVER_AUTH_METHOD_NONE, server->authentication_method);
    LONGS_EQUAL(-1, server->sasl_mechanism_used);
    STRCMP_EQUAL("127.0.0.1", server->current_address);
    CHECK(hashtable_has_key (server->cap_list, "away-notify"));
    CHECK(hashtable_has_key (server->cap_list, "account-notify"));
    CHECK(hashtable_has_key (server->cap_list, "extended-join"));
    STRCMP_EQUAL("ov", server->prefix_modes);
    STRCMP_EQUAL("@+", server->prefix_chars);
    LONGS_EQUAL(1024, server->msg_max_length);
    LONGS_EQUAL(12, server->user_max_length);
    LONGS_EQUAL(70, server->host_max_length);
    LONGS_EQUAL(1, server->utf8only);
    STRCMP_EQUAL("b,k,l,nt", server->chanmodes);
    LONGS_EQUAL(50, server->monitor);
    LONGS_EQUAL(2048, server->multiline_max_bytes);
    LONGS_EQUAL(10, server->multiline_max_lines);

    /* Channel with nicks speaking and smart filtered joins. */
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_integer (item, "type", IRC_CHANNEL_TYPE_CHANNEL);
    infolist_new_var_string (item, "name", "#old");
    infolist_new_var_string (item, "join_msg_received", "332,353");
    infolist_new_var_string (item, "nick_speaking0_00000", "bob");
    infolist_new_var_string (item, "nick_speaking1_00000", "carol");
    infolist_new_var_string (item, "nick_speaking_time_nick_00000", "bob");
    infolist_new_var_time (item, "nick_speaking_time_time_00000", time (NULL));
    infolist_new_var_string (item, "join_smart_filtered",
                             "bob:1700000000,invalid,carol:abc");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_CHANNEL, infolist));
    infolist_free (infolist);
    ptr_channel = irc_channel_search (server, "#old");
    CHECK(ptr_channel);
    POINTERS_EQUAL(ptr_channel, irc_upgrade_current_channel);
    CHECK(hashtable_has_key (ptr_channel->join_msg_received, "332"));
    CHECK(hashtable_has_key (ptr_channel->join_msg_received, "353"));
    CHECK(weelist_search (ptr_channel->nicks_speaking[0], "bob"));
    CHECK(weelist_search (ptr_channel->nicks_speaking[1], "carol"));
    LONGS_EQUAL(1, ptr_channel->join_smart_filtered->items_count);
    CHECK(hashtable_has_key (ptr_channel->join_smart_filtered, "bob"));

    /* Nick with old flags (op, voice, away). */
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", "bob");
    infolist_new_var_string (item, "host", "user@host");
    infolist_new_var_string (item, "prefixes", "  ");
    infolist_new_var_integer (item, "flags", 8 | 32 | 64);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", "carol");
    infolist_new_var_string (item, "prefixes", "  ");
    infolist_new_var_integer (item, "flags", 1 | 2 | 16 | 128);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_NICK, infolist));
    infolist_free (infolist);
    ptr_nick = irc_nick_search (server, ptr_channel, "bob");
    CHECK(ptr_nick);
    STRCMP_EQUAL("@+", ptr_nick->prefixes);
    LONGS_EQUAL(1, ptr_nick->away);
    CHECK(irc_nick_search (server, ptr_channel, "carol"));

    /* Modelist and item. */
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "type", "b");
    infolist_new_var_integer (item, "state", IRC_MODELIST_STATE_RECEIVED);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_MODELIST, infolist));
    infolist_free (infolist);
    ptr_modelist = irc_modelist_search (ptr_channel, 'b');
    POINTERS_EQUAL(ptr_modelist, irc_upgrade_current_modelist);
    LONGS_EQUAL(IRC_MODELIST_STATE_RECEIVED, ptr_modelist->state);
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "mask", "*!*@bad");
    infolist_new_var_integer (item, "number", 5);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_MODELIST_ITEM,
                                     infolist));
    infolist_free (infolist);
    CHECK(ptr_modelist->items);
    STRCMP_EQUAL("*!*@bad", ptr_modelist->items->mask);
    LONGS_EQUAL(5, ptr_modelist->items->number);

    /* Raw message without server (WeeChat < 2.7): ignored. */
    irc_raw_message_free_all ();
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "message", "PING :server");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_RAW_MESSAGE, infolist));
    infolist_free (infolist);
    LONGS_EQUAL(0, irc_raw_messages_count);
}

TEST(IrcUpgrade, ReadUnknownServer)
{
    struct t_infolist *infolist;
    struct t_infolist_item *item;

    /* Server not found: its channels, nicks, notify, redirects are ignored. */
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "name", "unknown_server");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_SERVER, infolist));
    POINTERS_EQUAL(NULL, irc_upgrade_current_server);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_CHANNEL, infolist));
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_NICK, infolist));
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_MODELIST, infolist));
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_MODELIST_ITEM,
                                     infolist));
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_REDIRECT, infolist));
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_NOTIFY, infolist));
    infolist_free (infolist);
    POINTERS_EQUAL(NULL, server->channels);

    /* Raw message of an unknown server: ignored. */
    irc_raw_message_free_all ();
    infolist = infolist_new (NULL);
    item = infolist_new_item (infolist);
    infolist_new_var_string (item, "server", "unknown_server");
    infolist_new_var_string (item, "message", "PING :server");
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_upgrade_read_cb (NULL, NULL, NULL,
                                     IRC_UPGRADE_TYPE_RAW_MESSAGE, infolist));
    infolist_free (infolist);
    LONGS_EQUAL(0, irc_raw_messages_count);
}
