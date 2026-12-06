/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC completion functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-completion.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-modelist.h"
#include "src/plugins/irc/irc-nick.h"
#include "src/plugins/irc/irc-server.h"

#define IRC_COMPLETION_CB(__name)                                       \
    extern int irc_completion_##__name##_cb (                           \
        const void *pointer, void *data,                                \
        const char *completion_item,                                    \
        struct t_gui_buffer *buffer,                                    \
        struct t_gui_completion *completion)

IRC_COMPLETION_CB(server);
IRC_COMPLETION_CB(server_nick);
IRC_COMPLETION_CB(server_channels);
IRC_COMPLETION_CB(server_privates);
IRC_COMPLETION_CB(server_nicks);
IRC_COMPLETION_CB(server_prefix_modes_filter);
IRC_COMPLETION_CB(servers);
IRC_COMPLETION_CB(channel);
IRC_COMPLETION_CB(channel_nicks);
IRC_COMPLETION_CB(channel_nicks_hosts);
IRC_COMPLETION_CB(modelist_masks);
IRC_COMPLETION_CB(modelist_numbers);
IRC_COMPLETION_CB(channel_topic);
IRC_COMPLETION_CB(channels);
IRC_COMPLETION_CB(channels_autojoin);
IRC_COMPLETION_CB(privates);
IRC_COMPLETION_CB(msg_kick);
IRC_COMPLETION_CB(msg_part);
IRC_COMPLETION_CB(ignores_numbers);
IRC_COMPLETION_CB(notify_nicks);
IRC_COMPLETION_CB(raw_filters);
}

#define IRC_FAKE_SERVER "fake"
#define IRC_FAKE_SERVER2 "fake2"

#define WEE_CHECK_COMPLETION_WORD(__word, __index)                      \
    STRCMP_EQUAL(__word,                                                \
                 ((struct t_gui_completion_word *)arraylist_get (       \
                     completion->list, __index))->word);

/* Check all words of a completion callback (separated by "|"). */
#define WEE_CHECK_COMPLETION(__words, __callback, __item, __buffer)     \
    str = run_completion (&irc_completion_##__callback##_cb,            \
                          __item, __buffer);                            \
    STRCMP_EQUAL(__words, str);                                         \
    free (str);

typedef int (t_test_completion_cb) (const void *pointer, void *data,
                                    const char *completion_item,
                                    struct t_gui_buffer *buffer,
                                    struct t_gui_completion *completion);

TEST_GROUP(IrcCompletionWithServer)
{
    struct t_irc_server *ptr_server = NULL;

    /*
     * Run a completion callback and return all words of the completion
     * list, separated by "|" (as for the arguments of a command, the nick
     * completer is not added after nicks).
     *
     * Note: result must be freed after use.
     */

    char *run_completion (t_test_completion_cb *callback, const char *item,
                          struct t_gui_buffer *buffer)
    {
        struct t_gui_completion *completion;
        char **words;
        int i, size;

        completion = gui_completion_new (NULL, buffer);
        CHECK(completion);
        completion->base_word_pos = 1;
        LONGS_EQUAL(WEECHAT_RC_OK,
                    (*callback) (NULL, NULL, item, buffer, completion));
        words = string_dyn_alloc (256);
        CHECK(words);
        size = arraylist_size (completion->list);
        for (i = 0; i < size; i++)
        {
            if (i > 0)
                string_dyn_concat (words, "|", -1);
            string_dyn_concat (
                words,
                ((struct t_gui_completion_word *)arraylist_get (
                    completion->list, i))->word,
                -1);
        }
        gui_completion_free (completion);
        return string_dyn_free (words, 0);
    }

    void setup ()
    {
        /* Create a fake server (no I/O). */
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=nick1,nick2,nick3");

        /* Connect to the fake server. */
        run_cmd_quiet ("/connect " IRC_FAKE_SERVER);

        /* Get the server pointer. */
        ptr_server = irc_server_search (IRC_FAKE_SERVER);
    }

    void teardown ()
    {
        /* Disconnect and delete the fake servers. */
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        if (irc_server_search (IRC_FAKE_SERVER2))
        {
            run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER2);
            run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER2);
        }
        ptr_server = NULL;
    }
};

/*
 * Test functions:
 *   irc_completion_server_cb
 */

