/*
 * SPDX-FileCopyrightText: 2024-2027 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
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
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/gui/gui-buffer.h"
#include "src/core/core-string.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-command.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-ignore.h"
#include "src/plugins/irc/irc-raw.h"
#include "src/plugins/irc/irc-sasl.h"
#include "src/plugins/irc/irc-notify.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/logger/logger-config.h"

extern char **irc_command_mode_masks_convert_ranges (char **argv, int arg_start);
extern int irc_command_check_target (struct t_irc_server *server,
                                     const char *command, const char *target);
extern void irc_command_display_away (struct t_irc_server *server,
                                      const char *string1,
                                      const char *string2);
extern int irc_command_run_away (const void *pointer, void *data,
                                 struct t_gui_buffer *buffer,
                                 const char *command);
extern int irc_command_reconnect_one_server (struct t_irc_server *server,
                                            int switch_address, int no_join);
extern void irc_send_nick_server (struct t_irc_server *server,
                                  const char *nickname);
extern char *irc_raw_filter;
}

#define IRC_FAKE_SERVER "fake_cmd"
#define SRV_BUFFER "irc.server." IRC_FAKE_SERVER
#define CHAN_BUFFER "irc." IRC_FAKE_SERVER ".#test"

/* Run an IRC command in the channel buffer. */
#define CMD_CHAN(__command)                                             \
    run_command (CHAN_BUFFER, __command);

/* Run an IRC command in the server buffer. */
#define CMD_SRV(__command)                                              \
    run_command (SRV_BUFFER, __command);

/* Check messages sent to the server (separated by "\n"). */
#define CHECK_SENT(__messages)                                          \
    STRCMP_EQUAL(__messages, *sent);

/* Check an error displayed in the server buffer. */
#define CHECK_SRV_ERROR(__message)                                      \
    if (!record_search (SRV_BUFFER, "=!=", __message, NULL))            \
    {                                                                   \
        char **msg = string_dyn_alloc (256);                            \
        string_dyn_concat (msg, "Error not displayed: ", -1);           \
        string_dyn_concat (msg, __message, -1);                         \
        string_dyn_concat (msg, "\nAll messages displayed:\n", -1);     \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

TEST_GROUP(IrcCommand)
{
};

TEST_GROUP(IrcCommandWithServer)
{
    struct t_irc_server *server = NULL;
    struct t_irc_channel *channel = NULL;
    struct t_hook *hook_irc_out = NULL;
    char **sent = NULL;

    /* Save messages sent to the server (separated by "\n"). */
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

    /*
     * Save string variables of infolist sent with signal "xfer_add" in the
     * hashtable pointed by pointer, and eat the signal (xfer plugin is not
     * called).
     */
    static int test_xfer_add_cb (const void *pointer, void *data,
                                 const char *signal, const char *type_data,
                                 void *signal_data)
    {
        struct t_infolist *ptr_infolist;
        char **fields;
        int i, num_fields;

        (void) data;
        (void) signal;
        (void) type_data;

        ptr_infolist = (struct t_infolist *)signal_data;
        if (ptr_infolist && infolist_next (ptr_infolist))
        {
            fields = string_split (infolist_fields (ptr_infolist), ",", NULL,
                                   0, 0, &num_fields);
            for (i = 0; i < num_fields; i++)
            {
                if (strncmp (fields[i], "s:", 2) == 0)
                {
                    hashtable_set ((struct t_hashtable *)pointer,
                                   fields[i] + 2,
                                   infolist_string (ptr_infolist,
                                                    fields[i] + 2));
                }
            }
            string_free_split (fields);
        }
        return WEECHAT_RC_OK_EAT;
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

    /* Run a command in a buffer, record messages and messages sent. */
    void run_command (const char *buffer, const char *command)
    {
        char str_command[8192];

        string_dyn_copy (sent, NULL);
        snprintf (str_command, sizeof (str_command),
                  "/command -buffer %s irc %s", buffer, command);
        record_start ();
        run_cmd_quiet (str_command);
        record_stop ();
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
        server_recv (":server 005 alice MODES=3 PREFIX=(ohv)@%+ "
                     "CHANMODES=beIq,k,l,imnpst CHANTYPES=# "
                     ":are supported");
        server_recv (":alice!user_a@host_a JOIN #test");
        server_recv (":server 353 alice = #test :@alice %helen +carol dave");
        server_recv (":server 366 alice #test :End of /NAMES list");
        server_recv (":bob!user_b@host_b JOIN #test");
        channel = irc_channel_search (server, "#test");
        CHECK(channel);
        hook_irc_out = hook_signal (NULL, IRC_FAKE_SERVER ",irc_out1_*",
                                    &irc_out_cb, sent, NULL);
    }

    void teardown ()
    {
        record_stop ();
        unhook (hook_irc_out);
        hook_irc_out = NULL;
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        server = NULL;
        channel = NULL;
        string_dyn_free (sent, 1);
        sent = NULL;
        config_file_option_reset (logger_config_look_backlog, 1);
    }
};

/*
 * Test functions:
 *   irc_command_mode_nicks
 *   irc_command_op
 *   irc_command_deop
 *   irc_command_voice
 *   irc_command_devoice
 *   irc_command_halfop
 *   irc_command_dehalfop
 */

TEST(IrcCommandWithServer, ModeNicks)
{
    /* "*" requires "-yes". */
    CMD_CHAN("/op *");
    CHECK_SENT("");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: \"-yes\" argument is required for nick \"*\" "
                         "(security reason), see /help op",
                         NULL));

    /* Nicks already op are ignored, nicks are sent once. */
    CMD_CHAN("/op alice bob bob b*");
    CHECK_SENT("MODE #test +o bob");

    /* Max 3 modes per message (option MODES of server). */
    CMD_CHAN("/op * -yes");
    CHECK_SENT("MODE #test +ooo helen carol dave\n"
               "MODE #test +o bob");

    /* Own nick is not deop with a wildcard. */
    CMD_CHAN("/deop * -yes");
    CHECK_SENT("");
    CMD_CHAN("/deop alice");
    CHECK_SENT("MODE #test -o alice");

    /* Own nick. */
    CMD_CHAN("/op");
    CHECK_SENT("MODE #test +o alice");

    CMD_CHAN("/op bob carol");
    CHECK_SENT("MODE #test +oo carol bob");

    CMD_SRV("/op bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"op\" command can only be executed in a channel "
                    "buffer");

    CMD_CHAN("/deop");
    CHECK_SENT("MODE #test -o alice");

    /* Nick without op is ignored. */
    CMD_CHAN("/deop alice bob");
    CHECK_SENT("MODE #test -o alice");

    CMD_SRV("/deop alice");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"deop\" command can only be executed in a channel "
                    "buffer");

    CMD_CHAN("/voice");
    CHECK_SENT("MODE #test +v alice");

    /* Nick already voiced is ignored. */
    CMD_CHAN("/voice bob carol dave");
    CHECK_SENT("MODE #test +vv dave bob");

    CMD_SRV("/voice bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"voice\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/devoice");
    CHECK_SENT("MODE #test -v alice");

    CMD_CHAN("/devoice bob carol");
    CHECK_SENT("MODE #test -v carol");

    CMD_SRV("/devoice carol");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"devoice\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/halfop");
    CHECK_SENT("MODE #test +h alice");

    CMD_CHAN("/halfop bob helen");
    CHECK_SENT("MODE #test +h bob");

    CMD_SRV("/halfop bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"halfop\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/dehalfop");
    CHECK_SENT("MODE #test -h alice");

    CMD_CHAN("/dehalfop bob helen");
    CHECK_SENT("MODE #test -h helen");

    CMD_SRV("/dehalfop helen");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"dehalfop\" command can only be executed in a "
                    "channel buffer");
}

/*
 * Test functions:
 *   irc_command_mode_masks
 *   irc_command_ban
 *   irc_command_unban
 *   irc_command_quiet
 *   irc_command_unquiet
 */

