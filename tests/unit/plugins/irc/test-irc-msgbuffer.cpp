/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC msgbuffer functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-window.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-msgbuffer.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/logger/logger-config.h"

extern struct t_config_option *irc_msgbuffer_get_option (
    struct t_irc_server *server, const char *message);
}

#define IRC_FAKE_SERVER "fake_msgbuf"
#define SRV_BUFFER "irc.server." IRC_FAKE_SERVER

TEST_GROUP(IrcMsgbuffer)
{
    struct t_irc_server *server = NULL;
    struct t_irc_channel *channel = NULL;
    struct t_irc_channel *channel_pv = NULL;
    struct t_gui_buffer *buffer_core = NULL;

    void server_recv (const char *message)
    {
        char str_command[8192];

        snprintf (str_command, sizeof (str_command),
                  "/command -buffer " SRV_BUFFER " irc "
                  "/server fakerecv \"%s\"",
                  message);
        run_cmd_quiet (str_command);
    }

    void setup ()
    {
        buffer_core = gui_buffer_search_main ();
        CHECK(buffer_core);
        gui_window_switch_to_buffer (gui_current_window, buffer_core, 0);
        config_file_option_set (logger_config_look_backlog, "0", 1);
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=alice");
        run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);
        server = irc_server_search (IRC_FAKE_SERVER);
        CHECK(server);
        server_recv (":server 001 alice :Welcome");
        server_recv (":alice!user_a@host_a JOIN #test");
        server_recv (":bob!user_b@host_b PRIVMSG alice :hi");
        channel = irc_channel_search (server, "#test");
        CHECK(channel);
        channel_pv = irc_channel_search (server, "bob");
        CHECK(channel_pv);
        gui_window_switch_to_buffer (gui_current_window, buffer_core, 0);
    }

    void teardown ()
    {
        gui_window_switch_to_buffer (gui_current_window, buffer_core, 0);
        run_cmd_quiet ("/mute /unset -mask irc.msgbuffer.*");
        config_file_option_reset (irc_config_look_msgbuffer_fallback, 1);
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        server = NULL;
        channel = NULL;
        channel_pv = NULL;
        config_file_option_reset (logger_config_look_backlog, 1);
    }
};

/*
 * Test functions:
 *   irc_msgbuffer_get_option
 */

TEST(IrcMsgbuffer, GetOption)
{
    struct t_config_option *ptr_option_whois, *ptr_option_server_whois;

    /* No options. */
    POINTERS_EQUAL(NULL, irc_msgbuffer_get_option (NULL, "whois"));
    POINTERS_EQUAL(NULL, irc_msgbuffer_get_option (server, "whois"));

    /* Global option. */
    run_cmd_quiet ("/mute /set irc.msgbuffer.whois current");
    ptr_option_whois = config_file_search_option (
        irc_config_file, irc_config_section_msgbuffer, "whois");
    CHECK(ptr_option_whois);
    POINTERS_EQUAL(ptr_option_whois,
                   irc_msgbuffer_get_option (NULL, "whois"));
    POINTERS_EQUAL(ptr_option_whois,
                   irc_msgbuffer_get_option (server, "whois"));
    POINTERS_EQUAL(NULL, irc_msgbuffer_get_option (NULL, "WHOIS"));
    POINTERS_EQUAL(NULL, irc_msgbuffer_get_option (server, "invite"));

    /* Server option (has precedence over global option). */
    run_cmd_quiet ("/mute /set irc.msgbuffer." IRC_FAKE_SERVER ".whois "
                   "private");
    ptr_option_server_whois = config_file_search_option (
        irc_config_file, irc_config_section_msgbuffer,
        IRC_FAKE_SERVER ".whois");
    CHECK(ptr_option_server_whois);
    POINTERS_EQUAL(ptr_option_whois,
                   irc_msgbuffer_get_option (NULL, "whois"));
    POINTERS_EQUAL(ptr_option_server_whois,
                   irc_msgbuffer_get_option (server, "whois"));

    /* Server option only. */
    run_cmd_quiet ("/mute /set irc.msgbuffer." IRC_FAKE_SERVER ".311 "
                   "weechat");
    POINTERS_EQUAL(NULL, irc_msgbuffer_get_option (NULL, "311"));
    CHECK(irc_msgbuffer_get_option (server, "311"));
}

/*
 * Test functions:
 *   irc_msgbuffer_get_target_buffer
 */

