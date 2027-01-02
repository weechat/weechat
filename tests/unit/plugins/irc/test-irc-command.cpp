/*
 * SPDX-FileCopyrightText: 2024-2027 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test IRC commands */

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
#include "src/gui/gui-buffer.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-command.h"
#include "src/plugins/irc/irc-server.h"

extern char **irc_command_mode_masks_convert_ranges (char **argv, int arg_start);
extern int irc_command_check_target (struct t_irc_server *server,
                                     const char *command, const char *target);
}

#define IRC_FAKE_SERVER "fake_cmd"

/* number of messages sent to the server, and the last one */
int test_irc_command_sent_count = 0;
char test_irc_command_sent[1024];

/*
 * Callback for signal "xxx,irc_out1_yyy": save the message sent to the server.
 */

int
test_irc_command_out1_cb (const void *pointer, void *data,
                          const char *signal, const char *type_data,
                          void *signal_data)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    test_irc_command_sent_count++;
    snprintf (test_irc_command_sent, sizeof (test_irc_command_sent),
              "%s", (const char *)signal_data);

    return WEECHAT_RC_OK;
}

TEST_GROUP(IrcCommand)
{
};

/*
 * Test functions:
 *   irc_command_mode_nicks
 */

TEST(IrcCommand, ModeNicks)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_mode_masks_convert_ranges
 */

TEST(IrcCommand, ModeMasksConvertRanges)
{
    char **args, **masks;

    POINTERS_EQUAL(NULL, irc_command_mode_masks_convert_ranges (NULL, 0));

    args = string_split ("test", " ", NULL, 0, 0, NULL);
    POINTERS_EQUAL(NULL, irc_command_mode_masks_convert_ranges (args, -1));
    masks = irc_command_mode_masks_convert_ranges (args, 0);
    CHECK(masks);
    STRCMP_EQUAL("test", masks[0]);
    POINTERS_EQUAL(NULL, masks[1]);
    string_free_split (masks);
    string_free_split (args);

    args = string_split ("3 test 6-9 5-1 -2 64-", " ", NULL, 0, 0, NULL);
    masks = irc_command_mode_masks_convert_ranges (args, 0);
    CHECK(masks);
    STRCMP_EQUAL("3", masks[0]);
    STRCMP_EQUAL("test", masks[1]);
    STRCMP_EQUAL("6", masks[2]);
    STRCMP_EQUAL("7", masks[3]);
    STRCMP_EQUAL("8", masks[4]);
    STRCMP_EQUAL("9", masks[5]);
    STRCMP_EQUAL("5-1", masks[6]);
    STRCMP_EQUAL("-2", masks[7]);
    STRCMP_EQUAL("64-", masks[8]);
    POINTERS_EQUAL(NULL, masks[9]);
    string_free_split (masks);
    string_free_split (args);

    args = string_split ("4-10", " ", NULL, 0, 0, NULL);
    masks = irc_command_mode_masks_convert_ranges (args, 0);
    CHECK(masks);
    STRCMP_EQUAL("4", masks[0]);
    STRCMP_EQUAL("5", masks[1]);
    STRCMP_EQUAL("6", masks[2]);
    STRCMP_EQUAL("7", masks[3]);
    STRCMP_EQUAL("8", masks[4]);
    STRCMP_EQUAL("9", masks[5]);
    STRCMP_EQUAL("10", masks[6]);
    POINTERS_EQUAL(NULL, masks[7]);
    string_free_split (masks);
    string_free_split (args);
}

/*
 * Test functions:
 *   irc_command_mode_masks
 */

TEST(IrcCommand, ModeMasks)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_me_channel_message
 */

TEST(IrcCommand, MeChannelMessage)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_me_channel
 */

TEST(IrcCommand, MeChannel)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_me_all_channels
 */

TEST(IrcCommand, MeAllChannels)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_check_target
 *   irc_command_action (invalid target)
 *   irc_command_ctcp (invalid target)
 *   irc_command_msg (invalid target)
 *   irc_command_notice (invalid target)
 *   irc_command_query (invalid target)
 */

