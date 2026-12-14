/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test OTR modifier functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-line.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/otr/otr.h"
#include "src/plugins/otr/otr-context.h"
#include "src/plugins/otr/otr-irc.h"
#include "src/plugins/otr/otr-key.h"
#include "src/plugins/otr/otr-modifier.h"

extern int otr_modifier_is_base64_part (const char *line);
extern int otr_modifier_is_encrypted_data (const char *message);
extern int otr_modifier_assembly_stale (struct t_otr_peer_data *peer_data,
                                        time_t now);
extern int otr_modifier_assemble (struct t_otr_peer_data *peer_data,
                                  const char *line, char **message);
extern int otr_modifier_assembly_timer_cb (const void *pointer, void *data,
                                           int remaining_calls);
extern int otr_modifier_parse_out_privmsg (const char *message, char **tags,
                                           char **target, const char **text);
extern int otr_modifier_all_targets_channels (const char *server,
                                              const char *targets);
extern int otr_modifier_must_hold (const char *account, const char *peer);
extern int otr_modifier_compute_policies ();
extern int otr_modifier_otr_used (int outgoing);
extern int otr_modifier_remove_batch (const char *server,
                                      const char *message);
extern char *otr_modifier_remove_batch_tag (const char *server,
                                            const char *tags);
}

TEST_GROUP(OtrModifier)
{
    /*
     * Count lines containing a string in all buffers.
     */
    int count_lines (const char *string)
    {
        struct t_gui_buffer *ptr_buffer;
        struct t_gui_line *ptr_line;
        int count;

        count = 0;
        for (ptr_buffer = gui_buffers; ptr_buffer;
             ptr_buffer = ptr_buffer->next_buffer)
        {
            for (ptr_line = ptr_buffer->own_lines->first_line; ptr_line;
                 ptr_line = ptr_line->next_line)
            {
                if (ptr_line->data->message
                    && strstr (ptr_line->data->message, string))
                {
                    count++;
                }
            }
        }
        return count;
    }
};

/*
 * Test functions:
 *   otr_modifier_is_base64_part
 */

TEST(OtrModifier, IsBase64Part)
{
    LONGS_EQUAL(0, otr_modifier_is_base64_part (""));
    LONGS_EQUAL(0, otr_modifier_is_base64_part ("."));
    LONGS_EQUAL(0, otr_modifier_is_base64_part ("a.b"));
    LONGS_EQUAL(0, otr_modifier_is_base64_part ("abc.."));
    LONGS_EQUAL(0, otr_modifier_is_base64_part ("hello world"));
    LONGS_EQUAL(0, otr_modifier_is_base64_part ("abc,"));
    LONGS_EQUAL(1, otr_modifier_is_base64_part ("abc"));
    LONGS_EQUAL(1, otr_modifier_is_base64_part ("abc."));
    LONGS_EQUAL(1, otr_modifier_is_base64_part ("AZaz09+/=="));
}

/*
 * Test functions:
 *   otr_modifier_is_encrypted_data
 */

TEST(OtrModifier, IsEncryptedData)
{
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data (NULL));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data (""));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data ("hello"));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data ("?OTR is that you"));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data ("hello ?OTR"));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data ("?OTRv23?"));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data ("?OTR Error: test"));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data ("?OTR:AAMCabc."));
    LONGS_EQUAL(0, otr_modifier_is_encrypted_data ("?OTR:"));

    /* Encrypted data (versions 3 and 2), optionally after some text. */
    LONGS_EQUAL(1, otr_modifier_is_encrypted_data ("?OTR:AAMDabc."));
    LONGS_EQUAL(1, otr_modifier_is_encrypted_data ("?OTR:AAIDabc."));
    LONGS_EQUAL(1, otr_modifier_is_encrypted_data ("text ?OTR:AAMDabc."));

    /* Fragments (versions 3 and 2). */
    LONGS_EQUAL(1, otr_modifier_is_encrypted_data (
                    "?OTR|5a73a599|27e31597,00001,00002,abc,"));
    LONGS_EQUAL(1, otr_modifier_is_encrypted_data ("?OTR,1,2,abc,"));
}

/*
 * Test functions:
 *   otr_modifier_assemble
 */

