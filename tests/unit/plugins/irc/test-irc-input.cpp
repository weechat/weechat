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
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-input.h"
#include "src/plugins/irc/irc-list.h"
#include "src/plugins/irc/irc-raw.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/logger/logger-config.h"

extern int irc_input_data (struct t_gui_buffer *buffer,
                           const char *input_data, int flags,
                           int force_user_message);
extern void irc_input_send_user_message (struct t_gui_buffer *buffer,
                                         int flags, const char *tags,
                                         char *message);
extern char *irc_raw_filter;
extern const char *irc_server_send_default_tags;
}

#define IRC_FAKE_SERVER "fake_input"
#define SRV_BUFFER "irc.server." IRC_FAKE_SERVER
#define CHAN_BUFFER "irc." IRC_FAKE_SERVER ".#test"
#define PV_BUFFER "irc." IRC_FAKE_SERVER ".bob"

#define TAGS_MSG "irc_privmsg,self_msg,notify_none,no_highlight,"      \
    "prefix_nick_white,nick_alice,log1"
#define TAGS_ACTION "irc_privmsg,irc_action,self_msg,notify_none,"      \
    "no_highlight,nick_alice,log1"

/* Check messages sent to the server (separated by "\n"). */
#define CHECK_SENT(__messages)                                          \
    STRCMP_EQUAL(__messages, *sent);

/* Check a message displayed in a buffer. */
#define CHECK_MSG(__buffer, __prefix, __message, __tags)                \
    RECORD_CHECK_MSG(__buffer, __prefix, __message, __tags);

TEST_GROUP(IrcInput)
{
};

TEST_GROUP(IrcInputWithServer)
{
    struct t_irc_server *server = NULL;
    struct t_irc_channel *channel = NULL;
    struct t_irc_channel *channel_pv = NULL;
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

    void server_recv (const char *message)
    {
        char str_command[8192];

        snprintf (str_command, sizeof (str_command),
                  "/command -buffer " SRV_BUFFER " irc "
                  "/server fakerecv \"%s\"",
                  message);
        run_cmd_quiet (str_command);
    }

    /* Count messages displayed in a buffer. */
    int count_msg (const char *buffer_name)
    {
        struct t_hashtable *ptr_msg;
        int i, size, count;

        count = 0;
        size = arraylist_size (recorded_messages);
        for (i = 0; i < size; i++)
        {
            ptr_msg = (struct t_hashtable *)arraylist_get (recorded_messages,
                                                           i);
            if (strcmp ((const char *)hashtable_get (ptr_msg, "buffer_name"),
                        buffer_name) == 0)
            {
                count++;
            }
        }
        return count;
    }

    /* Reset messages sent and start recording messages displayed. */
    void reset ()
    {
        string_dyn_copy (sent, NULL);
        record_stop ();
        record_start ();
    }

    /* Send input data to a buffer. */
    void input (struct t_gui_buffer *buffer, const char *input_data,
                int force_user_message)
    {
        reset ();
        LONGS_EQUAL(WEECHAT_RC_OK,
                    irc_input_data (buffer, input_data,
                                    IRC_SERVER_SEND_OUTQ_PRIO_HIGH,
                                    force_user_message));
    }

    /* Send signal "irc_input_send". */
    void input_send (const char *signal_data)
    {
        reset ();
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
        server_recv (":server 005 alice MODES=3 PREFIX=(ohv)@%+ "
                     "CHANMODES=beIq,k,l,imnpst CHANTYPES=# "
                     ":are supported");
        server_recv (":alice!user_a@host_a JOIN #test");
        server_recv (":server 353 alice = #test :@alice bob");
        server_recv (":server 366 alice #test :End of /NAMES list");
        server_recv (":bob!user_b@host_b PRIVMSG alice :hi");
        channel = irc_channel_search (server, "#test");
        CHECK(channel);
        channel_pv = irc_channel_search (server, "bob");
        CHECK(channel_pv);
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
        channel_pv = NULL;
        string_dyn_free (sent, 1);
        sent = NULL;
        config_file_option_reset (logger_config_look_backlog, 1);
        config_file_option_reset (irc_config_network_send_unknown_commands, 1);
        config_file_option_reset (irc_config_network_colors_send, 1);
    }
};

/*
 * Test functions:
 *   irc_input_user_message_display
 */

TEST(IrcInput, UserMessageDisplay)
{
    /* Invalid arguments: nothing displayed. */
    record_start ();
    irc_input_user_message_display (NULL, 0, 0, NULL, "#test", NULL,
                                    "privmsg", NULL, "test", 1);
    RECORD_CHECK_NO_MSG();
    record_stop ();
}

/*
 * Test functions:
 *   irc_input_user_message_display
 */