TEST(IrcCommand, CheckTarget)
{
    const char *commands[] = { "action", "ctcp", "msg", "notice", "query",
                               NULL };
    const char *targets[] = { "bob\nJOIN", "bob,carol\rJOIN", NULL };
    char command[256], error[256];
    struct t_irc_server *server;
    struct t_hook *hook;
    int i, j;

    run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                   "-nicks=alice -anti_flood=0");
    run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);
    server = irc_server_search (IRC_FAKE_SERVER);
    CHECK(server);
    run_cmd_quiet ("/command -buffer irc.server." IRC_FAKE_SERVER " irc "
                   "/server fakerecv \":server 001 alice :Welcome\"");
    LONGS_EQUAL(1, server->is_connected);
    hook = hook_signal (NULL, IRC_FAKE_SERVER ",irc_out1_*",
                        &test_irc_command_out1_cb, NULL, NULL);
    CHECK(hook);

    LONGS_EQUAL(1, irc_command_check_target (server, "msg", ""));
    LONGS_EQUAL(1, irc_command_check_target (server, "msg", "#test,bob"));
    LONGS_EQUAL(0, irc_command_check_target (server, "msg", "#test\n"));
    LONGS_EQUAL(0, irc_command_check_target (server, "msg", "#test\rJOIN"));

    /* allow newlines in commands (they are not split in multiple inputs) */
    gui_buffer_set (gui_buffers, "input_multiline", "1");
    gui_buffer_set (server->buffer, "input_multiline", "1");

    for (i = 0; commands[i]; i++)
    {
        snprintf (error, sizeof (error),
                  "irc: newline is not allowed in target of command \"%s\"",
                  commands[i]);
        for (j = 0; targets[j]; j++)
        {
            snprintf (command, sizeof (command),
                      "/command -buffer irc.server." IRC_FAKE_SERVER " irc "
                      "/%s %s #other hello", commands[i], targets[j]);
            test_irc_command_sent_count = 0;
            record_start ();
            run_cmd_quiet (command);
            record_stop ();
            LONGS_EQUAL(0, test_irc_command_sent_count);
            CHECK(record_search ("irc.server." IRC_FAKE_SERVER, "=!=", error,
                                 NULL));
        }
    }
    POINTERS_EQUAL(NULL, irc_channel_search (server, "bob"));

    /* newline in text is allowed (message received before split) */
    run_cmd_quiet ("/command -buffer irc.server." IRC_FAKE_SERVER " irc "
                   "/msg bob line1\nline2");
    LONGS_EQUAL(1, test_irc_command_sent_count);
    STRCMP_EQUAL("PRIVMSG bob :line1\nline2", test_irc_command_sent);

    gui_buffer_set (gui_buffers, "input_multiline", "0");
    gui_buffer_set (server->buffer, "input_multiline", "0");

    unhook (hook);
    run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
    run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
}

/*
 * Test functions:
 *   irc_command_action
 */

TEST(IrcCommand, Action)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_admin
 */

TEST(IrcCommand, Admin)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_exec_buffers
 */