TEST(OtrModifier, Assemble)
{
    struct t_otr_peer_data peer_data;
    char *message, *line;

    memset (&peer_data, 0, sizeof (peer_data));

    /* Lines returned as-is. */
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "hello", &message));
    STRCMP_EQUAL("hello", message);
    free (message);
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "?OTRv23?", &message));
    STRCMP_EQUAL("?OTRv23?", message);
    free (message);
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data,
                                          "?OTR|1|2,00001,00002,abc,",
                                          &message));
    STRCMP_EQUAL("?OTR|1|2,00001,00002,abc,", message);
    free (message);
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "?OTR:AAMDabc.",
                                          &message));
    STRCMP_EQUAL("?OTR:AAMDabc.", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);

    /* Plain text starting with "?OTR" must not hide next lines. */
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "?OTR is that you",
                                          &message));
    STRCMP_EQUAL("?OTR is that you", message);
    free (message);
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "hello", &message));
    STRCMP_EQUAL("hello", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);

    /* OTR message split over 3 lines. */
    message = NULL;
    LONGS_EQUAL(0, otr_modifier_assemble (&peer_data, "?OTR:AAMDabc",
                                          &message));
    POINTERS_EQUAL(NULL, message);
    STRCMP_EQUAL("?OTR:AAMDabc", peer_data.assembly);
    LONGS_EQUAL(0, otr_modifier_assemble (&peer_data, "defghi", &message));
    POINTERS_EQUAL(NULL, message);
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "j.", &message));
    STRCMP_EQUAL("?OTR:AAMDabcdefghij.", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);
    LONGS_EQUAL(0, peer_data.assembly_length);

    /* Plain text starting with "?OTR:" (not base64) must not be hidden. */
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "?OTR: what is that",
                                          &message));
    STRCMP_EQUAL("?OTR: what is that", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);
    message = NULL;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "?OTR:", &message));
    STRCMP_EQUAL("?OTR:", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);

    /* Short base64 line (not a continuation) after an incomplete message. */
    message = NULL;
    LONGS_EQUAL(0, otr_modifier_assemble (&peer_data, "?OTR:AAMDabcdef",
                                          &message));
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "ok", &message));
    STRCMP_EQUAL("ok", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);
    LONGS_EQUAL(0, peer_data.assembly_first_length);

    /* Incomplete OTR message dropped by a line which is not base64. */
    message = NULL;
    LONGS_EQUAL(0, otr_modifier_assemble (&peer_data, "?OTR:AAMDabc",
                                          &message));
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "hello world",
                                          &message));
    STRCMP_EQUAL("hello world", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);

    /* Incomplete OTR message dropped when the max size is reached. */
    line = (char *)malloc (OTR_MAX_ASSEMBLY);
    CHECK(line);
    memset (line, 'A', OTR_MAX_ASSEMBLY - 1);
    line[OTR_MAX_ASSEMBLY - 1] = '\0';
    message = NULL;
    LONGS_EQUAL(0, otr_modifier_assemble (&peer_data, "?OTR:AAMDabc",
                                          &message));
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, line, &message));
    STRCMP_EQUAL(line, message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);
    free (line);
}

/*
 * Test functions:
 *   otr_modifier_parse_out_privmsg
 */

TEST(OtrModifier, ParseOutPrivmsg)
{
    char *tags, *target;
    const char *text;

    tags = NULL;
    target = NULL;
    text = NULL;
    /* Not a PRIVMSG. */
    LONGS_EQUAL(0, otr_modifier_parse_out_privmsg ("", &tags, &target, &text));
    LONGS_EQUAL(0, otr_modifier_parse_out_privmsg ("NOTICE bob :hello",
                                                   &tags, &target, &text));
    LONGS_EQUAL(0, otr_modifier_parse_out_privmsg ("@batch=abc",
                                                   &tags, &target, &text));
    LONGS_EQUAL(0, otr_modifier_parse_out_privmsg ("@batch=abc NOTICE bob :hi",
                                                   &tags, &target, &text));
    LONGS_EQUAL(0, otr_modifier_parse_out_privmsg (
                    "BATCH +abc draft/multiline #chan", &tags, &target, &text));
    LONGS_EQUAL(0, otr_modifier_parse_out_privmsg ("BATCH -abc",
                                                   &tags, &target, &text));
    POINTERS_EQUAL(NULL, tags);
    POINTERS_EQUAL(NULL, target);

    /* Invalid PRIVMSG. */
    LONGS_EQUAL(-1, otr_modifier_parse_out_privmsg ("PRIVMSG bob",
                                                    &tags, &target, &text));
    LONGS_EQUAL(-1, otr_modifier_parse_out_privmsg ("@batch=abc PRIVMSG bob",
                                                    &tags, &target, &text));
    POINTERS_EQUAL(NULL, tags);
    POINTERS_EQUAL(NULL, target);

    LONGS_EQUAL(1, otr_modifier_parse_out_privmsg ("PRIVMSG bob :hello world",
                                                   &tags, &target, &text));
    POINTERS_EQUAL(NULL, tags);
    STRCMP_EQUAL("bob", target);
    STRCMP_EQUAL("hello world", text);
    free (target);

    LONGS_EQUAL(1, otr_modifier_parse_out_privmsg ("  privmsg  bob hello",
                                                   &tags, &target, &text));
    POINTERS_EQUAL(NULL, tags);
    STRCMP_EQUAL("bob", target);
    STRCMP_EQUAL("hello", text);
    free (target);

    /* Message with IRC tags (for example a multiline batch). */
    LONGS_EQUAL(1, otr_modifier_parse_out_privmsg (
                    "@batch=abc;+draft/reply=1 PRIVMSG #chan :line 1",
                    &tags, &target, &text));
    STRCMP_EQUAL("@batch=abc;+draft/reply=1 ", tags);
    STRCMP_EQUAL("#chan", target);
    STRCMP_EQUAL("line 1", text);
    free (tags);
    free (target);
}

/*
 * Test functions:
 *   otr_modifier_all_targets_channels
 */

TEST(OtrModifier, AllTargetsChannels)
{
    LONGS_EQUAL(0, otr_modifier_all_targets_channels ("test", "bob"));
    LONGS_EQUAL(0, otr_modifier_all_targets_channels ("test", "#chan,bob"));
    LONGS_EQUAL(1, otr_modifier_all_targets_channels ("test", "#chan"));
    LONGS_EQUAL(1, otr_modifier_all_targets_channels ("test", "#a,#b"));
    LONGS_EQUAL(1, otr_modifier_all_targets_channels ("test", ",#a,,#b,"));
}

/*
 * Test functions:
 *   otr_modifier_compute_policies
 *   otr_modifier_otr_used
 */