TEST(IrcCompletionWithServer, Server)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", server, "irc_server", gui_buffer_search_main ());
    WEE_CHECK_COMPLETION(IRC_FAKE_SERVER, server, "irc_server",
                         ptr_server->buffer);
}

/*
 * Test functions:
 *   irc_completion_server_nick_cb
 */

TEST(IrcCompletionWithServer, ServerNick)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", server_nick, "irc_server_nick",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("nick1", server_nick, "irc_server_nick",
                         ptr_server->buffer);
}

/*
 * Test functions:
 *   irc_completion_server_channels_cb
 */

TEST(IrcCompletionWithServer, ServerChannels)
{
    struct t_irc_channel *ptr_channel;
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", server_channels, "irc_server_channels",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("", server_channels, "irc_server_channels",
                         ptr_server->buffer);

    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#zz", 0, 0);
    CHECK(ptr_channel);
    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL, "#aa", 0, 0));
    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0));

    /* Channels sorted (privates are ignored). */
    WEE_CHECK_COMPLETION("#aa|#zz", server_channels, "irc_server_channels",
                         ptr_server->buffer);

    /* Current channel first. */
    WEE_CHECK_COMPLETION("#zz|#aa", server_channels, "irc_server_channels",
                         ptr_channel->buffer);
}

/*
 * Test functions:
 *   irc_completion_server_privates_cb
 */

TEST(IrcCompletionWithServer, ServerPrivates)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", server_privates, "irc_server_privates",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("", server_privates, "irc_server_privates",
                         ptr_server->buffer);

    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE, "carol", 0, 0));
    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0));
    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0));

    WEE_CHECK_COMPLETION("bob|carol", server_privates, "irc_server_privates",
                         ptr_server->buffer);
}

/*
 * Test functions:
 *   irc_completion_server_nicks_cb
 */

TEST(IrcCompletionWithServer, ServerNicks)
{
    struct t_irc_channel *ptr_channel1, *ptr_channel2;
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", server_nicks, "irc_server_nicks",
                         gui_buffer_search_main ());

    /* Only self nick. */
    WEE_CHECK_COMPLETION("nick1", server_nicks, "irc_server_nicks",
                         ptr_server->buffer);

    ptr_channel1 = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                    "#test1", 0, 0);
    CHECK(ptr_channel1);
    ptr_channel2 = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                    "#test2", 0, 0);
    CHECK(ptr_channel2);
    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE, "dave", 0, 0));
    CHECK(irc_nick_new (ptr_server, ptr_channel1, "carol", NULL, NULL, 0,
                        NULL, NULL));
    CHECK(irc_nick_new (ptr_server, ptr_channel1, "alice", NULL, NULL, 0,
                        NULL, NULL));
    CHECK(irc_nick_new (ptr_server, ptr_channel2, "bob", NULL, NULL, 0,
                        NULL, NULL));

    /* Nicks of all channels sorted (not privates), then self nick. */
    WEE_CHECK_COMPLETION("alice|bob|carol|nick1", server_nicks,
                         "irc_server_nicks", ptr_server->buffer);
}

/*
 * Test functions:
 *   irc_completion_server_prefix_modes_filter_cb
 */

TEST(IrcCompletionWithServer, ServerPrefixModesFilter)
{
    char *str;

    CHECK(ptr_server);

    /* No server: default prefix modes. */
    WEE_CHECK_COMPLETION("-o|-v|-*", server_prefix_modes_filter,
                         "irc_server_prefix_modes_filter",
                         gui_buffer_search_main ());

    irc_server_set_prefix_modes_chars (ptr_server, "(qaohv)~&@%+");
    WEE_CHECK_COMPLETION("-q|-a|-o|-h|-v|-*", server_prefix_modes_filter,
                         "irc_server_prefix_modes_filter",
                         ptr_server->buffer);
}

/*
 * Test functions:
 *   irc_completion_servers_cb
 */

TEST(IrcCompletionWithServer, Servers)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION(IRC_FAKE_SERVER, servers, "irc_servers",
                         gui_buffer_search_main ());

    run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER2 " fake:127.0.0.1");
    run_cmd_quiet ("/mute /server add abc fake:127.0.0.1");
    WEE_CHECK_COMPLETION("abc|" IRC_FAKE_SERVER "|" IRC_FAKE_SERVER2, servers,
                         "irc_servers", ptr_server->buffer);
    run_cmd_quiet ("/mute /server del abc");
}