TEST(IrcCommandWithServer, ModeMasks)
{
    /* Nick is replaced by the default ban mask (if host is known). */
    CMD_CHAN("/ban bob carol x!y@z");
    CHECK_SENT("MODE #test +bbb *!user_b@host_b carol x!y@z");

    /* Max 3 modes per message (option MODES of server). */
    CMD_CHAN("/ban a b c d e");
    CHECK_SENT("MODE #test +bbb a b c\n"
               "MODE #test +bb d e");

    /* List of bans. */
    CMD_CHAN("/ban");
    CHECK_SENT("MODE #test +b");
    CMD_SRV("/ban #test");
    CHECK_SENT("MODE #test +b");

    CMD_CHAN("/ban bob");
    CHECK_SENT("MODE #test +b *!user_b@host_b");
    CMD_SRV("/ban #test x!y@z");
    CHECK_SENT("MODE #test +b x!y@z");

    /* Server buffer without channel. */
    CMD_SRV("/ban");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"ban\" command can only be executed in a channel "
                    "buffer");
    CMD_SRV("/ban bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"ban\" command can only be executed in a channel "
                    "buffer");

    /* Bans received from server (numbers are used in /unban). */
    server_recv (":server 367 alice #test ban1!*@* alice 1700000000");
    server_recv (":server 367 alice #test ban2!*@* alice 1700000000");
    server_recv (":server 367 alice #test ban3!*@* alice 1700000000");
    server_recv (":server 368 alice #test :End of channel ban list");

    CMD_CHAN("/unban bob x!y@z");
    CHECK_SENT("MODE #test -bb *!user_b@host_b x!y@z");

    CMD_CHAN("/unban 1 3");
    CHECK_SENT("MODE #test -bb ban1!*@* ban3!*@*");
    CMD_CHAN("/unban 1-3");
    CHECK_SENT("MODE #test -bbb ban1!*@* ban2!*@* ban3!*@*");

    /* Unknown number: sent as-is. */
    CMD_CHAN("/unban 9");
    CHECK_SENT("MODE #test -b 9");

    CMD_SRV("/unban #test x!y@z");
    CHECK_SENT("MODE #test -b x!y@z");

    CMD_SRV("/unban x!y@z");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"unban\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/quiet");
    CHECK_SENT("MODE #test +q");

    CMD_CHAN("/quiet bob x!y@z");
    CHECK_SENT("MODE #test +qq *!user_b@host_b x!y@z");
    CMD_SRV("/quiet #test x!y@z");
    CHECK_SENT("MODE #test +q x!y@z");

    CMD_SRV("/quiet x!y@z");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"quiet\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/unquiet bob x!y@z");
    CHECK_SENT("MODE #test -qq *!user_b@host_b x!y@z");
    CMD_SRV("/unquiet #test x!y@z");
    CHECK_SENT("MODE #test -q x!y@z");

    CMD_SRV("/unquiet x!y@z");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"unquiet\" command can only be executed in a "
                    "channel buffer");

    /* Mode not supported by server. */
    server_recv (":server 005 alice CHANMODES=beI,k,l,imnpst "
                 ":are supported");
    CMD_CHAN("/quiet x");
    CHECK_SENT("");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: cannot execute command /quiet, channel mode "
                         "\"q\" is not supported by server",
                         NULL));
}

/*
 * Test functions:
 *   irc_command_kick_channel
 *   irc_command_kick
 *   irc_command_kickban
 *   irc_command_send_ban
 */

TEST(IrcCommandWithServer, Kick)
{
    /* Default kick message (option msg_kick). */
    config_file_option_set (server->options[IRC_SERVER_OPTION_MSG_KICK],
                            "${nick} kicks ${target} from ${channel}", 1);
    CMD_CHAN("/kick bob");
    CHECK_SENT("KICK #test bob :alice kicks bob from #test");
    CMD_CHAN("/kick bob you are out");
    CHECK_SENT("KICK #test bob :you are out");
    config_file_option_reset (server->options[IRC_SERVER_OPTION_MSG_KICK], 1);

    CMD_CHAN("/kick bob");
    CHECK_SENT("KICK #test bob");
    CMD_CHAN("/kick bob reason");
    CHECK_SENT("KICK #test bob :reason");
    CMD_SRV("/kick #test bob reason");
    CHECK_SENT("KICK #test bob :reason");

    CMD_SRV("/kick bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"kick\" command can only be executed in a channel "
                    "buffer");

    CMD_CHAN("/kickban bob reason");
    CHECK_SENT("MODE #test +b *!user_b@host_b\n"
               "KICK #test bob :reason");

    /* Nick with host: host is banned. */
    CMD_CHAN("/kickban bob!user@host");
    CHECK_SENT("MODE #test +b *!user@host\n"
               "KICK #test bob");
    CMD_SRV("/kickban #test bob@host");
    CHECK_SENT("MODE #test +b *!bob@host\n"
               "KICK #test bob");

    /* Mask must begin with a nick. */
    CMD_CHAN("/kickban *!*@host");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: mask must begin with nick");

    CMD_SRV("/kickban bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"kickban\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/kickban bob");
    CHECK_SENT("MODE #test +b *!user_b@host_b\n"
               "KICK #test bob");

    /* Nick without host: nick is used. */
    CMD_CHAN("/kickban carol");
    CHECK_SENT("MODE #test +b carol\n"
               "KICK #test carol");
}

/*
 * Test functions:
 *   irc_command_invite
 *   irc_command_topic
 *   irc_command_knock
 */

TEST(IrcCommandWithServer, InviteTopicKnock)
{
    CMD_CHAN("/invite bob");
    CHECK_SENT("INVITE bob #test");
    CMD_CHAN("/invite bob carol");
    CHECK_SENT("INVITE bob #test\n"
               "INVITE carol #test");
    CMD_SRV("/invite bob carol #other");
    CHECK_SENT("INVITE bob #other\n"
               "INVITE carol #other");

    CMD_SRV("/invite bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"invite\" command can only be executed in a "
                    "channel buffer");
    CMD_SRV("/invite bob carol");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"invite\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/topic");
    CHECK_SENT("TOPIC #test");
    CMD_CHAN("/topic new topic");
    CHECK_SENT("TOPIC #test :new topic");
    CMD_CHAN("/topic -delete");
    CHECK_SENT("TOPIC #test :");
    CMD_SRV("/topic #test");
    CHECK_SENT("TOPIC #test");
    CMD_SRV("/topic #test other topic");
    CHECK_SENT("TOPIC #test :other topic");

    CMD_SRV("/topic new topic");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"topic\" command can only be executed in a "
                    "channel buffer");

    CMD_SRV("/knock #secret");
    CHECK_SENT("KNOCK #secret");
    CMD_SRV("/knock #secret please let me in");
    CHECK_SENT("KNOCK #secret :please let me in");
}

/*
 * Test functions:
 *   irc_command_cycle
 *   irc_command_names
 *   irc_command_remove
 */

TEST(IrcCommandWithServer, CycleNamesRemove)
{
    /* Default part message (option msg_part). */
    config_file_option_set (server->options[IRC_SERVER_OPTION_MSG_PART],
                            "bye from ${channel}", 1);
    CMD_CHAN("/cycle");
    CHECK_SENT("PART #test :bye from #test");
    LONGS_EQUAL(1, channel->cycle);
    channel->cycle = 0;

    config_file_option_set (server->options[IRC_SERVER_OPTION_MSG_PART],
                            "", 1);
    CMD_CHAN("/cycle");
    CHECK_SENT("PART #test");
    LONGS_EQUAL(1, channel->cycle);
    channel->cycle = 0;

    CMD_CHAN("/cycle see you");
    CHECK_SENT("PART #test :see you");
    channel->cycle = 0;

    CMD_SRV("/cycle #test,#other bye");
    CHECK_SENT("PART #test,#other :bye");
    LONGS_EQUAL(1, channel->cycle);
    channel->cycle = 0;

    CMD_SRV("/cycle");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"part\" command cannot be executed on a server "
                    "buffer");
    CMD_SRV("/cycle bye");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"cycle\" command cannot be executed on a server "
                    "buffer");

    config_file_option_reset (server->options[IRC_SERVER_OPTION_MSG_PART], 1);

    CMD_CHAN("/names");
    CHECK_SENT("NAMES #test");
    CMD_SRV("/names #test,#other");
    CHECK_SENT("NAMES #test,#other");

    /* Filter on nick prefix. */
    CMD_CHAN("/names -o");
    CHECK_SENT("NAMES #test");
    STRCMP_EQUAL("o", (const char *)hashtable_get (
                     server->names_channel_filter, "#test"));
    CMD_SRV("/names -count #test");
    CHECK_SENT("NAMES #test");
    STRCMP_EQUAL("#", (const char *)hashtable_get (
                     server->names_channel_filter, "#test"));

    CMD_SRV("/names");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"names\" command can only be executed in a "
                    "channel buffer");

    CMD_CHAN("/remove bob");
    CHECK_SENT("REMOVE #test bob");
    CMD_CHAN("/remove bob go away");
    CHECK_SENT("REMOVE #test bob :go away");
    CMD_SRV("/remove #test bob");
    CHECK_SENT("REMOVE #test bob");

    CMD_SRV("/remove bob");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"remove\" command can only be executed in a "
                    "channel buffer");
}