TEST(OtrModifier, OtrUsed)
{
    struct t_otr_peer_data *ptr_peer_data;
    ConnContext *ptr_context;

    /* OTR not used. */
    LONGS_EQUAL(0, otr_modifier_compute_policies ());
    LONGS_EQUAL(0, otr_modifier_otr_used (0));
    LONGS_EQUAL(0, otr_modifier_otr_used (1));

    /* Whitespace tag sent: OTR used for outgoing messages only. */
    config_file_option_set_with_string ("otr.policy_default.send_tag", "on");
    LONGS_EQUAL(OTR_MODIFIER_POLICY_SEND_TAG,
                otr_modifier_compute_policies ());
    LONGS_EQUAL(0, otr_modifier_otr_used (0));
    LONGS_EQUAL(1, otr_modifier_otr_used (1));
    config_file_option_set_with_string ("otr.policy_default.send_tag", "off");
    LONGS_EQUAL(0, otr_modifier_otr_used (1));

    /* Encryption required for a peer: OTR used. */
    config_file_option_set_with_string (
        "otr.policy.srv_otr_used.alice.bob.require_encryption", "on");
    LONGS_EQUAL(OTR_MODIFIER_POLICY_REQUIRE_ENCRYPTION,
                otr_modifier_compute_policies ());
    LONGS_EQUAL(1, otr_modifier_otr_used (0));
    LONGS_EQUAL(1, otr_modifier_otr_used (1));
    run_cmd_quiet (
        "/mute /unset otr.policy.srv_otr_used.alice.bob.require_encryption");
    LONGS_EQUAL(0, otr_modifier_otr_used (0));
    LONGS_EQUAL(0, otr_modifier_otr_used (1));

    /* OTR session started with a peer: OTR used. */
    ptr_peer_data = otr_context_peer_data_for ("alice@srv_otr_used", "bob");
    CHECK(ptr_peer_data);
    ptr_context = otrl_context_find (otr_us, "bob", "alice@srv_otr_used",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    ptr_context->msgstate = OTRL_MSGSTATE_FINISHED;
    LONGS_EQUAL(1, otr_modifier_otr_used (0));
    LONGS_EQUAL(1, otr_modifier_otr_used (1));
    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;
    LONGS_EQUAL(0, otr_modifier_otr_used (0));

    /* Messages held: OTR used. */
    CHECK(otr_context_hold_message (ptr_peer_data, "held"));
    LONGS_EQUAL(1, otr_modifier_otr_used (0));
    LONGS_EQUAL(1, otr_modifier_otr_used (1));
    otr_context_clear_held_messages (ptr_peer_data);
    LONGS_EQUAL(0, otr_modifier_otr_used (1));

    /*
     * Whitespace tag sent, no answer yet: OTR used for incoming messages
     * (only if the policy "send_tag" is still enabled).
     */
    ptr_context->otr_offer = ConnContext::OFFER_SENT;
    LONGS_EQUAL(0, otr_modifier_otr_used (0));
    config_file_option_set_with_string ("otr.policy_default.send_tag", "on");
    LONGS_EQUAL(1, otr_modifier_otr_used (0));
    ptr_context->otr_offer = ConnContext::OFFER_REJECTED;
    LONGS_EQUAL(0, otr_modifier_otr_used (0));
    config_file_option_set_with_string ("otr.policy_default.send_tag", "off");
    ptr_context->otr_offer = ConnContext::OFFER_NOT;

    /* OTR message being assembled: OTR used for incoming messages. */
    ptr_peer_data->assembly = strdup ("?OTR:AAMR");
    LONGS_EQUAL(1, otr_modifier_otr_used (0));
    LONGS_EQUAL(0, otr_modifier_otr_used (1));
    free (ptr_peer_data->assembly);
    ptr_peer_data->assembly = NULL;
    LONGS_EQUAL(0, otr_modifier_otr_used (0));

    /* Private key being generated: OTR used for outgoing messages. */
    LONGS_EQUAL(1, otr_key_generate ("alice@srv_otr_used", OTR_PROTOCOL,
                                     NULL));
    LONGS_EQUAL(0, otr_modifier_otr_used (0));
    LONGS_EQUAL(1, otr_modifier_otr_used (1));
    otr_key_generation_free_all ();
    LONGS_EQUAL(0, otr_modifier_otr_used (1));

    /* Multiline batch removed: OTR used for outgoing messages. */
    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;
    run_cmd_quiet ("/mute /server add srv_otr_used fake:127.0.0.1");
    LONGS_EQUAL(1, otr_modifier_remove_batch (
                    "srv_otr_used", "BATCH +abc draft/multiline bob"));
    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;
    LONGS_EQUAL(0, otr_modifier_otr_used (0));
    LONGS_EQUAL(1, otr_modifier_otr_used (1));
    otr_modifier_free_removed_batches ();
    LONGS_EQUAL(0, otr_modifier_otr_used (1));
    run_cmd_quiet ("/mute /server del srv_otr_used");

    otrl_context_forget (ptr_context);
}

/*
 * Test functions:
 *   otr_modifier_in_cb (OTR not used)
 *   otr_modifier_out_cb (OTR not used)
 */

TEST(OtrModifier, OtrNotUsed)
{
    struct t_irc_server *server;
    ConnContext *ptr_context;
    char *str;

    run_cmd_quiet ("/mute /server add srv_otr_unused fake:127.0.0.1");
    run_cmd_quiet ("/connect srv_otr_unused");
    server = irc_server_search ("srv_otr_unused");
    CHECK(server);
    irc_server_set_nick (server, "alice");
    server->is_connected = 1;

    /* Incoming message without OTR: unchanged, not handled (no context). */
    POINTERS_EQUAL(NULL,
                   otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                       "srv_otr_unused",
                                       ":bob!u@h PRIVMSG alice :hello"));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us, "bob", "alice@srv_otr_unused",
                                      OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));

    /* Outgoing message: unchanged, not handled (no context). */
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_unused",
                                        "PRIVMSG carol :hello"));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us, "carol", "alice@srv_otr_unused",
                                      OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));

    /* Whitespace tag sent: outgoing message handled (tag added). */
    config_file_option_set_with_string ("otr.policy_default.send_tag", "on");
    str = otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                               "srv_otr_unused", "PRIVMSG carol :hello");
    CHECK(str);
    STRNCMP_EQUAL("PRIVMSG carol :hello" OTRL_MESSAGE_TAG_BASE, str,
                  strlen ("PRIVMSG carol :hello" OTRL_MESSAGE_TAG_BASE));
    free (str);
    CHECK(otrl_context_find (otr_us, "carol", "alice@srv_otr_unused",
                             OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                             NULL, NULL, NULL));

    /*
     * Whitespace tag sent, plain text answer of the peer: handled, so that
     * libotr stops sending the tag (peer does not use OTR).
     */
    ptr_context = otrl_context_find (otr_us, "carol", "alice@srv_otr_unused",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    LONGS_EQUAL(ConnContext::OFFER_SENT, ptr_context->otr_offer);
    POINTERS_EQUAL(NULL,
                   otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                       "srv_otr_unused",
                                       ":carol!u@h PRIVMSG alice :hello"));
    LONGS_EQUAL(ConnContext::OFFER_REJECTED, ptr_context->otr_offer);
    otrl_context_forget (ptr_context);
    config_file_option_set_with_string ("otr.policy_default.send_tag", "off");

    /*
     * OTR message split over several IRC lines: the next lines (only base64
     * chars) are assembled.
     */
    WEE_TEST_STR("",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                     "srv_otr_unused",
                                     ":eve!u@h PRIVMSG alice :?OTR:AAMR"));
    WEE_TEST_STR("",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                     "srv_otr_unused",
                                     ":eve!u@h PRIVMSG alice :QUJD"));
    ptr_context = otrl_context_find (otr_us, "eve", "alice@srv_otr_unused",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    STRCMP_EQUAL("?OTR:AAMRQUJD",
                 ((struct t_otr_peer_data *)ptr_context->app_data)->assembly);
    otrl_context_forget (ptr_context);

    /* Incoming OTR query: always handled (context created). */
    otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg", "srv_otr_unused",
                        ":dave!u@h PRIVMSG alice :?OTRv23?");
    ptr_context = otrl_context_find (otr_us, "dave", "alice@srv_otr_unused",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    otrl_context_forget (ptr_context);

    /* Outgoing OTR query typed by the user: rewritten by libotr. */
    str = otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                               "srv_otr_unused", "PRIVMSG frank :?OTR?");
    CHECK(str);
    STRNCMP_EQUAL("PRIVMSG frank :?OTRv", str,
                  strlen ("PRIVMSG frank :?OTRv"));
    free (str);
    ptr_context = otrl_context_find (otr_us, "frank", "alice@srv_otr_unused",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    otrl_context_forget (ptr_context);

    run_cmd_quiet ("/mute /disconnect srv_otr_unused");
    run_cmd_quiet ("/mute /server del srv_otr_unused");
}

