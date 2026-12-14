/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test OTR IRC functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-line.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/otr/otr.h"
#include "src/plugins/otr/otr-buffer.h"
#include "src/plugins/otr/otr-context.h"
#include "src/plugins/otr/otr-irc.h"
#include "src/plugins/otr/otr-modifier.h"

extern void otr_irc_nick_rename (const char *server, const char *old_nick,
                                 const char *new_nick);
}

TEST_GROUP(OtrIrc)
{
    /*
     * Check if a line containing a string has been displayed in core buffer
     * after a given line.
     */
    int core_line_displayed (struct t_gui_line *after_line, const char *string)
    {
        struct t_gui_line *ptr_line;

        for (ptr_line = gui_buffers->own_lines->last_line;
             ptr_line && (ptr_line != after_line);
             ptr_line = ptr_line->prev_line)
        {
            if (ptr_line->data->message
                && strstr (ptr_line->data->message, string))
            {
                return 1;
            }
        }
        return 0;
    }
};

/*
 * Test functions:
 *   otr_irc_target_is_channel
 */

TEST(OtrIrc, TargetIsChannel)
{
    LONGS_EQUAL(0, otr_irc_target_is_channel ("test", NULL));
    LONGS_EQUAL(0, otr_irc_target_is_channel ("test", ""));
    LONGS_EQUAL(0, otr_irc_target_is_channel ("test", "bob"));
    LONGS_EQUAL(1, otr_irc_target_is_channel ("test", "#chan"));
}

/*
 * Test functions:
 *   otr_irc_own_nick_is_invalid
 *   otr_irc_make_account
 *   otr_irc_peer_account
 */

TEST(OtrIrc, MakeAccount)
{
    struct t_irc_server *server;
    char *str, nick[512];

    /* Not connected to the server. */
    LONGS_EQUAL(0, otr_irc_own_nick_is_invalid ("unknown_server"));
    POINTERS_EQUAL(NULL, otr_irc_make_account ("unknown_server"));
    POINTERS_EQUAL(NULL, otr_irc_peer_account ("unknown_server", "bob"));

    run_cmd_quiet ("/mute /server add test_otr_account fake:127.0.0.1");
    run_cmd_quiet ("/connect test_otr_account");
    server = irc_server_search ("test_otr_account");
    CHECK(server);

    irc_server_set_nick (server, "Alice");
    LONGS_EQUAL(0, otr_irc_own_nick_is_invalid ("test_otr_account"));
    WEE_TEST_STR("alice@test_otr_account",
                 otr_irc_make_account ("test_otr_account"));
    WEE_TEST_STR("alice@test_otr_account",
                 otr_irc_peer_account ("test_otr_account", "bob"));

    /* Peer that can not be used with OTR. */
    POINTERS_EQUAL(NULL, otr_irc_peer_account ("test_otr_account", ""));
    POINTERS_EQUAL(NULL, otr_irc_peer_account ("test_otr_account", "bob\tx"));
    memset (nick, 'b', OTR_IRC_NAME_MAX_LENGTH + 1);
    nick[OTR_IRC_NAME_MAX_LENGTH + 1] = '\0';
    POINTERS_EQUAL(NULL, otr_irc_peer_account ("test_otr_account", nick));

    /* Own nick that can not be used with OTR. */
    irc_server_set_nick (server, "alice\tirc\tabcdef\tverified");
    LONGS_EQUAL(1, otr_irc_own_nick_is_invalid ("test_otr_account"));
    POINTERS_EQUAL(NULL, otr_irc_make_account ("test_otr_account"));
    POINTERS_EQUAL(NULL, otr_irc_peer_account ("test_otr_account", "bob"));
    memset (nick, 'a', OTR_IRC_NAME_MAX_LENGTH + 1);
    nick[OTR_IRC_NAME_MAX_LENGTH + 1] = '\0';
    irc_server_set_nick (server, nick);
    LONGS_EQUAL(1, otr_irc_own_nick_is_invalid ("test_otr_account"));
    POINTERS_EQUAL(NULL, otr_irc_make_account ("test_otr_account"));

    run_cmd_quiet ("/mute /disconnect test_otr_account");
    run_cmd_quiet ("/mute /server del test_otr_account");
}