/*
 * Test functions:
 *   irc_command_display_away
 *   irc_command_away_server
 *   irc_command_away
 *   irc_command_run_away
 */

TEST(IrcCommandWithServer, Away)
{
    struct t_gui_buffer *ptr_buffer;

    /* Away with message displayed locally (default). */
    CMD_CHAN("/away gone fishing");
    CHECK_SENT("AWAY :gone fishing");
    LONGS_EQUAL(1, server->is_away);
    STRCMP_EQUAL("gone fishing", server->away_message);
    CHECK(server->away_time > 0);
    CHECK(record_search (CHAN_BUFFER, "", "[alice away: gone fishing]",
                         NULL));

    /* Back. */
    CMD_CHAN("/away");
    CHECK_SENT("AWAY");
    LONGS_EQUAL(0, server->is_away);
    POINTERS_EQUAL(NULL, server->away_message);
    LONGS_EQUAL(0, server->away_time);
    CHECK(record_search_msg_regex (CHAN_BUFFER,
                                   "^\\[alice back: gone 00:00:0[0-9]\\]$"));

    /* Away message sent as action to channels. */
    config_file_option_set (irc_config_look_display_away, "channel", 1);
    CMD_SRV("/away busy");
    CHECK_SENT("AWAY :busy\n"
               "PRIVMSG #test :\001ACTION is away: busy\001");
    CMD_SRV("/away");
    CHECK(strncmp (*sent,
                   "AWAY\nPRIVMSG #test :\001ACTION is back (gone 00:00:0",
                   48) == 0);

    /* Nothing displayed or sent to channels. */
    config_file_option_set (irc_config_look_display_away, "off", 1);
    CMD_SRV("/away busy");
    CHECK_SENT("AWAY :busy");
    CMD_SRV("/away");
    CHECK_SENT("AWAY");
    config_file_option_reset (irc_config_look_display_away, 1);

    /* All servers. */
    CMD_CHAN("/away -all brb");
    CHECK_SENT("AWAY :brb");
    LONGS_EQUAL(1, server->is_away);
    CMD_CHAN("/away -all");
    CHECK_SENT("AWAY");
    LONGS_EQUAL(0, server->is_away);

    /* Callback of hook "command_run" on /away. */
    ptr_buffer = gui_buffer_search ("irc", "server." IRC_FAKE_SERVER);
    CHECK(ptr_buffer);
    string_dyn_copy (sent, NULL);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_command_run_away (NULL, NULL, ptr_buffer, "/away later"));
    CHECK_SENT("AWAY :later");
    string_dyn_copy (sent, NULL);
    irc_command_away_server (server, NULL, 0);
    CHECK_SENT("AWAY");

    /* Away on server not connected: message stored for next connection. */
    run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
    string_dyn_copy (sent, NULL);
    record_start ();
    irc_command_away_server (server, "later", 0);
    record_stop ();
    CHECK_SENT("");
    STRCMP_EQUAL("later", server->away_message);
    CHECK(record_search (SRV_BUFFER, "", "irc: future away: later", NULL));
    record_start ();
    irc_command_away_server (server, NULL, 0);
    record_stop ();
    POINTERS_EQUAL(NULL, server->away_message);
    CHECK(record_search (SRV_BUFFER, "", "irc: future away removed", NULL));

    /* Invalid server. */
    irc_command_away_server (NULL, "test", 0);
}

/*
 * Test functions:
 *   irc_send_nick_server
 *   irc_command_nick
 */

TEST(IrcCommandWithServer, Nick)
{
    CMD_SRV("/nick alice2");
    CHECK_SENT("NICK alice2");
    CMD_CHAN("/nick alice:2");
    CHECK_SENT("NICK :alice:2");
    CMD_CHAN("/nick -all alice3");
    CHECK_SENT("NICK alice3");

    /* Invalid arguments. */
    CMD_CHAN("/nick alice2 alice3");
    CHECK_SENT("");

    irc_send_nick_server (NULL, "test");

    /* Server not connected: nick is changed locally. */
    run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
    string_dyn_copy (sent, NULL);
    irc_send_nick_server (server, "alice4");
    CHECK_SENT("");
    STRCMP_EQUAL("alice4", server->nick);
}

/*
 * Test functions:
 *   irc_command_whois
 *   irc_command_whowas
 *   irc_command_who
 *   irc_command_userhost
 *   irc_command_ison
 */

TEST(IrcCommandWithServer, UserInfo)
{
    /* /whois: own nick by default, nick of private buffer. */
    CMD_SRV("/whois");
    CHECK_SENT("WHOIS alice");
    CMD_SRV("/whois bob");
    CHECK_SENT("WHOIS bob");
    CMD_SRV("/whois bob carol");
    CHECK_SENT("WHOIS bob carol");
    server_recv (":bob!user_b@host_b PRIVMSG alice :hi");
    run_command ("irc." IRC_FAKE_SERVER ".bob", "/whois");
    CHECK_SENT("WHOIS bob");

    /* Option irc.network.whois_double_nick. */
    config_file_option_set (irc_config_network_whois_double_nick, "on", 1);
    CMD_SRV("/whois bob");
    CHECK_SENT("WHOIS bob bob");
    CMD_SRV("/whois bob,carol");
    CHECK_SENT("WHOIS bob,carol");
    config_file_option_reset (irc_config_network_whois_double_nick, 1);

    CMD_SRV("/whowas bob");
    CHECK_SENT("WHOWAS bob");
    CMD_SRV("/whowas bob 5");
    CHECK_SENT("WHOWAS bob 5");

    CMD_SRV("/who");
    CHECK_SENT("WHO");
    CMD_SRV("/who #test o");
    CHECK_SENT("WHO #test o");

    CMD_SRV("/userhost bob carol");
    CHECK_SENT("USERHOST bob carol");

    CMD_SRV("/ison bob carol");
    CHECK_SENT("ISON :bob carol");

    /* Missing arguments. */
    CMD_SRV("/whowas");
    CMD_SRV("/userhost");
    CMD_SRV("/ison");
    CHECK_SENT("");
}

/*
 * Test functions:
 *   irc_command_ping
 *   irc_command_pong
 *   irc_command_kill
 *   irc_command_squery
 *   irc_command_setname
 *   irc_command_wallops
 */