/*
 * Test functions:
 *   irc_completion_channel_cb
 */

TEST(IrcCompletionWithServer, Channel)
{
    struct t_irc_channel *ptr_channel, *ptr_private;
    char *str;

    CHECK(ptr_server);

    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#test", 0, 0);
    CHECK(ptr_channel);
    ptr_private = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE,
                                   "bob", 0, 0);
    CHECK(ptr_private);

    WEE_CHECK_COMPLETION("", channel, "irc_channel",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("", channel, "irc_channel", ptr_server->buffer);
    WEE_CHECK_COMPLETION("#test", channel, "irc_channel",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("bob", channel, "irc_channel", ptr_private->buffer);
}

/*
 * Test functions:
 *   irc_completion_channel_nicks_add_speakers
 *   irc_completion_channel_nicks_cb
 */

TEST(IrcCompletionWithServer, ChannelNicks)
{
    struct t_irc_channel *ptr_channel, *ptr_private;
    char *str;

    CHECK(ptr_server);

    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#test", 0, 0);
    CHECK(ptr_channel);
    ptr_private = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE,
                                   "dave", 0, 0);
    CHECK(ptr_private);
    CHECK(irc_nick_new (ptr_server, ptr_channel, "carol", NULL, NULL, 0,
                        NULL, NULL));
    CHECK(irc_nick_new (ptr_server, ptr_channel, "alice", NULL, NULL, 0,
                        NULL, NULL));
    CHECK(irc_nick_new (ptr_server, ptr_channel, "bob", NULL, NULL, 0,
                        NULL, NULL));

    WEE_CHECK_COMPLETION("", channel_nicks, "nicks",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("", channel_nicks, "nicks", ptr_server->buffer);

    /* Channel: nicks sorted, then self nick. */
    ptr_channel->nick_completion_reset = 1;
    WEE_CHECK_COMPLETION("alice|bob|carol|nick1", channel_nicks, "nicks",
                         ptr_channel->buffer);
    LONGS_EQUAL(0, ptr_channel->nick_completion_reset);

    /* Private: remote nick, then self nick. */
    WEE_CHECK_COMPLETION("dave|nick1", channel_nicks, "nicks",
                         ptr_private->buffer);

    /*
     * Recent speakers first (last speaker first, a highlight is also a
     * message), nicks not on channel anymore are ignored.
     */
    irc_channel_nick_speaking_add (ptr_channel, "alice", 0);
    irc_channel_nick_speaking_add (ptr_channel, "unknown", 0);
    irc_channel_nick_speaking_add (ptr_channel, "carol", 0);
    irc_channel_nick_speaking_add (ptr_channel, "bob", 1);
    config_file_option_set (irc_config_look_nick_completion_smart,
                            "speakers", 1);
    WEE_CHECK_COMPLETION("bob|carol|alice|nick1", channel_nicks,
                         "nicks", ptr_channel->buffer);

    /* Nicks highlighting me recently first. */
    config_file_option_set (irc_config_look_nick_completion_smart,
                            "speakers_highlights", 1);
    WEE_CHECK_COMPLETION("bob|alice|carol|nick1", channel_nicks,
                         "nicks", ptr_channel->buffer);

    config_file_option_reset (irc_config_look_nick_completion_smart, 1);
}

/*
 * Test functions:
 *   irc_completion_channel_nicks_hosts_cb
 */

TEST(IrcCompletionWithServer, ChannelNicksHosts)
{
    struct t_irc_channel *ptr_channel, *ptr_private;
    char *str;

    CHECK(ptr_server);

    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#test", 0, 0);
    CHECK(ptr_channel);
    ptr_private = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE,
                                   "dave", 0, 0);
    CHECK(ptr_private);
    CHECK(irc_nick_new (ptr_server, ptr_channel, "bob", "user_b@host_b", NULL,
                        0, NULL, NULL));
    CHECK(irc_nick_new (ptr_server, ptr_channel, "alice", NULL, NULL, 0,
                        NULL, NULL));

    WEE_CHECK_COMPLETION("", channel_nicks_hosts, "irc_channel_nicks_hosts",
                         gui_buffer_search_main ());

    /* Channel: nicks, and nick!host if host is known. */
    WEE_CHECK_COMPLETION("alice|bob|bob!user_b@host_b", channel_nicks_hosts,
                         "irc_channel_nicks_hosts", ptr_channel->buffer);

    /* Private: remote nick. */
    WEE_CHECK_COMPLETION("dave", channel_nicks_hosts,
                         "irc_channel_nicks_hosts", ptr_private->buffer);
}