/*
 * Test functions:
 *   otr_modifier_in_cb (invalid nick)
 */

TEST(OtrModifier, InCbInvalidNick)
{
    struct t_irc_server *server;
    ConnContext *ptr_context;
    char message[1024], nick[512];

    run_cmd_quiet ("/mute /server add srv_otr_nick fake:127.0.0.1");
    run_cmd_quiet ("/connect srv_otr_nick");
    server = irc_server_search ("srv_otr_nick");
    CHECK(server);
    irc_server_set_nick (server, "alice");
    server->is_connected = 1;

    /* Incoming OTR query from a nick with tabs: not handled (no context). */
    POINTERS_EQUAL(NULL,
                   otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                       "srv_otr_nick",
                                       ":bob\tirc\t"
                                       "abababababababababababababababababababab"
                                       "!u@h PRIVMSG alice :?OTRv23?"));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us,
                                      "bob\tirc\t"
                                      "abababababababababababababababababababab",
                                      "alice@srv_otr_nick", OTR_PROTOCOL,
                                      OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));

    /* Incoming OTR query from a nick too long: not handled (no context). */
    memset (nick, 'a', OTR_IRC_NAME_MAX_LENGTH + 1);
    nick[OTR_IRC_NAME_MAX_LENGTH + 1] = '\0';
    snprintf (message, sizeof (message),
              ":%s!u@h PRIVMSG alice :?OTRv23?", nick);
    POINTERS_EQUAL(NULL,
                   otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                       "srv_otr_nick", message));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us, nick, "alice@srv_otr_nick",
                                      OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));

    /*
     * Incoming OTR query from a nick not valid for the IRC plugin (starting
     * with a digit, like a nick changed after a collision on IRCnet): handled
     * (context created).
     */
    otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg", "srv_otr_nick",
                        ":0PNAAAAAA!u@h PRIVMSG alice :?OTRv23?");
    ptr_context = otrl_context_find (otr_us, "0pnaaaaaa", "alice@srv_otr_nick",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    otrl_context_forget (ptr_context);

    /*
     * Incoming OTR query from a nick with non-ASCII chars (allowed by some
     * servers that do not send UTF8MAPPING): handled (context created).
     */
    otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg", "srv_otr_nick",
                        ":noël!u@h PRIVMSG alice :?OTRv23?");
    ptr_context = otrl_context_find (otr_us, "noël",
                                     "alice@srv_otr_nick",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    otrl_context_forget (ptr_context);

    CHECK(hashtable_has_key (otr_irc_nicks, "srv_otr_nick,0pnaaaaaa"));
    CHECK(hashtable_has_key (otr_irc_nicks, "srv_otr_nick,noël"));
    hashtable_remove (otr_irc_nicks, "srv_otr_nick,0pnaaaaaa");
    hashtable_remove (otr_irc_nicks, "srv_otr_nick,noël");

    run_cmd_quiet ("/mute /disconnect srv_otr_nick");
    run_cmd_quiet ("/mute /server del srv_otr_nick");
}