TEST(IrcCommandWithServer, MessagesToServer)
{
    CMD_SRV("/ping irc.example.com");
    CHECK_SENT("PING irc.example.com");
    CMD_SRV("/pong irc.example.com");
    CHECK_SENT("PONG irc.example.com");

    CMD_SRV("/kill bob");
    CHECK_SENT("KILL bob");
    CMD_SRV("/kill bob bad behavior");
    CHECK_SENT("KILL bob :bad behavior");

    CMD_SRV("/squery service");
    CHECK_SENT("SQUERY service");
    CMD_SRV("/squery service help me");
    CHECK_SENT("SQUERY service :help me");

    CMD_SRV("/setname Alice Liddell");
    CHECK_SENT("SETNAME :Alice Liddell");

    CMD_SRV("/wallops hello opers");
    CHECK_SENT("WALLOPS :hello opers");

    /* Missing arguments. */
    CMD_SRV("/ping");
    CMD_SRV("/pong");
    CMD_SRV("/kill");
    CMD_SRV("/squery");
    CMD_SRV("/setname");
    CMD_SRV("/wallops");
    CHECK_SENT("");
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

TEST(IrcCommandWithServer, CheckTarget)
{
    const char *commands[] = { "action", "ctcp", "msg", "notice", "query",
                               NULL };
    char command[256], error[256];
    int i;

    LONGS_EQUAL(1, irc_command_check_target (server, "msg", ""));
    LONGS_EQUAL(1, irc_command_check_target (server, "msg", "#test,bob"));
    LONGS_EQUAL(0, irc_command_check_target (server, "msg", "#test\n"));
    LONGS_EQUAL(0, irc_command_check_target (server, "msg", "#test\rJOIN"));

    /* Allow newlines in commands (they are not split in multiple inputs). */
    gui_buffer_set (gui_buffers, "input_multiline", "1");
    gui_buffer_set (server->buffer, "input_multiline", "1");

    for (i = 0; commands[i]; i++)
    {
        snprintf (error, sizeof (error),
                  "irc: newline is not allowed in target of command \"%s\"",
                  commands[i]);
        snprintf (command, sizeof (command),
                  "/%s bob\nJOIN #other hello", commands[i]);
        CMD_SRV(command);
        CHECK_SENT("");
        CHECK_SRV_ERROR(error);
        snprintf (command, sizeof (command),
                  "/%s bob,carol\rJOIN #other hello", commands[i]);
        CMD_SRV(command);
        CHECK_SENT("");
        CHECK_SRV_ERROR(error);
    }
    POINTERS_EQUAL(NULL, irc_channel_search (server, "bob"));

    /* Newline in text is allowed (message received before split). */
    CMD_SRV("/msg bob line1\nline2");
    CHECK_SENT("PRIVMSG bob :line1\nline2");
    CMD_SRV("/notice bob line1\nline2");
    CHECK_SENT("NOTICE bob :line1\nline2");

    gui_buffer_set (gui_buffers, "input_multiline", "0");
    gui_buffer_set (server->buffer, "input_multiline", "0");
}

/*
 * Test functions:
 *   irc_command_wallchops
 */

TEST(IrcCommandWithServer, Wallchops)
{
    /* No WALLCHOPS/STATUSMSG: notice sent to each op (except self). */
    server_recv (":server MODE #test +o bob");
    CMD_CHAN("/wallchops hello ops");
    CHECK_SENT("NOTICE bob :hello ops");
    CHECK(record_search_msg_regex (CHAN_BUFFER, "hello ops"));

    /* STATUSMSG with "@": notice sent to @#channel. */
    server_recv (":server 005 alice STATUSMSG=@+ :are supported");
    CMD_SRV("/wallchops #test hello ops");
    CHECK_SENT("NOTICE @#test :hello ops");

    /* Channel not joined. */
    CMD_SRV("/wallchops #other hello");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: you are not on channel \"#other\"");

    CMD_SRV("/wallchops hello");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"wallchops\" command can only be executed in a "
                    "channel buffer");
}

/*
 * Test functions:
 *   irc_command_admin
 *   irc_command_info
 *   irc_command_links
 *   irc_command_lusers
 *   irc_command_map
 *   irc_command_motd
 *   irc_command_rules
 *   irc_command_service
 *   irc_command_servlist
 *   irc_command_stats
 *   irc_command_summon
 *   irc_command_time
 *   irc_command_trace
 *   irc_command_users
 *   irc_command_version
 */

TEST(IrcCommandWithServer, ServerQueries)
{
    const char *commands[][3] = {
        { "admin", "ADMIN", "ADMIN irc.example.com" },
        { "info", "INFO", "INFO irc.example.com" },
        { "links", "LINKS", "LINKS irc.example.com" },
        { "lusers", "LUSERS", "LUSERS irc.example.com" },
        { "map", "MAP", "MAP irc.example.com" },
        { "motd", "MOTD", "MOTD irc.example.com" },
        { "servlist", "SERVLIST", "SERVLIST irc.example.com" },
        { "stats", "STATS", "STATS irc.example.com" },
        { "time", "TIME", "TIME irc.example.com" },
        { "trace", "TRACE", "TRACE irc.example.com" },
        { "users", "USERS", "USERS irc.example.com" },
        { "version", "VERSION", "VERSION irc.example.com" },
        { NULL, NULL, NULL },
    };
    char str_command[256];
    int i;

    for (i = 0; commands[i][0]; i++)
    {
        snprintf (str_command, sizeof (str_command), "/%s", commands[i][0]);
        CMD_SRV(str_command);
        CHECK_SENT(commands[i][1]);
        snprintf (str_command, sizeof (str_command),
                  "/%s irc.example.com", commands[i][0]);
        CMD_SRV(str_command);
        CHECK_SENT(commands[i][2]);
    }

    /* /rules ignores arguments. */
    CMD_SRV("/rules");
    CHECK_SENT("RULES");

    /* /version for a nick in channel: CTCP VERSION. */
    CMD_CHAN("/version bob");
    CHECK_SENT("PRIVMSG bob :\001VERSION\001");
    CMD_SRV("/version bob");
    CHECK_SENT("VERSION bob");

    CMD_SRV("/service svc 0 * * 0 :info");
    CHECK_SENT("SERVICE svc 0 * * 0 :info");
    CMD_SRV("/summon bob");
    CHECK_SENT("SUMMON bob");

    /* Missing arguments. */
    CMD_SRV("/service");
    CMD_SRV("/summon");
    CHECK_SENT("");
}

/*
 * Test functions:
 *   irc_command_die
 *   irc_command_oper
 *   irc_command_rehash
 *   irc_command_restart
 *   irc_command_sajoin
 *   irc_command_sanick
 *   irc_command_sapart
 *   irc_command_saquit
 *   irc_command_squit
 */

TEST(IrcCommandWithServer, OperCommands)
{
    CMD_SRV("/oper alice secret");
    CHECK_SENT("OPER alice secret");

    CMD_SRV("/die");
    CHECK_SENT("DIE");
    CMD_SRV("/die now");
    CHECK_SENT("DIE now");
    CMD_SRV("/rehash");
    CHECK_SENT("REHASH");
    CMD_SRV("/rehash motd");
    CHECK_SENT("REHASH motd");
    CMD_SRV("/restart");
    CHECK_SENT("RESTART");
    CMD_SRV("/restart now");
    CHECK_SENT("RESTART now");

    CMD_SRV("/sajoin bob #test");
    CHECK_SENT("SAJOIN bob #test");
    CMD_SRV("/sanick bob bob2");
    CHECK_SENT("SANICK bob bob2");
    CMD_SRV("/sapart bob #test");
    CHECK_SENT("SAPART bob #test");
    CMD_SRV("/saquit bob bye bye");
    CHECK_SENT("SAQUIT bob :bye bye");
    CMD_SRV("/squit irc2.example.com");
    CHECK_SENT("SQUIT irc2.example.com");

    /* Missing arguments. */
    CMD_SRV("/oper alice");
    CMD_SRV("/sajoin bob");
    CMD_SRV("/sanick bob");
    CMD_SRV("/sapart bob");
    CMD_SRV("/saquit bob");
    CMD_SRV("/squit");
    CHECK_SENT("");
}

/*
 * Test functions:
 *   irc_command_ignore_display
 *   irc_command_ignore
 */