TEST(IrcCommand, ExecBuffers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_exec_all_channels
 */

TEST(IrcCommand, ExecAllChannels)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_allchan
 */

TEST(IrcCommand, Allchan)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_allpv
 */

TEST(IrcCommand, Allpv)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_exec_all_servers
 */

TEST(IrcCommand, ExecAllServers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_allserv
 */

TEST(IrcCommand, Allserv)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_auth
 */

TEST(IrcCommand, Auth)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_autojoin
 */

TEST(IrcCommand, Autojoin)
{
    run_cmd_quiet ("/mute /server add test_autojoin fake:127.0.0.1 "
                   "-nicks=alice");
    run_cmd_quiet ("/mute /connect test_autojoin");
    run_cmd_quiet ("/command -buffer irc.server.test_autojoin irc "
                   "/server fakerecv \":server 001 alice :Welcome\"");

    /* add/del current channel in server buffer */
    record_start ();
    run_cmd_quiet ("/command -buffer irc.server.test_autojoin irc "
                   "/autojoin add");
    run_cmd_quiet ("/command -buffer irc.server.test_autojoin irc "
                   "/autojoin del");
    record_stop ();

    run_cmd_quiet ("/mute /disconnect test_autojoin");
    run_cmd_quiet ("/mute /server del test_autojoin");

    CHECK(record_search ("irc.server.test_autojoin", "=!=",
                         "irc: \"autojoin add\" command can only be executed "
                         "in a channel buffer",
                         NULL));
    CHECK(record_search ("irc.server.test_autojoin", "=!=",
                         "irc: \"autojoin del\" command can only be executed "
                         "in a channel buffer",
                         NULL));
}

/*
 * Test functions:
 *   irc_command_display_away
 */

TEST(IrcCommand, DisplayAway)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_away_server
 */

TEST(IrcCommand, AwayServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_away
 */

TEST(IrcCommand, Away)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_run_away
 */

TEST(IrcCommand, RunAway)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_send_ban
 */

TEST(IrcCommand, SendBan)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_ban
 */

TEST(IrcCommand, Ban)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_cap
 */

TEST(IrcCommand, Cap)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_connect_one_server
 *   irc_command_connect_apply_options
 *   irc_command_connect
 */

TEST(IrcCommand, Connect)
{
    struct t_irc_server *server;

    run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                   "-nicks=alice");
    server = irc_server_search (IRC_FAKE_SERVER);
    CHECK(server);

    /* options of command are not server options: no warning */
    record_start ();
    run_cmd_quiet ("/connect " IRC_FAKE_SERVER " -nojoin -switch -nicks=bob");
    record_stop ();
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "unknown option"));
    LONGS_EQUAL(1, server->disable_autojoin);
    STRCMP_EQUAL("bob",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));

    /* unknown server option */
    run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
    record_start ();
    run_cmd_quiet ("/connect " IRC_FAKE_SERVER " -nojoin -unknown");
    record_stop ();
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: warning: unknown option \"-unknown\" for "
                         "server \"" IRC_FAKE_SERVER "\"",
                         NULL));
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "unknown option \"-nojoin"));
    run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
    run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);

    /* option "-nojoin" is unknown in command /server */
    record_start ();
    run_cmd_quiet ("/server add test_srv1 fake:127.0.0.1 -nojoin");
    record_stop ();
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: warning: unknown option \"-nojoin\" for "
                         "server \"test_srv1\"",
                         NULL));
    run_cmd_quiet ("/mute /server del test_srv1");

    /* new server with URL */
    run_cmd_quiet ("/mute /connect irc://test_url/test "
                   "-addresses=fake:127.0.0.1 -nojoin");
    server = irc_server_search ("test_url");
    CHECK(server);
    STRCMP_EQUAL("#test",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    LONGS_EQUAL(1, server->disable_autojoin);
    run_cmd_quiet ("/mute /disconnect test_url");
    run_cmd_quiet ("/mute /server del test_url");

    /* new server with addresses */
    run_cmd_quiet ("/mute /connect fake:127.0.0.1,fake:127.0.0.2 "
                   "-nojoin -switch");
    server = irc_server_search ("fake:127.0.0.1,fake:127.0.0.2");
    CHECK(server);
    LONGS_EQUAL(1, server->disable_autojoin);
    LONGS_EQUAL(1, server->index_current_address);
    run_cmd_quiet ("/mute /disconnect fake:127.0.0.1,fake:127.0.0.2");
    run_cmd_quiet ("/mute /server del fake:127.0.0.1,fake:127.0.0.2");
}

/*
 * Test functions:
 *   irc_command_ctcp
 */

TEST(IrcCommand, Ctcp)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_cycle
 */

TEST(IrcCommand, Cycle)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_dcc
 */

TEST(IrcCommand, Dcc)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_dehalfop
 */

TEST(IrcCommand, Dehalfop)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_deop
 */

TEST(IrcCommand, Deop)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_devoice
 */

TEST(IrcCommand, Devoice)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_die
 */

TEST(IrcCommand, Die)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_quit_server
 */