/*
 * Test functions:
 *   otr_irc_account_server
 *   otr_irc_account_nick
 */

TEST(OtrIrc, AccountServerNick)
{
    char nick[128];

    STRCMP_EQUAL("", otr_irc_account_server (""));
    STRCMP_EQUAL("", otr_irc_account_server ("alice"));
    STRCMP_EQUAL("libera", otr_irc_account_server ("alice@libera"));
    STRCMP_EQUAL("libera", otr_irc_account_server ("al@ice@libera"));

    otr_irc_account_nick ("", nick, sizeof (nick));
    STRCMP_EQUAL("", nick);
    otr_irc_account_nick ("alice", nick, sizeof (nick));
    STRCMP_EQUAL("alice", nick);
    otr_irc_account_nick ("alice@libera", nick, sizeof (nick));
    STRCMP_EQUAL("alice", nick);
    otr_irc_account_nick ("alice@libera", nick, 3);
    STRCMP_EQUAL("al", nick);
    otr_irc_account_nick ("al@ice@libera", nick, sizeof (nick));
    STRCMP_EQUAL("al@ice", nick);
}

/*
 * Test functions:
 *   otr_irc_nick_cb
 */

TEST(OtrIrc, NickCb)
{
    struct t_irc_server *server;
    struct t_gui_line *ptr_last_line;
    struct t_otr_peer_data *ptr_peer_data, *ptr_new_peer_data;
    ConnContext *ptr_context;

    run_cmd_quiet ("/mute /server add test_otr_nick fake:127.0.0.1");
    run_cmd_quiet ("/connect test_otr_nick");
    server = irc_server_search ("test_otr_nick");
    CHECK(server);
    irc_server_set_nick (server, "alice3");

    /* Session started with our first nick "alice". */
    ptr_context = otrl_context_find (otr_us, "bob", "alice@test_otr_nick",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 1,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;

    /* Nick change of another user: no OTR query. */
    ptr_last_line = gui_buffers->own_lines->last_line;
    otr_irc_nick_cb (NULL, NULL, "test_otr_nick,irc_in2_nick", NULL,
                     (void *)":carol!u@h NICK :carol2");
    LONGS_EQUAL(0, core_line_displayed (ptr_last_line, "Sending OTR query"));

    /* Our second nick change ("alice2" -> "alice3"): OTR query sent to bob. */
    ptr_last_line = gui_buffers->own_lines->last_line;
    otr_irc_nick_cb (NULL, NULL, "test_otr_nick,irc_in2_nick", NULL,
                     (void *)":alice2!u@h NICK :alice3");
    LONGS_EQUAL(1, core_line_displayed (ptr_last_line, "Sending OTR query"));

    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;

    /*
     * Messages held for dave (no OTR session) with our nick "alice3", then
     * nick change ("alice3" -> "alice4"): messages moved to the new account
     * and OTR query sent with the new nick.
     */
    ptr_peer_data = otr_context_peer_data_for ("alice3@test_otr_nick", "dave");
    CHECK(ptr_peer_data);
    LONGS_EQUAL(1, otr_context_hold_message (ptr_peer_data, "line 1"));
    LONGS_EQUAL(1, otr_context_hold_message (ptr_peer_data, "line 2"));
    irc_server_set_nick (server, "alice4");
    ptr_last_line = gui_buffers->own_lines->last_line;
    otr_irc_nick_cb (NULL, NULL, "test_otr_nick,irc_in2_nick", NULL,
                     (void *)":alice3!u@h NICK :alice4");
    LONGS_EQUAL(1, core_line_displayed (ptr_last_line, "Sending OTR query"));
    POINTERS_EQUAL(NULL, ptr_peer_data->held_messages);
    ptr_new_peer_data = otr_context_peer_data_for ("alice4@test_otr_nick",
                                                   "dave");
    CHECK(ptr_new_peer_data);
    CHECK(ptr_new_peer_data->held_messages);
    STRCMP_EQUAL("line 1\nline 2", *(ptr_new_peer_data->held_messages));
    otr_context_clear_held_messages (ptr_new_peer_data);

    run_cmd_quiet ("/mute /disconnect test_otr_nick");
    run_cmd_quiet ("/mute /server del test_otr_nick");
}

/*
 * Test functions:
 *   otr_irc_nick_key
 *   otr_irc_nick_remember
 *   otr_irc_nick_rename
 *   otr_irc_nick_display
 *   otr_irc_nicks_free
 */

TEST(OtrIrc, NickDisplay)
{
    struct t_irc_server *server;
    struct t_irc_channel *channel;
    struct t_gui_line *ptr_last_line;
    ConnContext *ptr_context;

    otr_irc_nicks_free ();

    POINTERS_EQUAL(NULL, otr_irc_nick_display (NULL, NULL));
    STRCMP_EQUAL("bob", otr_irc_nick_display (NULL, "bob"));
    STRCMP_EQUAL("bob", otr_irc_nick_display ("", "bob"));

    /* Nick not known: nick given. */
    STRCMP_EQUAL("flashcode", otr_irc_nick_display ("srv_disp", "flashcode"));
    POINTERS_EQUAL(NULL, otr_irc_nicks);

    /* Nick remembered: real case displayed, for any case of nick given. */
    otr_irc_nick_remember ("srv_disp", "FlashCode", 1);
    CHECK(otr_irc_nicks);
    STRCMP_EQUAL("FlashCode", otr_irc_nick_display ("srv_disp", "flashcode"));
    STRCMP_EQUAL("FlashCode", otr_irc_nick_display ("srv_disp", "FLASHCODE"));
    STRCMP_EQUAL("flashcode", otr_irc_nick_display ("srv_other", "flashcode"));

    /* Nick known: not replaced if replace is 0. */
    otr_irc_nick_remember ("srv_disp", "flashcode", 0);
    STRCMP_EQUAL("FlashCode", otr_irc_nick_display ("srv_disp", "flashcode"));
    otr_irc_nick_remember ("srv_disp", "FLASHcode", 1);
    STRCMP_EQUAL("FLASHcode", otr_irc_nick_display ("srv_disp", "flashcode"));

    /* Casemapping rfc1459: "[]" are lower case of "{}". */
    otr_irc_nick_remember ("srv_disp", "Flash[X]", 1);
    STRCMP_EQUAL("Flash[X]", otr_irc_nick_display ("srv_disp", "flash{x}"));

    /* Nick change of a known nick: new nick remembered, old one removed. */
    otr_irc_nick_rename ("srv_disp", "FLASHcode", "FlashCode_");
    STRCMP_EQUAL("FlashCode_",
                 otr_irc_nick_display ("srv_disp", "flashcode_"));
    STRCMP_EQUAL("flashcode", otr_irc_nick_display ("srv_disp", "flashcode"));

    /* Nick change of an unknown nick: not remembered. */
    otr_irc_nick_rename ("srv_disp", "carol", "Carol2");
    STRCMP_EQUAL("carol2", otr_irc_nick_display ("srv_disp", "carol2"));

    otr_irc_nicks_free ();
    POINTERS_EQUAL(NULL, otr_irc_nicks);
    otr_irc_nicks_free ();

    run_cmd_quiet ("/mute /server add test_otr_disp fake:127.0.0.1");
    run_cmd_quiet ("/connect test_otr_disp");
    server = irc_server_search ("test_otr_disp");
    CHECK(server);
    irc_server_set_nick (server, "alice");
    server->is_connected = 1;

    /* Nick not known: nick displayed in the private buffer. */
    channel = irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE, "Bob", 0, 0);
    CHECK(channel);
    STRCMP_EQUAL("Bob", otr_irc_nick_display ("test_otr_disp", "bob"));
    gui_buffer_close (channel->buffer);
    STRCMP_EQUAL("bob", otr_irc_nick_display ("test_otr_disp", "bob"));

    /* Real case of nick received in a message, displayed in core buffer. */
    ptr_last_line = gui_buffers->own_lines->last_line;
    otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg", "test_otr_disp",
                        ":FlashCode!u@h PRIVMSG alice :?OTR Error: test");
    STRCMP_EQUAL("FlashCode",
                 otr_irc_nick_display ("test_otr_disp", "flashcode"));
    LONGS_EQUAL(1, core_line_displayed (ptr_last_line,
                                        "[FlashCode] Received OTR error: "
                                        "test"));
    ptr_last_line = gui_buffers->own_lines->last_line;
    otr_buffer_peer_print ("test_otr_disp", "flashcode", 0, "message");
    LONGS_EQUAL(1, core_line_displayed (ptr_last_line,
                                        "[FlashCode] message"));

    /* Nick change of the peer. */
    otr_irc_nick_cb (NULL, NULL, "test_otr_disp,irc_in2_nick", NULL,
                     (void *)":FlashCode!u@h NICK :FlashCode2");
    STRCMP_EQUAL("FlashCode2",
                 otr_irc_nick_display ("test_otr_disp", "flashcode2"));

    ptr_context = otrl_context_find (otr_us, "flashcode", "alice@test_otr_disp",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    if (ptr_context)
        otrl_context_forget (ptr_context);
    otr_irc_nicks_free ();

    run_cmd_quiet ("/mute /disconnect test_otr_disp");
    run_cmd_quiet ("/mute /server del test_otr_disp");
}