TEST(IrcCommandWithServer, Ignore)
{
    POINTERS_EQUAL(NULL, irc_ignore_list);

    CMD_SRV("/ignore");
    CHECK(record_search ("core.weechat", "", "irc: no ignore in list", NULL));

    /* Add ignores. */
    CMD_SRV("/ignore add bob");
    CHECK(irc_ignore_list);
    STRCMP_EQUAL("^bob$", irc_ignore_list->mask);
    CHECK(record_search ("core.weechat", "",
                         "  [1] mask: ^bob$ / server: * / channel: *", NULL));
    CMD_SRV("/ignore add toto*!*@host " IRC_FAKE_SERVER " #test");
    CHECK(record_search ("core.weechat", "",
                         "  [2] mask: ^toto.*!.*@host$ / server: "
                         IRC_FAKE_SERVER " / channel: #test",
                         NULL));
    CMD_SRV("/ignore add re:(?i)^carol");
    CHECK(record_search ("core.weechat", "",
                         "  [3] mask: (?i)^^carol$ / server: * / channel: *",
                         NULL));

    /* Ignore already exists, or is replaced. */
    CMD_SRV("/ignore add bob");
    CHECK(record_search ("core.weechat", "=!=", "irc: ignore already exists",
                         NULL));
    CMD_SRV("/ignore addreplace bob");
    CHECK(record_search ("core.weechat", "", "irc: ignore updated:", NULL));

    /* List of ignores. */
    CMD_SRV("/ignore list");
    CHECK(record_search ("core.weechat", "", "irc: ignore list:", NULL));
    LONGS_EQUAL(3, record_count_messages () - 2);

    /* Delete ignores. */
    CMD_SRV("/ignore del 1");
    CHECK(record_search_msg_regex ("core.weechat",
                                   "^irc: ignore \".*\" deleted$"));
    CMD_SRV("/ignore del 99");
    CHECK(record_search ("core.weechat", "=!=", "irc: ignore not found", NULL));
    CMD_SRV("/ignore del abc");
    CHECK(record_search ("core.weechat", "=!=", "irc: wrong ignore number",
                         NULL));
    CMD_SRV("/ignore del -all");
    CHECK(record_search ("core.weechat", "", "irc: all ignores deleted",
                         NULL));
    POINTERS_EQUAL(NULL, irc_ignore_list);
    CMD_SRV("/ignore del -all");
    CHECK(record_search ("core.weechat", "", "irc: no ignore in list", NULL));
}

/*
 * Test functions:
 *   irc_command_display_server
 *   irc_command_server
 */

TEST(IrcCommandWithServer, Server)
{
    struct t_irc_server *ptr_server, *ptr_server2;

    /* List servers. */
    CMD_SRV("/server");
    CHECK(record_search ("core.weechat", "", "All servers:", NULL));
    CHECK(record_search ("core.weechat", "",
                         " * " IRC_FAKE_SERVER " [connected], nick: alice "
                         "(fake), 1 channel, 0 pv",
                         NULL));
    CMD_SRV("/server list -connected fake_c");
    CHECK(record_search ("core.weechat", "",
                         "Connected servers with \"fake_c\":", NULL));
    CMD_SRV("/server list zzz");
    CHECK(record_search ("core.weechat", "", "No server found with \"zzz\"",
                         NULL));
    CMD_SRV("/server list -connected zzz");
    CHECK(record_search ("core.weechat", "",
                         "No connected server found with \"zzz\"", NULL));

    /* Detailed list: passwords are hidden. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_PASSWORD],
                            "secret_pwd", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                            "secret_sasl", 1);
    CMD_SRV("/server listfull " IRC_FAKE_SERVER);
    CHECK(record_search ("core.weechat", "",
                         "Server: " IRC_FAKE_SERVER " [connected], nick: alice "
                         "(fake)",
                         NULL));
    CHECK(record_search ("core.weechat", "",
                         "  password . . . . . . : (hidden)", NULL));
    CHECK(record_search ("core.weechat", "",
                         "  sasl_password. . . . : (hidden)", NULL));
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat", "secret_"));
    config_file_option_reset (server->options[IRC_SERVER_OPTION_PASSWORD], 1);
    config_file_option_reset (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                              1);

    /* Add a server. */
    CMD_SRV("/server add test_srv1 irc.example.com/6697 -tls -nicks=bob");
    ptr_server = irc_server_search ("test_srv1");
    CHECK(ptr_server);
    STRCMP_EQUAL("irc.example.com/6697",
                 CONFIG_STRING(
                     ptr_server->options[IRC_SERVER_OPTION_ADDRESSES]));
    STRCMP_EQUAL("bob",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_NICKS]));
    CHECK(record_search_msg_regex ("core.weechat",
                                   "^irc: server added: test_srv1 -> "
                                   "irc\\.example\\.com/6697 "));
    CMD_SRV("/server add test_srv1 irc.example.com");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"test_srv1\" already exists", NULL));
    CMD_SRV("/server addreplace test_srv1 irc2.example.com");
    CHECK(record_search_msg_regex ("core.weechat",
                                   "^irc: server updated: test_srv1 -> "
                                   "irc2\\.example\\.com/"));
    ptr_server = irc_server_search ("test_srv1");
    CHECK(ptr_server);
    STRCMP_EQUAL("irc2.example.com",
                 CONFIG_STRING(
                     ptr_server->options[IRC_SERVER_OPTION_ADDRESSES]));

    /* Copy a server. */
    CMD_SRV("/server copy test_srv1 test_srv2");
    CHECK(record_search ("core.weechat", "",
                         "irc: server test_srv1 has been copied to test_srv2",
                         NULL));
    CHECK(irc_server_search ("test_srv2"));
    CMD_SRV("/server copy zzz test_srv3");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"zzz\" not found for \"server copy\" "
                         "command",
                         NULL));
    CMD_SRV("/server copy test_srv1 test_srv2");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"test_srv2\" already exists for "
                         "\"server copy\" command",
                         NULL));

    /* Rename a server. */
    CMD_SRV("/server rename test_srv2 test_srv3");
    CHECK(record_search ("core.weechat", "",
                         "irc: server test_srv2 has been renamed to test_srv3",
                         NULL));
    POINTERS_EQUAL(NULL, irc_server_search ("test_srv2"));
    CHECK(irc_server_search ("test_srv3"));
    CMD_SRV("/server rename zzz test_srv4");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"zzz\" not found for \"server rename\" "
                         "command",
                         NULL));
    CMD_SRV("/server rename test_srv1 test_srv3");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"test_srv3\" already exists for "
                         "\"server rename\" command",
                         NULL));

    /* Reorder servers. */
    CMD_SRV("/server reorder test_srv3 test_srv1");
    CHECK(record_search_msg_regex ("core.weechat", "^[0-9]+ servers? moved$"));
    STRCMP_EQUAL("test_srv3", irc_servers->name);
    STRCMP_EQUAL("test_srv1", irc_servers->next_server->name);

    /* Open server buffers. */
    ptr_server = irc_server_search ("test_srv1");
    ptr_server2 = irc_server_search ("test_srv3");
    POINTERS_EQUAL(NULL, ptr_server->buffer);
    CMD_SRV("/server open test_srv1");
    CHECK(ptr_server->buffer);
    POINTERS_EQUAL(NULL, ptr_server2->buffer);
    CMD_SRV("/server open -all");
    CHECK(ptr_server2->buffer);
    CMD_SRV("/server open zzz");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"zzz\" not found for \"server open\" "
                         "command",
                         NULL));

    /* Delete servers. */
    CMD_SRV("/server del " IRC_FAKE_SERVER);
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: you cannot delete server \"" IRC_FAKE_SERVER
                         "\" because you are connected to. Try \"/disconnect "
                         IRC_FAKE_SERVER "\" before.",
                         NULL));
    CMD_SRV("/server del zzz");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"zzz\" not found for \"server del\" "
                         "command",
                         NULL));
    CMD_SRV("/server del test_srv1");
    CHECK(record_search ("core.weechat", "",
                         "irc: server test_srv1 has been deleted", NULL));
    POINTERS_EQUAL(NULL, irc_server_search ("test_srv1"));
    CMD_SRV("/server del test_srv3");
    POINTERS_EQUAL(NULL, irc_server_search ("test_srv3"));

    /* Delete messages in out queues. */
    CMD_SRV("/server deloutq");
    CHECK(record_search_msg_regex ("core.weechat",
                                   "^irc: messages outqueue DELETED"));

    /* Raw buffer, with filter. */
    CMD_SRV("/server raw");
    CHECK(irc_raw_buffer);
    CMD_SRV("/server raw s:" IRC_FAKE_SERVER);
    STRCMP_EQUAL("s:" IRC_FAKE_SERVER, irc_raw_filter);
    irc_raw_set_filter (NULL);
    gui_buffer_close ((struct t_gui_buffer *)irc_raw_buffer);

    /* Jump to server buffer, fake receive without message. */
    CMD_CHAN("/server jump");
    CMD_SRV("/server fakerecv");

    /* Unknown sub-command. */
    CMD_SRV("/server xxx");
    CHECK(record_search_msg_regex ("core.weechat", "^Error with command"));
}