TEST(IrcInputWithServer, UserMessageDisplay)
{
    /* Invalid target: nothing displayed. */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, NULL, NULL,
                                    "privmsg", NULL, "test", 1);
    RECORD_CHECK_NO_MSG();

    /* Message to channel. */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "#test", NULL,
                                    "privmsg", NULL, "msg chan", 1);
    CHECK_MSG(CHAN_BUFFER, "@alice", "msg chan", TAGS_MSG);

    /* Message to channel, colors decoded or kept (not decoded). */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "#test", NULL,
                                    "privmsg", NULL, "\002bold", 1);
    CHECK_MSG(CHAN_BUFFER, "@alice", "bold", TAGS_MSG);
    reset ();
    config_file_option_set (irc_config_network_colors_send, "off", 1);
    irc_input_user_message_display (server, 0, 0, NULL, "#test", NULL,
                                    "privmsg", NULL, "\002bold", 1);
    CHECK_MSG(CHAN_BUFFER, "@alice", "bold", TAGS_MSG);
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "#test", NULL,
                                    "privmsg", NULL, "\002bold", 0);
    CHECK_MSG(CHAN_BUFFER, "@alice", "\002bold", TAGS_MSG);
    config_file_option_reset (irc_config_network_colors_send, 1);

    /* Message to channel not joined: displayed on server buffer. */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "#other", NULL,
                                    "privmsg", NULL, "msg other", 1);
    CHECK_MSG(SRV_BUFFER, "--", "Msg(alice) -> #other: msg other",
              "irc_privmsg,self_msg,notify_none,no_highlight,nick_alice,"
              "log1");

    /* Message to nick (private buffer). */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "bob", NULL,
                                    "privmsg", NULL, "msg pv", 1);
    CHECK_MSG(PV_BUFFER, "alice", "msg pv", TAGS_MSG);

    /* Action with empty text. */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "#test", NULL,
                                    "privmsg", "action", "", 1);
    CHECK_MSG(CHAN_BUFFER, " *", "alice", TAGS_ACTION);

    /* Action to channel not joined: displayed on server buffer. */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "#other", NULL,
                                    "privmsg", "action", "is testing", 1);
    CHECK_MSG(SRV_BUFFER, "--", "Action -> #other: alice is testing",
              TAGS_ACTION);

    /* CTCP. */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "bob", NULL,
                                    "privmsg", "version", "", 1);
    CHECK_MSG(PV_BUFFER, "--", "CTCP query to bob: version",
              "irc_privmsg,irc_ctcp,self_msg,notify_none,no_highlight,"
              "nick_alice,log1");

    /* Hidden password. */
    reset ();
    irc_input_user_message_display (server, 0, 0, NULL, "nickserv", NULL,
                                    "privmsg", NULL, "identify secret", 1);
    CHECK_MSG(SRV_BUFFER, "--", "Msg(alice) -> nickserv: identify ******",
              "irc_privmsg,self_msg,notify_none,no_highlight,nick_alice,"
              "log1");
}

/*
 * Test functions:
 *   irc_input_send_user_message
 */

TEST(IrcInputWithServer, SendUserMessage)
{
    char message[4096], *msg;

    /* Invalid arguments: nothing sent. */
    reset ();
    irc_input_send_user_message (NULL, 0, NULL, NULL);
    irc_input_send_user_message (server->buffer, 0, NULL, NULL);
    snprintf (message, sizeof (message), "test");
    irc_input_send_user_message (server->buffer, 0, NULL, message);
    irc_input_send_user_message (channel->buffer, 0, NULL, NULL);
    message[0] = '\0';
    irc_input_send_user_message (channel->buffer, 0, NULL, message);
    CHECK_SENT("");
    RECORD_CHECK_NO_MSG();

    /* Message. */
    reset ();
    snprintf (message, sizeof (message), "msg chan");
    irc_input_send_user_message (channel->buffer, 0, NULL, message);
    CHECK_SENT("PRIVMSG #test :msg chan");
    CHECK_MSG(CHAN_BUFFER, "@alice", "msg chan", TAGS_MSG);

    /* Action. */
    reset ();
    snprintf (message, sizeof (message), "\001ACTION is testing\001");
    irc_input_send_user_message (channel->buffer, 0, NULL, message);
    CHECK_SENT("PRIVMSG #test :\001ACTION is testing\001");
    CHECK_MSG(CHAN_BUFFER, " *", "alice is testing", TAGS_ACTION);
    reset ();
    snprintf (message, sizeof (message), "\001ACTION\001");
    irc_input_send_user_message (channel->buffer, 0, NULL, message);
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_MSG(CHAN_BUFFER, " *", "alice", TAGS_ACTION);

    /* Long message: split in 2 messages (each one is displayed). */
    reset ();
    msg = string_repeat ("abcdefghi ", 60);
    CHECK(msg);
    snprintf (message, sizeof (message), "%s", msg);
    irc_input_send_user_message (channel->buffer, 0, NULL, message);
    snprintf (message, sizeof (message), "PRIVMSG #test :%s", msg);
    free (msg);
    CHECK_SENT(message);
    LONGS_EQUAL(2, count_msg (CHAN_BUFFER));

    /* Message with capability "echo-message": not displayed. */
    reset ();
    hashtable_set (server->cap_list, "echo-message", NULL);
    snprintf (message, sizeof (message), "msg echo");
    irc_input_send_user_message (channel->buffer, 0, NULL, message);
    CHECK_SENT("PRIVMSG #test :msg echo");
    RECORD_CHECK_NO_MSG();
    hashtable_remove (server->cap_list, "echo-message");

    /* Not connected: error. */
    reset ();
    server->is_connected = 0;
    snprintf (message, sizeof (message), "msg not connected");
    irc_input_send_user_message (channel->buffer, 0, NULL, message);
    server->is_connected = 1;
    CHECK_SENT("");
    CHECK_MSG(CHAN_BUFFER, "=!=", "irc: you are not connected to server",
              NULL);
}