/*
 * Test functions:
 *   otr_modifier_out_cb (invalid nick)
 */

TEST(OtrModifier, OutCbInvalidNick)
{
    struct t_irc_server *server;
    char *str, message[1024], nick[512];
    int count;

    run_cmd_quiet ("/mute /server add srv_otr_out_nick fake:127.0.0.1");
    run_cmd_quiet ("/connect srv_otr_out_nick");
    server = irc_server_search ("srv_otr_out_nick");
    CHECK(server);
    irc_server_set_nick (server, "alice");
    server->is_connected = 1;

    memset (nick, 'b', OTR_IRC_NAME_MAX_LENGTH + 1);
    nick[OTR_IRC_NAME_MAX_LENGTH + 1] = '\0';
    snprintf (message, sizeof (message), "PRIVMSG %s :hello", nick);

    /* Encryption not required: message sent unchanged (no context). */
    config_file_option_set_with_string ("otr.policy_default.send_tag", "on");
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_out_nick",
                                        "PRIVMSG bob\tx :hello"));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us, "bob\tx", "alice@srv_otr_out_nick",
                                      OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_out_nick", message));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us, nick, "alice@srv_otr_out_nick",
                                      OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));
    run_cmd_quiet ("/mute /unset otr.policy_default.send_tag");

    /* Encryption required: message not sent (no context). */
    config_file_option_set_with_string (
        "otr.policy.srv_otr_out_nick.alice.require_encryption", "on");
    count = count_lines ("can not be used with this nick; message not sent");
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_out_nick",
                                      "PRIVMSG bob\tx :hello"));
    LONGS_EQUAL(count + 1,
                count_lines ("can not be used with this nick; message not sent"));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us, "bob\tx", "alice@srv_otr_out_nick",
                                      OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_out_nick", message));
    POINTERS_EQUAL(NULL,
                   otrl_context_find (otr_us, nick, "alice@srv_otr_out_nick",
                                      OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                      NULL, NULL, NULL));
    run_cmd_quiet ("/mute /unset "
                   "otr.policy.srv_otr_out_nick.alice.require_encryption");

    /* OTR not used: message sent unchanged, even with an invalid own nick. */
    irc_server_set_nick (server, "alice\tx");
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_out_nick",
                                        "PRIVMSG bob :hello"));

    /* Own nick that can not be used with OTR: message not sent. */
    config_file_option_set_with_string ("otr.policy_default.send_tag", "on");
    count = count_lines ("OTR can not be used with your nick; message not sent");
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_out_nick", "PRIVMSG bob :hello"));
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_out_nick",
                                      "PRIVMSG bob\tx :hello"));
    LONGS_EQUAL(count + 2,
                count_lines ("OTR can not be used with your nick; "
                             "message not sent"));
    run_cmd_quiet ("/mute /unset otr.policy_default.send_tag");

    run_cmd_quiet ("/mute /disconnect srv_otr_out_nick");
    run_cmd_quiet ("/mute /server del srv_otr_out_nick");
}

/*
 * Test functions:
 *   otr_modifier_in_cb
 */

TEST(OtrModifier, InCb)
{
    ConnContext *ptr_context;
    char *str;

    ptr_context = otrl_context_find (otr_us, "bob", "alice@srv_otr",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 1,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);

    /* Plaintext without OTR session: unchanged. */
    POINTERS_EQUAL(NULL,
                   otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg", "srv_otr",
                                       ":bob!u@h PRIVMSG alice :hello"));

    /* Plaintext during an encrypted session: displayed with a prefix. */
    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :Unencrypted message received: hello",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg", "srv_otr",
                                     ":bob!u@h PRIVMSG alice :hello"));
    WEE_TEST_STR("@time=2026-01-01T00:00:00.000Z :bob!u@h PRIVMSG alice "
                 ":Unencrypted message received: hello",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg", "srv_otr",
                                     "@time=2026-01-01T00:00:00.000Z "
                                     ":bob!u@h PRIVMSG alice :hello"));
    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;
}

/*
 * Test functions:
 *   otr_modifier_out_cb
 */