/*
 * Test functions:
 *   irc_completion_modelist_masks_cb
 *   irc_completion_modelist_numbers_cb
 */

TEST(IrcCompletionWithServer, Modelist)
{
    struct t_irc_channel *ptr_channel;
    struct t_irc_modelist *ptr_modelist;
    char *str;

    CHECK(ptr_server);

    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#test", 0, 0);
    CHECK(ptr_channel);
    ptr_modelist = irc_modelist_search (ptr_channel, 'b');
    if (!ptr_modelist)
        ptr_modelist = irc_modelist_new (ptr_channel, 'b');
    CHECK(ptr_modelist);

    /* Empty list. */
    WEE_CHECK_COMPLETION("", modelist_masks, "irc_modelist_masks:b",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("", modelist_numbers, "irc_modelist_numbers:b",
                         ptr_channel->buffer);

    CHECK(irc_modelist_item_new (ptr_modelist, "zz!*@*", "bob", 0));
    CHECK(irc_modelist_item_new (ptr_modelist, "aa!*@*", NULL, 0));

    /* No mode in completion item, unknown mode, no channel. */
    WEE_CHECK_COMPLETION("", modelist_masks, "irc_modelist_masks",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("", modelist_masks, "irc_modelist_masks:",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("", modelist_masks, "irc_modelist_masks:z",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("", modelist_masks, "irc_modelist_masks:b",
                         ptr_server->buffer);
    WEE_CHECK_COMPLETION("", modelist_numbers, "irc_modelist_numbers",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("", modelist_numbers, "irc_modelist_numbers:",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("", modelist_numbers, "irc_modelist_numbers:z",
                         ptr_channel->buffer);
    WEE_CHECK_COMPLETION("", modelist_numbers, "irc_modelist_numbers:b",
                         ptr_server->buffer);

    /* Masks and numbers, in order of the list (not sorted). */
    WEE_CHECK_COMPLETION("zz!*@*|aa!*@*", modelist_masks,
                         "irc_modelist_masks:b", ptr_channel->buffer);
    WEE_CHECK_COMPLETION("1|2", modelist_numbers, "irc_modelist_numbers:b",
                         ptr_channel->buffer);
}

/*
 * Test functions:
 *   irc_completion_channel_topic_cb
 */

TEST(IrcCompletionWithServer, ChannelTopic)
{
    struct t_irc_channel *ptr_channel;
    struct t_gui_completion *completion;
    char *str;

    CHECK(ptr_server);

    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#test", 0, 0);
    CHECK(ptr_channel);

    /* No space added after the topic. */
    completion = gui_completion_new (NULL, ptr_channel->buffer);
    CHECK(completion);
    completion->add_space = 1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_completion_channel_topic_cb (NULL, NULL,
                                                 "irc_channel_topic",
                                                 ptr_channel->buffer,
                                                 completion));
    LONGS_EQUAL(0, completion->add_space);
    gui_completion_free (completion);

    /* No channel, no topic, empty topic. */
    WEE_CHECK_COMPLETION("", channel_topic, "irc_channel_topic",
                         ptr_server->buffer);
    WEE_CHECK_COMPLETION("", channel_topic, "irc_channel_topic",
                         ptr_channel->buffer);
    irc_channel_set_topic (ptr_channel, "");
    WEE_CHECK_COMPLETION("", channel_topic, "irc_channel_topic",
                         ptr_channel->buffer);

    /* Topic. */
    irc_channel_set_topic (ptr_channel, "this is the topic");
    WEE_CHECK_COMPLETION("this is the topic", channel_topic,
                         "irc_channel_topic", ptr_channel->buffer);

    /* Topic starting with the channel name: channel name added before. */
    irc_channel_set_topic (ptr_channel, "#TEST is a test channel");
    WEE_CHECK_COMPLETION("#test #TEST is a test channel", channel_topic,
                         "irc_channel_topic", ptr_channel->buffer);

    /* Topic starting with another channel name: channel name added before. */
    irc_channel_set_topic (ptr_channel, "#other is another channel");
    WEE_CHECK_COMPLETION("#test #other is another channel", channel_topic,
                         "irc_channel_topic", ptr_channel->buffer);
    irc_channel_set_topic (ptr_channel, "&local channel");
    WEE_CHECK_COMPLETION("#test &local channel", channel_topic,
                         "irc_channel_topic", ptr_channel->buffer);

    /* Topic starting with a char that is not a channel type. */
    irc_channel_set_topic (ptr_channel, "!test topic");
    WEE_CHECK_COMPLETION("!test topic", channel_topic,
                         "irc_channel_topic", ptr_channel->buffer);

    irc_channel_set_topic (ptr_channel, NULL);
}

/*
 * Test functions:
 *   irc_completion_channels_cb
 */

TEST(IrcCompletionWithServer, Channels)
{
    struct t_irc_server *ptr_server2;
    struct t_irc_channel *ptr_channel;
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", channels, "irc_channels",
                         gui_buffer_search_main ());

    run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER2 " fake:127.0.0.1 "
                   "-nicks=nick1");
    run_cmd_quiet ("/connect " IRC_FAKE_SERVER2);
    ptr_server2 = irc_server_search (IRC_FAKE_SERVER2);
    CHECK(ptr_server2);

    CHECK(irc_channel_new (ptr_server2, IRC_CHANNEL_TYPE_CHANNEL, "#s2b", 0, 0));
    CHECK(irc_channel_new (ptr_server2, IRC_CHANNEL_TYPE_CHANNEL, "#s2a", 0, 0));
    CHECK(irc_channel_new (ptr_server2, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0));
    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#s1b", 0, 0);
    CHECK(ptr_channel);
    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL, "#s1a", 0, 0));

    /* No current server: all channels sorted. */
    WEE_CHECK_COMPLETION("#s1a|#s1b|#s2a|#s2b", channels, "irc_channels",
                         gui_buffer_search_main ());

    /* Channels of current server first. */
    WEE_CHECK_COMPLETION("#s1a|#s1b|#s2a|#s2b", channels, "irc_channels",
                         ptr_server->buffer);
    WEE_CHECK_COMPLETION("#s2a|#s2b|#s1a|#s1b", channels, "irc_channels",
                         ptr_server2->buffer);

    /* Current channel first. */
    WEE_CHECK_COMPLETION("#s1b|#s1a|#s2a|#s2b", channels, "irc_channels",
                         ptr_channel->buffer);

}

/*
 * Test functions:
 *   irc_completion_channels_autojoin_cb
 */

TEST(IrcCompletionWithServer, ChannelsAutojoin)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", channels_autojoin, "irc_channels_autojoin",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("", channels_autojoin, "irc_channels_autojoin",
                         ptr_server->buffer);

    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_AUTOJOIN],
                            "#zz,#key1,#aa,#key2 secret1,secret2", 1);
    WEE_CHECK_COMPLETION("#zz|#key1|#aa|#key2", channels_autojoin,
                         "irc_channels_autojoin", ptr_server->buffer);
}

