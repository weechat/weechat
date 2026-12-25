/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC input functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-input.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/logger/logger-config.h"

extern int irc_input_data (struct t_gui_buffer *buffer,
                           const char *input_data, int flags,
                           int force_user_message);
}

#define IRC_FAKE_SERVER "fake_input"
#define SRV_BUFFER "irc.server." IRC_FAKE_SERVER

/* check messages sent to the server (separated by "\n") */
#define CHECK_SENT(__messages)                                          \
    STRCMP_EQUAL(__messages, *sent);

TEST_GROUP(IrcInputWithServer)
{
    struct t_irc_server *server = NULL;
    struct t_hook *hook_irc_out = NULL;
    char **sent = NULL;

    /* save messages sent to the server (separated by "\n") */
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

    void server_recv (const char *message)
    {
        char str_command[8192];

        snprintf (str_command, sizeof (str_command),
                  "/command -buffer " SRV_BUFFER " irc "
                  "/server fakerecv \"%s\"",
                  message);
        run_cmd_quiet (str_command);
    }

    /* send signal "irc_input_send" */
    void input_send (const char *signal_data)
    {
        string_dyn_copy (sent, NULL);
        LONGS_EQUAL(WEECHAT_RC_OK,
                    irc_input_send_cb (NULL, NULL, "irc_input_send",
                                       WEECHAT_HOOK_SIGNAL_STRING,
                                       (void *)signal_data));
    }

    void setup ()
    {
        sent = string_dyn_alloc (256);
        config_file_option_set (logger_config_look_backlog, "0", 1);
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=alice -anti_flood=0");
        run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);
        server = irc_server_search (IRC_FAKE_SERVER);
        CHECK(server);
        server_recv (":server 001 alice :Welcome");
        server_recv (":alice!user_a@host_a JOIN #test");
        CHECK(irc_channel_search (server, "#test"));
        hook_irc_out = hook_signal (NULL, IRC_FAKE_SERVER ",irc_out1_*",
                                    &irc_out_cb, sent, NULL);
    }

    void teardown ()
    {
        unhook (hook_irc_out);
        hook_irc_out = NULL;
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        server = NULL;
        string_dyn_free (sent, 1);
        sent = NULL;
        config_file_option_reset (logger_config_look_backlog, 1);
    }
};

/*
 * Test functions:
 *   irc_input_send_cb
 */

TEST(IrcInputWithServer, SendCb)
{
    struct t_hook *hook_irc_out_x;

    /* invalid data: nothing sent */
    input_send (NULL);
    input_send ("");
    input_send (IRC_FAKE_SERVER ";#test;;");
    input_send ("xxx;#test;;;msg unknown server");
    CHECK_SENT("");

    /* message to channel */
    input_send (IRC_FAKE_SERVER ";#test;;;msg chan");
    CHECK_SENT("PRIVMSG #test :msg chan");

    /* message starting with "/" (escaped with "//") */
    input_send (IRC_FAKE_SERVER ";#test;;;//msg slash");
    CHECK_SENT("PRIVMSG #test :/msg slash");
    input_send (IRC_FAKE_SERVER ";#test;user_message;;//msg slash");
    CHECK_SENT("PRIVMSG #test ://msg slash");

    /* command executed on server buffer */
    input_send (IRC_FAKE_SERVER ";;;;/join #test2");
    CHECK_SENT("JOIN #test2");

    /* server with a name of one char */
    run_cmd_quiet ("/mute /server add x fake:127.0.0.1 -nicks=alice");
    run_cmd_quiet ("/mute /connect x");
    run_cmd_quiet ("/command -buffer irc.server.x irc "
                   "/server fakerecv \":server 001 alice :Welcome\"");
    CHECK(irc_server_search ("x"));
    hook_irc_out_x = hook_signal (NULL, "x,irc_out1_*",
                                  &irc_out_cb, sent, NULL);
    input_send ("x;;;;/join #test4");
    unhook (hook_irc_out_x);
    run_cmd_quiet ("/mute /disconnect x");
    run_cmd_quiet ("/mute /server del x");
    CHECK_SENT("JOIN #test4");
}

/*
 * Test functions:
 *   irc_input_data (unknown command)
 */

TEST(IrcInputWithServer, DataUnknownCommand)
{
    config_file_option_set (irc_config_network_send_unknown_commands, "on", 1);

    /* unknown command sent to the server */
    string_dyn_copy (sent, NULL);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_input_data (server->buffer, "/unknown_cmd arg", 0, 0));
    CHECK_SENT("unknown_cmd arg");

    /* not connected to server: an error is displayed, nothing is sent */
    string_dyn_copy (sent, NULL);
    server->is_connected = 0;
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_input_data (server->buffer, "/unknown_cmd arg", 0, 0));
    record_stop ();
    server->is_connected = 1;
    CHECK_SENT("");
    LONGS_EQUAL(1, record_count_messages ());
    CHECK(record_search (SRV_BUFFER, "=!=",
                         "irc: you are not connected to server", ""));

    config_file_option_reset (irc_config_network_send_unknown_commands, 1);
}