/*
 * Test functions:
 *   irc_command_exec_buffers
 *   irc_command_exec_all_channels
 *   irc_command_allchan
 */

TEST(IrcCommandWithServer, Allchan)
{
    /* Second channel, parted channel and private buffer. */
    server_recv (":alice!user_a@host_a JOIN #test2");
    server_recv (":alice!user_a@host_a JOIN #parted");
    server_recv (":alice!user_a@host_a PART #parted");
    server_recv (":bob!user_b@host_b PRIVMSG alice :hello");
    CHECK(irc_channel_search (server, "#test2"));
    CHECK(irc_channel_search (server, "#parted"));
    POINTERS_EQUAL(NULL, irc_channel_search (server, "#parted")->nicks);
    CHECK(irc_channel_search (server, "bob"));

    /* Missing command. */
    CMD_SRV("/allchan");
    CHECK_SENT("");
    CMD_SRV("/allchan -exclude=#test");
    CHECK_SENT("");

    /* Joined channels (default), with IRC vars replaced. */
    CMD_SRV("/allchan /notice x $server $channel $nick");
    CHECK_SENT("NOTICE x :fake_cmd #test alice\n"
               "NOTICE x :fake_cmd #test2 alice");

    /* Evaluated expression, with pointers to the buffer and channel. */
    CMD_SRV("/allchan /notice x ${buffer.short_name} ${irc_channel.name} "
            "${irc_server.name}");
    CHECK_SENT("NOTICE x :#test #test fake_cmd\n"
               "NOTICE x :#test2 #test2 fake_cmd");

    /* All channels (joined and parted), parted channels only. */
    CMD_SRV("/allchan -all /notice x $channel");
    CHECK_SENT("NOTICE x :#test\n"
               "NOTICE x :#test2\n"
               "NOTICE x :#parted");
    CMD_SRV("/allchan -parted /notice x $channel");
    CHECK_SENT("NOTICE x :#parted");
    CMD_SRV("/allchan -all -parted /notice x $channel");
    CHECK_SENT("NOTICE x :#parted");
    CMD_SRV("/allchan -parted -all /notice x $channel");
    CHECK_SENT("NOTICE x :#test\n"
               "NOTICE x :#test2\n"
               "NOTICE x :#parted");

    /* Excluded channels (case-insensitive, with masks). */
    CMD_SRV("/allchan -exclude=#TEST2 /notice x $channel");
    CHECK_SENT("NOTICE x :#test");
    CMD_SRV("/allchan -exclude=#test* /notice x $channel");
    CHECK_SENT("");
    CMD_SRV("/allchan -all -exclude=#xxx,#test /notice x $channel");
    CHECK_SENT("NOTICE x :#test2\n"
               "NOTICE x :#parted");

    /* Included channels. */
    CMD_SRV("/allchan -include=#test2 /notice x $channel");
    CHECK_SENT("NOTICE x :#test2");
    CMD_SRV("/allchan -include=#xxx /notice x $channel");
    CHECK_SENT("");
    CMD_SRV("/allchan -all -include=*e* /notice x $channel");
    CHECK_SENT("NOTICE x :#test\n"
               "NOTICE x :#test2\n"
               "NOTICE x :#parted");

    /* Current server. */
    CMD_CHAN("/allchan -current /notice x $channel");
    CHECK_SENT("NOTICE x :#test\n"
               "NOTICE x :#test2");
    run_command ("core.weechat", "/allchan -current /notice x $channel");
    CHECK_SENT("");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: command \"allchan\" with option \"-current\" "
                         "must be executed on irc buffer (server, channel or "
                         "private)",
                         NULL));
}

/*
 * Test functions:
 *   irc_command_allpv
 */

TEST(IrcCommandWithServer, Allpv)
{
    server_recv (":bob!user_b@host_b PRIVMSG alice :hello");
    server_recv (":carol!user_c@host_c PRIVMSG alice :hello");
    CHECK(irc_channel_search (server, "bob"));
    CHECK(irc_channel_search (server, "carol"));

    /* Missing command. */
    CMD_SRV("/allpv");
    CHECK_SENT("");
    CMD_SRV("/allpv -include=bob");
    CHECK_SENT("");

    /* All private buffers. */
    CMD_SRV("/allpv /notice x $channel");
    CHECK_SENT("NOTICE x :bob\n"
               "NOTICE x :carol");

    /* Excluded and included nicks. */
    CMD_SRV("/allpv -exclude=BOB /notice x $channel");
    CHECK_SENT("NOTICE x :carol");
    CMD_SRV("/allpv -include=c* /notice x $channel");
    CHECK_SENT("NOTICE x :carol");
    CMD_SRV("/allpv -include=xxx /notice x $channel");
    CHECK_SENT("");

    /* Current server. */
    CMD_CHAN("/allpv -current /notice x $channel");
    CHECK_SENT("NOTICE x :bob\n"
               "NOTICE x :carol");
    run_command ("core.weechat", "/allpv -current /notice x $channel");
    CHECK_SENT("");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: command \"allpv\" with option \"-current\" "
                         "must be executed on irc buffer (server, channel or "
                         "private)",
                         NULL));
}

/*
 * Test functions:
 *   irc_command_exec_all_servers
 *   irc_command_allserv
 */

TEST(IrcCommandWithServer, Allserv)
{
    /* Missing command. */
    CMD_SRV("/allserv");
    CHECK_SENT("");
    CMD_SRV("/allserv -exclude=xxx");
    CHECK_SENT("");

    /* All servers, from any buffer. */
    run_command ("core.weechat", "/allserv /notice x $server $nick");
    CHECK_SENT("NOTICE x :fake_cmd alice");
    CMD_CHAN("/allserv /notice x ${irc_server.name} ${buffer.name}");
    CHECK_SENT("NOTICE x :fake_cmd server.fake_cmd");

    /* Excluded and included servers (case-sensitive, with masks). */
    CMD_SRV("/allserv -exclude=fake_* /notice x $server");
    CHECK_SENT("");
    CMD_SRV("/allserv -exclude=FAKE_CMD /notice x $server");
    CHECK_SENT("NOTICE x :fake_cmd");
    CMD_SRV("/allserv -include=xxx,fake_cmd /notice x $server");
    CHECK_SENT("NOTICE x :fake_cmd");
    CMD_SRV("/allserv -include=FAKE_CMD /notice x $server");
    CHECK_SENT("");
}

/*
 * Test functions:
 *   irc_command_auth
 */