TEST(OtrModifier, OutCb)
{
    ConnContext *ptr_context;
    char *str;

    ptr_context = otrl_context_find (otr_us, "bob", "alice@srv_otr_out",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 1,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);
    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;

    /* Not a PRIVMSG, or channel: unchanged. */
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_out", "BATCH -abc"));
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_out",
                                        "PRIVMSG #chan :hello"));

    /* CTCP other than ACTION: sent unencrypted. */
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_out",
                                        "PRIVMSG bob :\x01VERSION\x01"));
    POINTERS_EQUAL(NULL,
                   otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                        "srv_otr_out",
                                        "@batch=abc PRIVMSG bob :\x01" "DCC "
                                        "SEND file 2130706433 5000 1234\x01"));

    /* OTR disabled by policies during the session: not sent in plain text. */
    config_file_option_set_with_string (
        "otr.policy.srv_otr_out.alice.bob.allow_v2", "off");
    config_file_option_set_with_string (
        "otr.policy.srv_otr_out.alice.bob.allow_v3", "off");
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_out", "PRIVMSG bob :secret"));
    ptr_context->msgstate = OTRL_MSGSTATE_FINISHED;
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_out", "PRIVMSG bob :secret"));
    run_cmd_quiet ("/mute /unset otr.policy.srv_otr_out.alice.bob.allow_v2");
    run_cmd_quiet ("/mute /unset otr.policy.srv_otr_out.alice.bob.allow_v3");

    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;
}

/*
 * Test functions:
 *   otr_modifier_remove_batch
 *   otr_modifier_remove_batch_tag
 *   otr_modifier_free_removed_batches
 */

TEST(OtrModifier, RemoveBatch)
{
    ConnContext *ptr_context;
    char *str;

    ptr_context = otrl_context_find (otr_us, "bob", "alice@srv_otr_batch",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 1,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);

    /* Not a batch, or batch not removed. */
    LONGS_EQUAL(0, otr_modifier_remove_batch ("srv_otr_batch", "PING x"));
    LONGS_EQUAL(0, otr_modifier_remove_batch ("srv_otr_batch", "BATCH"));
    LONGS_EQUAL(0, otr_modifier_remove_batch ("srv_otr_batch", "BATCH +"));
    LONGS_EQUAL(0, otr_modifier_remove_batch ("srv_otr_batch", "BATCH -abc"));
    LONGS_EQUAL(0, otr_modifier_remove_batch (
                    "srv_otr_batch", "BATCH +abc draft/multiline bob"));
    LONGS_EQUAL(0, otr_modifier_remove_batch ("srv_otr_batch", "BATCH -abc"));
    WEE_TEST_STR("@batch=abc;+draft/reply=1 ",
                 otr_modifier_remove_batch_tag ("srv_otr_batch",
                                                "@batch=abc;+draft/reply=1 "));

    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;

    /* Batch to a channel: not removed. */
    LONGS_EQUAL(0, otr_modifier_remove_batch (
                    "srv_otr_batch", "BATCH +abc draft/multiline #chan"));
    LONGS_EQUAL(0, otr_modifier_remove_batch (
                    "srv_otr_batch", "BATCH +abc other/type bob"));

    /* Batch to a nick with an encrypted session: removed. */
    LONGS_EQUAL(1, otr_modifier_remove_batch (
                    "srv_otr_batch", "BATCH +abc draft/multiline Bob"));
    WEE_TEST_STR(NULL,
                 otr_modifier_remove_batch_tag ("srv_otr_batch",
                                                "@batch=abc "));
    WEE_TEST_STR("@+draft/reply=1 ",
                 otr_modifier_remove_batch_tag ("srv_otr_batch",
                                                "@batch=abc;+draft/reply=1 "));
    WEE_TEST_STR("@a=1;b ",
                 otr_modifier_remove_batch_tag ("srv_otr_batch",
                                                "@a=1;batch=abc;b "));
    WEE_TEST_STR("@batch=other ",
                 otr_modifier_remove_batch_tag ("srv_otr_batch",
                                                "@batch=other "));
    WEE_TEST_STR("@batch=abc ",
                 otr_modifier_remove_batch_tag ("other_server",
                                                "@batch=abc "));

    /* Tag "draft/multiline-concat" removed only with a batch removed. */
    WEE_TEST_STR("@+draft/reply=1 ",
                 otr_modifier_remove_batch_tag (
                     "srv_otr_batch",
                     "@batch=abc;draft/multiline-concat;+draft/reply=1 "));
    WEE_TEST_STR(NULL,
                 otr_modifier_remove_batch_tag (
                     "srv_otr_batch", "@batch=abc;draft/multiline-concat "));
    WEE_TEST_STR("@batch=other;draft/multiline-concat ",
                 otr_modifier_remove_batch_tag (
                     "srv_otr_batch", "@batch=other;draft/multiline-concat "));

    /* Line of the batch removed and sent unencrypted: batch tag removed. */
    WEE_TEST_STR("PRIVMSG bob :\x01VERSION\x01",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_batch",
                                      "@batch=abc PRIVMSG bob "
                                      ":\x01VERSION\x01"));

    /* Continuation of a line of the batch removed, sent unencrypted. */
    WEE_TEST_STR("PRIVMSG bob :\x01VERSION\x01",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_batch",
                                      "@batch=abc;draft/multiline-concat "
                                      "PRIVMSG bob :\x01VERSION\x01"));

    /* End of batch removed. */
    LONGS_EQUAL(1, otr_modifier_remove_batch ("srv_otr_batch", "BATCH -abc"));
    LONGS_EQUAL(0, otr_modifier_remove_batch ("srv_otr_batch", "BATCH -abc"));

    /* Batch to a nick with a finished session: removed. */
    ptr_context->msgstate = OTRL_MSGSTATE_FINISHED;
    LONGS_EQUAL(1, otr_modifier_remove_batch (
                    "srv_otr_batch", "BATCH +ghi draft/multiline bob"));
    LONGS_EQUAL(1, otr_modifier_remove_batch ("srv_otr_batch", "BATCH -ghi"));
    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;

    /* Free batches removed (end of batch never sent). */
    LONGS_EQUAL(1, otr_modifier_remove_batch (
                    "srv_otr_batch", "BATCH +def draft/multiline bob"));
    CHECK(otr_modifier_removed_batches);
    otr_modifier_free_removed_batches ();
    POINTERS_EQUAL(NULL, otr_modifier_removed_batches);

    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;
}

