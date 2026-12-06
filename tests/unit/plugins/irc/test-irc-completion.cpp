/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test IRC completion functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/gui/gui-completion.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-server.h"

extern int irc_completion_channel_topic_cb (const void *pointer, void *data,
                                            const char *completion_item,
                                            struct t_gui_buffer *buffer,
                                            struct t_gui_completion *completion);
}

#define IRC_FAKE_SERVER "fake"

#define WEE_CHECK_TOPIC_COMPLETION(__topic, __buffer)                   \
    completion = gui_completion_new (NULL, __buffer);                   \
    CHECK(completion);                                                  \
    completion->add_space = 1;                                          \
    LONGS_EQUAL(WEECHAT_RC_OK,                                          \
                irc_completion_channel_topic_cb (NULL, NULL,            \
                                                 "irc_channel_topic",   \
                                                 __buffer,              \
                                                 completion));          \
    LONGS_EQUAL(0, completion->add_space);                              \
    if (__topic)                                                        \
    {                                                                   \
        LONGS_EQUAL(1, arraylist_size (completion->list));              \
        STRCMP_EQUAL(                                                   \
            __topic,                                                    \
            ((struct t_gui_completion_word *)arraylist_get (            \
                completion->list, 0))->word);                           \
    }                                                                   \
    else                                                                \
    {                                                                   \
        LONGS_EQUAL(0, arraylist_size (completion->list));              \
    }                                                                   \
    gui_completion_free (completion);

TEST_GROUP(IrcCompletionWithServer)
{
    struct t_irc_server *ptr_server = NULL;

    void setup ()
    {
        /* create a fake server (no I/O) */
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=nick1,nick2,nick3");

        /* connect to the fake server */
        run_cmd_quiet ("/connect " IRC_FAKE_SERVER);

        /* get the server pointer */
        ptr_server = irc_server_search (IRC_FAKE_SERVER);
    }

    void teardown ()
    {
        /* disconnect and delete the fake server */
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        ptr_server = NULL;
    }
};

/*
 * Test functions:
 *   irc_completion_channel_topic_cb
 */

TEST(IrcCompletionWithServer, ChannelTopic)
{
    struct t_irc_channel *ptr_channel;
    struct t_gui_completion *completion;

    CHECK(ptr_server);

    ptr_channel = irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                   "#test", 0, 0);
    CHECK(ptr_channel);

    /* no channel, no topic, empty topic */
    WEE_CHECK_TOPIC_COMPLETION(NULL, ptr_server->buffer);
    WEE_CHECK_TOPIC_COMPLETION(NULL, ptr_channel->buffer);
    irc_channel_set_topic (ptr_channel, "");
    WEE_CHECK_TOPIC_COMPLETION(NULL, ptr_channel->buffer);

    /* topic */
    irc_channel_set_topic (ptr_channel, "this is the topic");
    WEE_CHECK_TOPIC_COMPLETION("this is the topic", ptr_channel->buffer);

    /* topic starting with the channel name: channel name added before */
    irc_channel_set_topic (ptr_channel, "#TEST is a test channel");
    WEE_CHECK_TOPIC_COMPLETION("#test #TEST is a test channel",
                               ptr_channel->buffer);

    /* topic starting with another channel name: channel name added before */
    irc_channel_set_topic (ptr_channel, "#other is another channel");
    WEE_CHECK_TOPIC_COMPLETION("#test #other is another channel",
                               ptr_channel->buffer);
    irc_channel_set_topic (ptr_channel, "&local channel");
    WEE_CHECK_TOPIC_COMPLETION("#test &local channel", ptr_channel->buffer);

    irc_channel_set_topic (ptr_channel, NULL);
}