/*
 * Test functions:
 *   irc_completion_privates_cb
 */

TEST(IrcCompletionWithServer, Privates)
{
    struct t_irc_server *ptr_server2;
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", privates, "irc_privates",
                         gui_buffer_search_main ());

    run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER2 " fake:127.0.0.1 "
                   "-nicks=nick1");
    run_cmd_quiet ("/connect " IRC_FAKE_SERVER2);
    ptr_server2 = irc_server_search (IRC_FAKE_SERVER2);
    CHECK(ptr_server2);

    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_PRIVATE, "carol", 0, 0));
    CHECK(irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL, "#test", 0, 0));
    CHECK(irc_channel_new (ptr_server2, IRC_CHANNEL_TYPE_PRIVATE, "alice", 0, 0));
    CHECK(irc_channel_new (ptr_server2, IRC_CHANNEL_TYPE_PRIVATE, "bob", 0, 0));

    /* Privates of all servers, whatever the current buffer. */
    WEE_CHECK_COMPLETION("alice|bob|carol", privates, "irc_privates",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("alice|bob|carol", privates, "irc_privates",
                         ptr_server->buffer);

}

/*
 * Test functions:
 *   irc_completion_msg_kick_cb
 *   irc_completion_msg_part_cb
 */

TEST(IrcCompletionWithServer, MsgKickPart)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", msg_kick, "irc_msg_kick",
                         gui_buffer_search_main ());
    WEE_CHECK_COMPLETION("", msg_part, "irc_msg_part",
                         gui_buffer_search_main ());

    /* Empty messages. */
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_MSG_KICK],
                            "", 1);
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_MSG_PART],
                            "", 1);
    WEE_CHECK_COMPLETION("", msg_kick, "irc_msg_kick", ptr_server->buffer);
    WEE_CHECK_COMPLETION("", msg_part, "irc_msg_part", ptr_server->buffer);

    /* Messages are added as-is (not evaluated). */
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_MSG_KICK],
                            "kick message", 1);
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_MSG_PART],
                            "WeeChat ${info:version}", 1);
    WEE_CHECK_COMPLETION("kick message", msg_kick, "irc_msg_kick",
                         ptr_server->buffer);
    WEE_CHECK_COMPLETION("WeeChat ${info:version}", msg_part, "irc_msg_part",
                         ptr_server->buffer);
}