/*
 * Test functions:
 *   otr_modifier_must_hold
 *   otr_modifier_hold_message
 */

TEST(OtrModifier, HoldMessages)
{
    struct t_irc_server *server;
    struct t_otr_peer_data *ptr_peer_data;
    ConnContext *ptr_context;
    char *str;
    int count;

    run_cmd_quiet ("/mute /server add srv_otr_hold fake:127.0.0.1");
    run_cmd_quiet ("/connect srv_otr_hold");
    server = irc_server_search ("srv_otr_hold");
    CHECK(server);
    irc_server_set_nick (server, "alice");

    ptr_peer_data = otr_context_peer_data_for ("alice@srv_otr_hold", "bob");
    CHECK(ptr_peer_data);
    ptr_context = otrl_context_find (otr_us, "bob", "alice@srv_otr_hold",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);

    /* Encryption not required: messages not held. */
    LONGS_EQUAL(0, otr_modifier_must_hold ("alice@srv_otr_hold", "bob"));

    config_file_option_set_with_string (
        "otr.policy.srv_otr_hold.alice.bob.require_encryption", "on");

    /* Encryption required and no session: messages held. */
    LONGS_EQUAL(1, otr_modifier_must_hold ("alice@srv_otr_hold", "bob"));
    count = count_lines ("NOT sent unencrypted");
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_hold", "PRIVMSG bob :line 1"));
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_hold",
                                      "@a=1 PRIVMSG bob :line 2"));
    CHECK(ptr_peer_data->held_messages);
    STRCMP_EQUAL("line 1\nline 2", *(ptr_peer_data->held_messages));

    /* Message displayed only for the first message held. */
    LONGS_EQUAL(count + 1, count_lines ("NOT sent unencrypted"));

    /* Multiline batch removed: its lines are held. */
    LONGS_EQUAL(1, otr_modifier_remove_batch (
                    "srv_otr_hold", "BATCH +ref draft/multiline bob"));
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_hold",
                                      "@batch=ref PRIVMSG bob :line 3"));
    LONGS_EQUAL(1, otr_modifier_remove_batch ("srv_otr_hold", "BATCH -ref"));
    STRCMP_EQUAL("line 1\nline 2\nline 3", *(ptr_peer_data->held_messages));

    /* Session encrypted: messages not held. */
    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;
    LONGS_EQUAL(0, otr_modifier_must_hold ("alice@srv_otr_hold", "bob"));

    /*
     * Session encrypted but messages held not sent yet: new message held
     * after them (to keep the order).
     */
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_hold",
                                      "PRIVMSG bob :line 3b"));
    STRCMP_EQUAL("line 1\nline 2\nline 3\nline 3b",
                 *(ptr_peer_data->held_messages));

    /* Policy changed during the session: messages held are being sent. */
    config_file_option_set_with_string (
        "otr.policy.srv_otr_hold.alice.bob.require_encryption", "off");
    CHECK(ptr_peer_data->held_messages);
    config_file_option_set_with_string (
        "otr.policy.srv_otr_hold.alice.bob.require_encryption", "on");
    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;

    /* Encryption not required anymore, no session: messages discarded. */
    config_file_option_set_with_string (
        "otr.policy.srv_otr_hold.alice.bob.require_encryption", "off");
    POINTERS_EQUAL(NULL, ptr_peer_data->held_messages);
    CHECK(strstr (gui_buffers->own_lines->last_line->data->message,
                  "4 messages held for the OTR session have been "
                  "discarded"));

    /* Encryption required again: new messages held. */
    config_file_option_set_with_string (
        "otr.policy.srv_otr_hold.alice.bob.require_encryption", "on");
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_hold", "PRIVMSG bob :line 4"));
    STRCMP_EQUAL("line 4", *(ptr_peer_data->held_messages));

    otr_context_clear_held_messages (ptr_peer_data);
    run_cmd_quiet ("/mute /unset "
                   "otr.policy.srv_otr_hold.alice.bob.require_encryption");

    /*
     * Encryption required by nick policy, invalid value for a new peer
     * option: refused, messages held are kept.
     */
    config_file_option_set_with_string (
        "otr.policy.srv_otr_hold.alice.require_encryption", "on");
    WEE_TEST_STR("",
                 otr_modifier_out_cb (NULL, NULL, "irc_out_privmsg",
                                      "srv_otr_hold", "PRIVMSG bob :line 5"));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_ERROR,
                config_file_option_set_with_string (
                    "otr.policy.srv_otr_hold.alice.bob.require_encryption",
                    "enabled"));
    CHECK(ptr_peer_data->held_messages);
    STRCMP_EQUAL("line 5", *(ptr_peer_data->held_messages));
    otr_context_clear_held_messages (ptr_peer_data);
    run_cmd_quiet ("/mute /unset "
                   "otr.policy.srv_otr_hold.alice.require_encryption");

    run_cmd_quiet ("/mute /disconnect srv_otr_hold");
    run_cmd_quiet ("/mute /server del srv_otr_hold");
}

/*
 * Test functions:
 *   otr_modifier_in_cb (CTCP ACTION received in plain text)
 */