TEST(IrcCommandWithServer, Auth)
{
    /* SASL not enabled and no username/password. */
    CMD_SRV("/auth");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: \"auth\" command can only be executed if SASL is "
                    "enabled via server options \"sasl_*\" (or you must give "
                    "username and password)");

    /* SASL not supported by the server. */
    CMD_SRV("/auth user1 secret");
    CHECK_SENT("");
    CHECK_SRV_ERROR("irc: SASL is not supported by the server");

    /* SASL supported by the server: request capability. */
    hashtable_set (server->cap_ls, "sasl", NULL);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_NONE, server->cap_req_sasl);
    CMD_SRV("/auth user1 secret with spaces");
    CHECK_SENT("CAP REQ sasl");
    STRCMP_EQUAL("user1", server->sasl_temp_username);
    STRCMP_EQUAL("secret with spaces", server->sasl_temp_password);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, server->cap_req_sasl);
    server->cap_req_sasl = IRC_SERVER_CAP_REQ_SASL_NONE;

    /* SASL capability enabled: authenticate. */
    hashtable_set (server->cap_list, "sasl", NULL);
    CMD_SRV("/auth user2 secret2");
    CHECK_SENT("AUTHENTICATE PLAIN");
    STRCMP_EQUAL("user2", server->sasl_temp_username);
    STRCMP_EQUAL("secret2", server->sasl_temp_password);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, server->sasl_scram_status);

    /* SASL options of the server, SCRAM mechanism. */
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_USERNAME],
                            "user3", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                            "secret3", 1);
    config_file_option_set (server->options[IRC_SERVER_OPTION_SASL_MECHANISM],
                            "scram-sha-256", 1);
    server->sasl_scram_client_first = strdup ("n=user3,r=nonce");
    CMD_SRV("/auth");
    CHECK_SENT("AUTHENTICATE SCRAM-SHA-256");
    POINTERS_EQUAL(NULL, server->sasl_temp_username);
    POINTERS_EQUAL(NULL, server->sasl_temp_password);
    POINTERS_EQUAL(NULL, server->sasl_scram_client_first);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_REQUESTED, server->sasl_scram_status);
    server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_NONE;
    config_file_option_reset (server->options[IRC_SERVER_OPTION_SASL_USERNAME],
                              1);
    config_file_option_reset (server->options[IRC_SERVER_OPTION_SASL_PASSWORD],
                              1);
    config_file_option_reset (server->options[IRC_SERVER_OPTION_SASL_MECHANISM],
                              1);
}

/*
 * Test functions:
 *   irc_command_autojoin
 */

TEST(IrcCommandWithServer, Autojoin)
{
    struct t_config_option *ptr_option;

    ptr_option = server->options[IRC_SERVER_OPTION_AUTOJOIN];

    /* Missing argument. */
    CMD_CHAN("/autojoin");
    CHECK(record_search_msg_regex ("core.weechat", "^Too few arguments"));

    /* Add current channel. */
    CMD_CHAN("/autojoin add");
    STRCMP_EQUAL("#test", CONFIG_STRING(ptr_option));
    CHECK(record_search (SRV_BUFFER, "",
                         "Autojoin changed from empty value to \"#test\"",
                         NULL));

    /* Add current channel again: no change. */
    CMD_CHAN("/autojoin add");
    STRCMP_EQUAL("#test", CONFIG_STRING(ptr_option));
    POINTERS_EQUAL(NULL, record_search_msg_regex (SRV_BUFFER, "^Autojoin"));

    /* Add current channel in server buffer. */
    CMD_SRV("/autojoin add");
    CHECK_SRV_ERROR("irc: \"autojoin add\" command can only be executed in a "
                    "channel buffer");

    /* Add channels, raw channels with keys. */
    CMD_SRV("/autojoin add #zzz #aaa");
    STRCMP_EQUAL("#test,#zzz,#aaa", CONFIG_STRING(ptr_option));
    CHECK(record_search (SRV_BUFFER, "",
                         "Autojoin changed from \"#test\" to "
                         "\"#test,#zzz,#aaa\"",
                         NULL));
    CMD_SRV("/autojoin addraw");
    CHECK(record_search_msg_regex ("core.weechat", "^Too few arguments"));
    CMD_SRV("/autojoin addraw #key1,#bbb key1");
    STRCMP_EQUAL("#key1,#test,#zzz,#aaa,#bbb key1",
                 CONFIG_STRING(ptr_option));

    /* Sort channels: alphabetically (default) or by buffer number. */
    CMD_SRV("/autojoin sort");
    STRCMP_EQUAL("#key1,#aaa,#bbb,#test,#zzz key1", CONFIG_STRING(ptr_option));
    CMD_SRV("/autojoin sort buffer");
    STRCMP_EQUAL("#key1,#test,#aaa,#bbb,#zzz key1", CONFIG_STRING(ptr_option));

    /* Delete channels. */
    CMD_SRV("/autojoin del #aaa #key1 #xxx");
    STRCMP_EQUAL("#test,#bbb,#zzz", CONFIG_STRING(ptr_option));
    CMD_CHAN("/autojoin del");
    STRCMP_EQUAL("#bbb,#zzz", CONFIG_STRING(ptr_option));
    CMD_SRV("/autojoin del");
    CHECK_SRV_ERROR("irc: \"autojoin del\" command can only be executed in a "
                    "channel buffer");

    /* Join channels. */
    CMD_SRV("/autojoin join");
    CHECK_SENT("JOIN #bbb,#zzz");

    /* Apply currently joined channels. */
    CMD_SRV("/autojoin apply");
    STRCMP_EQUAL("#test", CONFIG_STRING(ptr_option));

    /* Unknown sub-command: no change. */
    CMD_SRV("/autojoin xxx");
    STRCMP_EQUAL("#test", CONFIG_STRING(ptr_option));

    config_file_option_reset (ptr_option, 1);
}

/*
 * Test functions:
 *   irc_command_cap
 */

TEST(IrcCommandWithServer, Cap)
{
    CMD_SRV("/cap");
    CHECK_SENT("CAP LS " IRC_SERVER_VERSION_CAP "\n"
               "CAP LIST");
    CMD_SRV("/cap ls");
    CHECK_SENT("CAP LS " IRC_SERVER_VERSION_CAP);
    CMD_SRV("/cap ls 999");
    CHECK_SENT("CAP LS :999");
    CMD_SRV("/cap list");
    CHECK_SENT("CAP LIST");
    CMD_SRV("/cap req -sasl -away-notify");
    CHECK_SENT("CAP REQ :-sasl -away-notify");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_NONE, server->cap_req_sasl);
    CMD_SRV("/cap req sasl -away-notify");
    CHECK_SENT("CAP REQ :sasl -away-notify");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, server->cap_req_sasl);
    server->cap_req_sasl = IRC_SERVER_CAP_REQ_SASL_NONE;
    CMD_SRV("/cap end");
    CHECK_SENT("CAP END");
}

/*
 * Test functions:
 *   irc_command_dcc
 */

TEST(IrcCommandWithServer, Dcc)
{
    struct t_hook *ptr_hook;
    struct t_hashtable *dcc;

    dcc = hashtable_new (32,
                         WEECHAT_HASHTABLE_STRING,
                         WEECHAT_HASHTABLE_STRING,
                         NULL, NULL);
    CHECK(dcc);

    /* Signal handled before the xfer plugin, which is not called. */
    ptr_hook = hook_signal (NULL, "100000|xfer_add",
                            &test_xfer_add_cb, dcc, NULL);

    /* Missing arguments, unknown action. */
    CMD_SRV("/dcc send");
    CHECK(record_search_msg_regex ("core.weechat", "^Too few arguments"));
    CMD_SRV("/dcc send bob");
    CHECK(record_search_msg_regex ("core.weechat", "^Too few arguments"));
    CMD_SRV("/dcc xxx bob");
    CHECK(record_search_msg_regex ("core.weechat", "^Error with command"));
    LONGS_EQUAL(0, dcc->items_count);

    /* DCC send. */
    CMD_SRV("/dcc send bob /path/to/my file.txt");
    STRCMP_EQUAL("irc", (const char *)hashtable_get (dcc, "plugin_name"));
    STRCMP_EQUAL(IRC_FAKE_SERVER,
                 (const char *)hashtable_get (dcc, "plugin_id"));
    STRCMP_EQUAL("file_send_passive",
                 (const char *)hashtable_get (dcc, "type_string"));
    STRCMP_EQUAL("dcc", (const char *)hashtable_get (dcc, "protocol_string"));
    STRCMP_EQUAL("bob", (const char *)hashtable_get (dcc, "remote_nick"));
    STRCMP_EQUAL("alice", (const char *)hashtable_get (dcc, "local_nick"));
    STRCMP_EQUAL("/path/to/my file.txt",
                 (const char *)hashtable_get (dcc, "filename"));
    POINTERS_EQUAL(NULL, record_search_msg_regex (SRV_BUFFER, "DCC"));

    /* DCC chat. */
    hashtable_remove_all (dcc);
    CMD_SRV("/dcc chat bob");
    STRCMP_EQUAL("chat_send", (const char *)hashtable_get (dcc, "type_string"));
    STRCMP_EQUAL("bob", (const char *)hashtable_get (dcc, "remote_nick"));
    STRCMP_EQUAL("alice", (const char *)hashtable_get (dcc, "local_nick"));
    STRCMP_EQUAL("irc." IRC_FAKE_SERVER ".bob",
                 (const char *)hashtable_get (dcc, "charset_modifier"));
    POINTERS_EQUAL(NULL, hashtable_get (dcc, "filename"));

    unhook (ptr_hook);

    hashtable_free (dcc);
}