/*
 * Test functions:
 *   irc_completion_ignores_numbers_cb
 */

TEST(IrcCompletionWithServer, IgnoresNumbers)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("", ignores_numbers, "irc_ignores_numbers",
                         gui_buffer_search_main ());

    run_cmd_quiet ("/mute /ignore add nick_a");
    run_cmd_quiet ("/mute /ignore add nick_b " IRC_FAKE_SERVER);
    run_cmd_quiet ("/mute /ignore add nick_c " IRC_FAKE_SERVER " #test");
    WEE_CHECK_COMPLETION("1|2|3", ignores_numbers, "irc_ignores_numbers",
                         gui_buffer_search_main ());
    run_cmd_quiet ("/mute /ignore del -all");
}

/*
 * Test functions:
 *   irc_completion_notify_nicks_cb
 */

TEST(IrcCompletionWithServer, NotifyNicks)
{
    struct t_gui_completion *completion;
    char *str;

    CHECK(ptr_server);
    CHECK(ptr_server->buffer);

    /* No notify. */
    completion = gui_completion_new (NULL, ptr_server->buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_completion_notify_nicks_cb (NULL, NULL, "irc_notify_nicks",
                                                ptr_server->buffer,
                                                completion));
    LONGS_EQUAL(0, arraylist_size (completion->list));
    gui_completion_free (completion);

    /* One notify: no list of nicks separated by commas. */
    run_cmd_quiet ("/mute /notify add bob " IRC_FAKE_SERVER);
    completion = gui_completion_new (NULL, ptr_server->buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_completion_notify_nicks_cb (NULL, NULL, "irc_notify_nicks",
                                                ptr_server->buffer,
                                                completion));
    LONGS_EQUAL(1, arraylist_size (completion->list));
    WEE_CHECK_COMPLETION_WORD("bob", 0);
    gui_completion_free (completion);

    /* Three notify: nicks sorted, then all nicks separated by commas. */
    run_cmd_quiet ("/mute /notify add carol " IRC_FAKE_SERVER);
    run_cmd_quiet ("/mute /notify add alice " IRC_FAKE_SERVER);
    completion = gui_completion_new (NULL, ptr_server->buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                irc_completion_notify_nicks_cb (NULL, NULL, "irc_notify_nicks",
                                                ptr_server->buffer,
                                                completion));
    LONGS_EQUAL(4, arraylist_size (completion->list));
    WEE_CHECK_COMPLETION_WORD("alice", 0);
    WEE_CHECK_COMPLETION_WORD("bob", 1);
    WEE_CHECK_COMPLETION_WORD("carol", 2);
    WEE_CHECK_COMPLETION_WORD("alice,bob,carol", 3);
    gui_completion_free (completion);

    /* No server: nicks of all servers (no list separated by commas). */
    WEE_CHECK_COMPLETION("alice|bob|carol", notify_nicks, "irc_notify_nicks",
                         gui_buffer_search_main ());

    run_cmd_quiet ("/mute /notify del -all " IRC_FAKE_SERVER);
}

/*
 * Test functions:
 *   irc_completion_raw_filters_cb
 */

TEST(IrcCompletionWithServer, RawFilters)
{
    char *str;

    CHECK(ptr_server);

    WEE_CHECK_COMPLETION("*|c:${recv} && ${command}==PRIVMSG|f:modified|"
                         "f:recv|f:redirected|f:sent|m:notice|m:privmsg|"
                         "s:" IRC_FAKE_SERVER,
                         raw_filters, "irc_raw_filters",
                         gui_buffer_search_main ());
}