TEST(OtrModifier, InCbAction)
{
    struct t_irc_server *server;
    ConnContext *ptr_context;
    char *str;

    run_cmd_quiet ("/mute /server add srv_otr_action fake:127.0.0.1");
    run_cmd_quiet ("/connect srv_otr_action");
    server = irc_server_search ("srv_otr_action");
    CHECK(server);
    irc_server_set_nick (server, "alice");

    ptr_context = otrl_context_find (otr_us, "bob", "alice@srv_otr_action",
                                     OTR_PROTOCOL, OTRL_INSTAG_MASTER, 1,
                                     NULL, NULL, NULL);
    CHECK(ptr_context);

    /* No OTR session: unchanged. */
    POINTERS_EQUAL(NULL,
                   otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                       "srv_otr_action",
                                       ":bob!u@h PRIVMSG alice "
                                       ":\x01" "ACTION waves\x01"));

    /* Other CTCP: unchanged. */
    ptr_context->msgstate = OTRL_MSGSTATE_ENCRYPTED;
    POINTERS_EQUAL(NULL,
                   otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                       "srv_otr_action",
                                       ":bob!u@h PRIVMSG alice "
                                       ":\x01VERSION\x01"));

    /* Encrypted or finished session: flagged. */
    WEE_TEST_STR(":bob!u@h PRIVMSG alice "
                 ":Unencrypted message received: /me waves",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                     "srv_otr_action",
                                     ":bob!u@h PRIVMSG alice "
                                     ":\x01" "ACTION waves\x01"));
    /* CTCP type is case insensitive (like in IRC plugin). */
    WEE_TEST_STR(":bob!u@h PRIVMSG alice "
                 ":Unencrypted message received: /me waves",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                     "srv_otr_action",
                                     ":bob!u@h PRIVMSG alice "
                                     ":\x01" "action waves\x01"));
    ptr_context->msgstate = OTRL_MSGSTATE_FINISHED;
    WEE_TEST_STR(":bob!u@h PRIVMSG alice "
                 ":Unencrypted message received: /me waves",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                     "srv_otr_action",
                                     ":bob!u@h PRIVMSG alice "
                                     ":\x01" "ACTION waves\x01"));

    /* No OTR session, but encryption required: flagged. */
    ptr_context->msgstate = OTRL_MSGSTATE_PLAINTEXT;
    config_file_option_set_with_string (
        "otr.policy.srv_otr_action.alice.bob.require_encryption", "on");
    WEE_TEST_STR(":bob!u@h PRIVMSG alice "
                 ":Unencrypted message received: /me waves",
                 otr_modifier_in_cb (NULL, NULL, "irc_in_privmsg",
                                     "srv_otr_action",
                                     ":bob!u@h PRIVMSG alice "
                                     ":\x01" "ACTION waves\x01"));
    run_cmd_quiet ("/mute /unset "
                   "otr.policy.srv_otr_action.alice.bob.require_encryption");

    run_cmd_quiet ("/mute /disconnect srv_otr_action");
    run_cmd_quiet ("/mute /server del srv_otr_action");
}

/*
 * Test functions:
 *   otr_modifier_assembly_stale
 *   otr_modifier_drop_assembly
 *   otr_modifier_assembly_timer_cb
 */

TEST(OtrModifier, AssemblyTimeout)
{
    struct t_otr_peer_data peer_data, *ptr_peer_data;
    char *message;
    time_t now;

    memset (&peer_data, 0, sizeof (peer_data));
    now = time (NULL);

    LONGS_EQUAL(0, otr_modifier_assembly_stale (NULL, now));
    LONGS_EQUAL(0, otr_modifier_assembly_stale (&peer_data, now));

    /* Assembly started. */
    message = NULL;
    LONGS_EQUAL(0, otr_modifier_assemble (&peer_data, "?OTR:abc", &message));
    CHECK(peer_data.assembly);
    LONGS_EQUAL(0, otr_modifier_assembly_stale (&peer_data, now));
    LONGS_EQUAL(1, otr_modifier_assembly_stale (
                    &peer_data, now + OTR_ASSEMBLY_TIMEOUT + 1));

    /* Next line received too late: assembly dropped, line returned as-is. */
    peer_data.assembly_time -= OTR_ASSEMBLY_TIMEOUT + 1;
    LONGS_EQUAL(1, otr_modifier_assemble (&peer_data, "def.", &message));
    STRCMP_EQUAL("def.", message);
    free (message);
    POINTERS_EQUAL(NULL, peer_data.assembly);

    /*
     * Stale assemblies dropped by the timer (only stale ones); the timer is
     * created when an assembly starts and removed when there is no assembly
     * anymore.
     */
    otr_modifier_assembly_timer_cb (NULL, NULL, 0);
    POINTERS_EQUAL(NULL, otr_modifier_assembly_timer);
    ptr_peer_data = otr_context_peer_data_for ("alice@srv_otr_asm", "bob");
    CHECK(ptr_peer_data);
    LONGS_EQUAL(0, otr_modifier_assemble (ptr_peer_data, "?OTR:abc",
                                          &message));
    CHECK(otr_modifier_assembly_timer);
    otr_modifier_assembly_timer_cb (NULL, NULL, 0);
    CHECK(ptr_peer_data->assembly);
    CHECK(otr_modifier_assembly_timer);
    ptr_peer_data->assembly_time -= OTR_ASSEMBLY_TIMEOUT + 1;
    otr_modifier_assembly_timer_cb (NULL, NULL, 0);
    POINTERS_EQUAL(NULL, ptr_peer_data->assembly);
    LONGS_EQUAL(0, ptr_peer_data->assembly_length);
    POINTERS_EQUAL(NULL, otr_modifier_assembly_timer);
}