TEST(IrcMsgbuffer, GetTargetBuffer)
{
    /* No option: default buffer, or server buffer. */
    POINTERS_EQUAL(NULL,
                   irc_msgbuffer_get_target_buffer (NULL, NULL, NULL, NULL,
                                                    NULL));
    POINTERS_EQUAL(buffer_core,
                   irc_msgbuffer_get_target_buffer (NULL, NULL, "whois", NULL,
                                                    buffer_core));
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, NULL, NULL,
                                                    NULL));
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "whois",
                                                    "whois", NULL));
    POINTERS_EQUAL(channel->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "whois",
                                                    NULL, channel->buffer));

    /* Target "weechat". */
    run_cmd_quiet ("/mute /set irc.msgbuffer.whois weechat");
    POINTERS_EQUAL(NULL,
                   irc_msgbuffer_get_target_buffer (server, NULL, "whois",
                                                    NULL, channel->buffer));

    /* Target "server". */
    run_cmd_quiet ("/mute /set irc.msgbuffer.whois server");
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "whois",
                                                    NULL, channel->buffer));
    POINTERS_EQUAL(NULL,
                   irc_msgbuffer_get_target_buffer (NULL, NULL, "whois",
                                                    NULL, channel->buffer));

    /* Alias used if no option is found for message. */
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "311",
                                                    "whois",
                                                    channel->buffer));
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, NULL,
                                                    "whois",
                                                    channel->buffer));
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "",
                                                    "whois",
                                                    channel->buffer));
    POINTERS_EQUAL(channel->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "311",
                                                    "", channel->buffer));

    /* Message has precedence over alias. */
    run_cmd_quiet ("/mute /set irc.msgbuffer.311 weechat");
    POINTERS_EQUAL(NULL,
                   irc_msgbuffer_get_target_buffer (server, NULL, "311",
                                                    "whois",
                                                    channel->buffer));

    /* Target "current": current buffer if it's an IRC buffer. */
    run_cmd_quiet ("/mute /set irc.msgbuffer.whois current");
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "whois",
                                                    NULL, NULL));
    POINTERS_EQUAL(NULL,
                   irc_msgbuffer_get_target_buffer (NULL, NULL, "whois",
                                                    NULL, NULL));
    gui_window_switch_to_buffer (gui_current_window, channel->buffer, 0);
    POINTERS_EQUAL(channel->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "whois",
                                                    NULL, NULL));
    gui_window_switch_to_buffer (gui_current_window, buffer_core, 0);

    /* Target "private": private buffer if found. */
    run_cmd_quiet ("/mute /set irc.msgbuffer.whois private");
    POINTERS_EQUAL(channel_pv->buffer,
                   irc_msgbuffer_get_target_buffer (server, "bob", "whois",
                                                    NULL, NULL));
    POINTERS_EQUAL(channel_pv->buffer,
                   irc_msgbuffer_get_target_buffer (server, "BOB", "whois",
                                                    NULL, NULL));

    /* Target "private", no private buffer, fallback "current". */
    config_file_option_set (irc_config_look_msgbuffer_fallback, "current", 1);
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, "carol", "whois",
                                                    NULL, NULL));
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, NULL, "whois",
                                                    NULL, NULL));
    gui_window_switch_to_buffer (gui_current_window, channel->buffer, 0);
    POINTERS_EQUAL(channel->buffer,
                   irc_msgbuffer_get_target_buffer (server, "carol", "whois",
                                                    NULL, NULL));
    gui_window_switch_to_buffer (gui_current_window, buffer_core, 0);

    /* Target "private", no private buffer, fallback "server". */
    config_file_option_set (irc_config_look_msgbuffer_fallback, "server", 1);
    gui_window_switch_to_buffer (gui_current_window, channel->buffer, 0);
    POINTERS_EQUAL(server->buffer,
                   irc_msgbuffer_get_target_buffer (server, "carol", "whois",
                                                    NULL, NULL));
    gui_window_switch_to_buffer (gui_current_window, buffer_core, 0);

    /* Server option has precedence over global option. */
    run_cmd_quiet ("/mute /set irc.msgbuffer." IRC_FAKE_SERVER ".whois "
                   "weechat");
    POINTERS_EQUAL(NULL,
                   irc_msgbuffer_get_target_buffer (server, "bob", "whois",
                                                    NULL, NULL));
}