TEST(IrcCommand, QuitServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_disconnect_one_server
 */

TEST(IrcCommand, DisconnectOneServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_disconnect
 */

TEST(IrcCommand, Disconnect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_halfop
 */

TEST(IrcCommand, Halfop)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_ignore_display
 */

TEST(IrcCommand, IgnoreDisplay)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_ignore
 */

TEST(IrcCommand, Ignore)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_info
 */

TEST(IrcCommand, Info)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_invite
 */

TEST(IrcCommand, Invite)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_ison
 */

TEST(IrcCommand, Ison)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_join_server
 */

TEST(IrcCommand, JoinServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_join
 */

TEST(IrcCommand, Join)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_kick_channel
 */

TEST(IrcCommand, KickChannel)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_kick
 */

TEST(IrcCommand, Kick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_kickban
 */

TEST(IrcCommand, Kickban)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_kill
 */

TEST(IrcCommand, Kill)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_knock
 */

TEST(IrcCommand, Knock)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_links
 */

TEST(IrcCommand, Links)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_list_get_int_arg
 */

TEST(IrcCommand, ListGetIntArg)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_list
 */

TEST(IrcCommand, List)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_lusers
 */

TEST(IrcCommand, Lusers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_map
 */

TEST(IrcCommand, Map)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_me
 */

TEST(IrcCommand, Me)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_mode_server
 */

TEST(IrcCommand, ModeServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_mode
 */

TEST(IrcCommand, Mode)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_motd
 */

TEST(IrcCommand, Motd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_msg
 */

TEST(IrcCommand, Msg)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_names
 */

TEST(IrcCommand, Names)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_nick_server
 */

TEST(IrcCommand, NickServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_nick
 */

TEST(IrcCommand, Nick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_notice
 */

TEST(IrcCommand, Notice)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_notify
 */

TEST(IrcCommand, Notify)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_op
 */

TEST(IrcCommand, Op)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_oper
 */

TEST(IrcCommand, Oper)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_part_channel
 */

TEST(IrcCommand, PartChannel)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_part
 */

TEST(IrcCommand, Part)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_ping
 */

TEST(IrcCommand, Ping)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_pong
 */

TEST(IrcCommand, Pong)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_query
 */

TEST(IrcCommand, Query)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_quiet
 */

TEST(IrcCommand, Quiet)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_quote
 */

TEST(IrcCommand, Quote)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_reconnect_one_server
 */

TEST(IrcCommand, ReconnectOneServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_reconnect
 */

TEST(IrcCommand, Reconnect)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_rehash
 */

TEST(IrcCommand, Rehash)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_remove
 */

TEST(IrcCommand, Remove)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_restart
 */

TEST(IrcCommand, Restart)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_rules
 */

TEST(IrcCommand, Rules)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_sajoin
 */

TEST(IrcCommand, Sajoin)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_samode
 */

TEST(IrcCommand, Samode)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_sanick
 */

TEST(IrcCommand, Sanick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_sapart
 */

TEST(IrcCommand, Sapart)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_saquit
 */

TEST(IrcCommand, Saquit)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_display_server
 */

TEST(IrcCommand, DisplayServer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_server
 */

TEST(IrcCommand, Server)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_service
 */

TEST(IrcCommand, Service)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_servlist
 */

TEST(IrcCommand, Servlist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_squery
 */

TEST(IrcCommand, Squery)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_setname
 */

TEST(IrcCommand, Setname)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_squit
 */

TEST(IrcCommand, Squit)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_stats
 */

TEST(IrcCommand, Stats)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_summon
 */

TEST(IrcCommand, Summon)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_time
 */

TEST(IrcCommand, Time)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_topic
 */

TEST(IrcCommand, Topic)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_trace
 */

TEST(IrcCommand, Trace)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_unban
 */

TEST(IrcCommand, Unban)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_unquiet
 */

TEST(IrcCommand, Unquiet)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_userhost
 */

TEST(IrcCommand, Userhost)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_users
 */

TEST(IrcCommand, Users)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_version
 */

TEST(IrcCommand, Version)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_voice
 */

TEST(IrcCommand, Voice)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_wallchops
 */

TEST(IrcCommand, Wallchops)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_wallops
 */

TEST(IrcCommand, Wallops)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_who
 */

TEST(IrcCommand, Who)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_whois
 */

TEST(IrcCommand, Whois)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_whowas
 */

TEST(IrcCommand, Whowas)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_command_init
 */

TEST(IrcCommand, Init)
{
    /* TODO: write tests */
}