/*
 * Test functions:
 *   otr_irc_nick_tolower
 */

TEST(OtrIrc, NickTolower)
{
    struct t_irc_server *server;
    char *str;

    POINTERS_EQUAL(NULL, otr_irc_nick_tolower ("test", NULL));

    /* Unknown server: casemapping "rfc1459". */
    WEE_TEST_STR("", otr_irc_nick_tolower ("unknown_server", ""));
    WEE_TEST_STR("nick{a}|~_", otr_irc_nick_tolower ("unknown_server",
                                                     "NICK[A]\\^_"));
    WEE_TEST_STR("\xc3\x89lan", otr_irc_nick_tolower ("unknown_server",
                                                     "\xc3\x89lan"));

    run_cmd_quiet ("/mute /server add test_otr_cm fake:127.0.0.1");
    run_cmd_quiet ("/connect test_otr_cm");
    server = irc_server_search ("test_otr_cm");
    CHECK(server);

    /* No casemapping received from server: "rfc1459". */
    WEE_TEST_STR("nick{a}|~", otr_irc_nick_tolower ("test_otr_cm",
                                                    "Nick[A]\\^"));

    server->casemapping = IRC_SERVER_CASEMAPPING_RFC1459;
    WEE_TEST_STR("nick{a}|~", otr_irc_nick_tolower ("test_otr_cm",
                                                    "Nick[A]\\^"));

    server->casemapping = IRC_SERVER_CASEMAPPING_STRICT_RFC1459;
    WEE_TEST_STR("nick{a}|^", otr_irc_nick_tolower ("test_otr_cm",
                                                    "Nick[A]\\^"));

    server->casemapping = IRC_SERVER_CASEMAPPING_ASCII;
    WEE_TEST_STR("nick[a]\\^", otr_irc_nick_tolower ("test_otr_cm",
                                                     "Nick[A]\\^"));

    run_cmd_quiet ("/mute /disconnect test_otr_cm");
    run_cmd_quiet ("/mute /server del test_otr_cm");
}