/*
 * Test functions:
 *   irc_input_data
 *   irc_input_data_cb
 */

TEST(IrcInputWithServer, Data)
{
    struct t_gui_buffer *ptr_buffer;

    /* Message to channel and nick. */
    input (channel->buffer, "msg chan", 0);
    CHECK_SENT("PRIVMSG #test :msg chan");
    CHECK_MSG(CHAN_BUFFER, "@alice", "msg chan", TAGS_MSG);
    input (channel_pv->buffer, "msg pv", 0);
    CHECK_SENT("PRIVMSG bob :msg pv");
    CHECK_MSG(PV_BUFFER, "alice", "msg pv", TAGS_MSG);

    /* Message with the callback. */
    reset ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_input_data_cb (NULL, NULL, channel->buffer, "msg cb"));
    CHECK_SENT("PRIVMSG #test :msg cb");

    /* Message starting with "/" (escaped with "//"). */
    input (channel->buffer, "//msg slash", 0);
    CHECK_SENT("PRIVMSG #test :/msg slash");

    /* Message starting with "/", forced as user message. */
    input (channel->buffer, "/msg forced", 1);
    CHECK_SENT("PRIVMSG #test :/msg forced");
    input (channel->buffer, "//msg forced", 1);
    CHECK_SENT("PRIVMSG #test ://msg forced");

    /* Colors encoded, or removed if option colors_send is off. */
    input (channel->buffer, "\x02" "bold", 0);
    CHECK_SENT("PRIVMSG #test :\x02" "bold");
    config_file_option_set (irc_config_network_colors_send, "off", 1);
    input (channel->buffer, "\x02" "bold", 0);
    CHECK_SENT("PRIVMSG #test :bold");
    config_file_option_reset (irc_config_network_colors_send, 1);

    /* Text in server buffer: error. */
    input (server->buffer, "msg server", 0);
    CHECK_SENT("");
    CHECK_MSG(SRV_BUFFER, "=!=", "irc: this buffer is not a channel!", NULL);

    /* Unknown command sent to the server. */
    config_file_option_set (irc_config_network_send_unknown_commands, "on", 1);
    input (channel->buffer, "/unknown_cmd arg1 arg2", 0);
    CHECK_SENT("unknown_cmd arg1 arg2");
    RECORD_CHECK_NO_MSG();
    input (server->buffer, "/unknown_cmd arg1", 0);
    CHECK_SENT("unknown_cmd arg1");
    input (channel->buffer, "//msg slash", 0);
    CHECK_SENT("PRIVMSG #test :/msg slash");
    input (channel->buffer, "/msg forced", 1);
    CHECK_SENT("PRIVMSG #test :/msg forced");
    /* Not connected to server: an error is displayed, nothing is sent. */
    string_dyn_copy (sent, NULL);
    server->is_connected = 0;
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_input_data (server->buffer, "/unknown_cmd arg", 0, 0));
    record_stop ();
    server->is_connected = 1;
    CHECK_SENT("");
    LONGS_EQUAL(1, record_count_messages ());
    CHECK_MSG(SRV_BUFFER, "=!=", "irc: you are not connected to server", "");

    config_file_option_reset (irc_config_network_send_unknown_commands, 1);

    /* Raw buffer: set filter, then close buffer with "q". */
    irc_raw_open (0);
    CHECK(irc_raw_buffer);
    input (irc_raw_buffer, "irc_privmsg", 0);
    CHECK_SENT("");
    STRCMP_EQUAL("irc_privmsg", irc_raw_filter);
    input (irc_raw_buffer, "*", 0);
    POINTERS_EQUAL(NULL, irc_raw_filter);
    input (irc_raw_buffer, "q", 0);
    POINTERS_EQUAL(NULL, irc_raw_buffer);
    CHECK_SENT("");

    /* List buffer: refresh with "$", then close buffer with "q". */
    ptr_buffer = irc_list_create_buffer (server);
    CHECK(ptr_buffer);
    server->list->buffer = ptr_buffer;
    input (ptr_buffer, "$", 0);
    CHECK_SENT("LIST");
    input (ptr_buffer, "q", 0);
    POINTERS_EQUAL(NULL, server->list->buffer);
    CHECK_SENT("");
}

