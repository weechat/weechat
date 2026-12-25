/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC redirect functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-hdata.h"
#include "src/core/hook/hook-hsignal.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc.h"
#include "src/plugins/irc/irc-redirect.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/logger/logger-config.h"

extern struct t_irc_redirect_pattern *irc_redirect_pattern_search (const char *name);
extern void irc_redirect_pattern_free (struct t_irc_redirect_pattern *redirect_pattern);
extern void irc_redirect_stop (struct t_irc_redirect *redirect,
                               const char *error);
}

#define IRC_FAKE_SERVER "fake_redirect"
#define SRV_BUFFER "irc.server." IRC_FAKE_SERVER

#define RECV(__irc_msg)                                                 \
    server_recv (__irc_msg);

TEST_GROUP(IrcRedirectWithServer)
{
    struct t_irc_server *server = NULL;
    struct t_hook *hook_redirection = NULL;
    struct t_hashtable *result = NULL;
    int count_results;

    static int redirection_cb (const void *pointer, void *data,
                               const char *signal,
                               struct t_hashtable *hashtable)
    {
        struct t_hashtable **ptr_result;

        (void) data;
        (void) signal;

        ptr_result = (struct t_hashtable **)pointer;
        hashtable_free (*ptr_result);
        *ptr_result = hashtable_dup (hashtable);
        return WEECHAT_RC_OK;
    }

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
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=alice -anti_flood=0");
        server = irc_server_search (IRC_FAKE_SERVER);
        CHECK(server);
        result = NULL;
        hook_redirection = hook_hsignal (NULL, "irc_redirection_test_*",
                                         &redirection_cb, &result, NULL);
    }

    void teardown ()
    {
        struct t_irc_redirect_pattern *ptr_pattern;

        record_stop ();
        unhook (hook_redirection);
        hashtable_free (result);
        result = NULL;
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        server = NULL;
        ptr_pattern = irc_redirect_pattern_search ("test_pattern");
        if (ptr_pattern)
            irc_redirect_pattern_free (ptr_pattern);
        config_file_option_reset (logger_config_look_backlog, 1);
    }

    /* connect to the fake server (without redirect) */
    void connect ()
    {
        run_cmd_quiet ("/connect " IRC_FAKE_SERVER);
        RECV(":server 001 alice :Welcome");
        LONGS_EQUAL(1, server->is_connected);
        irc_redirect_free_all (server);
    }

    /* return a value in result of last redirection */
    const char *res (const char *key)
    {
        return (result) ? (const char *)hashtable_get (result, key) : NULL;
    }
};

/*
 * Hsignal callback: disconnect from the server.
 */

int
test_irc_redirect_disconnect_cb (const void *pointer, void *data,
                                 const char *signal,
                                 struct t_hashtable *hashtable)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) hashtable;

    irc_server_disconnect ((struct t_irc_server *)pointer, 0, 0);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_redirect_valid
 *   irc_redirect_stop (disconnection by a callback)
 *   irc_redirect_message (disconnection by a callback)
 *   irc_server_timer_cb (disconnection by a callback)
 */

TEST(IrcRedirectWithServer, DisconnectInCallback)
{
    struct t_irc_redirect *redirect1, *redirect2;
    struct t_hook *hook;
    int i;

    hook = hook_hsignal (NULL, "irc_redirection_test_*",
                         &test_irc_redirect_disconnect_cb, server, NULL);
    CHECK(hook);

    for (i = 0; i < 3; i++)
    {
        connect ();
        hashtable_free (result);
        result = NULL;

        /* two redirects, assigned to commands sent */
        redirect1 = irc_redirect_new (server, "mode_channel", "test", 1,
                                      "#test", 0, NULL);
        CHECK(redirect1);
        irc_server_sendf (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH, NULL,
                          "MODE #test");
        redirect2 = irc_redirect_new (server, "mode_channel", "test", 1,
                                      "#test2", 0, NULL);
        CHECK(redirect2);
        irc_server_sendf (server, IRC_SERVER_SEND_OUTQ_PRIO_HIGH, NULL,
                          "MODE #test2");
        LONGS_EQUAL(0, irc_redirect_valid (NULL, NULL));
        LONGS_EQUAL(0, irc_redirect_valid (NULL, redirect1));
        LONGS_EQUAL(0, irc_redirect_valid (server, NULL));
        LONGS_EQUAL(1, irc_redirect_valid (server, redirect1));
        LONGS_EQUAL(1, irc_redirect_valid (server, redirect2));

        switch (i)
        {
            case 0:  /* stop, then extra command */
                RECV(":server 324 alice #test +nt");
                RECV(":server 329 alice #test 1700000000");
                break;
            case 1:  /* stop, then another command */
                RECV(":server 324 alice #test +nt");
                RECV(":server 332 alice #test :topic");
                break;
            case 2:  /* timeout */
                redirect1->start_time = 1;
                redirect2->start_time = 1;
                irc_server_timer_cb (NULL, NULL, 0);
                break;
        }

        STRCMP_EQUAL((i == 2) ? "timeout" : "", res ("error"));
        STRCMP_EQUAL("MODE #test", res ("command"));
        POINTERS_EQUAL(NULL, server->redirects);
        POINTERS_EQUAL(NULL, server->last_redirect);
        LONGS_EQUAL(0, server->is_connected);
        LONGS_EQUAL(0, irc_redirect_valid (server, redirect2));
    }

    unhook (hook);
}