/*
 * Test functions:
 *   otr_irc_privmsg_max_length
 */

TEST(OtrIrc, PrivmsgMaxLength)
{
    struct t_irc_server *server;

    LONGS_EQUAL(-1, otr_irc_privmsg_max_length ("test", NULL));

    /* Unknown server: 510 - 93 - "PRIVMSG " - nick - " " - ":". */
    LONGS_EQUAL(403, otr_irc_privmsg_max_length ("unknown_server", "nick"));
    LONGS_EQUAL(403, otr_irc_privmsg_max_length (NULL, "nick"));

    run_cmd_quiet ("/mute /server add test_otr_max fake:127.0.0.1");
    run_cmd_quiet ("/connect test_otr_max");
    server = irc_server_search ("test_otr_max");
    CHECK(server);

    LONGS_EQUAL(403, otr_irc_privmsg_max_length ("test_otr_max", "nick"));

    /* NICKLEN=32 received from server. */
    server->nick_max_length = 32;
    LONGS_EQUAL(387, otr_irc_privmsg_max_length ("test_otr_max", "nick"));

    /* Split disabled. */
    run_cmd_quiet ("/mute /set irc.server.test_otr_max.split_msg_max_length 0");
    LONGS_EQUAL(-1, otr_irc_privmsg_max_length ("test_otr_max", "nick"));

    run_cmd_quiet ("/mute /disconnect test_otr_max");
    run_cmd_quiet ("/mute /server del test_otr_max");
}