/*
 * Test functions:
 *   irc_command_connect_one_server
 *   irc_command_connect_apply_options
 *   irc_command_connect
 */

TEST(IrcCommandWithServer, Connect)
{
    struct t_irc_server *ptr_server;

    /* Options of command are not server options: no warning. */
    run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
    LONGS_EQUAL(0, server->is_connected);
    CMD_SRV("/connect " IRC_FAKE_SERVER " -nojoin -switch -nicks=bob");
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "unknown option"));
    LONGS_EQUAL(1, server->disable_autojoin);
    STRCMP_EQUAL("bob",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NICKS]));

    /* Unknown server option. */
    run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
    CMD_SRV("/connect " IRC_FAKE_SERVER " -nojoin -unknown");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: warning: unknown option \"-unknown\" for "
                         "server \"" IRC_FAKE_SERVER "\"",
                         NULL));
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat",
                                                  "unknown option \"-nojoin"));

    /* Option "-nojoin" is unknown in command /server. */
    CMD_SRV("/server add test_srv1 fake:127.0.0.1 -nojoin");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: warning: unknown option \"-nojoin\" for "
                         "server \"test_srv1\"",
                         NULL));
    CMD_SRV("/server del test_srv1");

    /* New server with URL. */
    CMD_SRV("/connect irc://test_url/test -addresses=fake:127.0.0.1 -nojoin");
    ptr_server = irc_server_search ("test_url");
    CHECK(ptr_server);
    STRCMP_EQUAL("#test",
                 CONFIG_STRING(
                     ptr_server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    LONGS_EQUAL(1, ptr_server->disable_autojoin);
    run_cmd_quiet ("/mute /disconnect test_url");
    run_cmd_quiet ("/mute /server del test_url");

    /* New server with addresses. */
    CMD_SRV("/connect fake:127.0.0.1,fake:127.0.0.2 -nojoin -switch");
    ptr_server = irc_server_search ("fake:127.0.0.1,fake:127.0.0.2");
    CHECK(ptr_server);
    LONGS_EQUAL(1, ptr_server->disable_autojoin);
    LONGS_EQUAL(1, ptr_server->index_current_address);
    run_cmd_quiet ("/mute /disconnect fake:127.0.0.1,fake:127.0.0.2");
    run_cmd_quiet ("/mute /server del fake:127.0.0.1,fake:127.0.0.2");
}

/*
 * Test functions:
 *   irc_command_reconnect_one_server
 *   irc_command_reconnect
 */

TEST(IrcCommandWithServer, Reconnect)
{
    LONGS_EQUAL(0, irc_command_reconnect_one_server (NULL, 0, 0));

    /* Server not found. */
    CMD_SRV("/reconnect zzz");
    CHECK(record_search ("core.weechat", "=!=",
                         "irc: server \"zzz\" not found", NULL));
    LONGS_EQUAL(1, server->is_connected);

    /* Reconnect current server, without autojoin. */
    CMD_SRV("/reconnect -nojoin");
    CHECK(strncmp (*sent, "QUIT", 4) == 0);
    LONGS_EQUAL(1, server->disable_autojoin);
    LONGS_EQUAL(0, server->reconnect_delay);
    LONGS_EQUAL(0, server->reconnect_start);

    /* Reconnect server by name, then all servers. */
    CMD_CHAN("/reconnect " IRC_FAKE_SERVER);
    LONGS_EQUAL(0, server->disable_autojoin);
    CMD_SRV("/reconnect -all -switch");
    LONGS_EQUAL(0, server->disable_autojoin);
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
 *   irc_command_action
 */

TEST(IrcCommand, Action)
{
    /* TODO: write tests */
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
 *   irc_command_msg
 */

TEST(IrcCommand, Msg)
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
    struct t_irc_server *server;

    run_cmd_quiet ("/mute /server add test_notify 127.0.0.1");
    server = irc_server_search ("test_notify");
    CHECK(server);

    /* Add a single nick. */
    run_cmd_quiet ("/mute /notify add nick1 test_notify");
    LONGS_EQUAL(1, server->notify_count);
    CHECK(irc_notify_search (server, "nick1"));
    LONGS_EQUAL(0, irc_notify_search (server, "nick1")->check_away);

    /* Add multiple nicks, including one already existing. */
    run_cmd_quiet ("/mute /notify add nick2,nick1,nick3 test_notify");
    LONGS_EQUAL(3, server->notify_count);
    CHECK(irc_notify_search (server, "nick2"));
    CHECK(irc_notify_search (server, "nick3"));
    STRCMP_EQUAL("nick1,nick2,nick3",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NOTIFY]));

    /* Add multiple nicks with empty items. */
    run_cmd_quiet ("/mute /notify add ,nick4,, test_notify");
    LONGS_EQUAL(4, server->notify_count);
    CHECK(irc_notify_search (server, "nick4"));

    /* Add or replace multiple nicks, including one not existing. */
    run_cmd_quiet ("/mute /notify addreplace nick1,nick5 test_notify -away");
    LONGS_EQUAL(5, server->notify_count);
    LONGS_EQUAL(1, irc_notify_search (server, "nick1")->check_away);
    LONGS_EQUAL(0, irc_notify_search (server, "nick2")->check_away);
    LONGS_EQUAL(0, irc_notify_search (server, "nick3")->check_away);
    LONGS_EQUAL(0, irc_notify_search (server, "nick4")->check_away);
    LONGS_EQUAL(1, irc_notify_search (server, "nick5")->check_away);
    STRCMP_EQUAL("nick2,nick3,nick4,nick1 away,nick5 away",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NOTIFY]));
    run_cmd_quiet ("/mute /notify del nick5 test_notify");
    LONGS_EQUAL(4, server->notify_count);

    /* Delete a single nick. */
    run_cmd_quiet ("/mute /notify del nick2 test_notify");
    LONGS_EQUAL(3, server->notify_count);
    POINTERS_EQUAL(NULL, irc_notify_search (server, "nick2"));

    /* Delete multiple nicks, including one not found. */
    run_cmd_quiet ("/mute /notify del nick1,unknown,nick4 test_notify");
    LONGS_EQUAL(1, server->notify_count);
    POINTERS_EQUAL(NULL, irc_notify_search (server, "nick1"));
    POINTERS_EQUAL(NULL, irc_notify_search (server, "nick4"));
    CHECK(irc_notify_search (server, "nick3"));
    STRCMP_EQUAL("nick3",
                 CONFIG_STRING(server->options[IRC_SERVER_OPTION_NOTIFY]));

    run_cmd_quiet ("/mute /notify add nick5 test_notify");
    run_cmd_quiet ("/mute /notify add nick6 test_notify");
    LONGS_EQUAL(3, server->notify_count);

    /* Delete multiple nicks with empty items. */
    run_cmd_quiet ("/mute /notify del ,nick5,,nick6, test_notify");
    LONGS_EQUAL(1, server->notify_count);

    /* Delete all nicks. */
    run_cmd_quiet ("/mute /notify del -all test_notify");
    LONGS_EQUAL(0, server->notify_count);

    run_cmd_quiet ("/mute /server del test_notify");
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
 *   irc_command_query
 */

TEST(IrcCommand, Query)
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
 *   irc_command_samode
 */

TEST(IrcCommand, Samode)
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