/*
 * Test functions:
 *   irc_input_send_cb
 */

TEST(IrcInputWithServer, SendCb)
{
    struct t_hook *hook_irc_out_x;

    /* Invalid data: nothing sent. */
    input_send (NULL);
    input_send ("");
    input_send ("abc");
    input_send (IRC_FAKE_SERVER);
    input_send (IRC_FAKE_SERVER ";#test");
    input_send (IRC_FAKE_SERVER ";#test;");
    input_send (IRC_FAKE_SERVER ";#test;;");
    input_send ("xxx;#test;;;msg unknown server");
    input_send (";#test;;;msg no server");
    CHECK_SENT("");
    RECORD_CHECK_NO_MSG();

    /* Message to channel. */
    input_send (IRC_FAKE_SERVER ";#test;;;msg chan");
    CHECK_SENT("PRIVMSG #test :msg chan");
    CHECK_MSG(CHAN_BUFFER, "@alice", "msg chan", TAGS_MSG);

    /* Message to nick. */
    input_send (IRC_FAKE_SERVER ";bob;;;msg pv");
    CHECK_SENT("PRIVMSG bob :msg pv");
    CHECK_MSG(PV_BUFFER, "alice", "msg pv", TAGS_MSG);

    /* Message with options. */
    input_send (IRC_FAKE_SERVER ";#test;priority_low;;msg low");
    CHECK_SENT("PRIVMSG #test :msg low");
    input_send (IRC_FAKE_SERVER ";#test;priority_high,unknown;;msg high");
    CHECK_SENT("PRIVMSG #test :msg high");
    input_send (IRC_FAKE_SERVER ";#test;priority_low,user_message;;"
                "/msg user");
    CHECK_SENT("PRIVMSG #test :/msg user");


    /* Message starting with "/" (escaped with "//"). */
    input_send (IRC_FAKE_SERVER ";#test;;;//msg slash");
    CHECK_SENT("PRIVMSG #test :/msg slash");
    input_send (IRC_FAKE_SERVER ";#test;user_message;;//msg slash");
    CHECK_SENT("PRIVMSG #test ://msg slash");

    /* Message with tags, default tags are reset after send. */
    input_send (IRC_FAKE_SERVER ";#test;;tag1,tag2;msg tags");
    CHECK_SENT("PRIVMSG #test :msg tags");
    POINTERS_EQUAL(NULL, irc_server_send_default_tags);

    /* Message with ";". */
    input_send (IRC_FAKE_SERVER ";#test;;;msg;with;semicolons");
    CHECK_SENT("PRIVMSG #test :msg;with;semicolons");

    /* Command executed on channel buffer. */
    input_send (IRC_FAKE_SERVER ";#test;;;/topic new topic");
    CHECK_SENT("TOPIC #test :new topic");

    /* Command executed on server buffer (no channel or channel not found). */
    input_send (IRC_FAKE_SERVER ";;;;/join #test2");
    CHECK_SENT("JOIN #test2");
    input_send (IRC_FAKE_SERVER ";#unknown;;;/join #test3");
    CHECK_SENT("JOIN #test3");

    /* Server with a name of one char. */
    run_cmd_quiet ("/mute /server add x fake:127.0.0.1 -nicks=alice");
    run_cmd_quiet ("/mute /connect x");
    run_cmd_quiet ("/command -buffer irc.server.x irc "
                   "/server fakerecv \":server 001 alice :Welcome\"");
    CHECK(irc_server_search ("x"));
    reset ();
    hook_irc_out_x = hook_signal (NULL, "x,irc_out1_*",
                                  &irc_out_cb, sent, NULL);
    input_send ("x;;;;/join #test4");
    unhook (hook_irc_out_x);
    run_cmd_quiet ("/mute /disconnect x");
    run_cmd_quiet ("/mute /server del x");
    CHECK_SENT("JOIN #test4");

    /* Message on server buffer (no channel): error. */
    input_send (IRC_FAKE_SERVER ";;;;msg server");
    CHECK_SENT("");
    CHECK_MSG(SRV_BUFFER, "=!=", "irc: this buffer is not a channel!", NULL);
}