/*
 * Test functions:
 *   otr_irc_name_is_valid
 */

TEST(OtrIrc, NameIsValid)
{
    char name[512];

    LONGS_EQUAL(0, otr_irc_name_is_valid (NULL));
    LONGS_EQUAL(0, otr_irc_name_is_valid (""));
    LONGS_EQUAL(0, otr_irc_name_is_valid ("bob\tcarol"));
    LONGS_EQUAL(0, otr_irc_name_is_valid ("bob\rcarol"));
    LONGS_EQUAL(0, otr_irc_name_is_valid ("bob\ncarol"));
    LONGS_EQUAL(0, otr_irc_name_is_valid ("\x01" "bob"));
    LONGS_EQUAL(0, otr_irc_name_is_valid ("bob\x1f"));
    LONGS_EQUAL(1, otr_irc_name_is_valid ("bob"));
    LONGS_EQUAL(1, otr_irc_name_is_valid ("bob carol"));
    LONGS_EQUAL(1, otr_irc_name_is_valid ("noël"));
    LONGS_EQUAL(1, otr_irc_name_is_valid ("[bob]~^"));

    memset (name, 'a', OTR_IRC_NAME_MAX_LENGTH + 1);
    name[OTR_IRC_NAME_MAX_LENGTH + 1] = '\0';
    LONGS_EQUAL(0, otr_irc_name_is_valid (name));
    name[OTR_IRC_NAME_MAX_LENGTH] = '\0';
    LONGS_EQUAL(1, otr_irc_name_is_valid (name));
}

/*
 * Test functions:
 *   otr_irc_is_nick
 */

TEST(OtrIrc, IsNick)
{
    LONGS_EQUAL(0, otr_irc_is_nick ("test", NULL));
    LONGS_EQUAL(0, otr_irc_is_nick ("test", ""));
    LONGS_EQUAL(0, otr_irc_is_nick ("test", "#chan"));
    LONGS_EQUAL(0, otr_irc_is_nick ("test", "@#chan"));
    LONGS_EQUAL(0, otr_irc_is_nick ("test", "bob,carol"));
    LONGS_EQUAL(0, otr_irc_is_nick ("test", "bob carol"));
    LONGS_EQUAL(1, otr_irc_is_nick ("test", "bob"));
    LONGS_EQUAL(1, otr_irc_is_nick ("test", "nick[a]"));
    LONGS_EQUAL(1, otr_irc_is_nick (NULL, "bob"));
}

/*
 * Test functions:
 *   otr_irc_nick_equal
 */

TEST(OtrIrc, NickEqual)
{
    struct t_irc_server *server;

    LONGS_EQUAL(0, otr_irc_nick_equal ("test", NULL, NULL));
    LONGS_EQUAL(0, otr_irc_nick_equal ("test", "bob", NULL));
    LONGS_EQUAL(0, otr_irc_nick_equal ("test", NULL, "bob"));
    LONGS_EQUAL(0, otr_irc_nick_equal ("test", "bob", "alice"));
    LONGS_EQUAL(1, otr_irc_nick_equal ("test", "bob", "bob"));
    LONGS_EQUAL(1, otr_irc_nick_equal ("test", "bob", "BOB"));
    LONGS_EQUAL(1, otr_irc_nick_equal ("test", "nick[a]", "NICK{A}"));
    LONGS_EQUAL(1, otr_irc_nick_equal (NULL, "nick^", "nick~"));

    run_cmd_quiet ("/mute /server add test_otr_eq fake:127.0.0.1");
    run_cmd_quiet ("/connect test_otr_eq");
    server = irc_server_search ("test_otr_eq");
    CHECK(server);

    server->casemapping = IRC_SERVER_CASEMAPPING_ASCII;
    LONGS_EQUAL(1, otr_irc_nick_equal ("test_otr_eq", "bob", "BOB"));
    LONGS_EQUAL(0, otr_irc_nick_equal ("test_otr_eq", "nick[a]", "nick{a}"));

    run_cmd_quiet ("/mute /disconnect test_otr_eq");
    run_cmd_quiet ("/mute /server del test_otr_eq");
}
