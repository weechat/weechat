/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC protocol functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-input.h"
#include "src/core/core-list.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-nicklist.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-batch.h"
#include "src/plugins/irc/irc-ctcp.h"
#include "src/plugins/irc/irc-ignore.h"
#include "src/plugins/irc/irc-protocol.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-modelist.h"
#include "src/plugins/irc/irc-nick.h"
#include "src/plugins/irc/irc-sasl.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/irc/irc-typing.h"
#include "src/plugins/logger/logger-config.h"
#include "src/plugins/typing/typing-config.h"
#include "src/plugins/typing/typing-status.h"
#include "src/plugins/xfer/xfer-buffer.h"

extern int irc_protocol_is_numeric_command (const char *str);
extern int irc_protocol_log_level_for_command (const char *command);
extern const char *irc_protocol_nick_address (struct t_irc_server *server,
                                              int server_message,
                                              struct t_irc_nick *nick,
                                              const char *nickname,
                                              const char *address);
extern char *irc_protocol_string_params (const char **params,
                                         int arg_start, int arg_end);
extern char *irc_protocol_cap_to_enable (const char *capabilities,
                                         int sasl_requested);
extern int gui_line_prefix_is_same_nick (struct t_gui_line *line,
                                         int direction);
}

#define IRC_FAKE_SERVER "fake"
#define IRC_MSG_005 "PREFIX=(ohv)@%+ MAXLIST=bqeI:100 MODES=4 "         \
    "NETWORK=StaticBox STATUSMSG=@+ CALLERID=g "                        \
    "CASEMAPPING=strict-rfc1459 LINELEN=4096 NICKLEN=30 MAXNICKLEN=31 " \
    "USERLEN=16 HOSTLEN=32 CHANNELLEN=50 TOPICLEN=390 DEAF=D "          \
    "CHANTYPES=# CHANMODES=eIbq,k,flj,CFLMPQScgimnprstuz "              \
    "MONITOR=100 UTF8MAPPING=rfc8265 UTF8ONLY"
#define IRC_ALL_CAPS "account-notify,account-tag,away-notify,batch,"    \
    "cap-notify,chghost,draft/multiline,echo-message,extended-join,"    \
    "invite-notify,message-tags,multi-prefix,server-time,setname,"      \
    "userhost-in-names"

#define WEE_CHECK_PROTOCOL_TAGS(__result, __server, __command, __tags,  \
                                __extra_tags)                           \
    ctxt.server = __server;                                             \
    ctxt.command = (char *)__command;                                   \
    ctxt.tags = __tags;                                                 \
    STRCMP_EQUAL(__result, irc_protocol_tags (&ctxt, __extra_tags));

#define WEE_CHECK_CAP_TO_ENABLE(__result, __string, __sasl_requested)   \
    str = irc_protocol_cap_to_enable (__string, __sasl_requested);      \
    STRCMP_EQUAL(__result, str);                                        \
    free (str);

#define RECV(__irc_msg)                                                 \
    server_recv (__irc_msg);

#define CHECK_CORE(__prefix, __message)                                 \
    if (!record_search ("core.weechat", __prefix, __message, NULL))     \
    {                                                                   \
        char **msg = build_error (                                      \
            "Core message not displayed",                               \
            __prefix,                                                   \
            __message,                                                  \
            NULL,                                                       \
            "All messages displayed");                                  \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define CHECK_SRV(__prefix, __message, __tags)                          \
    if (!record_search ("irc.server." IRC_FAKE_SERVER, __prefix,        \
                        __message, __tags))                             \
    {                                                                   \
        char **msg = build_error (                                      \
            "Server message not displayed",                             \
            __prefix,                                                   \
            __message,                                                  \
            __tags,                                                     \
            "All messages displayed");                                  \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define CHECK_ERROR_PARAMS(__command, __params, __expected_params)      \
    CHECK_SRV("=!=",                                                    \
              "irc: too few parameters received in command "            \
              "\"" __command "\" (received: " #__params ", "            \
              "expected: at least " #__expected_params ")",             \
              "");

#define CHECK_ERROR_NICK(__command)                                     \
    CHECK_SRV("=!=",                                                    \
              "irc: command \"" __command "\" received without nick",   \
              "");

#define CHECK_ERROR_PARSE(__command, __message)                         \
    CHECK_SRV("=!=",                                                    \
              "irc: failed to parse command \"" __command "\" "         \
              "(please report to developers): \"" __message "\"",       \
              "");

#define CHECK_CHAN(__prefix, __message, __tags)                         \
    if (!record_search ("irc." IRC_FAKE_SERVER ".#test", __prefix,      \
                        __message, __tags))                             \
    {                                                                   \
        char **msg = build_error (                                      \
            "Channel message not displayed",                            \
            __prefix,                                                   \
            __message,                                                  \
            __tags,                                                     \
            "All messages displayed");                                  \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define CHECK_CHAN_DATE_VALUE(__prefix, __message, __tags,              \
                              __date_sec, __date_usec)                  \
    {                                                                   \
        struct timeval tv_now;                                          \
        const char *ptr_date;                                           \
        long value;                                                     \
        char *error;                                                    \
        gettimeofday (&tv_now, NULL);                                   \
        struct t_hashtable *record = record_search (                    \
            "irc." IRC_FAKE_SERVER ".#test",                            \
            __prefix, __message, __tags);                               \
        if (!record)                                                    \
        {                                                               \
            char **msg = build_error (                                  \
                "Channel message not displayed",                        \
                __prefix,                                               \
                __message,                                              \
                __tags,                                                 \
                "All messages displayed");                              \
            record_dump (msg);                                          \
            FAIL(string_dyn_free (msg, 0));                             \
        }                                                               \
        ptr_date = (const char *)hashtable_get (record, "date");        \
        CHECK(ptr_date);                                                \
        value = strtol (ptr_date, &error, 10);                          \
        CHECK(error && !error[0]);                                      \
        LONGS_EQUAL(__date_sec, value);                                 \
        ptr_date = (const char *)hashtable_get (record, "date_usec");   \
        CHECK(ptr_date);                                                \
        value = strtol (ptr_date, &error, 10);                          \
        CHECK(error && !error[0]);                                      \
        LONGS_EQUAL(__date_usec, value);                                \
    }

#define CHECK_CHAN_DATE_NOW(__prefix, __message, __tags)                \
    {                                                                   \
        struct timeval tv_now;                                          \
        const char *ptr_date;                                           \
        long value;                                                     \
        char *error;                                                    \
        gettimeofday (&tv_now, NULL);                                   \
        struct t_hashtable *record = record_search (                    \
            "irc." IRC_FAKE_SERVER ".#test",                            \
            __prefix, __message, __tags);                               \
        if (!record)                                                    \
        {                                                               \
            char **msg = build_error (                                  \
                "Channel message not displayed",                        \
                __prefix,                                               \
                __message,                                              \
                __tags,                                                 \
                "All messages displayed");                              \
            record_dump (msg);                                          \
            FAIL(string_dyn_free (msg, 0));                             \
        }                                                               \
        ptr_date = (const char *)hashtable_get (record, "date");        \
        CHECK(ptr_date);                                                \
        value = strtol (ptr_date, &error, 10);                          \
        CHECK(error && !error[0]);                                      \
        CHECK(value >= tv_now.tv_sec - 5);                              \
        CHECK(value <= tv_now.tv_sec + 5);                              \
    }

#define CHECK_PV(__nick, __prefix, __message, __tags)                   \
    if (!record_search ("irc." IRC_FAKE_SERVER "." __nick,              \
                        __prefix, __message, __tags))                   \
    {                                                                   \
        char **msg = build_error (                                      \
            "Private message not displayed",                            \
            __prefix,                                                   \
            __message,                                                  \
            __tags,                                                     \
            "All messages displayed");                                  \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define CHECK_PV_CLOSE(__nick, __prefix, __message, __tags)             \
    CHECK_PV(__nick, __prefix, __message, __tags);                      \
    gui_buffer_close (                                                  \
        gui_buffer_search_by_full_name ("irc." IRC_FAKE_SERVER          \
                                        "." __nick));

#define CHECK_NO_MSG                                                    \
    if (arraylist_size (recorded_messages) > 0)                         \
    {                                                                   \
        char **msg = build_error (                                      \
            "Unexpected message(s) displayed",                          \
            NULL,                                                       \
            NULL,                                                       \
            NULL,                                                       \
            NULL);                                                      \
        record_dump (msg);                                              \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define CHECK_SENT(__message)                                           \
    if ((__message != NULL)                                             \
        && !arraylist_search (sent_messages, (void *)__message,         \
                              NULL, NULL))                              \
    {                                                                   \
        char **msg = build_error (                                      \
            "Message not sent to the IRC server",                       \
            NULL,                                                       \
            __message,                                                  \
            NULL,                                                       \
            "All messages sent");                                       \
        sent_msg_dump (msg);                                            \
        FAIL(string_dyn_free (msg, 0));                                 \
    }                                                                   \
    else if ((__message == NULL)                                        \
             && (arraylist_size (sent_messages) > 0))                   \
    {                                                                   \
        char **msg = build_error (                                      \
            "Unexpected response(s) sent to the IRC server",            \
            NULL,                                                       \
            NULL,                                                       \
            NULL,                                                       \
            NULL);                                                      \
        sent_msg_dump (msg);                                            \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define SRV_INIT                                                        \
    RECV(":server 001 alice :Welcome on this server, alice!");          \
    CHECK_SRV("--", "Welcome on this server, alice!",                   \
              "irc_001,irc_numeric,nick_server,log3");

#define SRV_INIT_JOIN                                                   \
    SRV_INIT;                                                           \
    RECV(":alice!user_a@host_a JOIN #test");                            \
    CHECK_CHAN("-->", "alice (user_a@host_a) has joined #test",         \
               "irc_join,nick_alice,host_user_a@host_a,log4");

#define SRV_INIT_JOIN2                                                  \
    SRV_INIT_JOIN;                                                      \
    RECV(":bob!user_b@host_b JOIN #test");                              \
    CHECK_CHAN("-->", "bob (user_b@host_b) has joined #test",           \
               "irc_join,irc_smart_filter,nick_bob,host_user_b@host_b," \
               "log4");

/*
 * Callback for timers created in tests (never called).
 */

int
test_irc_protocol_timer_cb (const void *pointer, void *data,
                            int remaining_calls)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "irc_pv": increment the counter given as pointer.
 */

int
test_irc_protocol_signal_irc_pv_cb (const void *pointer, void *data,
                                    const char *signal,
                                    const char *type_data,
                                    void *signal_data)
{
    /* Make C compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    (*((int *)pointer))++;

    return WEECHAT_RC_OK;
}

TEST_GROUP(IrcProtocol)
{
};

/* Hook closing the buffer and number of calls to its callback. */
struct t_hook *test_irc_hook_close = NULL;
int test_irc_count_close = 0;

TEST_GROUP(IrcProtocolWithServer)
{
    struct t_irc_server *ptr_server = NULL;
    struct t_arraylist *sent_messages = NULL;
    struct t_hook *hook_signal_irc_out = NULL;

    void server_recv (const char *command)
    {
        char str_command[8192];

        record_start ();
        arraylist_clear (sent_messages);

        snprintf (str_command, sizeof (str_command),
                  "/command -buffer irc.server." IRC_FAKE_SERVER " irc "
                  "/server fakerecv \"%s\"",
                  command);
        run_cmd_quiet (str_command);

        record_stop ();
    }

    void server_input_data (const char *buffer, const char *data)
    {
        struct t_gui_buffer *ptr_buffer;

        record_start ();
        arraylist_clear (sent_messages);

        ptr_buffer = gui_buffer_search_by_full_name (buffer);
        if (ptr_buffer)
            input_data (ptr_buffer, data, NULL, 0, 0);

        record_stop ();
    }

    char **build_error (const char *msg1,
                        const char *prefix,
                        const char *message,
                        const char *tags,
                        const char *msg2)
    {
        char **msg;

        msg = string_dyn_alloc (1024);
        string_dyn_concat (msg, msg1, -1);
        if (message)
        {
            string_dyn_concat (msg, ": prefix=\"", -1);
            string_dyn_concat (msg, prefix, -1);
            string_dyn_concat (msg, "\", message=\"", -1);
            string_dyn_concat (msg, message, -1);
            string_dyn_concat (msg, "\", tags=\"", -1);
            string_dyn_concat (msg, tags, -1);
            string_dyn_concat (msg, "\"\n", -1);
        }
        else
        {
            string_dyn_concat (msg, ":\n", -1);
        }
        if (msg2)
        {
            string_dyn_concat (msg, msg2, -1);
            string_dyn_concat (msg, ":\n", -1);
        }
        return msg;
    }

    static int signal_irc_out_cb (const void *pointer, void *data,
                                  const char *signal, const char *type_data,
                                  void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) data;
        (void) signal;
        (void) type_data;

        if (signal_data)
        {
            arraylist_add ((struct t_arraylist *)pointer,
                           strdup ((const char *)signal_data));
        }

        return WEECHAT_RC_OK;
    }

    static int sent_msg_cmp_cb (void *data, struct t_arraylist *arraylist,
                                void *pointer1, void *pointer2)
    {
        /* Make C++ compiler happy. */
        (void) data;
        (void) arraylist;

        return strcmp ((char *)pointer1, (char *)pointer2);
    }

    static void sent_msg_free_cb (void *data, struct t_arraylist *arraylist,
                                  void *pointer)
    {
        /* Make C++ compiler happy. */
        (void) data;
        (void) arraylist;

        free (pointer);
    }

    void sent_msg_dump (char **msg)
    {
        int i;

        for (i = 0; i < arraylist_size (sent_messages); i++)
        {
            string_dyn_concat (msg, "  \"", -1);
            string_dyn_concat (msg,
                               (const char *)arraylist_get (sent_messages, i),
                               -1);
            string_dyn_concat (msg, "\"\n", -1);
        }
    }

    void setup ()
    {
        /* Initialize list of messages sent to the server. */
        if (sent_messages)
        {
            arraylist_clear (sent_messages);
        }
        else
        {
            sent_messages = arraylist_new (16, 0, 1,
                                           &sent_msg_cmp_cb, NULL,
                                           &sent_msg_free_cb, NULL);
        }

        if (!hook_signal_irc_out)
        {
            hook_signal_irc_out = hook_signal (
                NULL,
                IRC_FAKE_SERVER ",irc_out1_*",
                &signal_irc_out_cb, sent_messages, NULL);
        }

        /*
         * Disable backlog feature during tests, so we are not polluted by
         * these messages when buffers are opened.
         */
        config_file_option_set (logger_config_look_backlog, "0", 1);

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
        /* Remove the hook here, so that it is removed if the test fails. */
        unhook (test_irc_hook_close);
        test_irc_hook_close = NULL;

        /* Disconnect and delete the fake server. */
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        ptr_server = NULL;

        /* Restore backlog feature. */
        config_file_option_reset (logger_config_look_backlog, 1);
    }
};

/*
 * Test functions:
 *   irc_protocol_is_numeric_command
 */

TEST(IrcProtocol, IsNumericCommand)
{
    LONGS_EQUAL(0, irc_protocol_is_numeric_command (NULL));
    LONGS_EQUAL(0, irc_protocol_is_numeric_command (""));
    LONGS_EQUAL(0, irc_protocol_is_numeric_command ("abc"));

    LONGS_EQUAL(1, irc_protocol_is_numeric_command ("0"));
    LONGS_EQUAL(1, irc_protocol_is_numeric_command ("1"));
    LONGS_EQUAL(1, irc_protocol_is_numeric_command ("12"));
    LONGS_EQUAL(1, irc_protocol_is_numeric_command ("123"));
}

/*
 * Test functions:
 *   irc_protocol_log_level_for_command
 */

TEST(IrcProtocol, LogLevelForCommand)
{
    LONGS_EQUAL(0, irc_protocol_log_level_for_command (NULL));
    LONGS_EQUAL(0, irc_protocol_log_level_for_command (""));

    LONGS_EQUAL(1, irc_protocol_log_level_for_command ("privmsg"));
    LONGS_EQUAL(1, irc_protocol_log_level_for_command ("notice"));

    LONGS_EQUAL(2, irc_protocol_log_level_for_command ("nick"));

    LONGS_EQUAL(4, irc_protocol_log_level_for_command ("join"));
    LONGS_EQUAL(4, irc_protocol_log_level_for_command ("part"));
    LONGS_EQUAL(4, irc_protocol_log_level_for_command ("quit"));
    LONGS_EQUAL(4, irc_protocol_log_level_for_command ("nick_back"));

    LONGS_EQUAL(3, irc_protocol_log_level_for_command ("001"));
    LONGS_EQUAL(3, irc_protocol_log_level_for_command ("away"));
    LONGS_EQUAL(3, irc_protocol_log_level_for_command ("kick"));
    LONGS_EQUAL(3, irc_protocol_log_level_for_command ("topic"));
}

/*
 * Test functions:
 *   irc_protocol_tags
 */

TEST(IrcProtocolWithServer, Tags)
{
    struct t_irc_protocol_ctxt ctxt;
    struct t_hashtable *tags_empty, *tags_1, *tags_2;

    SRV_INIT;

    memset (&ctxt, 0, sizeof (ctxt));

    ctxt.nick = strdup ("alice");
    ctxt.nick_is_me = 1;
    ctxt.address = strdup ("user@example.com");

    tags_empty = hashtable_new (32,
                                WEECHAT_HASHTABLE_STRING,
                                WEECHAT_HASHTABLE_STRING,
                                NULL, NULL);

    tags_1 = hashtable_new (32,
                            WEECHAT_HASHTABLE_STRING,
                            WEECHAT_HASHTABLE_STRING,
                            NULL, NULL);
    hashtable_set (tags_1, "key1", "value1");

    tags_2 = hashtable_new (32,
                            WEECHAT_HASHTABLE_STRING,
                            WEECHAT_HASHTABLE_STRING,
                            NULL, NULL);
    hashtable_set (tags_2, "key1", "value1");
    hashtable_set (tags_2, "key_2,comma", "value2,comma");
    hashtable_set (tags_2, "key_3_empty", "");
    hashtable_set (tags_2, "key_4_null", NULL);

    WEE_CHECK_PROTOCOL_TAGS("nick_alice,host_user@example.com",
                            NULL, NULL, NULL, NULL);

    /* Command */
    WEE_CHECK_PROTOCOL_TAGS("irc_privmsg,nick_alice,host_user@example.com,log1",
                            NULL, "privmsg", NULL, NULL);
    WEE_CHECK_PROTOCOL_TAGS("irc_join,nick_alice,host_user@example.com,log4",
                            NULL, "join", NULL, NULL);

    /* Command + irc_msg_tags */
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,nick_alice,host_user@example.com,log1",
        NULL, "privmsg", tags_empty, NULL);
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_join,nick_alice,host_user@example.com,log4",
        NULL, "join", tags_empty, NULL);
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,irc_tag_key1=value1,nick_alice,host_user@example.com,log1",
        NULL, "privmsg", tags_1, NULL);
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_join,irc_tag_key1=value1,nick_alice,host_user@example.com,log4",
        NULL, "join", tags_1, NULL);
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,irc_tag_key1=value1,"
        "irc_tag_key_2;comma=value2;comma,"
        "irc_tag_key_3_empty=,irc_tag_key_4_null,nick_alice,"
        "host_user@example.com,log1",
        NULL, "privmsg", tags_2, NULL);
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_join,irc_tag_key1=value1,"
        "irc_tag_key_2;comma=value2;comma,"
        "irc_tag_key_3_empty=,irc_tag_key_4_null,nick_alice,"
        "host_user@example.com,log4",
        NULL, "join", tags_2, NULL);

    /* Command + extra_tags */
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,nick_alice,host_user@example.com,log1",
        NULL, "privmsg", NULL, "");
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_join,nick_alice,host_user@example.com,log4",
        NULL, "join", NULL, "");
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,tag1,tag2,nick_alice,host_user@example.com,log1",
        NULL, "privmsg", NULL, "tag1,tag2");
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_join,tag1,tag2,nick_alice,host_user@example.com,log4",
        NULL, "join", NULL, "tag1,tag2");

    /* Command + irc_msg_tags + extra_tags + nick */
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,irc_tag_key1=value1,irc_tag_key_2;comma=value2;comma,"
        "irc_tag_key_3_empty=,irc_tag_key_4_null,tag1,tag2,nick_bob,log1",
        NULL, "privmsg", tags_2, "tag1,tag2,nick_bob");

    /* Command + irc_msg_tags + extra_tags + nick + address */
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,irc_tag_key1=value1,irc_tag_key_2;comma=value2;comma,"
        "irc_tag_key_3_empty=,irc_tag_key_4_null,tag1,tag2,nick_bob,"
        "host_user@host,log1",
        NULL, "privmsg", tags_2,
        "tag1,tag2,nick_bob,host_user@host");

    /* Self message */
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,self_msg,host_user@example.com,log1",
        NULL, "privmsg", NULL, "self_msg");

    /* Server + self message */
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,self_msg,nick_alice,host_user@example.com,log1",
        ptr_server, "privmsg", NULL, "self_msg");

    /* Server + self message + host */
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,self_msg,host_user@host,nick_alice,log1",
        ptr_server, "privmsg", NULL, "self_msg,host_user@host");

    /* Server + self message (other nick) + host */
    ctxt.nick_is_me = 0;
    WEE_CHECK_PROTOCOL_TAGS(
        "irc_privmsg,self_msg,nick_bob,log1",
        ptr_server, "privmsg", NULL, "self_msg,nick_bob");

    hashtable_free (tags_empty);
    hashtable_free (tags_1);
    hashtable_free (tags_2);

    free (ctxt.nick);
    free (ctxt.address);
}

/*
 * Test functions:
 *   irc_protocol_string_params
 */

TEST(IrcProtocol, StringParams)
{
    char *str;
    const char *params_empty[] = { "", NULL };
    const char *params_1[] = { "param1", NULL };
    const char *params_2[] = { "param1", "param2", NULL };
    const char *params_3[] = { "param1", "param2", "param3", NULL };

    /* Invalid arguments */
    WEE_TEST_STR("", irc_protocol_string_params (NULL, -1, -1));
    WEE_TEST_STR("", irc_protocol_string_params (NULL, 0, 0));
    WEE_TEST_STR("", irc_protocol_string_params (NULL, 0, -1));
    WEE_TEST_STR("", irc_protocol_string_params (params_1, 1, 0));

    /* Empty parameter */
    WEE_TEST_STR("", irc_protocol_string_params (params_empty, 0, 0));
    WEE_TEST_STR("", irc_protocol_string_params (params_empty, 1, 1));

    /* One parameter */
    WEE_TEST_STR("param1", irc_protocol_string_params (params_1, 0, 0));
    WEE_TEST_STR("", irc_protocol_string_params (params_1, 1, 1));

    /* Two parameters */
    WEE_TEST_STR("param1 param2", irc_protocol_string_params (params_2, 0, 1));
    WEE_TEST_STR("param2", irc_protocol_string_params (params_2, 1, 1));
    WEE_TEST_STR("", irc_protocol_string_params (params_2, 2, 2));

    /* Three parameters */
    WEE_TEST_STR("param1 param2 param3", irc_protocol_string_params (params_3, 0, 2));
    WEE_TEST_STR("param2 param3", irc_protocol_string_params (params_3, 1, 2));
    WEE_TEST_STR("param2", irc_protocol_string_params (params_3, 1, 1));
    WEE_TEST_STR("param3", irc_protocol_string_params (params_3, 2, 2));
    WEE_TEST_STR("", irc_protocol_string_params (params_3, 3, 3));
}

/*
 * Tests send of messages to channel (STATUSMSG and normal) and nick,
 * without capability "echo-message" enabled:
 *   - message (text)
 *   - notice (/notice)
 *   - action (/me + /ctcp)
 *   - CTCP (/ctcp)
 */

TEST(IrcProtocolWithServer, SendMessagesWithoutEchoMessage)
{
    const char *buffer_server = "irc.server." IRC_FAKE_SERVER;
    const char *buffer_chan = "irc." IRC_FAKE_SERVER ".#test";
    const char *buffer_pv = "irc." IRC_FAKE_SERVER ".bob";

    SRV_INIT_JOIN;

    /* Open private buffer */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");

    /* Message to channel (text in buffer) */
    server_input_data (buffer_chan, "\002msg chan 1");
    CHECK_SENT("PRIVMSG #test :\002msg chan 1");
    CHECK_CHAN("alice", "msg chan 1",
               "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
               "nick_alice,log1");

    /* Message to channel (with /msg <channel>) */
    server_input_data (buffer_server, "/msg #test \002msg chan 2");
    CHECK_SENT("PRIVMSG #test :\002msg chan 2");
    CHECK_CHAN("alice", "msg chan 2",
               "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
               "nick_alice,log1");

    /* Message to channel (with /msg <channel>), channel not joined */
    server_input_data (buffer_server, "/msg #zzz \002msg chan not joined");
    CHECK_SENT("PRIVMSG #zzz :\002msg chan not joined");
    CHECK_SRV("--", "Msg(alice) -> #zzz: msg chan not joined",
              "irc_privmsg,self_msg,notify_none,no_highlight,nick_alice,log1");

    /* STATUSMSG message to channel (with /msg @<channel>) */
    server_input_data (buffer_server, "/msg @#test \002msg chan ops");
    CHECK_SENT("PRIVMSG @#test :\002msg chan ops");
    CHECK_CHAN("--", "Msg(alice) -> @#test: msg chan ops",
               "irc_privmsg,self_msg,notify_none,no_highlight,nick_alice,log1");

    /* STATUSMSG message to channel (with /msg @<channel>), channel not joined */
    server_input_data (buffer_server, "/msg @#zzz \002msg chan ops not joined");
    CHECK_SENT("PRIVMSG @#zzz :\002msg chan ops not joined");
    CHECK_SRV("--", "Msg(alice) -> @#zzz: msg chan ops not joined",
              "irc_privmsg,self_msg,notify_none,no_highlight,nick_alice,log1");

    /* Message to a nick (text in private buffer) */
    server_input_data (buffer_pv, "\002msg pv 1");
    CHECK_SENT("PRIVMSG bob :\002msg pv 1");
    CHECK_PV("bob", "alice", "msg pv 1",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");

    /* Message to a nick (with /msg <nick>) */
    server_input_data (buffer_server, "/msg bob \002msg pv 2");
    CHECK_SENT("PRIVMSG bob :\002msg pv 2");
    CHECK_PV("bob", "alice", "msg pv 2",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");

    /* Message to a nick (with /msg <nick>), hidden password */
    server_input_data (buffer_server, "/msg nickserv identify secret");
    CHECK_SENT("PRIVMSG nickserv :identify secret");
    CHECK_SRV("--", "Msg(alice) -> nickserv: identify ******",
              "irc_privmsg,self_msg,notify_none,no_highlight,nick_alice,log1");

    /* Message to a nick (with /query <nick>) */
    server_input_data (buffer_server, "/query bob \002msg pv 3");
    CHECK_SENT("PRIVMSG bob :\002msg pv 3");
    CHECK_PV("bob", "alice", "msg pv 3",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");

    /* Message to a nick (with /query <nick>), private buffer does not exist */
    server_input_data (buffer_server, "/query bob_query \002msg pv 4");
    CHECK_SENT("PRIVMSG bob_query :\002msg pv 4");
    CHECK_PV("bob_query", "alice", "msg pv 4",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");

    /* Notice to channel */
    server_input_data (buffer_server, "/notice #test \002notice chan");
    CHECK_SENT("NOTICE #test :\002notice chan");
    CHECK_CHAN("-alice-", "notice chan",
               "irc_notice,self_msg,notify_none,no_highlight,nick_alice,log1");

    /* STATUSMSG notice to channel */
    server_input_data (buffer_server, "/notice @#test \002notice chan ops");
    CHECK_SENT("NOTICE @#test :\002notice chan ops");
    CHECK_CHAN("-alice:@#test-", "notice chan ops",
               "irc_notice,self_msg,notify_none,no_highlight,nick_alice,log1");

    /* Notice to a nick */
    server_input_data (buffer_server, "/notice bob \002notice pv");
    CHECK_SENT("NOTICE bob :\002notice pv");
    CHECK_PV("bob", "-alice-", "notice pv",
             "irc_notice,self_msg,notify_none,no_highlight,nick_alice,log1");

    /* Action on channel (with /me) */
    server_input_data (buffer_chan, "/me \002action chan 1");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 1\001");
    CHECK_CHAN(" *", "alice action chan 1",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with /me), no message */
    server_input_data (buffer_chan, "/me");
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_CHAN(" *", "alice",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with raw code: "\001ACTION") */
    server_input_data (buffer_chan, "\001ACTION \002is testing\001");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002is testing\001");
    CHECK_CHAN(" *", "alice is testing",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with raw code: "\001ACTION"), no message */
    server_input_data (buffer_chan, "\001ACTION\001");
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_CHAN(" *", "alice",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with /action *) */
    server_input_data (buffer_chan, "/action * \002action chan 2");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 2\001");
    CHECK_CHAN(" *", "alice action chan 2",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with /action <channel>) */
    server_input_data (buffer_server, "/action #test \002action chan 3");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 3\001");
    CHECK_CHAN(" *", "alice action chan 3",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with /action <channel>), no message */
    server_input_data (buffer_chan, "/action #test");
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_CHAN(" *", "alice",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* STATUSMSG action on channel (with /action @<channel>) */
    server_input_data (buffer_server, "/action @#test \002action chan 4");
    CHECK_SENT("PRIVMSG @#test :\001ACTION \002action chan 4\001");
    CHECK_CHAN("--", "Action -> @#test: alice action chan 4",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* STATUSMSG action on channel (with /action @<channel>), no message */
    server_input_data (buffer_server, "/action @#test");
    CHECK_SENT("PRIVMSG @#test :\001ACTION\001");
    CHECK_CHAN("--", "Action -> @#test: alice",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with /ctcp <channel> action) */
    server_input_data (buffer_server, "/ctcp #test action \002action chan 5");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 5\001");
    CHECK_CHAN(" *", "alice action chan 5",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action on channel (with /ctcp <channel> action), no message */
    server_input_data (buffer_server, "/ctcp #test action");
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_CHAN(" *", "alice",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* STATUSMSG action on channel (with /ctcp @<channel> action) */
    server_input_data (buffer_server, "/ctcp @#test action \002action chan ops");
    CHECK_SENT("PRIVMSG @#test :\001ACTION \002action chan ops\001");
    CHECK_CHAN("--", "Action -> @#test: alice action chan ops",
               "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Action in private (with /me) */
    server_input_data (buffer_pv, "/me \002action pv 1");
    CHECK_SENT("PRIVMSG bob :\001ACTION \002action pv 1\001");
    CHECK_PV("bob", " *", "alice action pv 1",
             "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
             "nick_alice,log1");

    /* Action in private (with /ctcp) */
    server_input_data (buffer_server, "/ctcp bob action \002action pv 2");
    CHECK_SENT("PRIVMSG bob :\001ACTION \002action pv 2\001");
    CHECK_PV("bob", " *", "alice action pv 2",
             "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
             "nick_alice,log1");

    /* Action in private (with /ctcp), without private buffer */
    server_input_data (buffer_server, "/ctcp bob2 action \002action pv 3");
    CHECK_SENT("PRIVMSG bob2 :\001ACTION \002action pv 3\001");
    CHECK_SRV("--", "Action -> bob2: alice action pv 3",
              "irc_privmsg,irc_action,self_msg,notify_none,no_highlight,"
              "nick_alice,log1");

    /* CTCP version to channel */
    server_input_data (buffer_server, "/ctcp #test version");
    CHECK_SENT("PRIVMSG #test :\001VERSION\001");
    CHECK_CHAN("--", "CTCP query to #test: VERSION",
               "irc_privmsg,irc_ctcp,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* Unknown CTCP to channel */
    server_input_data (buffer_server, "/ctcp #test unknown1 \002some args");
    CHECK_SENT("PRIVMSG #test :\001UNKNOWN1 \002some args\001");
    CHECK_CHAN("--", "CTCP query to #test: UNKNOWN1 some args",
               "irc_privmsg,irc_ctcp,self_msg,notify_none,no_highlight,"
               "nick_alice,log1");

    /* CTCP version to nick */
    server_input_data (buffer_server, "/ctcp bob version");
    CHECK_SENT("PRIVMSG bob :\001VERSION\001");
    CHECK_PV("bob", "--", "CTCP query to bob: VERSION",
             "irc_privmsg,irc_ctcp,self_msg,notify_none,no_highlight,"
             "nick_alice,log1");

    /* CTCP version to other nick (no private buffer) */
    server_input_data (buffer_server, "/ctcp other_nick version");
    CHECK_SENT("PRIVMSG other_nick :\001VERSION\001");
    CHECK_SRV("--", "CTCP query to other_nick: VERSION",
              "irc_privmsg,irc_ctcp,self_msg,notify_none,no_highlight,"
              "nick_alice,log1");

    /* Unknown CTCP to nick */
    server_input_data (buffer_server, "/ctcp bob unknown2 \002some args");
    CHECK_SENT("PRIVMSG bob :\001UNKNOWN2 \002some args\001");
    CHECK_PV("bob", "--", "CTCP query to bob: UNKNOWN2 some args",
             "irc_privmsg,irc_ctcp,self_msg,notify_none,no_highlight,"
             "nick_alice,log1");
}

/*
 * Tests send of messages to channel (STATUSMSG and normal) and nick,
 * with capability "echo-message" enabled:
 *   - message (text)
 *   - notice (/notice)
 *   - action (/me + /ctcp)
 *   - CTCP (/ctcp)
 */

TEST(IrcProtocolWithServer, SendMessagesWithEchoMessage)
{
    const char *buffer_server = "irc.server." IRC_FAKE_SERVER;
    const char *buffer_chan = "irc." IRC_FAKE_SERVER ".#test";
    const char *buffer_pv = "irc." IRC_FAKE_SERVER ".bob";

    /* Assume "echo-message" capability is enabled in server. */
    hashtable_set (ptr_server->cap_list, "echo-message", NULL);

    SRV_INIT_JOIN;

    /* Open private buffer. */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");

    /* Message to channel (text in buffer) */
    server_input_data (buffer_chan, "\002msg chan 1");
    CHECK_SENT("PRIVMSG #test :\002msg chan 1");
    CHECK_NO_MSG;

    /* Message to channel (with /msg <channel>) */
    server_input_data (buffer_server, "/msg #test \002msg chan 2");
    CHECK_SENT("PRIVMSG #test :\002msg chan 2");
    CHECK_NO_MSG;

    /* Message to channel (with /msg <channel>), channel not joined */
    server_input_data (buffer_server, "/msg #zzz \002msg chan not joined");
    CHECK_SENT("PRIVMSG #zzz :\002msg chan not joined");
    CHECK_NO_MSG;

    /* STATUSMSG message to channel (with /msg @<channel>) */
    server_input_data (buffer_server, "/msg @#test \002msg chan ops");
    CHECK_SENT("PRIVMSG @#test :\002msg chan ops");
    CHECK_NO_MSG;

    /* STATUSMSG message to channel (with /msg @<channel>), channel not joined */
    server_input_data (buffer_server, "/msg @#zzz \002msg chan ops not joined");
    CHECK_SENT("PRIVMSG @#zzz :\002msg chan ops not joined");
    CHECK_NO_MSG;

    /* Message to a nick (text in private buffer) */
    server_input_data (buffer_pv, "\002msg pv 1");
    CHECK_SENT("PRIVMSG bob :\002msg pv 1");
    CHECK_NO_MSG;

    /* Message to a nick (with /msg <nick>) */
    server_input_data (buffer_server, "/msg bob \002msg pv 2");
    CHECK_SENT("PRIVMSG bob :\002msg pv 2");
    CHECK_NO_MSG;

    /* Message to a nick (with /msg <nick>), hidden password */
    server_input_data (buffer_server, "/msg nickserv identify secret");
    CHECK_SENT("PRIVMSG nickserv :identify secret");
    CHECK_NO_MSG;

    /* Message to a nick (with /query <nick>) */
    server_input_data (buffer_server, "/query bob \002msg pv 3");
    CHECK_SENT("PRIVMSG bob :\002msg pv 3");
    CHECK_NO_MSG;

    /* Message to a nick (with /query <nick>), private buffer does not exist */
    server_input_data (buffer_server, "/query bob_query \002msg pv 4");
    CHECK_SENT("PRIVMSG bob_query :\002msg pv 4");
    CHECK_NO_MSG;

    /* Notice to channel */
    server_input_data (buffer_server, "/notice #test \002notice chan");
    CHECK_SENT("NOTICE #test :\002notice chan");
    CHECK_NO_MSG;

    /* STATUSMSG notice to channel */
    server_input_data (buffer_server, "/notice @#test \002notice chan ops");
    CHECK_SENT("NOTICE @#test :\002notice chan ops");
    CHECK_NO_MSG;

    /* Notice to a nick */
    server_input_data (buffer_server, "/notice bob \002notice pv");
    CHECK_SENT("NOTICE bob :\002notice pv");
    CHECK_NO_MSG;

    /* Action on channel (with /me) */
    server_input_data (buffer_chan, "/me \002action chan 1");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 1\001");
    CHECK_NO_MSG;

    /* Action on channel (with /me), no message */
    server_input_data (buffer_chan, "/me");
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_NO_MSG;

    /* Action on channel (with raw code: "\001ACTION") */
    server_input_data (buffer_chan, "\001ACTION \002is testing\001");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002is testing\001");
    CHECK_NO_MSG;

    /* Action on channel (with raw code: "\001ACTION"), no message */
    server_input_data (buffer_chan, "\001ACTION\001");
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_NO_MSG;

    /* Action on channel (with /action *) */
    server_input_data (buffer_chan, "/action * \002action chan 2");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 2\001");
    CHECK_NO_MSG;

    /* Action on channel (with /action <channel>) */
    server_input_data (buffer_server, "/action #test \002action chan 3");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 3\001");
    CHECK_NO_MSG;

    /* Action on channel (with /action <channel>), no message */
    server_input_data (buffer_chan, "/action #test");
    CHECK_SENT("PRIVMSG #test :\001ACTION\001");
    CHECK_NO_MSG;

    /* STATUSMSG action on channel (with /action @<channel>) */
    server_input_data (buffer_server, "/action @#test \002action chan 4");
    CHECK_SENT("PRIVMSG @#test :\001ACTION \002action chan 4\001");
    CHECK_NO_MSG;

    /* STATUSMSG action on channel (with /action @<channel>), no message */
    server_input_data (buffer_server, "/action @#test");
    CHECK_SENT("PRIVMSG @#test :\001ACTION\001");
    CHECK_NO_MSG;

    /* Action on channel (with /ctcp <channel> action) */
    server_input_data (buffer_server, "/ctcp #test action \002action chan 5");
    CHECK_SENT("PRIVMSG #test :\001ACTION \002action chan 5\001");
    CHECK_NO_MSG;

    /* STATUSMSG action on channel (with /ctcp @<channel> action) */
    server_input_data (buffer_server, "/ctcp @#test action \002action chan ops");
    CHECK_SENT("PRIVMSG @#test :\001ACTION \002action chan ops\001");
    CHECK_NO_MSG;

    /* Action in private (with /me) */
    server_input_data (buffer_pv, "/me \002action pv 1");
    CHECK_SENT("PRIVMSG bob :\001ACTION \002action pv 1\001");
    CHECK_NO_MSG;

    /* Action in private (with /ctcp) */
    server_input_data (buffer_server, "/ctcp bob action \002action pv 2");
    CHECK_SENT("PRIVMSG bob :\001ACTION \002action pv 2\001");
    CHECK_NO_MSG;

    /* Action in private (with /ctcp), without private buffer */
    server_input_data (buffer_server, "/ctcp bob2 action \002action pv 3");
    CHECK_SENT("PRIVMSG bob2 :\001ACTION \002action pv 3\001");
    CHECK_NO_MSG;

    /* CTCP version to channel */
    server_input_data (buffer_server, "/ctcp #test version");
    CHECK_SENT("PRIVMSG #test :\001VERSION\001");
    CHECK_NO_MSG;

    /* Unknown CTCP to channel */
    server_input_data (buffer_server, "/ctcp #test unknown1 \002some args");
    CHECK_SENT("PRIVMSG #test :\001UNKNOWN1 \002some args\001");
    CHECK_NO_MSG;

    /* CTCP version to nick */
    server_input_data (buffer_server, "/ctcp bob version");
    CHECK_SENT("PRIVMSG bob :\001VERSION\001");
    CHECK_NO_MSG;

    /* CTCP version to other nick (no private buffer) */
    server_input_data (buffer_server, "/ctcp other_nick version");
    CHECK_SENT("PRIVMSG other_nick :\001VERSION\001");
    CHECK_NO_MSG;

    /* Unknown CTCP to nick */
    server_input_data (buffer_server, "/ctcp bob unknown2 \002some args");
    CHECK_SENT("PRIVMSG bob :\001UNKNOWN2 \002some args\001");
    CHECK_NO_MSG;

    hashtable_remove (ptr_server->cap_list, "echo-message");
}

/*
 * Tests send of long messages to a channel and a nick, which are split in
 * multiple messages: each message sent must be displayed.
 */

TEST(IrcProtocolWithServer, SendMessagesSplit)
{
    const char *buffer_server = "irc.server." IRC_FAKE_SERVER;
    const char *buffer_chan = "irc." IRC_FAKE_SERVER ".#test";
    const char *buffer_pv = "irc." IRC_FAKE_SERVER ".bob";

    SRV_INIT_JOIN;

    /* Open private buffer */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");

    /* Force a small max length to split messages */
    ptr_server->msg_max_length = 150;

    /* Message to channel (text in buffer) */
    server_input_data (buffer_chan,
                       "chan1 aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd eeeeeeeeee");
    CHECK_CHAN("alice", "chan1 aaaaaaaaaa bbbbbbbbbb cccccccccc",
               "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
               "nick_alice,log1");
    CHECK_CHAN("alice", "dddddddddd eeeeeeeeee",
               "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
               "nick_alice,log1");
    LONGS_EQUAL(2, arraylist_size (recorded_messages));

    /* Message to channel (with /msg <channel>) */
    server_input_data (buffer_server, "/msg #test "
                       "chan2 aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd eeeeeeeeee");
    CHECK_CHAN("alice", "chan2 aaaaaaaaaa bbbbbbbbbb cccccccccc",
               "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
               "nick_alice,log1");
    CHECK_CHAN("alice", "dddddddddd eeeeeeeeee",
               "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
               "nick_alice,log1");
    LONGS_EQUAL(2, arraylist_size (recorded_messages));

    /* Message to a nick (text in private buffer) */
    server_input_data (buffer_pv,
                       "pv1 aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd eeeeeeeeee");
    CHECK_PV("bob", "alice", "pv1 aaaaaaaaaa bbbbbbbbbb cccccccccc",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");
    CHECK_PV("bob", "alice", "dddddddddd eeeeeeeeee",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");
    LONGS_EQUAL(2, arraylist_size (recorded_messages));

    /* Message to a nick (with /msg <nick>) */
    server_input_data (buffer_server, "/msg bob "
                       "pv2 aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd eeeeeeeeee");
    CHECK_PV("bob", "alice", "pv2 aaaaaaaaaa bbbbbbbbbb cccccccccc",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");
    CHECK_PV("bob", "alice", "dddddddddd eeeeeeeeee",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");
    LONGS_EQUAL(2, arraylist_size (recorded_messages));

    /* Message to a nick (with /query <nick>) */
    server_input_data (buffer_server, "/query bob "
                       "pv3 aaaaaaaaaa bbbbbbbbbb cccccccccc dddddddddd eeeeeeeeee");
    CHECK_PV("bob", "alice", "pv3 aaaaaaaaaa bbbbbbbbbb cccccccccc",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");
    CHECK_PV("bob", "alice", "dddddddddd eeeeeeeeee",
             "irc_privmsg,self_msg,notify_none,no_highlight,prefix_nick_white,"
             "nick_alice,log1");
    LONGS_EQUAL(2, arraylist_size (recorded_messages));

    ptr_server->msg_max_length = 0;
}

/*
 * Tests send of modes with commands /mode and /samode, with split of modes
 * according to the server limit (MODES in message 005).
 */

TEST(IrcProtocolWithServer, SendModes)
{
    const char *buffer_server = "irc.server." IRC_FAKE_SERVER;
    const char *buffer_chan = "irc." IRC_FAKE_SERVER ".#test";
    const char *buffer_pv = "irc." IRC_FAKE_SERVER ".bob";

    SRV_INIT_JOIN;

    RECV(":server 005 alice MODES=2 :are supported");

    /* Open private buffer */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");

    /* Modes on channel, no split needed */
    server_input_data (buffer_chan, "/mode +nt");
    CHECK_SENT("MODE #test +nt");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    server_input_data (buffer_chan, "/mode +o-v n1 n2");
    CHECK_SENT("MODE #test +o-v n1 n2");
    LONGS_EQUAL(1, arraylist_size (sent_messages));

    /* Modes on current channel, split needed */
    server_input_data (buffer_chan, "/mode +ooo-v+b n1 n2 n3 n4 mask1");
    CHECK_SENT("MODE #test +oo n1 n2");
    CHECK_SENT("MODE #test +o-v n3 n4");
    CHECK_SENT("MODE #test +b mask1");
    LONGS_EQUAL(3, arraylist_size (sent_messages));

    /* Modes on a channel given in arguments, split needed */
    server_input_data (buffer_server, "/mode #test2 +vvv n1 n2 n3");
    CHECK_SENT("MODE #test2 +vv n1 n2");
    CHECK_SENT("MODE #test2 +v n3");
    LONGS_EQUAL(2, arraylist_size (sent_messages));

    /* Command /samode, split needed */
    server_input_data (buffer_chan, "/samode +ooo n1 n2 n3");
    CHECK_SENT("SAMODE #test +oo n1 n2");
    CHECK_SENT("SAMODE #test +o n3");
    LONGS_EQUAL(2, arraylist_size (sent_messages));

    /* User modes: never split */
    server_input_data (buffer_server, "/mode alice +iwxz");
    CHECK_SENT("MODE alice +iwxz");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    server_input_data (buffer_pv, "/mode +ooo n1 n2 n3");
    CHECK_SENT("MODE bob +ooo n1 n2 n3");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
}

/*
 * Test functions:
 *   irc_protocol_nick_address
 */

TEST(IrcProtocolWithServer, NickAddress)
{
    struct t_irc_nick *ptr_nick;
    char result[1024];

    SRV_INIT_JOIN;

    ptr_nick = ptr_server->channels->nicks;

    STRCMP_EQUAL("", irc_protocol_nick_address (NULL, 0, NULL,
                                                NULL, NULL));
    STRCMP_EQUAL("", irc_protocol_nick_address (ptr_server, 0, NULL,
                                                NULL, NULL));
    STRCMP_EQUAL("", irc_protocol_nick_address (ptr_server, 0, ptr_nick,
                                                NULL, NULL));
    STRCMP_EQUAL("", irc_protocol_nick_address (ptr_server, 0, ptr_nick,
                                                NULL, NULL));

    snprintf (result, sizeof (result),
              "%s%s%s",
              ptr_nick->color,
              "alice",
              gui_color_get_custom ("reset"));
    STRCMP_EQUAL(result, irc_protocol_nick_address (ptr_server, 0, ptr_nick,
                                                    "alice", NULL));

    snprintf (result, sizeof (result),
              "%s%s %s(%s%s%s)%s",
              ptr_nick->color,
              "alice",
              gui_color_search_config ("chat_delimiters"),
              gui_color_search_config ("chat_host"),
              "example.com",
              gui_color_search_config ("chat_delimiters"),
              gui_color_get_custom ("reset"));
    STRCMP_EQUAL(result, irc_protocol_nick_address (ptr_server, 0, ptr_nick,
                                                    "alice", "example.com"));

    config_file_option_set (irc_config_look_color_nicks_in_server_messages,
                            "off", 1);
    snprintf (result, sizeof (result),
              "%s%s %s(%s%s%s)%s",
              ptr_nick->color,
              "alice",
              gui_color_search_config ("chat_delimiters"),
              gui_color_search_config ("chat_host"),
              "example.com",
              gui_color_search_config ("chat_delimiters"),
              gui_color_get_custom ("reset"));
    STRCMP_EQUAL(result, irc_protocol_nick_address (ptr_server, 0, ptr_nick,
                                                    "alice", "example.com"));
    snprintf (result, sizeof (result),
              "%s%s %s(%s%s%s)%s",
              gui_color_search_config ("chat_nick"),
              "alice",
              gui_color_search_config ("chat_delimiters"),
              gui_color_search_config ("chat_host"),
              "example.com",
              gui_color_search_config ("chat_delimiters"),
              gui_color_get_custom ("reset"));
    STRCMP_EQUAL(result, irc_protocol_nick_address (ptr_server, 1, ptr_nick,
                                                    "alice", "example.com"));
    config_file_option_reset (irc_config_look_color_nicks_in_server_messages, 1);
}

/*
 * Test functions:
 *   irc_protocol_recv_command (command not found)
 */

TEST(IrcProtocolWithServer, recv_command_not_found)
{
    SRV_INIT;

    RECV(":alice!user@host XYZ");
    CHECK_SRV("=!=", "irc: command \"XYZ\" not found: \":alice!user@host XYZ\"",
              "");

    RECV(":alice!user@host XYZ abc :\002def");
    CHECK_SRV("=!=",
              "irc: command \"XYZ\" not found: \":alice!user@host XYZ abc :\002def\"",
              "");

    RECV(":alice!user@host 099");
    CHECK_ERROR_PARAMS("099", 0, 1);

    RECV(":alice!user@host 099 abc :\002def");
    CHECK_SRV("--", "abc def",
              "irc_099,irc_numeric,nick_alice,host_user@host,log3");
}

/*
 * Test functions:
 *   irc_protocol_recv_command (invalid message)
 */

TEST(IrcProtocolWithServer, recv_command_invalid_message)
{
    SRV_INIT;

    RECV(":");
    CHECK_NO_MSG;

    RECV("abc");
    CHECK_SRV("=!=", "irc: command \"abc\" not found: \"abc\"", "");

    RECV(":alice!user@host");
    CHECK_NO_MSG;

    RECV("@");
    CHECK_SRV("=!=", "irc: command \"@\" not found: \"@\"", "");

    RECV("@test");
    CHECK_SRV("=!=", "irc: command \"@test\" not found: \"@test\"", "");

    RECV("@test :");
    CHECK_NO_MSG;

    RECV("@test :abc");
    CHECK_NO_MSG;
}

/*
 * Test functions:
 *   irc_protocol_cb_account (without account-notify capability)
 */

TEST(IrcProtocolWithServer, account_without_account_notify_cap)
{
    struct t_irc_nick *ptr_nick;

    SRV_INIT_JOIN2;

    RECV(":bob!user@host PRIVMSG alice :hi Alice!");

    ptr_nick = ptr_server->channels->last_nick;

    STRCMP_EQUAL(NULL, ptr_nick->account);

    /* Not enough parameters */
    RECV(":bob!user@host ACCOUNT");
    CHECK_ERROR_PARAMS("account", 0, 1);

    STRCMP_EQUAL(NULL, ptr_nick->account);

    RECV(":bob!user@host ACCOUNT *");
    CHECK_CHAN("--", "bob has unidentified",
               "irc_account,irc_smart_filter,nick_bob,host_user@host,log3");
    CHECK_PV("bob", "--", "bob has unidentified",
             "irc_account,nick_bob,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->account);

    RECV(":bob!user@host ACCOUNT :*");
    CHECK_CHAN("--", "bob has unidentified",
               "irc_account,irc_smart_filter,nick_bob,host_user@host,log3");
    CHECK_PV("bob", "--", "bob has unidentified",
             "irc_account,nick_bob,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->account);

    RECV(":bob!user@host ACCOUNT new_account");
    CHECK_CHAN("--", "bob has identified as new_account",
               "irc_account,irc_smart_filter,nick_bob,host_user@host,log3");
    CHECK_PV("bob", "--", "bob has identified as new_account",
             "irc_account,nick_bob,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->account);

    RECV(":bob!user@host ACCOUNT :\002new_account");
    CHECK_CHAN("--", "bob has identified as new_account",
               "irc_account,irc_smart_filter,nick_bob,host_user@host,log3");
    CHECK_PV("bob", "--", "bob has identified as new_account",
             "irc_account,nick_bob,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->account);
}

/*
 * Test functions:
 *   irc_protocol_cb_account (with account-notify capability)
 */

TEST(IrcProtocolWithServer, account_with_account_notify_cap)
{
    struct t_irc_nick *ptr_nick;

    /* Assume "account-notify" capability is enabled in server. */
    hashtable_set (ptr_server->cap_list, "account-notify", NULL);

    SRV_INIT_JOIN;

    ptr_nick = ptr_server->channels->nicks;

    STRCMP_EQUAL(NULL, ptr_nick->account);

    RECV(":alice!user@host ACCOUNT new_account");
    CHECK_CHAN("--", "alice has identified as new_account",
               "irc_account,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("new_account", ptr_nick->account);

    RECV(":alice!user@host ACCOUNT : \002new account with spaces ");
    CHECK_CHAN("--", "alice has identified as  new account with spaces ",
               "irc_account,nick_alice,host_user@host,log3");
    STRCMP_EQUAL(" \002new account with spaces ", ptr_nick->account);

    RECV(":alice!user@host ACCOUNT *");
    CHECK_CHAN("--", "alice has unidentified",
               "irc_account,nick_alice,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->account);

    RECV(":alice!user@host ACCOUNT :new_account2");
    CHECK_CHAN("--", "alice has identified as new_account2",
               "irc_account,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("new_account2", ptr_nick->account);

    RECV(":alice!user@host ACCOUNT :*");
    CHECK_CHAN("--", "alice has unidentified",
               "irc_account,nick_alice,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->account);

    hashtable_remove (ptr_server->cap_list, "account-notify");
}

/*
 * Test functions:
 *   irc_protocol_cb_authenticate
 */

TEST(IrcProtocolWithServer, authenticate)
{
    char *path, message[4096];

    SRV_INIT;

    /* Not enough parameters */
    RECV("AUTHENTICATE");
    CHECK_ERROR_PARAMS("authenticate", 0, 1);
    RECV(":server.address AUTHENTICATE");
    CHECK_ERROR_PARAMS("authenticate", 0, 1);

    RECV("AUTHENTICATE "
         "QQDaUzXAmVffxuzFy77XWBGwABBQAgdinelBrKZaR3wE7nsIETuTVY= ");
    CHECK_NO_MSG;
    RECV(":server.address AUTHENTICATE "
         "QQDaUzXAmVffxuzFy77XWBGwABBQAgdinelBrKZaR3wE7nsIETuTVY= ");
    CHECK_NO_MSG;
    CHECK_SENT(NULL);

    /* Mechanism "plain". */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_username "
                   "alice");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_password "
                   "secret");
    RECV("AUTHENTICATE +");
    CHECK_NO_MSG;
    /* Base64 of "alice\0alice\0secret". */
    CHECK_SENT("AUTHENTICATE YWxpY2UAYWxpY2UAc2VjcmV0");
    LONGS_EQUAL(IRC_SASL_MECHANISM_PLAIN, ptr_server->sasl_mechanism_used);

    /* Mechanisms "scram-sha-*": no authentication started by the client. */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_mechanism "
                   "scram-sha-1");
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);
    RECV("AUTHENTICATE +");
    CHECK_SRV("=!=", "irc: SASL error: protocol error", "");
    CHECK_SENT("CAP END");
    POINTERS_EQUAL(NULL, ptr_server->sasl_scram_client_first);

    /* Mechanisms "scram-sha-*": first message of client (random nonce). */
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    RECV("AUTHENTICATE +");
    CHECK_NO_MSG;
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    /* Base64 of "n,,n=alice,r=" (followed by the nonce). */
    STRNCMP_EQUAL("AUTHENTICATE biwsbj1hbGljZSxy",
                  (const char *)arraylist_get (sent_messages, 0), 29);
    LONGS_EQUAL(IRC_SASL_MECHANISM_SCRAM_SHA_1,
                ptr_server->sasl_mechanism_used);

    /* Mechanisms "scram-sha-*": exchange already started. */
    RECV("AUTHENTICATE +");
    CHECK_SRV("=!=", "irc: SASL error: protocol error", "");
    CHECK_SENT("CAP END");

    /* Mechanisms "scram-sha-*": SCRAM data freed by "900": not restarted. */
    RECV(":server 900 alice alice!user@host alice :logged in");
    CHECK_SRV("--", "logged in (alice!user@host)",
              "irc_900,irc_numeric,nick_server,log3");
    POINTERS_EQUAL(NULL, ptr_server->sasl_scram_client_first);
    RECV("AUTHENTICATE +");
    CHECK_SRV("=!=", "irc: SASL error: protocol error", "");
    CHECK_SENT("CAP END");
    POINTERS_EQUAL(NULL, ptr_server->sasl_scram_client_first);

    irc_server_free_sasl_data (ptr_server);
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_mechanism "
                   "scram-sha-256");
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    RECV("AUTHENTICATE +");
    LONGS_EQUAL(IRC_SASL_MECHANISM_SCRAM_SHA_256,
                ptr_server->sasl_mechanism_used);
    irc_server_free_sasl_data (ptr_server);
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_mechanism "
                   "scram-sha-512");
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    RECV("AUTHENTICATE +");
    LONGS_EQUAL(IRC_SASL_MECHANISM_SCRAM_SHA_512,
                ptr_server->sasl_mechanism_used);

    /* Mechanism "scram-sha-512": error sent by the server. */
    ptr_server->sasl_mechanism_used = -1;
    /* Base64 of "e=invalid-proof". */
    RECV("AUTHENTICATE ZT1pbnZhbGlkLXByb29m");
    CHECK_SRV("=!=", "irc: SASL error: invalid-proof", "");
    CHECK_SENT("CAP END");
    LONGS_EQUAL(-1, ptr_server->sasl_mechanism_used);
    irc_server_free_sasl_data (ptr_server);

    /*
     * Mechanism "ecdsa-nist256p-challenge": username sent, then the
     * challenge can not be signed (private key not found).
     */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_mechanism "
                   "ecdsa-nist256p-challenge");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_key "
                   "${weechat_config_dir}/sasl_key_not_found.pem");
    RECV("AUTHENTICATE +");
    CHECK_NO_MSG;
    /* Base64 of "alice\0alice". */
    CHECK_SENT("AUTHENTICATE YWxpY2UAYWxpY2U=");
    LONGS_EQUAL(IRC_SASL_MECHANISM_ECDSA_NIST256P_CHALLENGE,
                ptr_server->sasl_mechanism_used);
    ptr_server->sasl_mechanism_used = -1;
    /* Base64 of "challenge". */
    RECV("AUTHENTICATE Y2hhbGxlbmdl");
    path = string_eval_path_home (
        "${weechat_config_dir}/sasl_key_not_found.pem", NULL, NULL, NULL);
    CHECK(path);
    snprintf (message, sizeof (message),
              "irc: SASL error: unable to read private key in file \"%s\"",
              path);
    free (path);
    CHECK_SRV("=!=", message, "");
    CHECK_SENT("CAP END");
    LONGS_EQUAL(-1, ptr_server->sasl_mechanism_used);

    /* Mechanism "external": with and without username. */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_mechanism "
                   "external");
    RECV("AUTHENTICATE +");
    CHECK_NO_MSG;
    /* Base64 of "alice". */
    CHECK_SENT("AUTHENTICATE YWxpY2U=");
    LONGS_EQUAL(IRC_SASL_MECHANISM_EXTERNAL, ptr_server->sasl_mechanism_used);
    run_cmd_quiet ("/mute /unset irc.server." IRC_FAKE_SERVER ".sasl_username");
    RECV("AUTHENTICATE +");
    CHECK_NO_MSG;
    CHECK_SENT("AUTHENTICATE +");
}

/*
 * Test functions:
 *   irc_protocol_cb_away
 */

TEST(IrcProtocolWithServer, away)
{
    struct t_irc_nick *ptr_nick;

    SRV_INIT_JOIN;

    /* Missing nick */
    RECV("AWAY");
    CHECK_ERROR_NICK("away");

    ptr_nick = ptr_server->channels->nicks;

    LONGS_EQUAL(0, ptr_nick->away);

    RECV(":alice!user@host AWAY Bye");
    CHECK_NO_MSG;
    LONGS_EQUAL(1, ptr_nick->away);

    RECV(":alice!user@host AWAY : \002Holidays now! ");
    CHECK_NO_MSG;
    LONGS_EQUAL(1, ptr_nick->away);

    RECV(":alice!user@host AWAY");
    CHECK_NO_MSG;
    LONGS_EQUAL(0, ptr_nick->away);
}

/*
 * Test functions:
 *   irc_protocol_cb_batch (without batch cap)
 */

TEST(IrcProtocolWithServer, batch_without_batch_cap)
{
    SRV_INIT_JOIN2;

    /* Not enough parameters */
    RECV(":server BATCH");
    CHECK_ERROR_PARAMS("batch", 0, 1);
    RECV(":server BATCH +test");
    CHECK_NO_MSG;

    /* Invalid reference: does not start with '+' or '-' */
    RECV(":server BATCH zzz type");
    CHECK_NO_MSG;
    POINTERS_EQUAL(NULL, ptr_server->batches);

    /* Start batch without parameters. */
    RECV(":server BATCH +ref example");
    CHECK_NO_MSG;
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref"));

    /* New messages with batch reference */
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test : \002this is a test ");
    CHECK_CHAN("bob", " this is a test ",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :second test");
    CHECK_CHAN("bob", "second test",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :third test");
    CHECK_CHAN("bob", "third test",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");

    /* End batch. */
    RECV(":server BATCH -ref");
    CHECK_NO_MSG;

    /* Start batch with parameters. */
    RECV(":server BATCH +ref example param1 param2 param3");
    CHECK_NO_MSG;
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref"));

    /* New messages with batch reference */
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 1");
    CHECK_CHAN("bob", "test 1",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 2");
    CHECK_CHAN("bob", "test 2",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 3");
    CHECK_CHAN("bob", "test 3",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");

    /* End batch. */
    RECV(":server BATCH -ref");
    CHECK_NO_MSG;

    /* Start/end batch without parameters. */
    RECV(":server BATCH +ref example");
    RECV(":server BATCH -ref");
    CHECK_NO_MSG;
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref"));

    /* Interleaving batches */
    RECV(":server BATCH +1 example");
    CHECK_NO_MSG;
    RECV("@batch=1 :bob!user_b@host_b PRIVMSG #test :message 1");
    CHECK_CHAN("bob", "message 1",
               "irc_privmsg,irc_tag_batch=1,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV(":server BATCH +2 example");
    CHECK_NO_MSG;
    RECV("@batch=1 :bob!user_b@host_b PRIVMSG #test :message 2");
    CHECK_CHAN("bob", "message 2",
               "irc_privmsg,irc_tag_batch=1,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=2 :bob!user_b@host_b PRIVMSG #test :message 4");
    CHECK_CHAN("bob", "message 4",
               "irc_privmsg,irc_tag_batch=2,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=1 :bob!user_b@host_b PRIVMSG #test :message 3");
    CHECK_CHAN("bob", "message 3",
               "irc_privmsg,irc_tag_batch=1,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV(":server BATCH -1");
    CHECK_NO_MSG;
    RECV("@batch=2 :bob!user_b@host_b PRIVMSG #test :message 5");
    CHECK_CHAN("bob", "message 5",
               "irc_privmsg,irc_tag_batch=2,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV(":server BATCH -2");
    CHECK_NO_MSG;

    /* Nested batch */
    RECV(":server BATCH +ref1 example1");
    CHECK_NO_MSG;
    RECV("@batch=ref1 :server BATCH +ref2 example2");
    RECV("@batch=ref1 :bob!user_b@host_b PRIVMSG #test :test ref1");
    CHECK_CHAN("bob", "test ref1",
               "irc_privmsg,irc_tag_batch=ref1,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=ref2 :bob!user_b@host_b PRIVMSG #test :test ref2");
    CHECK_CHAN("bob", "test ref2",
               "irc_privmsg,irc_tag_batch=ref2,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV(":server BATCH -ref2");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref1");
    CHECK_NO_MSG;

    /* Multiline */
    RECV(":server BATCH +ref draft/multiline #test");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :line 1");
    CHECK_CHAN("bob", "line 1",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :line 2");
    CHECK_CHAN("bob", "line 2",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV(":server BATCH -ref");
    CHECK_NO_MSG;

    /* Multiline with CTCP */
    RECV(":server BATCH +ref draft/multiline #test");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :\001ACTION is testing");
    CHECK_CHAN(" *", "bob is testing",
               "irc_privmsg,irc_tag_batch=ref,irc_action,notify_message,"
               "nick_bob,host_user_b@host_b,log1");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :again\001");
    CHECK_CHAN("bob", "again\001",
               "irc_privmsg,irc_tag_batch=ref,notify_message,"
               "prefix_nick_248,nick_bob,host_user_b@host_b,log1");
    RECV(":server BATCH -ref");
    CHECK_NO_MSG;
}

/*
 * Test functions:
 *   irc_protocol_cb_batch (with batch cap)
 */

TEST(IrcProtocolWithServer, batch_with_batch_cap)
{
    struct t_irc_batch *ptr_batch;

    /* Assume "batch" capability  is enabled in server. */
    hashtable_set (ptr_server->cap_list, "batch", NULL);

    SRV_INIT_JOIN2;

    /* Not enough parameters */
    RECV(":server BATCH");
    CHECK_ERROR_PARAMS("batch", 0, 1);
    RECV(":server BATCH +test");
    CHECK_ERROR_PARSE("batch", ":server BATCH +test");

    /* Invalid reference: does not start with '+' or '-' */
    RECV(":server BATCH zzz type");
    CHECK_NO_MSG;
    POINTERS_EQUAL(NULL, ptr_server->batches);

    /* Start batch without parameters. */
    RECV(":server BATCH +ref example ");
    CHECK_NO_MSG;
    ptr_batch = irc_batch_search (ptr_server, "ref");
    CHECK(ptr_batch);
    STRCMP_EQUAL(NULL, ptr_batch->parent_ref);
    STRCMP_EQUAL("example", ptr_batch->type);
    STRCMP_EQUAL(NULL, ptr_batch->parameters);
    POINTERS_EQUAL(NULL, ptr_batch->messages);
    LONGS_EQUAL(0, ptr_batch->end_received);
    LONGS_EQUAL(0, ptr_batch->messages_processed);

    /* New messages with batch reference */
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test : \002this is a test ");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :second test");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :third test");
    CHECK_NO_MSG;

    /* End batch. */
    RECV(":server BATCH -ref");
    CHECK_CHAN("bob", " this is a test ",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "second test",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "third test",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref"));

    /* Start batch with parameters. */
    RECV(":server BATCH +ref example param1 param2 param3 ");
    CHECK_NO_MSG;
    ptr_batch = irc_batch_search (ptr_server, "ref");
    CHECK(ptr_batch);
    STRCMP_EQUAL(NULL, ptr_batch->parent_ref);
    STRCMP_EQUAL("example", ptr_batch->type);
    STRCMP_EQUAL("param1 param2 param3", ptr_batch->parameters);
    POINTERS_EQUAL(NULL, ptr_batch->messages);
    LONGS_EQUAL(0, ptr_batch->end_received);
    LONGS_EQUAL(0, ptr_batch->messages_processed);

    /* New messages with batch reference */
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 1");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 2");
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 3");
    CHECK_NO_MSG;

    /* End batch. */
    RECV(":server BATCH -ref");
    CHECK_CHAN("bob", "test 1",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "test 2",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "test 3",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref"));

    /* Start/end batch without parameters. */
    RECV(":server BATCH +ref example");
    RECV(":server BATCH -ref");
    CHECK_NO_MSG;
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref"));

    /* Interleaving batches */
    RECV(":server BATCH +1 example");
    CHECK_NO_MSG;
    CHECK(irc_batch_search (ptr_server, "1"));
    RECV("@batch=1 :bob!user_b@host_b PRIVMSG #test :message 1");
    CHECK_NO_MSG;
    RECV(":server BATCH +2 example");
    CHECK_NO_MSG;
    CHECK(irc_batch_search (ptr_server, "2"));
    RECV("@batch=1 :bob!user_b@host_b PRIVMSG #test :message 2");
    CHECK_NO_MSG;
    RECV("@batch=2 :bob!user_b@host_b PRIVMSG #test :message 4");
    CHECK_NO_MSG;
    RECV("@batch=1 :bob!user_b@host_b PRIVMSG #test :message 3");
    CHECK_NO_MSG;
    RECV(":server BATCH -1");
    CHECK_CHAN("bob", "message 1",
               "irc_privmsg,irc_tag_batch=1,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "message 2",
               "irc_privmsg,irc_tag_batch=1,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "message 3",
               "irc_privmsg,irc_tag_batch=1,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "1"));
    RECV("@batch=2 :bob!user_b@host_b PRIVMSG #test :message 5");
    CHECK_NO_MSG;
    RECV(":server BATCH -2");
    CHECK_CHAN("bob", "message 4",
               "irc_privmsg,irc_tag_batch=2,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "message 5",
               "irc_privmsg,irc_tag_batch=2,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "2"));

    /* Nested batch */
    RECV(":server BATCH +ref1 example1");
    CHECK_NO_MSG;
    CHECK(irc_batch_search (ptr_server, "ref1"));
    RECV("@batch=ref1 :server BATCH +ref2 example2");
    CHECK_NO_MSG;
    CHECK(irc_batch_search (ptr_server, "ref2"));
    POINTERS_EQUAL(irc_batch_search (ptr_server, "ref1"),
                   irc_batch_search (ptr_server, "ref2")->parent_batch);
    RECV("@batch=ref1 :bob!user_b@host_b PRIVMSG #test :test ref1");
    CHECK_NO_MSG;
    RECV("@batch=ref2 :bob!user_b@host_b PRIVMSG #test :test ref2");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref2");
    CHECK_NO_MSG;
    CHECK(irc_batch_search (ptr_server, "ref2"));
    RECV(":server BATCH -ref1");
    CHECK_CHAN("bob", "test ref1",
               "irc_privmsg,irc_tag_batch=ref1,irc_batch_type_example1,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "test ref2",
               "irc_privmsg,irc_tag_batch=ref2,irc_batch_type_example2,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref1"));
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref2"));

    /* Batch with itself as parent */
    RECV("@batch=ref :server BATCH +ref example");
    CHECK_NO_MSG;
    ptr_batch = irc_batch_search (ptr_server, "ref");
    CHECK(ptr_batch);
    STRCMP_EQUAL("ref", ptr_batch->parent_ref);
    POINTERS_EQUAL(NULL, ptr_batch->parent_batch);
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test ref");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref");
    CHECK_CHAN("bob", "test ref",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_example,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref"));

    /* Batches with each other as parent */
    RECV("@batch=ref2 :server BATCH +ref1 example1");
    CHECK_NO_MSG;
    RECV("@batch=ref1 :server BATCH +ref2 example2");
    CHECK_NO_MSG;
    ptr_batch = irc_batch_search (ptr_server, "ref1");
    CHECK(ptr_batch);
    POINTERS_EQUAL(NULL, ptr_batch->parent_batch);
    POINTERS_EQUAL(ptr_batch,
                   irc_batch_search (ptr_server, "ref2")->parent_batch);
    RECV("@batch=ref1 :bob!user_b@host_b PRIVMSG #test :test ref1");
    CHECK_NO_MSG;
    RECV("@batch=ref2 :bob!user_b@host_b PRIVMSG #test :test ref2");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref2");
    CHECK_NO_MSG;
    CHECK(irc_batch_search (ptr_server, "ref2"));
    RECV(":server BATCH -ref1");
    CHECK_CHAN("bob", "test ref1",
               "irc_privmsg,irc_tag_batch=ref1,irc_batch_type_example1,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    CHECK_CHAN("bob", "test ref2",
               "irc_privmsg,irc_tag_batch=ref2,irc_batch_type_example2,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref1"));
    POINTERS_EQUAL(NULL, irc_batch_search (ptr_server, "ref2"));

    /* Multiline */
    RECV("@time=2023-08-09T07:43:01.830Z;msgid=icqfzy7zdbpix4gy8pvzuv49kw "
         ":server BATCH +ref draft/multiline #test");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :line 1");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :line 2");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref");
    CHECK_CHAN("bob", "line 1",
               "irc_privmsg,irc_tag_batch=ref,irc_tag_time=2023-08-09T07:43:01.830Z,"
               "irc_tag_msgid=icqfzy7zdbpix4gy8pvzuv49kw,"
               "irc_batch_type_draft/multiline,notify_message,prefix_nick_248,"
               "nick_bob,host_user_b@host_b,log1");
    CHECK_CHAN("bob", "line 2",
               "irc_privmsg,irc_tag_batch=ref,irc_tag_time=2023-08-09T07:43:01.830Z,"
               "irc_tag_msgid=icqfzy7zdbpix4gy8pvzuv49kw,irc_batch_type_draft/multiline,"
               "notify_message,prefix_nick_248,nick_bob,host_user_b@host_b,log1");

    /* Multiline with CTCP */
    RECV(":server BATCH +ref draft/multiline #test");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :\001ACTION is testing");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :again\001");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref");
    CHECK_CHAN(" *", "bob is testing",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_draft/multiline,"
               "irc_action,notify_message,nick_bob,host_user_b@host_b,log1");
    CHECK_CHAN("bob", "again\001",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_draft/multiline,"
               "notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");
    RECV(":bob!user_b@host_b PRIVMSG #test :prout\001");
    CHECK_CHAN("bob", "prout\001",
               "irc_privmsg,notify_message,prefix_nick_248,nick_bob,"
               "host_user_b@host_b,log1");

    /* Assume "draft/multiline" capability is enabled in server. */
    hashtable_set (ptr_server->cap_list, "draft/multiline", NULL);
    irc_server_set_buffer_input_multiline (ptr_server, 1);

    /* Multiline */
    RECV("@time=2023-08-09T07:43:01.830Z;msgid=icqfzy7zdbpix4gy8pvzuv49kw "
         ":server BATCH +ref draft/multiline #test");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :line 1");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :line 2");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref");
    CHECK_CHAN("bob", "line 1\n"
               "line 2",
               "irc_privmsg,irc_tag_batch=ref,irc_tag_time=2023-08-09T07:43:01.830Z,"
               "irc_tag_msgid=icqfzy7zdbpix4gy8pvzuv49kw,"
               "irc_batch_type_draft/multiline,notify_message,prefix_nick_248,"
               "nick_bob,host_user_b@host_b,log1");

    /* Multiline with CTCP */
    RECV(":server BATCH +ref draft/multiline #test");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :\001ACTION is testing");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :again\001");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref");
    CHECK_CHAN(" *", "bob is testing\n"
               "again",
               "irc_privmsg,irc_tag_batch=ref,irc_batch_type_draft/multiline,"
               "irc_action,notify_message,nick_bob,host_user_b@host_b,log1");

    hashtable_remove (ptr_server->cap_list, "draft/multiline");
    irc_server_set_buffer_input_multiline (ptr_server, 0);

    hashtable_remove (ptr_server->cap_list, "batch");
}

/*
 * Test functions:
 *   irc_protocol_cb_batch (with batch cap, server disconnected while the
 *   batched messages are processed)
 */

TEST(IrcProtocolWithServer, batch_with_batch_cap_disconnect)
{
    /* Assume "batch" capability is enabled in server. */
    hashtable_set (ptr_server->cap_list, "batch", NULL);

    SRV_INIT_JOIN2;

    LONGS_EQUAL(1, ptr_server->is_connected);

    /*
     * A batched message can disconnect the server, which frees all batches
     * (including the one being processed) while the remaining messages are
     * still being dispatched; this must not lead to any use-after-free:
     *   - read of batch->tags for each remaining message
     *   - write of batch->messages_processed after processing
     *   - scan of the batches list (batch->next_batch) after processing.
     *
     * The "@time" tag on the BATCH command gives the batch a non-empty tags
     * hashtable, so the copy made before dispatching is actually exercised;
     * this test is meant to be run with an address sanitizer, which catches
     * the use-after-free (on a plain build the freed memory usually still
     * holds its old contents, so the bug goes unnoticed).
     */
    RECV("@time=2023-08-09T07:43:01.830Z :server BATCH +ref example");
    CHECK_NO_MSG;
    CHECK(irc_batch_search (ptr_server, "ref"));
    RECV("@batch=ref ERROR :Closing Link: irc.example.org (Bad Password)");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 1");
    CHECK_NO_MSG;
    RECV("@batch=ref :bob!user_b@host_b PRIVMSG #test :test 2");
    CHECK_NO_MSG;
    RECV(":server BATCH -ref");
    POINTERS_EQUAL(NULL, ptr_server->batches);
    POINTERS_EQUAL(NULL, ptr_server->last_batch);
    LONGS_EQUAL(0, ptr_server->is_connected);

    hashtable_remove (ptr_server->cap_list, "batch");
}

/*
 * Test functions:
 *   irc_protocol_cap_to_enable
 */

TEST(IrcProtocol, cap_to_enable)
{
    char *str;

    WEE_CHECK_CAP_TO_ENABLE("", NULL, 0);
    WEE_CHECK_CAP_TO_ENABLE("", "", 0);
    WEE_CHECK_CAP_TO_ENABLE("extended-join", "extended-join", 0);
    WEE_CHECK_CAP_TO_ENABLE("extended-join,sasl", "extended-join", 1);
    WEE_CHECK_CAP_TO_ENABLE(IRC_ALL_CAPS, "*", 0);
    WEE_CHECK_CAP_TO_ENABLE(IRC_ALL_CAPS ",sasl", "*", 1);
    WEE_CHECK_CAP_TO_ENABLE(IRC_ALL_CAPS ",!away-notify,!extended-join,sasl",
                            "*,!away-notify,!extended-join", 1);
}

/*
 * Test functions:
 *   irc_protocol_cb_cap
 */

TEST(IrcProtocolWithServer, cap)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV("CAP");
    CHECK_ERROR_PARAMS("cap", 0, 2);
    RECV("CAP *");
    CHECK_ERROR_PARAMS("cap", 1, 2);
    RECV(":server CAP");
    CHECK_ERROR_PARAMS("cap", 0, 2);
    RECV(":server CAP *");
    CHECK_ERROR_PARAMS("cap", 1, 2);

    /* CAP LS */
    RECV("CAP * LS :multi-prefix sasl ");
    CHECK_SRV("--", "irc: client capability, server supports: multi-prefix sasl",
              "irc_cap,log3");
    RECV("CAP * LS * :multi-prefix sasl");
    CHECK_NO_MSG;
    RECV(":server CAP * LS :multi-prefix sasl");
    CHECK_SRV("--", "irc: client capability, server supports: multi-prefix sasl",
              "irc_cap,log3");
    RECV(":server CAP * LS * :multi-prefix sasl");
    CHECK_NO_MSG;

    /* CAP LIST */
    RECV("CAP * LIST : multi-prefix sasl ");
    CHECK_SRV("--", "irc: client capability, currently enabled: multi-prefix sasl",
              "irc_cap,log3");
    RECV("CAP * LIST * :multi-prefix sasl");
    CHECK_NO_MSG;
    RECV(":server CAP * LIST :multi-prefix sasl");
    CHECK_SRV("--", "irc: client capability, currently enabled: multi-prefix sasl",
              "irc_cap,log3");
    RECV(":server CAP * LIST * :multi-prefix sasl");
    CHECK_NO_MSG;

    /* CAP NEW */
    RECV("CAP * NEW : multi-prefix sasl ");
    CHECK_SRV("--", "irc: client capability, now available:  multi-prefix sasl ",
              "irc_cap,log3");
    RECV(":server CAP * NEW :multi-prefix sasl");
    CHECK_SRV("--", "irc: client capability, now available: multi-prefix sasl",
              "irc_cap,log3");

    /* CAP DEL */
    RECV("CAP * DEL : multi-prefix sasl ");
    CHECK_SRV("--", "irc: client capability, removed:  multi-prefix sasl ",
              "irc_cap,log3");
    RECV(":server CAP * DEL :multi-prefix sasl");
    CHECK_SRV("--", "irc: client capability, removed: multi-prefix sasl",
              "irc_cap,log3");

    /* CAP ACK */
    RECV("CAP * ACK : sasl ");
    CHECK_SRV("--", "irc: client capability, enabled: sasl", "irc_cap,log3");
    RECV(":server CAP * ACK :sasl");
    CHECK_SRV("--", "irc: client capability, enabled: sasl", "irc_cap,log3");

    /* CAP ACK: "sasl" not requested, no SASL authentication */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_mechanism "
                   "scram-sha-256");
    ptr_server->sasl_scram_client_first = strdup ("n=alice,r=nonce");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_NONE, ptr_server->cap_req_sasl);
    RECV(":server CAP * ACK :sasl");
    CHECK_SRV("--", "irc: client capability, enabled: sasl", "irc_cap,log3");
    CHECK_SENT(NULL);
    STRCMP_EQUAL("n=alice,r=nonce", ptr_server->sasl_scram_client_first);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_NONE, ptr_server->cap_req_sasl);

    /* CAP ACK: "sasl" disabled, no SASL authentication */
    ptr_server->cap_req_sasl = IRC_SERVER_CAP_REQ_SASL_PENDING;
    RECV(":server CAP * ACK :-sasl");
    CHECK_SRV("--", "irc: client capability, disabled: sasl", "irc_cap,log3");
    CHECK_SENT(NULL);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, ptr_server->cap_req_sasl);

    /*
     * CAP ACK: "sasl" requested, SASL authentication (SCRAM data of a
     * previous SASL authentication is discarded)
     */
    RECV(":server CAP * ACK :sasl");
    CHECK_SRV("--", "irc: client capability, enabled: sasl", "irc_cap,log3");
    CHECK_SENT("AUTHENTICATE SCRAM-SHA-256");
    POINTERS_EQUAL(NULL, ptr_server->sasl_scram_client_first);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_REQUESTED, ptr_server->sasl_scram_status);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_DONE, ptr_server->cap_req_sasl);

    /* CAP ACK: "sasl" acknowledged again, no new SASL authentication */
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_NONE;
    RECV(":server CAP * ACK :sasl");
    CHECK_SRV("--", "irc: client capability, enabled: sasl", "irc_cap,log3");
    CHECK_SENT(NULL);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_DONE, ptr_server->cap_req_sasl);
    run_cmd_quiet ("/mute /unset irc.server." IRC_FAKE_SERVER
                   ".sasl_mechanism");

    /* CAP NAK */
    RECV("CAP * NAK : sasl ");
    CHECK_SRV("=!=", "irc: client capability, refused:  sasl ", "irc_cap,log3");
    RECV(":server CAP * NAK :sasl");
    CHECK_SRV("=!=", "irc: client capability, refused: sasl", "irc_cap,log3");

    /* CAP NAK: "sasl" refused, no SASL authentication */
    ptr_server->cap_req_sasl = IRC_SERVER_CAP_REQ_SASL_PENDING;
    RECV(":server CAP * NAK :multi-prefix");
    CHECK_SRV("=!=", "irc: client capability, refused: multi-prefix",
              "irc_cap,log3");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, ptr_server->cap_req_sasl);
    RECV(":server CAP * NAK :multi-prefix sasl");
    CHECK_SRV("=!=", "irc: client capability, refused: multi-prefix sasl",
              "irc_cap,log3");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_DONE, ptr_server->cap_req_sasl);
    RECV(":server CAP * ACK :sasl");
    CHECK_SENT(NULL);
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (request of capability "sasl")
 *   irc_protocol_cap_sync
 */

TEST(IrcProtocolWithServer, cap_req_sasl)
{
    SRV_INIT;

    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_username "
                   "alice");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_password "
                   "secret");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_NONE, ptr_server->cap_req_sasl);

    /* "sasl" now available: requested */
    RECV(":server CAP alice NEW :sasl");
    CHECK_SENT("CAP REQ :sasl");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, ptr_server->cap_req_sasl);

    /* "sasl" enabled: SASL authentication */
    RECV(":server CAP alice ACK :sasl");
    CHECK_SENT("AUTHENTICATE PLAIN");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_DONE, ptr_server->cap_req_sasl);

    /* "sasl" removed then available again: not requested again */
    RECV(":server CAP alice DEL :sasl");
    RECV(":server CAP alice NEW :sasl");
    CHECK_SENT("CAP END");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    RECV(":server CAP alice ACK :sasl");
    CHECK_SENT(NULL);

    /* "sasl" disabled then available again: not requested again */
    RECV(":server CAP alice ACK :-sasl");
    RECV(":server CAP alice NEW :sasl");
    CHECK_SENT("CAP END");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_DONE, ptr_server->cap_req_sasl);

    run_cmd_quiet ("/mute /unset irc.server." IRC_FAKE_SERVER
                   ".sasl_username");
    run_cmd_quiet ("/mute /unset irc.server." IRC_FAKE_SERVER
                   ".sasl_password");
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (request of capability "sasl", not connected)
 *   irc_protocol_cap_sync
 */

TEST(IrcProtocolWithServer, cap_req_sasl_not_connected)
{
    LONGS_EQUAL(0, ptr_server->is_connected);
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_username "
                   "alice");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_password "
                   "secret");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_fail "
                   "continue");

    /* "sasl" supported by the server: requested */
    RECV("CAP * LS :sasl");
    CHECK_SENT("CAP REQ :sasl");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, ptr_server->cap_req_sasl);

    /* "CAP LS" received again before ACK: SASL is still to do */
    RECV("CAP * LS :sasl");
    CHECK_SENT(NULL);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, ptr_server->cap_req_sasl);

    /* "sasl" enabled: SASL authentication */
    RECV("CAP * ACK :sasl");
    CHECK_SENT("AUTHENTICATE PLAIN");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_DONE, ptr_server->cap_req_sasl);

    /* "sasl" disabled then supported again: not requested again */
    RECV("CAP * ACK :-sasl");
    RECV("CAP * LS :sasl");
    CHECK_SENT("CAP END");
    LONGS_EQUAL(1, arraylist_size (sent_messages));
    RECV("CAP * ACK :sasl");
    CHECK_SENT(NULL);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_DONE, ptr_server->cap_req_sasl);

    run_cmd_quiet ("/mute /unset irc.server." IRC_FAKE_SERVER
                   ".sasl_username");
    run_cmd_quiet ("/mute /unset irc.server." IRC_FAKE_SERVER
                   ".sasl_password");
    run_cmd_quiet ("/mute /unset irc.server." IRC_FAKE_SERVER
                   ".sasl_fail");
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (limits of capability "draft/multiline")
 */

TEST(IrcProtocolWithServer, cap_multiline_limits)
{
    SRV_INIT;

    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES,
                ptr_server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                ptr_server->multiline_max_lines);

    /* CAP LS */
    RECV(":server CAP alice LS :batch draft/multiline=max-bytes=8192,max-lines=50");
    LONGS_EQUAL(8192, ptr_server->multiline_max_bytes);
    LONGS_EQUAL(50, ptr_server->multiline_max_lines);

    /* CAP LS without value: default limits */
    RECV(":server CAP alice LS :batch draft/multiline");
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES,
                ptr_server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                ptr_server->multiline_max_lines);
    RECV(":server CAP alice LS :batch draft/multiline=max-bytes=8192,max-lines=50");

    /* CAP NEW with new limits */
    RECV(":server CAP alice DEL :draft/multiline");
    RECV(":server CAP alice NEW :draft/multiline=max-bytes=2048,max-lines=10");
    LONGS_EQUAL(2048, ptr_server->multiline_max_bytes);
    LONGS_EQUAL(10, ptr_server->multiline_max_lines);

    /* CAP NEW without value: default limits */
    RECV(":server CAP alice DEL :draft/multiline");
    RECV(":server CAP alice NEW :draft/multiline");
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES,
                ptr_server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                ptr_server->multiline_max_lines);
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (property "input_multiline" in buffers)
 */

TEST(IrcProtocolWithServer, cap_input_multiline)
{
    struct t_irc_channel *ptr_channel, *ptr_channel_pv;

    SRV_INIT_JOIN;

    ptr_channel = ptr_server->channels;
    CHECK(ptr_channel);
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);

    /* Only "draft/multiline": multiline disabled */
    RECV(":server CAP alice ACK :draft/multiline");
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);

    /* "batch" enabled: multiline enabled */
    RECV(":server CAP alice ACK :batch");
    LONGS_EQUAL(1, ptr_channel->buffer->input_multiline);

    /* New private buffer */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    ptr_channel_pv = irc_channel_search (ptr_server, "bob");
    CHECK(ptr_channel_pv);
    LONGS_EQUAL(1, ptr_channel_pv->buffer->input_multiline);

    /* "batch" removed: multiline disabled */
    RECV(":server CAP alice DEL :batch");
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);
    LONGS_EQUAL(0, ptr_channel_pv->buffer->input_multiline);
    RECV(":server CAP alice ACK :batch");
    LONGS_EQUAL(1, ptr_channel->buffer->input_multiline);
    RECV(":server CAP alice ACK :-batch");
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);

    /* Multi-line "CAP LIST": update only on last line */
    RECV(":server CAP alice LIST * :batch");
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);
    RECV(":server CAP alice LIST :draft/multiline");
    LONGS_EQUAL(1, ptr_channel->buffer->input_multiline);
    RECV(":server CAP alice LIST :batch");
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (local variables "multiline_max_bytes" and
 *                        "multiline_max_lines" in buffers)
 */

TEST(IrcProtocolWithServer, cap_multiline_localvar)
{
    struct t_irc_channel *ptr_channel, *ptr_channel_pv;

    SRV_INIT_JOIN;

    ptr_channel = ptr_server->channels;
    CHECK(ptr_channel);

    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_multiline_max_bytes"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_multiline_max_lines"));

    /* Multiline enabled */
    RECV(":server CAP alice LS :batch draft/multiline=max-bytes=8192,max-lines=50");
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_multiline_max_bytes"));
    RECV(":server CAP alice ACK :batch draft/multiline");
    LONGS_EQUAL(1, ptr_channel->buffer->input_multiline);
    STRCMP_EQUAL("8192",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_multiline_max_bytes"));
    STRCMP_EQUAL("50",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_multiline_max_lines"));

    /* No local variables in server buffer */
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_server->buffer,
                                          "localvar_multiline_max_bytes"));

    /* New limits received while multiline is enabled */
    RECV(":server CAP alice LS :batch draft/multiline=max-bytes=2048,max-lines=10");
    STRCMP_EQUAL("2048",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_multiline_max_bytes"));
    STRCMP_EQUAL("10",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_multiline_max_lines"));

    /* New private buffer: local variables set on creation */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    ptr_channel_pv = irc_channel_search (ptr_server, "bob");
    CHECK(ptr_channel_pv);
    STRCMP_EQUAL("2048",
                 gui_buffer_get_string (ptr_channel_pv->buffer,
                                        "localvar_multiline_max_bytes"));
    STRCMP_EQUAL("10",
                 gui_buffer_get_string (ptr_channel_pv->buffer,
                                        "localvar_multiline_max_lines"));

    /* Multiline disabled: local variables removed */
    RECV(":server CAP alice DEL :draft/multiline");
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_multiline_max_bytes"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_multiline_max_lines"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel_pv->buffer,
                                          "localvar_multiline_max_bytes"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel_pv->buffer,
                                          "localvar_multiline_max_lines"));

    /* Only "draft/multiline" enabled: new limits do not enable multiline */
    RECV(":server CAP alice ACK :draft/multiline -batch");
    RECV(":server CAP alice NEW :draft/multiline=max-bytes=1024,max-lines=5");
    LONGS_EQUAL(1024, ptr_server->multiline_max_bytes);
    LONGS_EQUAL(0, ptr_channel->buffer->input_multiline);
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_multiline_max_bytes"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_multiline_max_lines"));
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (refresh of nick prefixes with "multi-prefix")
 */

TEST(IrcProtocolWithServer, cap_multi_prefix)
{
    struct t_irc_channel *ptr_channel;
    struct t_gui_nick *ptr_gui_nick;
    char *prompt;

    SRV_INIT_JOIN;

    ptr_channel = ptr_server->channels;
    CHECK(ptr_channel);

    RECV(":server 353 alice = #test :@+alice @+bob");
    ptr_gui_nick = gui_nicklist_search_nick (ptr_channel->buffer, NULL, "bob");
    CHECK(ptr_gui_nick);
    STRCMP_EQUAL("@", ptr_gui_nick->prefix);
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);

    /* Capability "multi-prefix" enabled: all prefixes displayed */
    RECV(":server CAP alice ACK :multi-prefix");
    STRCMP_EQUAL("@+", ptr_gui_nick->prefix);
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@+alice", prompt);
    free (prompt);

    /* Multi-line "CAP LIST": refresh only on last line */
    RECV(":server CAP alice LIST * :away-notify");
    STRCMP_EQUAL("@+", ptr_gui_nick->prefix);
    RECV(":server CAP alice LIST :multi-prefix");
    STRCMP_EQUAL("@+", ptr_gui_nick->prefix);

    /* "CAP LIST" without "multi-prefix": only the highest prefix displayed */
    RECV(":server CAP alice LIST :away-notify");
    STRCMP_EQUAL("@", ptr_gui_nick->prefix);
    RECV(":server CAP alice ACK :multi-prefix");
    STRCMP_EQUAL("@+", ptr_gui_nick->prefix);

    /* Capability "multi-prefix" removed: only the highest prefix displayed */
    RECV(":server CAP alice DEL :multi-prefix");
    STRCMP_EQUAL("@", ptr_gui_nick->prefix);
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (local variable "irc_caps" in buffers)
 */

TEST(IrcProtocolWithServer, cap_localvar)
{
    struct t_irc_channel *ptr_channel, *ptr_channel_pv;

    SRV_INIT_JOIN;

    ptr_channel = ptr_server->channels;
    CHECK(ptr_channel);

    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_server->buffer,
                                          "localvar_irc_caps"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_irc_caps"));

    /* CAP ACK: capabilities enabled (sorted) */
    RECV(":server CAP alice ACK :server-time message-tags batch");
    STRCMP_EQUAL("batch,message-tags,server-time",
                 gui_buffer_get_string (ptr_server->buffer,
                                        "localvar_irc_caps"));
    STRCMP_EQUAL("batch,message-tags,server-time",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_caps"));

    /* CAP ACK: capability disabled */
    RECV(":server CAP alice ACK :-batch");
    STRCMP_EQUAL("message-tags,server-time",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_caps"));

    /* CAP NAK, CAP LS, CAP NEW: no change */
    RECV(":server CAP alice NAK :batch");
    RECV(":server CAP alice LS :batch message-tags server-time");
    RECV(":server CAP alice NEW :echo-message");
    STRCMP_EQUAL("message-tags,server-time",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_caps"));

    /* Multi-line "CAP LIST": update only on last line */
    RECV(":server CAP alice LIST * :away-notify");
    STRCMP_EQUAL("message-tags,server-time",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_caps"));
    RECV(":server CAP alice LIST :message-tags sasl=PLAIN");
    STRCMP_EQUAL("away-notify,message-tags,sasl",
                 gui_buffer_get_string (ptr_server->buffer,
                                        "localvar_irc_caps"));
    STRCMP_EQUAL("away-notify,message-tags,sasl",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_caps"));

    /* New private buffer: local variable set on creation */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    ptr_channel_pv = irc_channel_search (ptr_server, "bob");
    CHECK(ptr_channel_pv);
    STRCMP_EQUAL("away-notify,message-tags,sasl",
                 gui_buffer_get_string (ptr_channel_pv->buffer,
                                        "localvar_irc_caps"));

    /* CAP DEL */
    RECV(":server CAP alice DEL :sasl away-notify");
    STRCMP_EQUAL("message-tags",
                 gui_buffer_get_string (ptr_server->buffer,
                                        "localvar_irc_caps"));
    STRCMP_EQUAL("message-tags",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_caps"));
    STRCMP_EQUAL("message-tags",
                 gui_buffer_get_string (ptr_channel_pv->buffer,
                                        "localvar_irc_caps"));

    /* No more capabilities: local variable removed */
    RECV(":server CAP alice DEL :message-tags");
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_server->buffer,
                                          "localvar_irc_caps"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_irc_caps"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel_pv->buffer,
                                          "localvar_irc_caps"));
}

/*
 * Test functions:
 *   irc_protocol_cb_chghost
 */

TEST(IrcProtocolWithServer, chghost)
{
    struct t_irc_nick *ptr_nick, *ptr_nick2;

    SRV_INIT_JOIN2;

    RECV(":bob!user_\00304red@host_\00304red PRIVMSG alice :hi Alice!");

    ptr_nick = ptr_server->channels->nicks;
    ptr_nick2 = ptr_server->channels->last_nick;

    STRCMP_EQUAL("user_a@host_a", ptr_nick->host);

    /* Not enough parameters */
    RECV(":alice!user@host CHGHOST");
    CHECK_ERROR_PARAMS("chghost", 0, 2);
    RECV(":alice!user@host CHGHOST user2");
    CHECK_ERROR_PARAMS("chghost", 1, 2);

    /* Missing nick */
    RECV("CHGHOST user2 host2");
    CHECK_ERROR_NICK("chghost");

    STRCMP_EQUAL("user_a@host_a", ptr_nick->host);

    /* Self nick */
    RECV(":alice!user@host CHGHOST user2 host2 ");
    CHECK_CHAN("--", "alice (user@host) has changed host to user2@host2",
               "irc_chghost,new_host_user2@host2,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("user2@host2", ptr_nick->host);

    RECV(":alice!user@host CHGHOST user2 host2");
    CHECK_CHAN("--", "alice (user@host) has changed host to user2@host2",
               "irc_chghost,new_host_user2@host2,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("user2@host2", ptr_nick->host);

    RECV(":alice!user2@host2 CHGHOST user3 :host3");
    CHECK_CHAN("--", "alice (user2@host2) has changed host to user3@host3",
               "irc_chghost,new_host_user3@host3,nick_alice,host_user2@host2,log3");
    STRCMP_EQUAL("user3@host3", ptr_nick->host);

    /* Another nick */
    RECV(":bob!user_\00304red@host_\00304red CHGHOST user_\00302blue host_\00302blue");
    CHECK_CHAN("--",
               "bob (user_red@host_red) has changed host to user_blue@host_blue",
               "irc_chghost,new_host_user_\00302blue@host_\00302blue,irc_smart_filter,"
               "nick_bob,host_user_\00304red@host_\00304red,log3");
    STRCMP_EQUAL("user_\00302blue@host_\00302blue", ptr_nick2->host);
    CHECK_PV("bob",
             "--",
             "bob (user_red@host_red) has changed host to user_blue@host_blue",
             "irc_chghost,new_host_user_\00302blue@host_\00302blue,nick_bob,"
             "host_user_\00304red@host_\00304red,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_error
 */

TEST(IrcProtocolWithServer, error)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV("ERROR");
    CHECK_ERROR_PARAMS("error", 0, 1);

    RECV("ERROR test");
    CHECK_SRV("=!=", "test", "irc_error,log3");
    RECV("ERROR : Closing Link: irc.server.org (\002Bad Password\002) ");
    CHECK_SRV("=!=", " Closing Link: irc.server.org (Bad Password) ",
              "irc_error,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_fail
 */

TEST(IrcProtocolWithServer, fail)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server FAIL");
    CHECK_ERROR_PARAMS("fail", 0, 2);
    RECV(":server FAIL *");
    CHECK_ERROR_PARAMS("fail", 1, 2);
    RECV(":server FAIL COMMAND");
    CHECK_ERROR_PARAMS("fail", 1, 2);

    RECV(":server FAIL * TEST");
    CHECK_SRV("=!=", "Failure: [] TEST", "irc_fail,nick_server,log3");
    RECV(":server FAIL * TEST : \002the message ");
    CHECK_SRV("=!=", "Failure: [TEST]  the message ", "irc_fail,nick_server,log3");
    RECV(":server FAIL * TEST TEST2");
    CHECK_SRV("=!=", "Failure: [TEST] TEST2", "irc_fail,nick_server,log3");
    RECV(":server FAIL * TEST TEST2 :the message");
    CHECK_SRV("=!=", "Failure: [TEST TEST2] the message",
              "irc_fail,nick_server,log3");

    RECV(":server FAIL COMMAND TEST");
    CHECK_SRV("=!=", "Failure: COMMAND [] TEST", "irc_fail,nick_server,log3");
    RECV(":server FAIL COMMAND TEST :the message");
    CHECK_SRV("=!=", "Failure: COMMAND [TEST] the message",
              "irc_fail,nick_server,log3");
    RECV(":server FAIL COMMAND TEST TEST2");
    CHECK_SRV("=!=", "Failure: COMMAND [TEST] TEST2", "irc_fail,nick_server,log3");
    RECV(":server FAIL COMMAND TEST TEST2 :the message");
    CHECK_SRV("=!=", "Failure: COMMAND [TEST TEST2] the message",
              "irc_fail,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_invite
 */

TEST(IrcProtocolWithServer, invite)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":bob!user@host INVITE");
    CHECK_ERROR_PARAMS("invite", 0, 2);
    RECV(":bob!user@host INVITE alice");
    CHECK_ERROR_PARAMS("invite", 1, 2);

    /* Missing nick */
    RECV("INVITE alice #channel");
    CHECK_ERROR_NICK("invite");

    RECV(":bob!user@host INVITE alice #channel ");
    CHECK_SRV("--", "You have been invited to #channel by bob",
              "irc_invite,notify_highlight,nick_bob,host_user@host,log3");
    RECV(":bob!user@host INVITE xxx #channel");
    CHECK_SRV("--", "bob has invited xxx to #channel",
              "irc_invite,nick_bob,host_user@host,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_join
 */

TEST(IrcProtocolWithServer, join)
{
    struct t_irc_channel *ptr_channel;
    struct t_irc_nick *ptr_nick;

    SRV_INIT;

    POINTERS_EQUAL(NULL, ptr_server->channels);

    /* Not enough parameters */
    RECV(":alice!user@host JOIN");
    CHECK_ERROR_PARAMS("join", 0, 1);

    /* Missing nick */
    RECV("JOIN #test");
    CHECK_ERROR_NICK("join");

    POINTERS_EQUAL(NULL, ptr_server->channels);

    /* Join of a user while the channel does not yet exist in local. */
    RECV(":bob!user@host JOIN #test");
    CHECK_NO_MSG;

    RECV(":alice!user@host JOIN #test ");
    CHECK_CHAN("-->", "alice (user@host) has joined #test",
               "irc_join,nick_alice,host_user@host,log4");

    ptr_channel = ptr_server->channels;

    CHECK(ptr_channel);
    CHECK(ptr_channel == ptr_server->last_channel);

    LONGS_EQUAL(IRC_CHANNEL_TYPE_CHANNEL, ptr_channel->type);
    STRCMP_EQUAL("#test", ptr_channel->name);
    STRCMP_EQUAL(NULL, ptr_channel->topic);
    STRCMP_EQUAL(NULL, ptr_channel->modes);
    LONGS_EQUAL(0, ptr_channel->limit);
    STRCMP_EQUAL(NULL, ptr_channel->key);
    LONGS_EQUAL(0, ptr_channel->checking_whox);
    STRCMP_EQUAL(NULL, ptr_channel->away_message);
    LONGS_EQUAL(0, ptr_channel->has_quit_server);
    LONGS_EQUAL(0, ptr_channel->cycle);
    LONGS_EQUAL(0, ptr_channel->part);
    STRCMP_EQUAL(NULL, ptr_channel->pv_remote_nick_color);
    POINTERS_EQUAL(NULL, ptr_channel->hook_autorejoin);

    ptr_nick = ptr_channel->nicks;

    LONGS_EQUAL(1, ptr_channel->nicks_count);
    CHECK(ptr_nick);
    CHECK(ptr_nick == ptr_channel->last_nick);
    STRCMP_EQUAL("alice", ptr_nick->name);
    STRCMP_EQUAL("user@host", ptr_nick->host);
    STRCMP_EQUAL("  ", ptr_nick->prefixes);
    STRCMP_EQUAL(" ", ptr_nick->prefix);
    LONGS_EQUAL(0, ptr_nick->away);
    STRCMP_EQUAL(NULL, ptr_nick->account);
    STRCMP_EQUAL(NULL, ptr_nick->realname);
    CHECK(ptr_nick->color);

    CHECK(ptr_channel->buffer);

    /* Second self JOIN should be ignored if already joined. */
    RECV(":alice!user@host JOIN #test ");
    CHECK_NO_MSG;

    RECV(":bob!user@host JOIN #test  *  :   ");
    CHECK_CHAN("-->", "bob (   ) (user@host) has joined #test",
               "irc_join,irc_smart_filter,nick_bob,host_user@host,log4");

    ptr_nick = ptr_channel->last_nick;

    LONGS_EQUAL(2, ptr_channel->nicks_count);
    CHECK(ptr_nick);
    STRCMP_EQUAL("bob", ptr_nick->name);
    STRCMP_EQUAL("user@host", ptr_nick->host);
    STRCMP_EQUAL("  ", ptr_nick->prefixes);
    STRCMP_EQUAL(" ", ptr_nick->prefix);
    LONGS_EQUAL(0, ptr_nick->away);
    STRCMP_EQUAL(NULL, ptr_nick->account);
    STRCMP_EQUAL("   ", ptr_nick->realname);
    CHECK(ptr_nick->color);

    RECV(":carol!user@host JOIN #test carol_account : \002Carol Name ");
    CHECK_CHAN("-->",
               "carol [carol_account] ( Carol Name ) (user@host) "
               "has joined #test",
               "irc_join,irc_smart_filter,nick_carol,host_user@host,log4");

    ptr_nick = ptr_channel->last_nick;

    LONGS_EQUAL(3, ptr_channel->nicks_count);
    CHECK(ptr_nick);
    STRCMP_EQUAL("carol", ptr_nick->name);
    STRCMP_EQUAL("user@host", ptr_nick->host);
    STRCMP_EQUAL("  ", ptr_nick->prefixes);
    STRCMP_EQUAL(" ", ptr_nick->prefix);
    LONGS_EQUAL(0, ptr_nick->away);
    STRCMP_EQUAL("carol_account", ptr_nick->account);
    STRCMP_EQUAL(" \002Carol Name ", ptr_nick->realname);
    CHECK(ptr_nick->color);

    /* Join with option irc.look.display_host_join set to off. */
    config_file_option_set (irc_config_look_display_host_join, "off", 1);
    RECV(":dan!user@host JOIN #test");
    CHECK_CHAN("-->",
               "dan has joined #test",
               "irc_join,irc_smart_filter,nick_dan,host_user@host,log4");
    config_file_option_reset (irc_config_look_display_host_join, 1);

    /* Join with option irc.look.display_host_join_local set to off. */
    config_file_option_set (irc_config_look_display_host_join_local, "off", 1);
    RECV(":alice!user@host PART #test");
    RECV(":alice!user@host JOIN #test");
    CHECK_CHAN("-->", "alice has joined #test",
               "irc_join,nick_alice,host_user@host,log4");
    config_file_option_reset (irc_config_look_display_host_join_local, 1);
}

/*
 * Test functions:
 *   irc_protocol_cb_kick
 */

TEST(IrcProtocolWithServer, kick)
{
    struct t_irc_channel *ptr_channel;

    SRV_INIT;

    POINTERS_EQUAL(NULL, ptr_server->channels);

    RECV(":alice!user@host JOIN #test");
    CHECK_CHAN("-->", "alice (user@host) has joined #test",
               "irc_join,nick_alice,host_user@host,log4");
    RECV(":bob!user@host JOIN #test");
    CHECK_CHAN("-->", "bob (user@host) has joined #test",
               "irc_join,irc_smart_filter,nick_bob,host_user@host,log4");

    ptr_channel = ptr_server->channels;

    CHECK(ptr_channel);
    CHECK(ptr_channel->nicks);
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    CHECK(ptr_channel->nicks->next_nick);
    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);

    /* Not enough parameters */
    RECV(":alice!user@host KICK");
    CHECK_ERROR_PARAMS("kick", 0, 2);
    RECV(":alice!user@host KICK #test");
    CHECK_ERROR_PARAMS("kick", 1, 2);

    /* Missing nick */
    RECV("KICK #test bob");
    CHECK_ERROR_NICK("kick");

    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);

    /* Channel not found */
    RECV(":alice!user@host KICK #xyz bob :\002the reason");
    CHECK_NO_MSG;

    /* Kick without a reason */
    RECV(":alice!user@host KICK #test bob");
    CHECK_CHAN("<--", "alice has kicked bob",
               "irc_kick,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick);

    RECV(":bob!user@host JOIN #test");
    CHECK_CHAN("-->", "bob (user@host) has joined #test",
               "irc_join,irc_smart_filter,nick_bob,host_user@host,log4");

    /* With kick a reason */
    RECV(":alice!user@host KICK #test bob :\002no spam here! ");
    CHECK_CHAN("<--", "alice has kicked bob (no spam here! )",
               "irc_kick,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick);

    RECV(":bob!user@host JOIN #test");
    CHECK_CHAN("-->", "bob (user@host) has joined #test",
               "irc_join,irc_smart_filter,nick_bob,host_user@host,log4");

    /* Kick of self nick */
    RECV(":bob!user@host KICK #test alice :\002no spam here! ");
    CHECK_CHAN("<--", "bob has kicked alice (no spam here! )",
               "irc_kick,nick_bob,host_user@host,log3");
    POINTERS_EQUAL(NULL, ptr_channel->nicks);
}

/*
 * Test functions:
 *   irc_protocol_cb_kill
 */

TEST(IrcProtocolWithServer, kill)
{
    struct t_irc_channel *ptr_channel;

    SRV_INIT_JOIN2;

    ptr_channel = ptr_server->channels;

    CHECK(ptr_channel);
    CHECK(ptr_channel->nicks);
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    CHECK(ptr_channel->nicks->next_nick);
    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);

    /* Not enough parameters */
    RECV(":alice!user@host KILL");
    CHECK_ERROR_PARAMS("kill", 0, 1);

    /* Missing nick */
    RECV("KILL alice");
    CHECK_ERROR_NICK("kill");

    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);

    /* Kill without a reason */
    RECV(":bob!user@host KILL alice");
    CHECK_CHAN("<--", "You were killed by bob",
               "irc_kill,nick_bob,host_user@host,log3");
    POINTERS_EQUAL(NULL, ptr_channel->nicks);

    RECV(":alice!user@host JOIN #test");
    CHECK_CHAN("-->", "alice (user@host) has joined #test",
               "irc_join,nick_alice,host_user@host,log4");
    RECV(":bob!user@host JOIN #test");
    CHECK_CHAN("-->", "bob (user@host) has joined #test",
               "irc_join,irc_smart_filter,nick_bob,host_user@host,log4");

    /* Kill with a reason */
    RECV(":bob!user@host KILL alice :\002killed by admin ");
    CHECK_CHAN("<--", "You were killed by bob (killed by admin )",
               "irc_kill,nick_bob,host_user@host,log3");
    POINTERS_EQUAL(NULL, ptr_channel->nicks);
}

/*
 * Test functions:
 *   irc_protocol_cb_mode
 */

TEST(IrcProtocolWithServer, mode)
{
    struct t_irc_channel *ptr_channel;
    struct t_irc_nick *ptr_nick;
    char *prompt;

    SRV_INIT_JOIN;

    ptr_channel = ptr_server->channels;
    CHECK(ptr_channel);
    STRCMP_EQUAL(NULL, ptr_channel->modes);
    ptr_nick = ptr_channel->nicks;
    CHECK(ptr_nick);
    STRCMP_EQUAL("alice", ptr_nick->name);
    STRCMP_EQUAL("  ", ptr_nick->prefixes);
    STRCMP_EQUAL(" ", ptr_nick->prefix);

    /* Not enough parameters */
    RECV(":admin MODE");
    CHECK_ERROR_PARAMS("mode", 0, 2);
    RECV(":admin MODE #test");
    CHECK_ERROR_PARAMS("mode", 1, 2);

    /* Missing nick */
    RECV("MODE #test +nt");
    CHECK_ERROR_NICK("mode");

    STRCMP_EQUAL(NULL, ptr_channel->modes);

    /* Channel mode */
    RECV(":admin!user@host MODE #test +nt ");
    CHECK_CHAN("--", "Mode #test [+nt] by admin",
               "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("+tn", ptr_channel->modes);

    /* Channel mode removed */
    RECV(":admin!user@host MODE #test -n");
    CHECK_CHAN("--", "Mode #test [-n] by admin",
               "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("+t", ptr_channel->modes);

    /* Channel mode removed */
    RECV(":admin!user@host MODE #test -t");
    CHECK_CHAN("--", "Mode #test [-t] by admin",
               "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_channel->modes);

    /* Bans added on channel */
    RECV(":admin!user@host MODE #test +bb "
         "bob!user_\00304red@host_\00304red "
         "carol!user_\00304red@host_\00304red");
    CHECK_CHAN("--", "Mode #test [+bb bob!user_red@host_red "
               "carol!user_red@host_red] by admin",
               "irc_mode,nick_admin,host_user@host,log3");

    /* Bans removed from channel */
    RECV(":admin!user@host MODE #test -bb "
         "bob!user_\00304red@host_\00304red "
         "carol!user_\00304red@host_\00304red");
    CHECK_CHAN("--", "Mode #test [-bb bob!user_red@host_red "
               "carol!user_red@host_red] by admin",
               "irc_mode,nick_admin,host_user@host,log3");

    /* Nick mode '@' on channel #test */
    RECV(":admin!user@host MODE #test +o alice ");
    CHECK_CHAN("--", "Mode #test [+o alice] by admin",
               "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("@ ", ptr_nick->prefixes);
    STRCMP_EQUAL("@", ptr_nick->prefix);

    /* Another nick mode '+' on channel #test */
    RECV(":admin!user@host MODE #test +v alice");
    CHECK_CHAN("--", "Mode #test [+v alice] by admin",
               "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("@+", ptr_nick->prefixes);
    STRCMP_EQUAL("@", ptr_nick->prefix);
    STRCMP_EQUAL("@+", ptr_nick->all_prefixes);

    /* Input prompt: only the highest prefix without capability "multi-prefix" */
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);

    /* Input prompt: all prefixes with capability "multi-prefix" */
    hashtable_set (ptr_server->cap_list, "multi-prefix", NULL);
    irc_channel_set_buffer_input_prompt (ptr_server, ptr_channel);
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@+alice", prompt);
    free (prompt);

    /* Input prompt: only the highest prefix if option is disabled */
    config_file_option_set (irc_config_look_multi_prefix_in_prompt, "off", 1);
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);
    config_file_option_unset (irc_config_look_multi_prefix_in_prompt);
    hashtable_remove (ptr_server->cap_list, "multi-prefix");
    irc_channel_set_buffer_input_prompt (ptr_server, ptr_channel);

    /* Nick mode '@' removed on channel #test */
    RECV(":admin!user@host MODE #test -o alice");
    CHECK_CHAN("--", "Mode #test [-o alice] by admin",
               "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL(" +", ptr_nick->prefixes);
    STRCMP_EQUAL("+", ptr_nick->prefix);

    /* Nick mode '+' removed on channel #test */
    RECV(":admin!user@host MODE #test -v alice");
    CHECK_CHAN("--", "Mode #test [-v alice] by admin",
               "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("  ", ptr_nick->prefixes);
    STRCMP_EQUAL(" ", ptr_nick->prefix);

    /* Nick mode 'i' */
    STRCMP_EQUAL(NULL, ptr_server->nick_modes);
    RECV(":admin!user@host MODE alice +i");
    CHECK_SRV("--", "User mode [+i] by admin",
              "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("i", ptr_server->nick_modes);

    /* Nick mode 'R' */
    RECV(":admin!user@host MODE alice +R");
    CHECK_SRV("--", "User mode [+R] by admin",
              "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("iR", ptr_server->nick_modes);

    /* Remove nick mode 'i' */
    RECV(":admin!user@host MODE alice -i");
    CHECK_SRV("--", "User mode [-i] by admin",
              "irc_mode,nick_admin,host_user@host,log3");
    STRCMP_EQUAL("R", ptr_server->nick_modes);
}

/*
 * Test functions:
 *   irc_protocol_cb_nick
 */

TEST(IrcProtocolWithServer, nick)
{
    struct t_irc_channel *ptr_channel;
    struct t_irc_nick *ptr_nick1, *ptr_nick2;
    char *prompt;

    SRV_INIT_JOIN2;

    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    CHECK_PV("bob", "bob", "hi Alice!",
             "irc_privmsg,notify_private,prefix_nick_248,nick_bob,"
             "host_user@host,log1");

    ptr_channel = ptr_server->channels;
    CHECK(ptr_channel);
    ptr_nick1 = ptr_channel->nicks;
    CHECK(ptr_nick1);
    ptr_nick2 = ptr_nick1->next_nick;
    CHECK(ptr_nick2);
    STRCMP_EQUAL("alice", ptr_nick1->name);
    STRCMP_EQUAL("bob", ptr_nick2->name);

    /* Not enough parameters */
    RECV(":alice!user@host NICK");
    CHECK_ERROR_PARAMS("nick", 0, 1);
    STRCMP_EQUAL("alice", ptr_nick1->name);
    STRCMP_EQUAL("bob", ptr_nick2->name);

    /* Missing nick */
    RECV("NICK alice_away");
    CHECK_ERROR_NICK("nick");

    /* New nick for alice (op on channel) */
    RECV(":admin!user@host MODE #test +o alice");
    RECV(":alice!user@host NICK alice_away ");
    CHECK_SRV("--", "You are now known as alice_away",
              "irc_nick,irc_nick1_alice,irc_nick2_alice_away,"
              "nick_alice,host_user@host,log2");
    CHECK_CHAN("--", "You are now known as alice_away",
               "irc_nick,irc_nick1_alice,irc_nick2_alice_away,"
               "nick_alice,host_user@host,log2");
    STRCMP_EQUAL("alice_away", ptr_nick1->name);
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice_away", prompt);
    free (prompt);

    /* New nick for alice_away (with ":") */
    RECV(":alice_away!user@host NICK :alice2");
    CHECK_SRV("--", "You are now known as alice2",
              "irc_nick,irc_nick1_alice_away,irc_nick2_alice2,"
              "nick_alice_away,host_user@host,log2");
    CHECK_CHAN("--", "You are now known as alice2",
               "irc_nick,irc_nick1_alice_away,irc_nick2_alice2,"
               "nick_alice_away,host_user@host,log2");
    STRCMP_EQUAL("alice2", ptr_nick1->name);

    /* New nick for bob */
    RECV(":bob!user@host NICK bob_away");
    CHECK_CHAN("--", "bob is now known as bob_away",
               "irc_nick,irc_smart_filter,irc_nick1_bob,irc_nick2_bob_away,"
               "nick_bob,host_user@host,log2");
    CHECK_PV("bob_away", "--", "bob is now known as bob_away",
             "irc_nick,irc_nick1_bob,irc_nick2_bob_away,nick_bob,host_user@host,"
             "log2");
    STRCMP_EQUAL("bob_away", ptr_nick2->name);

    /* New nick for bob_away (with ":") */
    RECV(":bob_away!user@host NICK :bob2");
    CHECK_CHAN("--", "bob_away is now known as bob2",
               "irc_nick,irc_smart_filter,irc_nick1_bob_away,"
               "irc_nick2_bob2,nick_bob_away,host_user@host,log2");
    CHECK_PV("bob2", "--", "bob_away is now known as bob2",
             "irc_nick,irc_nick1_bob_away,irc_nick2_bob2,"
             "nick_bob_away,host_user@host,log2");
    STRCMP_EQUAL("bob2", ptr_nick2->name);

    STRCMP_EQUAL("bob2", ptr_server->last_channel->name);
}

/*
 * Test functions:
 *   irc_protocol_cb_note
 */

TEST(IrcProtocolWithServer, note)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server NOTE");
    CHECK_ERROR_PARAMS("note", 0, 2);
    RECV(":server NOTE *");
    CHECK_ERROR_PARAMS("note", 1, 2);
    RECV(":server NOTE COMMAND");
    CHECK_ERROR_PARAMS("note", 1, 2);

    RECV(":server NOTE * TEST");
    CHECK_SRV("--", "Note: [] TEST", "irc_note,nick_server,log3");
    RECV(":server NOTE * TEST : \002the message ");
    CHECK_SRV("--", "Note: [TEST]  the message ", "irc_note,nick_server,log3");
    RECV(":server NOTE * TEST TEST2");
    CHECK_SRV("--", "Note: [TEST] TEST2", "irc_note,nick_server,log3");
    RECV(":server NOTE * TEST TEST2 :the message");
    CHECK_SRV("--", "Note: [TEST TEST2] the message", "irc_note,nick_server,log3");

    RECV(":server NOTE COMMAND TEST");
    CHECK_SRV("--", "Note: COMMAND [] TEST", "irc_note,nick_server,log3");
    RECV(":server NOTE COMMAND TEST :the message");
    CHECK_SRV("--", "Note: COMMAND [TEST] the message", "irc_note,nick_server,log3");
    RECV(":server NOTE COMMAND TEST TEST2");
    CHECK_SRV("--", "Note: COMMAND [TEST] TEST2", "irc_note,nick_server,log3");
    RECV(":server NOTE COMMAND TEST TEST2 :the message");
    CHECK_SRV("--", "Note: COMMAND [TEST TEST2] the message",
              "irc_note,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_notice
 */

TEST(IrcProtocolWithServer, notice)
{
    struct t_gui_buffer *ptr_buffer;
    char str_long[2048];
    int echo_message;

    SRV_INIT_JOIN;

    /* Test without and with capability "echo-message" */
    for (echo_message = 0; echo_message < 2; echo_message++)
    {
        if (echo_message == 1)
        {
            /* Assume "echo-message" capability is enabled in server. */
            hashtable_set (ptr_server->cap_list, "echo-message", NULL);
        }

        /* Not enough parameters */
        RECV("NOTICE");
        CHECK_ERROR_PARAMS("notice", 0, 2);
        RECV("NOTICE AUTH");
        CHECK_ERROR_PARAMS("notice", 1, 2);
        RECV(":bob!user@host NOTICE");
        CHECK_ERROR_PARAMS("notice", 0, 2);
        RECV(":bob!user@host NOTICE #test");
        CHECK_ERROR_PARSE("notice", ":bob!user@host NOTICE #test");
        RECV(":bob!user@host NOTICE alice");
        CHECK_ERROR_PARSE("notice", ":bob!user@host NOTICE alice");

        /* Notice from server */
        RECV("NOTICE AUTH :\002*** Looking up your hostname... ");
        CHECK_SRV("--", "*** Looking up your hostname... ", "irc_notice,log1");
        RECV(":server.address NOTICE AUTH :*** Looking up your hostname... ");
        CHECK_SRV("--", "server.address: *** Looking up your hostname... ",
                  "irc_notice,nick_server.address,log1");
        RECV(":server.address NOTICE * :*** Looking up your hostname... ");
        CHECK_SRV("--", "server.address: *** Looking up your hostname... ",
                  "irc_notice,nick_server.address,log1");

        /* Notice to channel without prefix */
        RECV("NOTICE #test :a notice ");
        CHECK_CHAN("-?-", "a notice ", "irc_notice,notify_message,log1");

        /* Notice to channel/user */
        RECV(":server.address NOTICE #test :\002a notice ");
        CHECK_CHAN("--", "server.address: a notice ",
                   "irc_notice,notify_message,nick_server.address,log1");
        RECV(":server.address NOTICE alice :a notice ");
        CHECK_SRV("--", "server.address: a notice ",
                  "irc_notice,nick_server.address,log1");
        RECV(":bob!user@host NOTICE #test :a notice ");
        CHECK_CHAN("-bob-", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :a notice ");
        CHECK_SRV("-bob-", "(user@host) a notice ",
                  "irc_notice,notify_private,nick_bob,host_user@host,log1");
        RECV(":bob NOTICE alice :a notice ");
        CHECK_SRV("-bob-", "a notice ",
                  "irc_notice,notify_private,nick_bob,log1");

        /* Notice to channel/user with color in address */
        RECV(":bob!user_\00304red@host_\00304red NOTICE #test :a notice ");
        CHECK_CHAN("-bob-", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user_\00304red@host_\00304red,log1");
        RECV(":bob!user_\00304red@host_\00304red NOTICE alice :a notice ");
        CHECK_SRV("-bob-", "(user_red@host_red) a notice ",
                  "irc_notice,notify_private,nick_bob,host_user_\00304red@host_\00304red,log1");

        /* Notice to channel/user with option irc.look.display_host_notice set to off */
        config_file_option_set (irc_config_look_display_host_notice, "off", 1);
        RECV(":server.address NOTICE #test :\002a notice ");
        CHECK_CHAN("--", "server.address: a notice ",
                   "irc_notice,notify_message,nick_server.address,log1");
        RECV(":server.address NOTICE alice :a notice ");
        CHECK_SRV("--", "server.address: a notice ",
                  "irc_notice,nick_server.address,log1");
        RECV(":bob!user@host NOTICE #test :a notice ");
        CHECK_CHAN("-bob-", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :a notice ");
        CHECK_SRV("-bob-", "a notice ",
                  "irc_notice,notify_private,nick_bob,host_user@host,log1");
        config_file_option_reset (irc_config_look_display_host_notice, 1);

        /*
         * Notice to channel: no highlight on sender nick and target
         * (issue #845)
         */
        ptr_buffer = ptr_server->channels->buffer;
        gui_buffer_set (ptr_buffer, "highlight_words", "bob,test");
        RECV(":bob!user@host NOTICE #test :a notice ");
        CHECK_CHAN("-bob-", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        LONGS_EQUAL(0, ptr_buffer->own_lines->last_line->data->highlight);
        RECV(":bob!user@host NOTICE @#test :a notice ");
        CHECK_CHAN("-bob:@#test-", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        LONGS_EQUAL(0, ptr_buffer->own_lines->last_line->data->highlight);
        RECV(":bob!user@host NOTICE #test :a notice for bob ");
        CHECK_CHAN("-bob-", "a notice for bob ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        LONGS_EQUAL(1, ptr_buffer->own_lines->last_line->data->highlight);
        gui_buffer_set (ptr_buffer, "highlight_words", "");

        /*
         * Notice to user: no highlight on sender host displayed at
         * beginning of message
         */
        gui_buffer_set (ptr_server->buffer, "highlight_words", "host");
        RECV(":bob!user@host NOTICE alice :a notice ");
        CHECK_SRV("-bob-", "(user@host) a notice ",
                  "irc_notice,notify_private,nick_bob,host_user@host,log1");
        LONGS_EQUAL(0, ptr_server->buffer->own_lines->last_line->data->highlight);
        RECV(":bob!user@host NOTICE alice :a notice for host ");
        CHECK_SRV("-bob-", "(user@host) a notice for host ",
                  "irc_notice,notify_private,nick_bob,host_user@host,log1");
        LONGS_EQUAL(1, ptr_server->buffer->own_lines->last_line->data->highlight);
        gui_buffer_set (ptr_server->buffer, "highlight_words", "");

        /*
         * Notice to channel/user with options irc.look.notice_nick_prefix
         * and irc.look.notice_nick_suffix
         */
        config_file_option_set (irc_config_look_notice_nick_prefix, "<", 1);
        config_file_option_set (irc_config_look_notice_nick_suffix, ">", 1);
        config_file_option_set (irc_config_look_notice_target_separator,
                                " -> ", 1);
        RECV(":bob!user@host NOTICE #test :a notice ");
        CHECK_CHAN("<bob>", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE @#test :a notice ");
        CHECK_CHAN("<bob -> @#test>", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :a notice ");
        CHECK_SRV("<bob>", "(user@host) a notice ",
                  "irc_notice,notify_private,nick_bob,host_user@host,log1");
        config_file_option_set (irc_config_look_notice_nick_prefix, "", 1);
        config_file_option_set (irc_config_look_notice_nick_suffix, "", 1);
        RECV(":bob!user@host NOTICE #test :a notice ");
        CHECK_CHAN("bob", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE @#test :a notice ");
        CHECK_CHAN("bob -> @#test", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");

        /* Very long prefix: message is still displayed */
        memset (str_long, 'x', sizeof (str_long) - 1);
        str_long[sizeof (str_long) - 1] = '\0';
        config_file_option_set (irc_config_look_notice_nick_prefix,
                                str_long, 1);
        RECV(":bob!user@host NOTICE #test :a notice ");
        ptr_buffer = ptr_server->channels->buffer;
        STRCMP_EQUAL("a notice ",
                     ptr_buffer->own_lines->last_line->data->message);

        config_file_option_reset (irc_config_look_notice_nick_prefix, 1);
        config_file_option_reset (irc_config_look_notice_nick_suffix, 1);
        config_file_option_reset (irc_config_look_notice_target_separator, 1);

        /*
         * Notice to channel/user from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV(":alice!user@host NOTICE #test :\002a notice ");
        CHECK_CHAN("-alice-", "a notice ",
                   "irc_notice,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");

        /* Notice to ops of channel */
        RECV(":server.address NOTICE @#test :\002a notice ");
        CHECK_CHAN("--", "server.address -> @#test: a notice ",
                   "irc_notice,notify_message,nick_server.address,log1");
        RECV(":bob!user@host NOTICE @#test :a notice ");
        CHECK_CHAN("-bob:@#test-", "a notice ",
                   "irc_notice,notify_message,nick_bob,host_user@host,log1");

        /*
         * Notice to ops of channel from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV(":alice!user@host NOTICE @#test :\002a notice ");
        CHECK_CHAN("-alice:@#test-", "a notice ",
                   "irc_notice,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");

        /*
         * Notice from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV(":alice!user@host NOTICE alice :\002a notice ");
        CHECK_SRV("-alice:alice-", "a notice ",
                  "irc_notice,notify_private,nick_alice,host_user@host,log1");

        /* Notice with channel name at beginning */
        RECV(":server.address NOTICE alice :[#test] \002a notice ");
        CHECK_CHAN("--", "server.address -> alice: a notice ",
                   "irc_notice,nick_server.address,log1");
        RECV(":server.address NOTICE alice :(#test) a notice ");
        CHECK_CHAN("--", "server.address -> alice: a notice ",
                   "irc_notice,nick_server.address,log1");
        RECV(":server.address NOTICE alice :{#test} a notice ");
        CHECK_CHAN("--", "server.address -> alice: a notice ",
                   "irc_notice,nick_server.address,log1");
        RECV(":server.address NOTICE alice :<#test> a notice ");
        CHECK_CHAN("--", "server.address -> alice: a notice ",
                   "irc_notice,nick_server.address,log1");
        RECV(":bob!user@host NOTICE alice :[#test] a notice ");
        CHECK_CHAN("-bob:alice-", "a notice ",
                   "irc_notice,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :(#test) a notice ");
        CHECK_CHAN("-bob:alice-", "a notice ",
                   "irc_notice,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :{#test} a notice ");
        CHECK_CHAN("-bob:alice-", "a notice ",
                   "irc_notice,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :<#test> a notice ");
        CHECK_CHAN("-bob:alice-", "a notice ",
                   "irc_notice,nick_bob,host_user@host,log1");

        /*
         * Notice to another nick with channel name at beginning
         * (case of a notice sent if echo-message capability is enabled).
         */
        RECV(":alice!user@host NOTICE bob :[#test] \002a notice ");
        CHECK_SRV("-alice:bob-", "[#test] a notice ",
                   "irc_notice,notify_private,nick_alice,host_user@host,log1");

        /* Broken CTCP to channel */
        RECV(":bob!user@host NOTICE #test :\001");
        CHECK_SRV("--", "CTCP reply from bob: ",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001TEST");
        CHECK_SRV("--", "CTCP reply from bob: TEST",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001ACTION");
        CHECK_SRV("--", "CTCP reply from bob: ACTION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001ACTION is testing");
        CHECK_SRV("--", "CTCP reply from bob: ACTION is testing",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001VERSION");
        CHECK_SRV("--", "CTCP reply from bob: VERSION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001DCC");
        CHECK_SRV("--", "CTCP reply from bob: DCC",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001DCC SEND");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001DCC SEND file.txt");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND file.txt",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001DCC SEND file.txt 1 2 3");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND file.txt 1 2 3",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");

        /* Broken CTCP to user */
        RECV(":bob!user@host NOTICE alice :\001");
        CHECK_SRV("--", "CTCP reply from bob: ",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001TEST");
        CHECK_SRV("--", "CTCP reply from bob: TEST",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001ACTION");
        CHECK_SRV("--", "CTCP reply from bob: ACTION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001ACTION is testing");
        CHECK_SRV("--", "CTCP reply from bob: ACTION is testing",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001VERSION");
        CHECK_SRV("--", "CTCP reply from bob: VERSION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001DCC");
        CHECK_SRV("--", "CTCP reply from bob: DCC",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001DCC SEND");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001DCC SEND file.txt");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND file.txt",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001DCC SEND file.txt 1 2 3");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND file.txt 1 2 3",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");

        /* Valid CTCP to channel */
        RECV(":bob!user@host NOTICE #test :\001TEST\001");
        CHECK_SRV("--", "CTCP reply from bob: TEST",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001ACTION\001");
        CHECK_SRV("--", "CTCP reply from bob: ACTION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001ACTION is testing\001");
        CHECK_SRV("--", "CTCP reply from bob: ACTION is testing",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001VERSION\001");
        CHECK_SRV("--", "CTCP reply from bob: VERSION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE #test :\001DCC SEND file.txt 1 2 3\001");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND file.txt 1 2 3",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");

        /* Valid CTCP to user */
        RECV(":bob!user@host NOTICE alice :\001TEST\001");
        CHECK_SRV("--", "CTCP reply from bob: TEST",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001ACTION\001");
        CHECK_SRV("--", "CTCP reply from bob: ACTION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001ACTION is testing\001");
        CHECK_SRV("--", "CTCP reply from bob: ACTION is testing",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001VERSION\001");
        CHECK_SRV("--", "CTCP reply from bob: VERSION",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host NOTICE alice :\001DCC SEND file.txt 1 2 3\001");
        CHECK_SRV("--", "CTCP reply from bob: DCC SEND file.txt 1 2 3",
                  "irc_notice,irc_ctcp,nick_bob,host_user@host,log1");

        if (echo_message == 1)
            hashtable_remove (ptr_server->cap_list, "echo-message");
    }
}

/*
 * Test functions:
 *   irc_protocol_channel_context
 *   irc_protocol_cb_notice (with client tag "+channel-context")
 */

TEST(IrcProtocolWithServer, notice_channel_context)
{
    struct t_config_option *ptr_option;
    struct t_irc_ignore *ptr_ignore;

    SRV_INIT_JOIN2;

    /* Tag on a notice to channel: ignored */
    RECV("@+channel-context=#other :bob!user@host NOTICE #test :a notice ");
    CHECK_CHAN("-bob-", "a notice ",
               "irc_notice,irc_tag_+channel-context=#other,notify_message,"
               "nick_bob,host_user@host,log1");

    /* Invalid channel name: notice displayed on server buffer */
    RECV("@+channel-context=test :bob!user@host NOTICE alice :a notice ");
    CHECK_SRV("-bob-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=test,notify_private,"
              "nick_bob,host_user@host,log1");

    /* Channel not joined: notice displayed on server buffer */
    RECV("@+channel-context=#zzz :bob!user@host NOTICE alice :a notice ");
    CHECK_SRV("-bob-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=#zzz,notify_private,"
              "nick_bob,host_user@host,log1");

    /* Empty channel name: notice displayed on server buffer */
    RECV("@+channel-context= :bob!user@host NOTICE alice :a notice ");
    CHECK_SRV("-bob-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=,notify_private,"
              "nick_bob,host_user@host,log1");

    /* Notice not sent to my nick: notice displayed on server buffer */
    RECV("@+channel-context=#test :bob!user@host NOTICE $*.net :a notice ");
    CHECK_SRV("-bob-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=#test,notify_private,"
              "nick_bob,host_user@host,log1");

    /* Notice from a server: notice displayed on server buffer */
    RECV("@+channel-context=#test :server.address NOTICE alice :a notice ");
    CHECK_SRV("--", "server.address: a notice ",
              "irc_notice,irc_tag_+channel-context=#test,"
              "nick_server.address,log1");

    /* Notice without sender: notice displayed on server buffer */
    RECV("@+channel-context=#test NOTICE alice :a notice ");
    CHECK_SRV("--", "a notice ",
              "irc_notice,irc_tag_+channel-context=#test,log1");

    /* Sender ignored on channel: notice displayed on server buffer */
    ptr_ignore = irc_ignore_new ("^bob$", IRC_FAKE_SERVER, "#test");
    CHECK(ptr_ignore);
    RECV("@+channel-context=#test :bob!user@host NOTICE alice :a notice ");
    CHECK_SRV("-bob-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=#test,notify_private,"
              "nick_bob,host_user@host,log1");
    irc_ignore_free (ptr_ignore);

    /* Sender not on channel: notice displayed on server buffer */
    RECV("@+channel-context=#test :carol!user@host NOTICE alice :a notice ");
    CHECK_SRV("-carol-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=#test,notify_private,"
              "nick_carol,host_user@host,log1");

    /* Sender on channel: notice displayed on channel */
    RECV("@+channel-context=#test :bob!user@host NOTICE alice :a notice ");
    CHECK_CHAN("-bob:alice-", "a notice ",
               "irc_notice,irc_tag_+channel-context=#test,"
               "irc_channel_context,notify_private,"
               "nick_bob,host_user@host,log1");
    RECV("@+channel-context=#TEST :bob!user@host NOTICE alice :a notice ");
    CHECK_CHAN("-bob:alice-", "a notice ",
               "irc_notice,irc_tag_+channel-context=#TEST,"
               "irc_channel_context,notify_private,"
               "nick_bob,host_user@host,log1");

    /* Sender on channel, nick in irc.look.notice_nicks_disable_notify */
    config_file_search_with_string ("irc.look.notice_nicks_disable_notify",
                                    NULL, NULL, &ptr_option, NULL);
    config_file_option_set (ptr_option, "bob", 1);
    RECV("@+channel-context=#test :bob!user@host NOTICE alice :a notice ");
    CHECK_CHAN("-bob:alice-", "a notice ",
               "irc_notice,irc_tag_+channel-context=#test,"
               "irc_channel_context,nick_bob,"
               "host_user@host,log1");
    config_file_option_reset (ptr_option, 1);

    /*
     * Notice from self nick
     * (case of bouncer or if echo-message capability is enabled).
     */
    RECV("@+channel-context=#test :alice!user@host NOTICE bob :a notice ");
    CHECK_CHAN("-alice:bob-", "a notice ",
               "irc_notice,irc_tag_+channel-context=#test,"
               "irc_channel_context,self_msg,"
               "notify_none,no_highlight,nick_alice,host_user@host,log1");

    /* CTCP reply: not displayed on channel */
    RECV("@+channel-context=#test :bob!user@host NOTICE alice "
         ":\001VERSION 1.0\001");
    CHECK_SRV("--", "CTCP reply from bob: VERSION 1.0",
              "irc_notice,irc_tag_+channel-context=#test,irc_ctcp,nick_bob,"
              "host_user@host,log1");

    /* Kicked from channel: notices displayed on server buffer */
    RECV(":bob!user@host KICK #test alice :bye");
    RECV("@+channel-context=#test :bob!user@host NOTICE alice :a notice ");
    CHECK_SRV("-bob-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=#test,notify_private,"
              "nick_bob,host_user@host,log1");
    RECV("@+channel-context=#test :alice!user@host NOTICE bob :a notice ");
    CHECK_SRV("-alice:bob-", "a notice ",
              "irc_notice,irc_tag_+channel-context=#test,notify_private,"
              "nick_alice,host_user@host,log1");

    /* Join channel again */
    RECV(":alice!user@host JOIN #test");
    RECV(":bob!user@host JOIN #test");

    /* Channel parted: notice displayed on server buffer */
    RECV(":alice!user@host PART #test");
    RECV("@+channel-context=#test :bob!user@host NOTICE alice :a notice ");
    CHECK_SRV("-bob-", "(user@host) a notice ",
              "irc_notice,irc_tag_+channel-context=#test,notify_private,"
              "nick_bob,host_user@host,log1");
}

/*
 * Test functions:
 *   irc_protocol_cb_part
 */

TEST(IrcProtocolWithServer, part)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":alice!user@host PART");
    CHECK_ERROR_PARAMS("part", 0, 1);

    /* Missing nick */
    RECV("PART #test");
    CHECK_ERROR_NICK("part");

    STRCMP_EQUAL("#test", ptr_server->channels->name);
    CHECK(ptr_server->channels->nicks);
    LONGS_EQUAL(0, ptr_server->channels->part);

    /* Channel not found */
    RECV(":alice!user@host PART #xyz");
    CHECK_NO_MSG;
    STRCMP_EQUAL("#test", ptr_server->channels->name);
    CHECK(ptr_server->channels->nicks);
    LONGS_EQUAL(0, ptr_server->channels->part);

    /* Without part message */
    RECV(":alice!user@host PART #test");
    CHECK_CHAN("<--", "alice (user@host) has left #test",
               "irc_part,nick_alice,host_user@host,log4");
    STRCMP_EQUAL("#test", ptr_server->channels->name);
    POINTERS_EQUAL(NULL, ptr_server->channels->nicks);
    LONGS_EQUAL(1, ptr_server->channels->part);

    /* Without part message (but empty trailing parameter) */
    RECV(":alice!user@host JOIN #test");
    RECV(":alice!user@host PART #test :");
    CHECK_CHAN("<--", "alice (user@host) has left #test",
               "irc_part,nick_alice,host_user@host,log4");
    STRCMP_EQUAL("#test", ptr_server->channels->name);
    POINTERS_EQUAL(NULL, ptr_server->channels->nicks);
    LONGS_EQUAL(1, ptr_server->channels->part);

    /* With part message */
    RECV(":alice!user@host JOIN #test");
    RECV(":alice!user@host PART #test :\002part message ");
    CHECK_CHAN("<--", "alice (user@host) has left #test (part message )",
               "irc_part,nick_alice,host_user@host,log4");
    STRCMP_EQUAL("#test", ptr_server->channels->name);
    POINTERS_EQUAL(NULL, ptr_server->channels->nicks);
    LONGS_EQUAL(1, ptr_server->channels->part);

    RECV(":alice!user@host JOIN #test");
    CHECK_CHAN("-->", "alice (user@host) has joined #test",
               "irc_join,nick_alice,host_user@host,log4");
    RECV(":bob!user@host JOIN #test");
    CHECK_CHAN("-->", "bob (user@host) has joined #test",
               "irc_join,irc_smart_filter,nick_bob,host_user@host,log4");

    /* Part from another user */
    RECV(":bob!user@host PART #test :part message ");
    CHECK_CHAN("<--", "bob (user@host) has left #test (part message )",
               "irc_part,irc_smart_filter,nick_bob,host_user@host,log4");
    STRCMP_EQUAL("#test", ptr_server->channels->name);
    CHECK(ptr_server->channels->nicks == ptr_server->channels->last_nick);
    LONGS_EQUAL(0, ptr_server->channels->part);

    /* Part from another user who has sent a notice to the channel */
    RECV(":bob!user@host JOIN #test");
    CHECK_CHAN("-->", "bob (user@host) has joined #test",
               "irc_join,irc_smart_filter,nick_bob,host_user@host,log4");
    RECV(":bob!user@host NOTICE #test :a notice ");
    CHECK_CHAN("-bob-", "a notice ",
               "irc_notice,notify_message,nick_bob,host_user@host,log1");
    RECV(":bob!user@host PART #test :part message ");
    CHECK_CHAN("<--", "bob (user@host) has left #test (part message )",
               "irc_part,nick_bob,host_user@host,log4");
}

/*
 * Test functions:
 *   irc_protocol_cb_ping
 */

TEST(IrcProtocolWithServer, ping)
{
    SRV_INIT;

    /* Not enough parameters, no response */
    RECV("PING");
    CHECK_ERROR_PARAMS("ping", 0, 1);
    CHECK_SENT(NULL);

    RECV("PING :\002123456789 ");
    CHECK_NO_MSG;
    CHECK_SENT("PONG :\002123456789 ");
}

/*
 * Test functions:
 *   irc_protocol_cb_pong
 */

TEST(IrcProtocolWithServer, pong)
{
    SRV_INIT;

    RECV(":server PONG");
    CHECK_SRV("", "PONG", "irc_pong,nick_server,log3");
    RECV(":server PONG server");
    CHECK_SRV("", "PONG", "irc_pong,nick_server,log3");
    RECV(":server PONG server : \002info ");
    CHECK_SRV("", "PONG:  info ", "irc_pong,nick_server,log3");
    RECV(":server PONG server :extra info");
    CHECK_SRV("", "PONG: extra info", "irc_pong,nick_server,log3");

    /* Reply to the lag check: lag computed, nothing displayed. */
    gettimeofday (&ptr_server->lag_check_time, NULL);
    ptr_server->lag_check_time.tv_sec -= 2;
    ptr_server->lag_next_check = 0;
    RECV(":server PONG server :lag");
    CHECK_NO_MSG;
    CHECK(ptr_server->lag >= 2000);
    CHECK(ptr_server->lag < 60000);
    LONGS_EQUAL(ptr_server->lag, ptr_server->lag_displayed);
    LONGS_EQUAL(0, ptr_server->lag_check_time.tv_sec);
    LONGS_EQUAL(0, ptr_server->lag_check_time.tv_usec);
    CHECK(ptr_server->lag_next_check > 0);
}

/*
 * Test functions:
 *   irc_protocol_cb_privmsg
 */

TEST(IrcProtocolWithServer, privmsg)
{
    char *info, message[1024];
    int echo_message;

    SRV_INIT_JOIN2;

    /* Test without and with capability "echo-message". */
    for (echo_message = 0; echo_message < 2; echo_message++)
    {
        if (echo_message == 1)
        {
            /* Assume "echo-message" capability is enabled in server. */
            hashtable_set (ptr_server->cap_list, "echo-message", NULL);
        }

        /* Not enough parameters */
        RECV(":bob!user@host PRIVMSG");
        CHECK_ERROR_PARAMS("privmsg", 0, 2);
        RECV(":bob!user@host PRIVMSG #test");
        CHECK_ERROR_PARAMS("privmsg", 1, 2);
        RECV(":bob!user@host PRIVMSG alice");
        CHECK_ERROR_PARAMS("privmsg", 1, 2);

        /* Missing nick */
        RECV("PRIVMSG #test :this is the message");
        CHECK_ERROR_NICK("privmsg");

        /* Message to channel/user */
        RECV(":bob!user@host PRIVMSG #test :\002this is the message ");
        CHECK_CHAN_DATE_NOW("bob", "this is the message ",
                            "irc_privmsg,notify_message,prefix_nick_248,nick_bob,"
                            "host_user@host,log1");
        RECV(":bob!user@host PRIVMSG alice :this is the message ");
        CHECK_PV_CLOSE("bob", "bob", "this is the message ",
                       "irc_privmsg,notify_private,prefix_nick_248,nick_bob,"
                       "host_user@host,log1");

        /* Message with tags to channel/user */
        RECV("@tag1=value1;tag2=value2 :bob!user@host PRIVMSG #test "
             ":\002this is the message ");
        CHECK_CHAN_DATE_NOW("bob", "this is the message ",
                            "irc_privmsg,irc_tag_tag1=value1,irc_tag_tag2=value2,"
                            "notify_message,prefix_nick_248,nick_bob,host_user@host,log1");
        RECV("@tag1=value1;tag2=value2 :bob!user@host PRIVMSG alice "
             ":this is the message ");
        CHECK_PV_CLOSE("bob", "bob", "this is the message ",
                       "irc_privmsg,irc_tag_tag1=value1,irc_tag_tag2=value2,"
                       "notify_private,prefix_nick_248,nick_bob,host_user@host,log1");

        /* Message with tags + time as timestamp to channel/user */
        RECV("@tag1=value1;tag2=value2;time=1703500149 :bob!user@host PRIVMSG #test "
             ":\002this is the message ");
        CHECK_CHAN_DATE_VALUE(
            "bob",
            "this is the message ",
            "irc_privmsg,irc_tag_tag1=value1,irc_tag_tag2=value2,"
            "irc_tag_time=1703500149,notify_message,prefix_nick_248,nick_bob,"
            "host_user@host,log1",
            1703500149, 0);

        /* Message with tags + time as timestamp with milliseconds to channel/user */
        RECV("@tag1=value1;tag2=value2;time=1703500149.456 :bob!user@host PRIVMSG #test "
             ":\002this is the message ");
        CHECK_CHAN_DATE_VALUE(
            "bob",
            "this is the message ",
            "irc_privmsg,irc_tag_tag1=value1,irc_tag_tag2=value2,"
            "irc_tag_time=1703500149.456,notify_message,prefix_nick_248,nick_bob,"
            "host_user@host,log1",
            1703500149, 456000);

        /* Message with tags + time as timestamp with microseconds to channel/user */
        RECV("@tag1=value1;tag2=value2;time=1703500149.456789 :bob!user@host PRIVMSG #test "
             ":\002this is the message ");
        CHECK_CHAN_DATE_VALUE(
            "bob",
            "this is the message ",
            "irc_privmsg,irc_tag_tag1=value1,irc_tag_tag2=value2,"
            "irc_tag_time=1703500149.456789,notify_message,prefix_nick_248,nick_bob,"
            "host_user@host,log1",
            1703500149, 456789);

        /* Message with tags + time as ISO 8601 with microseconds to channel/user */
        RECV("@tag1=value1;tag2=value2;time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG #test :\002this is the message ");
        CHECK_CHAN_DATE_VALUE(
            "bob",
            "this is the message ",
            "irc_privmsg,irc_tag_tag1=value1,irc_tag_tag2=value2,"
            "irc_tag_time=2023-12-25T10:29:09.456789Z,notify_message,"
            "prefix_nick_248,nick_bob,"
            "host_user@host,log1",
            1703500149, 456789);

        /*
         * Message to channel/user from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV(":alice!user@host PRIVMSG #test :\002this is the message ");
        CHECK_CHAN("alice", "this is the message ",
                   "irc_privmsg,self_msg,notify_none,no_highlight,"
                   "prefix_nick_white,nick_alice,host_user@host,log1");

        /* Message to ops of channel */
        RECV(":bob!user@host PRIVMSG @#test :\002this is the message ");
        CHECK_CHAN("--", "Msg(bob) -> @#test: this is the message ",
                   "irc_privmsg,notify_message,nick_bob,host_user@host,log1");

        /*
         * Message to ops of channel from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV(":alice!user@host PRIVMSG @#test :\002this is the message ");
        CHECK_CHAN("--", "Msg(alice) -> @#test: this is the message ",
                   "irc_privmsg,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");

        /*
         * Message from self nick in private
         * (case of bouncer or if echo-message capability is enabled).
         */
        if (echo_message == 0)
        {
            /* Without echo-message */
            RECV(":alice!user@host PRIVMSG bob :\002this is the message ");
            CHECK_PV_CLOSE("bob", "alice", "this is the message ",
                           "irc_privmsg,self_msg,notify_none,no_highlight,"
                           "prefix_nick_white,nick_alice,host_user@host,log1");
        }
        else
        {
            /* With echo-message */
            RECV(":alice!user@host PRIVMSG bob :\002this is the message ");
            CHECK_PV_CLOSE("bob", "alice", "this is the message ",
                           "irc_privmsg,self_msg,notify_none,no_highlight,"
                           "prefix_nick_white,nick_alice,host_user@host,log1");
            /* With echo-message, option irc.look.open_pv_buffer_echo_msg off */
            config_file_option_set (irc_config_look_open_pv_buffer_echo_msg,
                                    "off", 1);
            RECV(":alice!user@host PRIVMSG bob :\002this is the message ");
            CHECK_SRV("--", "Msg(alice) -> bob: this is the message ",
                      "irc_privmsg,self_msg,notify_none,no_highlight,"
                      "nick_alice,host_user@host,log1");
            config_file_option_reset (irc_config_look_open_pv_buffer_echo_msg, 1);
        }

        /*
         * Message from self nick in private, with password hidden (nickserv)
         * (case of bouncer or if echo-message capability is enabled).
         */
        if (echo_message == 0)
        {
            /* Without echo-message */
            RECV(":alice!user@host PRIVMSG nickserv :identify secret");
            CHECK_PV_CLOSE("nickserv", "alice", "identify ******",
                           "irc_privmsg,self_msg,notify_none,no_highlight,"
                           "prefix_nick_white,nick_alice,host_user@host,log1");
        }
        else
        {
            /* With echo-message */
            RECV(":alice!user@host PRIVMSG nickserv :identify secret");
            CHECK_PV_CLOSE("nickserv", "alice", "identify ******",
                           "irc_privmsg,self_msg,notify_none,no_highlight,"
                           "prefix_nick_white,nick_alice,host_user@host,log1");
            /* With echo-message, option irc.look.open_pv_buffer_echo_msg off */
            config_file_option_set (irc_config_look_open_pv_buffer_echo_msg,
                                    "off", 1);
            RECV(":alice!user@host PRIVMSG nickserv :identify secret");
            CHECK_SRV("--", "Msg(alice) -> nickserv: identify ******",
                      "irc_privmsg,self_msg,notify_none,no_highlight,"
                      "nick_alice,host_user@host,log1");
            config_file_option_reset (irc_config_look_open_pv_buffer_echo_msg, 1);
        }

        /* Broken CTCP to channel */
        RECV(":bob!user@host PRIVMSG #test :\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Unknown CTCP requested by bob: ",
                   "irc_privmsg,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host PRIVMSG #test :\001TEST");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Unknown CTCP requested by bob: TEST",
                   "irc_privmsg,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host PRIVMSG #test :\001ACTION");
        CHECK_SENT(NULL);
        CHECK_CHAN(" *", "bob",
                   "irc_privmsg,irc_action,notify_message,nick_bob,"
                   "host_user@host,log1");
        RECV(":bob!user@host PRIVMSG #test :\001ACTION \002is testing");
        CHECK_SENT(NULL);
        CHECK_CHAN(" *", "bob is testing",
                   "irc_privmsg,irc_action,notify_message,nick_bob,"
                   "host_user@host,log1");
        info = irc_ctcp_eval_reply (ptr_server,
                                    irc_ctcp_get_reply (ptr_server, "VERSION"),
                                    "bob", NULL);
        RECV(":bob!user@host PRIVMSG #test :\001VERSION");
        snprintf (message, sizeof (message),
                  "NOTICE bob :\001VERSION %s\001", info);
        CHECK_SENT(message);
        CHECK_CHAN("--", "CTCP requested by bob: VERSION",
                   "irc_privmsg,irc_ctcp,nick_bob,host_user@host,log1");
        snprintf (message, sizeof (message),
                  "CTCP reply to bob: VERSION %s", info);
        if (echo_message == 0)
        {
            /* Reply is displayed only if echo-message is NOT enabled. */
            CHECK_SRV("--", message,
                      "irc_privmsg,irc_ctcp,irc_ctcp_reply,self_msg,notify_none,"
                      "no_highlight,nick_alice,log1");
        }
        snprintf (message, sizeof (message),
                  "NOTICE bob :\001VERSION %s\001", info);
        CHECK_SENT(message);
        free (info);
        RECV(":bob!user@host PRIVMSG #test :\001DCC");
        CHECK_SENT(NULL);
        CHECK_NO_MSG;
        RECV(":bob!user@host PRIVMSG #test :\001DCC SEND");
        CHECK_SENT(NULL);
        CHECK_NO_MSG;
        RECV(":bob!user@host PRIVMSG #test :\001DCC SEND file.txt");
        CHECK_SENT(NULL);
        CHECK_SRV("=!=", "irc: cannot parse \"privmsg\" command", "");
        RECV(":bob!user@host PRIVMSG #test :\001DCC SEND file.txt 1 2 3");
        CHECK_SENT(NULL);
        CHECK_CORE("",
                   "xfer: incoming file from bob (0.0.0.1, irc." IRC_FAKE_SERVER
                   "), name: file.txt, size: 3 (protocol: dcc)");

        /* Broken CTCP to user */
        RECV(":bob!user@host PRIVMSG alice :\001");
        CHECK_SENT(NULL);
        CHECK_SRV("--", "Unknown CTCP requested by bob: ",
                  "irc_privmsg,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host PRIVMSG alice :\001TEST");
        CHECK_SENT(NULL);
        CHECK_SRV("--", "Unknown CTCP requested by bob: TEST",
                  "irc_privmsg,irc_ctcp,nick_bob,host_user@host,log1");
        RECV(":bob!user@host PRIVMSG alice :\001ACTION");
        CHECK_SENT(NULL);
        CHECK_PV_CLOSE("bob", " *", "bob",
                       "irc_privmsg,irc_action,notify_private,nick_bob,"
                       "host_user@host,log1");
        RECV(":bob!user@host PRIVMSG alice :\001ACTION \002is testing");
        CHECK_SENT(NULL);
        CHECK_PV_CLOSE("bob", " *", "bob is testing",
                       "irc_privmsg,irc_action,notify_private,nick_bob,"
                       "host_user@host,log1");
        info = irc_ctcp_eval_reply (ptr_server,
                                    irc_ctcp_get_reply (ptr_server, "VERSION"),
                                    "bob", NULL);
        RECV(":bob!user@host PRIVMSG alice :\001VERSION");
        snprintf (message, sizeof (message),
                  "NOTICE bob :\001VERSION %s\001", info);
        CHECK_SENT(message);
        snprintf (message, sizeof (message),
                  "CTCP reply to bob: VERSION %s", info);
        if (echo_message == 0)
        {
            /* Reply is displayed only if echo-message is NOT enabled. */
            CHECK_SRV("--", message,
                      "irc_privmsg,irc_ctcp,irc_ctcp_reply,self_msg,notify_none,"
                      "no_highlight,nick_alice,log1");
        }
        free (info);
        RECV(":bob!user@host PRIVMSG alice :\001DCC");
        CHECK_SENT(NULL);
        CHECK_NO_MSG;
        RECV(":bob!user@host PRIVMSG alice :\001DCC SEND");
        CHECK_SENT(NULL);
        CHECK_NO_MSG;
        RECV(":bob!user@host PRIVMSG alice :\001DCC SEND file.txt");
        CHECK_SENT(NULL);
        CHECK_SRV("=!=", "irc: cannot parse \"privmsg\" command", "");
        RECV(":bob!user@host PRIVMSG alice :\001DCC SEND file.txt 1 2 3");
        CHECK_SENT(NULL);
        CHECK_CORE("",
                   "xfer: incoming file from bob (0.0.0.1, irc." IRC_FAKE_SERVER
                   "), name: file.txt, size: 3 (protocol: dcc)");

        /* Valid CTCP to channel */
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG #test :\001TEST\001");
        CHECK_SENT(NULL);
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG #test :\001ACTION\001");
        CHECK_SENT(NULL);
        CHECK_CHAN(" *", "bob",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,notify_message,nick_bob,host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG #test :\001ACTION is testing with \002bold\002\001");
        CHECK_SENT(NULL);
        CHECK_CHAN(" *", "bob is testing with bold",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,notify_message,nick_bob,host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG #test :\001PING 1703496549 905284\001");
        CHECK_SENT("NOTICE bob :\001PING 1703496549 905284\001");
        CHECK_CHAN("--", "CTCP requested by bob: PING 1703496549 905284",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,nick_bob,host_user@host,log1");
        if (echo_message == 0)
        {
            /* Reply is displayed only if echo-message is NOT enabled. */
            CHECK_SRV("--", "CTCP reply to bob: PING 1703496549 905284",
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,irc_ctcp_reply,self_msg,notify_none,"
                      "no_highlight,nick_alice,log1");
        }
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG #test :\001UNKNOWN\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Unknown CTCP requested by bob: UNKNOWN",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,nick_bob,host_user@host,log1");

        /* Valid CTCP to ops of channel */
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG @#test :\001ACTION\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Action -> @#test: bob",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,notify_message,nick_bob,host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG @#test :\001ACTION \002is testing\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Action -> @#test: bob is testing",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,notify_message,nick_bob,host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG @#test :\001PING 1703496549 905284\001");
        CHECK_SENT("NOTICE bob :\001PING 1703496549 905284\001");
        CHECK_CHAN("--", "CTCP requested by bob: PING 1703496549 905284",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,nick_bob,host_user@host,log1");
        if (echo_message == 0)
        {
            /* Reply is displayed only if echo-message is NOT enabled. */
            CHECK_SRV("--", "CTCP reply to bob: PING 1703496549 905284",
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,irc_ctcp_reply,self_msg,notify_none,"
                      "no_highlight,nick_alice,log1");
        }
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG @#test :\001UNKNOWN\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Unknown CTCP requested by bob: UNKNOWN",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,nick_bob,host_user@host,log1");

        /*
         * Valid CTCP to channel from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG #test :\001VERSION\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "CTCP query to #test: VERSION",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG #test :\001ACTION\001");
        CHECK_SENT(NULL);
        CHECK_CHAN(" *", "alice",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG #test :\001ACTION is testing with \002bold\002\001");
        CHECK_SENT(NULL);
        CHECK_CHAN(" *", "alice is testing with bold",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG #test :\001PING 1703496549 905284\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "CTCP query to #test: PING 1703496549 905284",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,self_msg,notify_none,no_highlight,"
                   "nick_alice,host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG #test :\001UNKNOWN\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "CTCP query to #test: UNKNOWN",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,self_msg,notify_none,no_highlight,"
                   "nick_alice,host_user@host,log1");

        /*
         * Valid CTCP to ops of channel from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG @#test :\001ACTION\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Action -> @#test: alice",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG @#test :\001ACTION \002is testing\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "Action -> @#test: alice is testing",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_action,self_msg,notify_none,no_highlight,nick_alice,"
                   "host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG @#test :\001PING 1703496549 905284\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "CTCP query to @#test: PING 1703496549 905284",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,self_msg,notify_none,no_highlight,"
                   "nick_alice,host_user@host,log1");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG @#test :\001UNKNOWN\001");
        CHECK_SENT(NULL);
        CHECK_CHAN("--", "CTCP query to @#test: UNKNOWN",
                   "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                   "irc_ctcp,self_msg,notify_none,no_highlight,"
                   "nick_alice,host_user@host,log1");

        /* Valid CTCP to user */
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001TEST\001");
        CHECK_SENT(NULL);
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001ACTION\001");
        CHECK_SENT(NULL);
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001ACTION \002is testing\001");
        CHECK_SENT(NULL);
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001PING 1703496549 905284\001");
        CHECK_SENT("NOTICE bob :\001PING 1703496549 905284\001");
        CHECK_SRV("--", "CTCP requested by bob: PING 1703496549 905284",
                  "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                  "irc_ctcp,nick_bob,host_user@host,log1");
        if (echo_message == 0)
        {
            /* Reply is displayed only if echo-message is NOT enabled. */
            CHECK_SRV("--", "CTCP reply to bob: PING 1703496549 905284",
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,irc_ctcp_reply,self_msg,notify_none,"
                      "no_highlight,nick_alice,log1");
        }
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001UNKNOWN\001");
        CHECK_SENT(NULL);
        CHECK_SRV("--", "Unknown CTCP requested by bob: UNKNOWN",
                  "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                  "irc_ctcp,nick_bob,host_user@host,log1");
        info = irc_ctcp_eval_reply (ptr_server,
                                    irc_ctcp_get_reply (ptr_server, "VERSION"),
                                    "bob", NULL);
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001VERSION\001");
        snprintf (message, sizeof (message),
                  "NOTICE bob :\001VERSION %s\001", info);
        CHECK_SENT(message);
        CHECK_SRV("--", "CTCP requested by bob: VERSION",
                  "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                  "irc_ctcp,nick_bob,host_user@host,log1");
        snprintf (message, sizeof (message),
                  "CTCP reply to bob: VERSION %s", info);
        if (echo_message == 0)
        {
            /* Reply is displayed only if echo-message is NOT enabled. */
            CHECK_SRV("--", message,
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,irc_ctcp_reply,self_msg,notify_none,no_highlight,"
                      "nick_alice,log1");
        }
        snprintf (message, sizeof (message),
                  "NOTICE bob :\001VERSION %s\001", info);
        CHECK_SENT(message);
        free (info);
        info = hook_info_get (NULL, "weechat_site_download", "");
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001SOURCE\001");
        snprintf (message, sizeof (message),
                  "NOTICE bob :\001SOURCE %s\001", info);
        CHECK_SENT(message);
        free (info);
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":bob!user@host PRIVMSG alice :\001DCC SEND file.txt 1 2 3\001");
        CHECK_SENT(NULL);
        CHECK_CORE("",
                   "xfer: incoming file from bob (0.0.0.1, irc." IRC_FAKE_SERVER
                   "), name: file.txt, size: 3 (protocol: dcc)");
        CHECK_SENT(NULL);

        /*
         * Valid CTCP to user from self nick
         * (case of bouncer or if echo-message capability is enabled).
         */
        RECV("@time=2023-12-25T10:29:09.456789Z "
             ":alice!user@host PRIVMSG alice :\001CLIENTINFO\001");
        if (echo_message == 0)
        {
            CHECK_SENT("NOTICE alice :\001CLIENTINFO ACTION CLIENTINFO DCC "
                       "PING SOURCE TIME VERSION\001");
            CHECK_SRV("--", "CTCP requested by alice: CLIENTINFO",
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,nick_alice,host_user@host,log1");
            CHECK_SRV("--", "CTCP reply to alice: CLIENTINFO ACTION CLIENTINFO "
                      "DCC PING SOURCE TIME VERSION",
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,irc_ctcp_reply,self_msg,notify_none,"
                      "no_highlight,nick_alice,host_user@host,log1");
        }
        else
        {
            CHECK_SENT(NULL);
            CHECK_SRV("--", "CTCP query to alice: CLIENTINFO",
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,self_msg,notify_none,no_highlight,nick_alice,"
                      "host_user@host,log1");
            RECV("@time=2023-12-25T10:29:09.456789Z "
                 ":alice!user@host PRIVMSG alice :\001CLIENTINFO\001");
            CHECK_SENT("NOTICE alice :\001CLIENTINFO ACTION CLIENTINFO DCC "
                       "PING SOURCE TIME VERSION\001");
            CHECK_SRV("--", "CTCP requested by alice: CLIENTINFO",
                      "irc_privmsg,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,nick_alice,host_user@host,log1");
            RECV("@time=2023-12-25T10:29:09.456789Z "
                 ":alice!user@host NOTICE alice :\001CLIENTINFO DCC PING "
                 "SOURCE TIME VERSION\001");
            CHECK_SENT(NULL);
            CHECK_SRV("--", "CTCP reply to alice: CLIENTINFO DCC PING "
                      "SOURCE TIME VERSION",
                      "irc_notice,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,irc_ctcp_reply,self_msg,notify_none,"
                      "no_highlight,nick_alice,host_user@host,log1");
            RECV("@time=2023-12-25T10:29:09.456789Z "
                 ":alice!user@host NOTICE alice :\001CLIENTINFO DCC PING "
                 "SOURCE TIME VERSION\001");
            CHECK_SENT(NULL);
            CHECK_SRV("--", "CTCP reply from alice: CLIENTINFO DCC PING "
                      "SOURCE TIME VERSION",
                      "irc_notice,irc_tag_time=2023-12-25T10:29:09.456789Z,"
                      "irc_ctcp,nick_alice,host_user@host,log1");
        }

        /* Close xfer buffer. */
        if (xfer_buffer)
            gui_buffer_close (xfer_buffer);

        if (echo_message == 1)
            hashtable_remove (ptr_server->cap_list, "echo-message");
    }
}

/*
 * Print callback: close the buffer.
 */

int
test_irc_print_close_cb (const void *pointer, void *data,
                         struct t_gui_buffer *buffer,
                         time_t date, int date_usec,
                         int tags_count, const char **tags,
                         int displayed, int highlight,
                         const char *prefix, const char *message)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) date;
    (void) date_usec;
    (void) tags_count;
    (void) tags;
    (void) displayed;
    (void) highlight;
    (void) prefix;
    (void) message;

    test_irc_count_close++;
    gui_buffer_close (buffer);

    return WEECHAT_RC_OK;
}

/*
 * Line callback: close the buffer.
 */

struct t_hashtable *
test_irc_line_close_cb (const void *pointer, void *data,
                        struct t_hashtable *line)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;

    test_irc_count_close++;
    gui_buffer_close (
        gui_buffer_search_by_full_name (
            (const char *)hashtable_get (line, "buffer_name")));

    return NULL;
}

/*
 * Test functions:
 *   irc_protocol_cb_notice (buffer closed by a callback)
 *   irc_protocol_cb_privmsg (buffer closed by a callback)
 *   irc_protocol_privmsg_display_channel_context (buffer closed by a callback)
 */

TEST(IrcProtocolWithServer, notice_privmsg_close_buffer)
{
    const char *commands[] = {
        ":bob!user@host PRIVMSG #test :close",
        ":bob!user@host PRIVMSG @#test :close",
        ":bob!user@host PRIVMSG #test :\01ACTION close\01",
        ":bob!user@host NOTICE #test :close",
        ":server.address NOTICE #test :close",
        "@+channel-context=#test :bob!user@host PRIVMSG alice :close",
        "@+channel-context=#test :bob!user@host NOTICE alice :close",
        ":bob!user@host PRIVMSG alice :close",
        ":bob!user@host PRIVMSG alice :\01ACTION close\01",
        ":bob!user@host NOTICE alice :close",
        NULL,
    };
    int i, j;

    SRV_INIT_JOIN2;

    for (i = 0; i < 2; i++)
    {
        for (j = 0; commands[j]; j++)
        {
            /* Ensure that channel and private buffers are opened. */
            if (!irc_channel_search (ptr_server, "#test"))
            {
                RECV(":alice!user@host JOIN #test");
                RECV(":bob!user@host JOIN #test");
            }
            if (!irc_channel_search (ptr_server, "bob"))
            {
                RECV(":bob!user@host PRIVMSG alice :hello");
            }
            LONGS_EQUAL(2, irc_server_get_channel_count (ptr_server)
                        + irc_server_get_pv_count (ptr_server));

            /* Buffer closed by a print hook (i == 0) or line hook (i == 1). */
            test_irc_count_close = 0;
            test_irc_hook_close = (i == 0) ?
                hook_print (NULL, NULL, NULL, "close", 1,
                            &test_irc_print_close_cb, NULL, NULL) :
                hook_line (NULL, "formatted", "irc." IRC_FAKE_SERVER ".*",
                           "irc_privmsg,irc_notice",
                           &test_irc_line_close_cb, NULL, NULL);
            CHECK(test_irc_hook_close);
            RECV(commands[j]);
            unhook (test_irc_hook_close);
            test_irc_hook_close = NULL;

            LONGS_EQUAL(1, test_irc_count_close);
            LONGS_EQUAL(1, irc_server_get_channel_count (ptr_server)
                        + irc_server_get_pv_count (ptr_server));
        }
    }
}

/*
 * Line callback: close all channels and private buffers of the server.
 */

struct t_hashtable *
test_irc_line_close_all_cb (const void *pointer, void *data,
                            struct t_hashtable *line)
{
    struct t_irc_server *server;

    /* Make C++ compiler happy. */
    (void) data;
    (void) line;

    server = (struct t_irc_server *)pointer;

    test_irc_count_close++;
    while (server->channels)
    {
        gui_buffer_close (server->channels->buffer);
    }

    return NULL;
}

/*
 * Line callback: close the first channel of the server.
 */

struct t_hashtable *
test_irc_line_close_first_cb (const void *pointer, void *data,
                              struct t_hashtable *line)
{
    /* Make C++ compiler happy. */
    (void) data;
    (void) line;

    test_irc_count_close++;
    gui_buffer_close (((struct t_irc_server *)pointer)->channels->buffer);

    return NULL;
}

/*
 * Close all channels and private buffers of the server, then open 2 channels
 * and 3 private buffers.
 */

void
test_irc_open_buffers (struct t_irc_server *server)
{
    const char *channels[] = { "#test1", "#test2", NULL };
    const char *join_msg[] = { "324", "329", "332", "333", "353", "366", NULL };
    struct t_irc_channel *ptr_channel;
    int i, j;

    while (server->channels)
    {
        gui_buffer_close (server->channels->buffer);
    }
    server->is_connected = 1;
    irc_server_set_nick (server, "alice");
    for (i = 0; channels[i]; i++)
    {
        ptr_channel = irc_channel_new (server,
                                       IRC_CHANNEL_TYPE_CHANNEL,
                                       channels[i], 0, 0);
        CHECK(ptr_channel);
        irc_nick_new (server, ptr_channel, "alice", "user@host",
                      NULL, 0, NULL, NULL);
        irc_nick_new (server, ptr_channel, "bob", "user@host",
                      NULL, 0, NULL, NULL);
        irc_nick_new (server, ptr_channel, "carl", "user@host",
                      NULL, 0, NULL, NULL);
        for (j = 0; join_msg[j]; j++)
        {
            hashtable_set (ptr_channel->join_msg_received,
                           join_msg[j], "1");
        }
    }
    ptr_channel = irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE,
                                   "bob", 0, 0);
    CHECK(ptr_channel);
    irc_channel_set_topic (ptr_channel, "user@host");
    ptr_channel = irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE,
                                   "dan", 0, 0);
    CHECK(ptr_channel);
    irc_channel_set_topic (ptr_channel, "user@host_dan");
    ptr_channel->has_quit_server = 1;
    ptr_channel = irc_channel_new (server, IRC_CHANNEL_TYPE_PRIVATE,
                                   "zoe", 0, 0);
    CHECK(ptr_channel);
    ptr_channel->has_quit_server = 1;
}

/*
 * Test functions:
 *   irc_channel_get_list
 *   irc_channel_set_topic_private_buffers (buffer closed by a callback)
 *   irc_channel_display_nick_back_in_pv (buffer closed by a callback)
 *   irc_command_display_away (buffer closed by a callback)
 *   irc_command_me_all_channels (buffer closed by a callback)
 *   irc_command_me_channel (buffer closed by a callback)
 *   irc_command_send_privmsg (buffer closed by a callback)
 *   irc_command_ctcp (buffer closed by a callback)
 *   irc_command_wallchops (buffer closed by a callback)
 *   irc_input_send_user_message (buffer closed by a callback)
 *   irc_protocol_cb_xxx (buffer closed by a callback)
 *   irc_server_disconnect (buffer closed by a callback)
 */

TEST(IrcProtocolWithServer, close_buffer)
{
    /*
     * Messages received from the server (if starting with ":"), or commands
     * and text sent on buffer of channel #test1 ("LONG" is replaced by a long
     * text, split in multiple messages).
     */
    const char *messages[] = {
        ":bob!user@host ACCOUNT bob_account",
        ":bob!user@host CHGHOST user2 host2",
        ":bob!user@host SETNAME :new realname",
        ":carol!user@host JOIN #test1",
        ":dan!user@host JOIN #test1",
        ":bob!user@host2 JOIN #test1",
        ":bob!user@host KICK #test1 carl :reason",
        ":bob!user@host KICK #test1 alice :reason",
        ":bob!user@host KILL carl :reason",
        ":bob!user@host KILL alice :reason",
        ":bob!user@host NICK bob2",
        ":carl!user@host NICK dan",
        ":alice!user@host NICK alice2",
        ":bob!user@host PART #test1 :bye",
        ":alice!user@host PART #test1 :bye",
        ":bob!user@host QUIT :bye",
        ":bob!user@host TOPIC #test1 :new topic",
        ":bob!user@host2 PRIVMSG alice :address has changed",
        ":server 301 alice bob :I am away",
        ":server 324 alice #test1 +nt",
        ":server 329 alice #test1 1205327894",
        ":server 332 alice #test1 :the topic",
        ":server 333 alice #test1 bob!user@host 1205428096",
        ":server 366 alice #test1 :End of /NAMES list",
        "LONG",
        "/me LONG",
        "/action *,* test",
        "/msg *,* test",
        "/msg * LONG",
        "/ctcp *,* VERSION",
        "/wallchops test",
        "/away local",
        "/away channel",
        "/disconnect " IRC_FAKE_SERVER,
        NULL,
    };
    char *long_msg, *input;
    int i;
    struct t_irc_channel *ptr_channel;
    struct t_arraylist *list;

    POINTERS_EQUAL(NULL, irc_channel_get_list (NULL));

    SRV_INIT;

    list = irc_channel_get_list (ptr_server);
    CHECK(list);
    LONGS_EQUAL(0, arraylist_size (list));
    arraylist_free (list);

    long_msg = string_repeat ("abcdefghi ", 60);
    CHECK(long_msg);

    config_file_option_set (irc_config_look_display_pv_warning_address, "on", 1);
    hashtable_set (ptr_server->cap_list, "account-notify", NULL);
    hashtable_set (ptr_server->cap_list, "setname", NULL);

    for (i = 0; messages[i]; i++)
    {
        /* Away displayed on local buffers, or sent to channels. */
        record_start ();
        config_file_option_set (
            irc_config_look_display_away,
            (strcmp (messages[i], "/away channel") == 0) ? "channel" : "local",
            1);
        record_stop ();

        test_irc_open_buffers (ptr_server);

        list = irc_channel_get_list (ptr_server);
        LONGS_EQUAL(5, arraylist_size (list));
        POINTERS_EQUAL(ptr_server->channels, arraylist_get (list, 0));
        POINTERS_EQUAL(ptr_server->last_channel, arraylist_get (list, 4));
        arraylist_free (list);

        /* Receive or send the message: all buffers are closed. */
        test_irc_count_close = 0;
        test_irc_hook_close = hook_line (
            NULL, "formatted", "irc." IRC_FAKE_SERVER ".*", NULL,
            &test_irc_line_close_all_cb, ptr_server, NULL);
        CHECK(test_irc_hook_close);
        if (messages[i][0] == ':')
        {
            RECV(messages[i]);
        }
        else
        {
            input = string_replace (messages[i], "LONG", long_msg);
            CHECK(input);
            server_input_data ("irc." IRC_FAKE_SERVER ".#test1", input);
            free (input);
        }
        unhook (test_irc_hook_close);
        test_irc_hook_close = NULL;

        /* Check that all buffers have been closed. */
        if (test_irc_count_close == 0)
            FAIL(messages[i]);
        POINTERS_EQUAL(NULL, ptr_server->channels);
    }

    /* All buffers are closed when "is back on server" is displayed. */
    test_irc_open_buffers (ptr_server);
    test_irc_count_close = 0;
    test_irc_hook_close = hook_line (
        NULL, "formatted", "irc." IRC_FAKE_SERVER ".*", "irc_nick_back",
        &test_irc_line_close_all_cb, ptr_server, NULL);
    RECV(":dan!user@host_dan JOIN #test1");
    unhook (test_irc_hook_close);
    test_irc_hook_close = NULL;
    LONGS_EQUAL(1, test_irc_count_close);
    POINTERS_EQUAL(NULL, ptr_server->channels);

    /* All buffers are closed when the change of address is displayed. */
    test_irc_open_buffers (ptr_server);
    test_irc_count_close = 0;
    test_irc_hook_close = hook_line (
        NULL, "formatted", "irc." IRC_FAKE_SERVER ".*", "warning_nick_address",
        &test_irc_line_close_all_cb, ptr_server, NULL);
    RECV(":dan!user@host JOIN #test1");
    unhook (test_irc_hook_close);
    test_irc_hook_close = NULL;
    LONGS_EQUAL(1, test_irc_count_close);
    POINTERS_EQUAL(NULL, ptr_server->channels);

    /*
     * Only the channel with the nick is closed when "is back on server" is
     * displayed: the private buffers are still updated.
     */
    test_irc_open_buffers (ptr_server);
    test_irc_count_close = 0;
    test_irc_hook_close = hook_line (
        NULL, "formatted", "irc." IRC_FAKE_SERVER ".*", "irc_nick_back",
        &test_irc_line_close_first_cb, ptr_server, NULL);
    RECV(":dan!user@host_dan JOIN #test1");
    unhook (test_irc_hook_close);
    test_irc_hook_close = NULL;
    LONGS_EQUAL(1, test_irc_count_close);
    POINTERS_EQUAL(NULL, irc_channel_search (ptr_server, "#test1"));
    ptr_channel = irc_channel_search (ptr_server, "dan");
    CHECK(ptr_channel);
    LONGS_EQUAL(0, ptr_channel->has_quit_server);
    ptr_channel = irc_channel_search (ptr_server, "zoe");
    CHECK(ptr_channel);
    LONGS_EQUAL(1, ptr_channel->has_quit_server);
    while (ptr_server->channels)
    {
        gui_buffer_close (ptr_server->channels->buffer);
    }

    /* Only the first channel is closed: the other one is still updated. */
    ptr_server->is_connected = 1;
    irc_server_set_nick (ptr_server, "alice");
    RECV(":alice!user@host JOIN #test1");
    RECV(":bob!user@host JOIN #test1");
    RECV(":alice!user@host JOIN #test2");
    RECV(":bob!user@host JOIN #test2");
    test_irc_count_close = 0;
    test_irc_hook_close = hook_line (
        NULL, "formatted", "irc." IRC_FAKE_SERVER ".#test1", NULL,
        &test_irc_line_close_cb, NULL, NULL);
    RECV(":bob!user@host QUIT :bye");
    unhook (test_irc_hook_close);
    test_irc_hook_close = NULL;
    LONGS_EQUAL(1, test_irc_count_close);
    POINTERS_EQUAL(NULL, irc_channel_search (ptr_server, "#test1"));
    ptr_channel = irc_channel_search (ptr_server, "#test2");
    CHECK(ptr_channel);
    CHECK(irc_nick_search (ptr_server, ptr_channel, "alice"));
    POINTERS_EQUAL(NULL, irc_nick_search (ptr_server, ptr_channel, "bob"));

    free (long_msg);
    config_file_option_reset (irc_config_look_display_away, 1);
    config_file_option_reset (irc_config_look_display_pv_warning_address, 1);
}

/*
 * Signal callback: close all channels of the server.
 */

int
test_irc_signal_close_all_cb (const void *pointer, void *data,
                              const char *signal, const char *type_data,
                              void *signal_data)
{
    struct t_irc_server *server;

    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    server = (struct t_irc_server *)pointer;

    test_irc_count_close++;
    while (server->channels)
    {
        gui_buffer_close (server->channels->buffer);
    }

    return WEECHAT_RC_OK;
}

/*
 * Signal callback: close the buffer received in signal data.
 */

int
test_irc_signal_close_buffer_cb (const void *pointer, void *data,
                                 const char *signal, const char *type_data,
                                 void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    test_irc_count_close++;
    gui_buffer_close ((struct t_gui_buffer *)signal_data);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_channel_create_buffer (buffer closed by a callback)
 *   irc_channel_new (buffer closed by a callback)
 *   irc_protocol_cb_join (buffer closed by a callback)
 *
 * The buffer of the channel or private is closed by a callback as soon as it
 * is opened.
 */

TEST(IrcProtocolWithServer, close_buffer_opened)
{
    const char *signals[] = {
        "buffer_opened",
        "logger_backlog",
        "buffer_switch",
        "irc_channel_opened;irc_pv_opened",
        NULL
    };
    const char *messages[] = {
        ":alice!user@host JOIN #test",
        ":bob!user@host PRIVMSG alice :hello",
        ":bob!user@host PRIVMSG alice :\01ACTION is testing\01",
        ":bob!user@host NOTICE alice :hello",
        NULL
    };
    struct t_hook *hook;
    int i, j, count;

    SRV_INIT;

    /* Display notices in private buffers and switch to new buffers. */
    config_file_option_set (irc_config_look_notice_as_pv, "always", 1);
    config_file_option_set (irc_config_look_buffer_switch_autojoin, "on", 1);
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_AUTOJOIN],
                            "#test", 1);
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_MSG_PART],
                            "bye", 1);

    for (i = 0; signals[i]; i++)
    {
        hook = hook_signal (NULL, signals[i],
                            &test_irc_signal_close_buffer_cb, NULL, NULL);
        CHECK(hook);
        test_irc_count_close = 0;
        count = 0;
        for (j = 0; messages[j]; j++)
        {
            /* There is no switch to a new private buffer. */
            if ((j > 0) && (strcmp (signals[i], "buffer_switch") == 0))
                break;
            RECV(messages[j]);
            LONGS_EQUAL(++count, test_irc_count_close);
            POINTERS_EQUAL(NULL, ptr_server->channels);
            if (j == 0)
            {
                /* The channel is left on the server. */
                CHECK_SENT("PART #test :bye");
            }
        }

        /* Command /query, without and with text. */
        server_input_data ("irc.server." IRC_FAKE_SERVER, "/query bob");
        LONGS_EQUAL(++count, test_irc_count_close);
        POINTERS_EQUAL(NULL, ptr_server->channels);
        server_input_data ("irc.server." IRC_FAKE_SERVER, "/query bob hello");
        LONGS_EQUAL(++count, test_irc_count_close);
        POINTERS_EQUAL(NULL, ptr_server->channels);

        unhook (hook);
    }

    config_file_option_reset (irc_config_look_notice_as_pv, 1);
    config_file_option_reset (irc_config_look_buffer_switch_autojoin, 1);
}

/*
 * Signal callback: close the buffer received in signal data when the callback
 * is called for the Nth time (N is the integer in "pointer").
 */

int
test_irc_signal_close_buffer_nth_cb (const void *pointer, void *data,
                                     const char *signal, const char *type_data,
                                     void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    test_irc_count_close++;
    if (test_irc_count_close == *((int *)pointer))
        gui_buffer_close ((struct t_gui_buffer *)signal_data);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_channel_pv_rename (buffer closed by a callback)
 *   irc_protocol_cb_nick (buffer closed by a callback)
 *   irc_protocol_cb_notice (buffer closed by a callback)
 *   irc_protocol_cb_privmsg (buffer closed by a callback)
 *
 * The private buffer is closed by a callback while it is renamed.
 */

TEST(IrcProtocolWithServer, close_buffer_renamed)
{
    /*
     * Signals are sent when setting: name (both signals), short name
     * ("buffer_renamed") and local variable "channel"
     * ("buffer_localvar_changed").
     */
    const char *signals[] = {
        "buffer_renamed",
        "buffer_localvar_changed",
        NULL
    };
    /* Message received and message displayed on server buffer (optional). */
    const char *messages[][2] = {
        { ":bob!user@host NICK carl", NULL },
        { ":Bob!user@host NOTICE alice :test notice", "test notice" },
        { ":Bob!user@host PRIVMSG alice :test message", "test message" },
        { NULL, NULL },
    };
    struct t_hook *hook;
    int i, j, close_at;

    SRV_INIT;

    for (i = 0; signals[i]; i++)
    {
        for (close_at = 1; close_at <= 2; close_at++)
        {
            for (j = 0; messages[j][0]; j++)
            {
                RECV(":bob!user@host PRIVMSG alice :hello");
                CHECK(ptr_server->channels);
                test_irc_count_close = 0;
                hook = hook_signal (NULL, signals[i],
                                    &test_irc_signal_close_buffer_nth_cb,
                                    &close_at, NULL);
                CHECK(hook);
                RECV(messages[j][0]);
                unhook (hook);
                LONGS_EQUAL(close_at, test_irc_count_close);
                POINTERS_EQUAL(NULL, ptr_server->channels);
                if (messages[j][1])
                {
                    CHECK(record_search_msg_regex (
                              "irc.server." IRC_FAKE_SERVER,
                              messages[j][1]));
                }
            }
        }
    }
}

/*
 * Signal callback: close the buffer in "pointer" if set, otherwise the buffer
 * received in signal data, which is a pointer to the buffer, or a string
 * starting with this pointer, or a pointer to line data (signal
 * "buffer_line_data_changed").
 */

int
test_irc_signal_close_buffer_data_cb (const void *pointer, void *data,
                                      const char *signal, const char *type_data,
                                      void *signal_data)
{
    unsigned long value;
    struct t_gui_buffer *ptr_buffer;

    /* Make C++ compiler happy. */
    (void) data;

    ptr_buffer = NULL;
    if (pointer)
        ptr_buffer = (struct t_gui_buffer *)pointer;
    else if (strcmp (type_data, WEECHAT_HOOK_SIGNAL_STRING) == 0)
    {
        if (sscanf ((const char *)signal_data, "%lx", &value) == 1)
            ptr_buffer = (struct t_gui_buffer *)value;
    }
    else if (strcmp (signal, "buffer_line_data_changed") == 0)
        ptr_buffer = ((struct t_gui_line_data *)signal_data)->buffer;
    else
        ptr_buffer = (struct t_gui_buffer *)signal_data;

    if (ptr_buffer && gui_buffer_valid (ptr_buffer))
    {
        test_irc_count_close++;
        gui_buffer_close (ptr_buffer);
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_channel_join_smart_filtered_unmask (buffer closed by a callback)
 *   irc_protocol_privmsg_display_channel_context (buffer closed by a callback)
 *   irc_protocol_cb_notice (buffer closed by a callback)
 *   irc_protocol_cb_part (buffer closed by a callback)
 *   irc_protocol_cb_privmsg (buffer closed by a callback)
 *   irc_protocol_cb_quit (buffer closed by a callback)
 *   irc_protocol_cb_tagmsg (buffer closed by a callback)
 *   irc_protocol_cb_topic (buffer closed by a callback)
 *
 * The buffer of channel or private is closed by a callback of a typing signal
 * or when a smart filtered join is unmasked.
 */

TEST(IrcProtocolWithServer, close_buffer_typing_unmask)
{
    const char *signals[] = {
        "typing_set_nick;typing_reset_buffer",
        "buffer_line_data_changed",
        NULL,
    };
    /* Signals tested (0 = typing, 1 = unmask, -1 = both) and message. */
    const struct
    {
        int signal;
        const char *message;
    } messages[] = {
        { -1, ":bob!user@host NOTICE #test :hello" },
        { -1, ":bob!user@host PRIVMSG #test :hello" },
        { -1, "@+channel-context=#test "
          ":bob!user@host PRIVMSG alice :hello" },
        { 1, ":bob!user@host TOPIC #test :new topic" },
        { 0, ":bob!user@host NOTICE alice :hello" },
        { 0, ":bob!user@host PRIVMSG alice :hello" },
        { 0, ":bob!user@host PART #test :bye" },
        { 0, ":alice!user@host PART #test :bye" },
        { 0, ":bob!user@host QUIT :bye" },
        { 0, "@+typing=active :bob!user@host TAGMSG #test" },
        { 0, NULL },
    };
    struct t_irc_channel *ptr_channel;
    struct t_hook *hook;
    int i, j;

    SRV_INIT;

    config_file_option_set (irc_config_look_typing_status_nicks, "on", 1);
    config_file_option_set (irc_config_look_notice_as_pv, "always", 1);

    for (i = 0; signals[i]; i++)
    {
        for (j = 0; messages[j].message; j++)
        {
            if ((messages[j].signal >= 0) && (messages[j].signal != i))
                continue;
            RECV(":alice!user@host JOIN #test");
            RECV(":bob!user@host JOIN #test");
            /* The private buffer is not needed with signal of line. */
            if (i == 0)
            {
                RECV(":bob!user@host PRIVMSG alice :hello");
            }
            CHECK(ptr_server->channels);

            test_irc_count_close = 0;
            hook = hook_signal (NULL, signals[i],
                                &test_irc_signal_close_buffer_data_cb,
                                NULL, NULL);
            CHECK(hook);
            RECV(messages[j].message);
            unhook (hook);
            CHECK(test_irc_count_close > 0);

            while (ptr_server->channels)
            {
                gui_buffer_close (ptr_server->channels->buffer);
            }
        }
    }

    /*
     * Private message displayed in a channel: buffer of channel closed by the
     * callback of typing signal on the private buffer.
     */
    RECV(":alice!user@host JOIN #test");
    RECV(":bob!user@host JOIN #test");
    RECV(":bob!user@host PRIVMSG alice :hello");
    ptr_channel = irc_channel_search (ptr_server, "#test");
    CHECK(ptr_channel);
    test_irc_count_close = 0;
    hook = hook_signal (NULL, "typing_set_nick",
                        &test_irc_signal_close_buffer_data_cb,
                        ptr_channel->buffer, NULL);
    CHECK(hook);
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :hello");
    unhook (hook);
    LONGS_EQUAL(1, test_irc_count_close);
    POINTERS_EQUAL(NULL, irc_channel_search (ptr_server, "#test"));
    CHECK(irc_channel_search (ptr_server, "bob"));

    config_file_option_reset (irc_config_look_typing_status_nicks, 1);
    config_file_option_reset (irc_config_look_notice_as_pv, 1);
}

/*
 * Signal callback: close the buffer received in signal data if it is the
 * buffer of a channel or private on the server ("pointer").
 */

int
test_irc_signal_close_channel_cb (const void *pointer, void *data,
                                  const char *signal, const char *type_data,
                                  void *signal_data)
{
    struct t_irc_channel *ptr_channel;

    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    for (ptr_channel = ((struct t_irc_server *)pointer)->channels; ptr_channel;
         ptr_channel = ptr_channel->next_channel)
    {
        if (ptr_channel->buffer == signal_data)
        {
            test_irc_count_close++;
            gui_buffer_close (ptr_channel->buffer);
            break;
        }
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_config_change_buffer_modes (buffer closed by a callback)
 *   irc_config_change_look_pv_buffer (buffer closed by a callback)
 *   irc_protocol_cb_324 (buffer closed by a callback)
 *   irc_protocol_cb_mode (buffer closed by a callback)
 *   irc_server_disconnect (buffer closed by a callback)
 *   irc_server_rename (buffer closed by a callback)
 *   irc_server_set_away (buffer closed by a callback)
 *   irc_server_set_buffer_input_multiline (buffer closed by a callback)
 *   irc_server_set_buffer_input_prompt (buffer closed by a callback)
 *   irc_server_set_buffer_localvar (buffer closed by a callback)
 *
 * The buffers of channels and privates are closed by a callback when a
 * property is changed on them.
 */

TEST(IrcProtocolWithServer, close_buffer_property_changed)
{
    struct
    {
        const char *action;            /* Message received, command, name   */
                                       /* of option or function called.     */
        const char *signal;            /* Signal on which buffer is closed. */
        int count_close;               /* Number of buffers closed.         */
    } tests[] = {
        { "rename", "buffer_renamed", 4 },
        { "rename", "buffer_localvar_changed", 4 },
        { ":alice!user_a@host_a NICK alice2", "buffer_localvar_changed", 4 },
        { ":alice!user_a@host_a NICK alice2", "input_prompt_changed", 4 },
        { "/away test", "buffer_localvar_added", 4 },
        { "/away", "buffer_localvar_removed", 4 },
        { "multiline_on", "buffer_localvar_added", 4 },
        { "multiline_off", "buffer_localvar_removed", 4 },
        { ":alice!user_a@host_a MODE #test1 +nt", "buffer_modes_changed", 1 },
        { ":server 324 alice #test1 +nt", "buffer_modes_changed", 1 },
        { "option_modes", "buffer_modes_changed", 2 },
        { "option_pv_buffer", "buffer_merged", 1 },
        { "option_pv_buffer", "buffer_unmerged", 1 },
        { "disconnect", "buffer_localvar_removed", 4 },
        { NULL, NULL, 0 },
    };
    struct t_hook *hook;
    int i;

    SRV_INIT;

    for (i = 0; tests[i].action; i++)
    {
        RECV(":alice!user_a@host_a JOIN #test1");
        RECV(":alice!user_a@host_a JOIN #test2");
        RECV(":bob!user_b@host_b PRIVMSG alice :hello");
        RECV(":carl!user_c@host_c PRIVMSG alice :hello");
        if (strcmp (tests[i].action, "option_modes") == 0)
        {
            RECV(":alice!user_a@host_a MODE #test1 +k key1");
            RECV(":alice!user_a@host_a MODE #test2 +k key2");
        }
        else if (strcmp (tests[i].signal, "buffer_unmerged") == 0)
        {
            config_file_option_set (irc_config_look_pv_buffer,
                                    "merge_by_server", 1);
        }
        else if ((strcmp (tests[i].action, "/away") == 0)
                 || (strcmp (tests[i].action, "disconnect") == 0))
        {
            server_input_data ("irc.server." IRC_FAKE_SERVER, "/away test");
        }
        else if (strcmp (tests[i].action, "multiline_off") == 0)
        {
            irc_server_set_buffer_input_multiline (ptr_server, 1);
        }
        LONGS_EQUAL(2, irc_server_get_channel_count (ptr_server));
        LONGS_EQUAL(2, irc_server_get_pv_count (ptr_server));

        test_irc_count_close = 0;
        hook = hook_signal (NULL, tests[i].signal,
                            &test_irc_signal_close_channel_cb,
                            ptr_server, NULL);
        CHECK(hook);
        if (strcmp (tests[i].action, "rename") == 0)
            irc_server_rename (ptr_server, "new_name");
        else if (strcmp (tests[i].action, "multiline_on") == 0)
            irc_server_set_buffer_input_multiline (ptr_server, 1);
        else if (strcmp (tests[i].action, "multiline_off") == 0)
            irc_server_set_buffer_input_multiline (ptr_server, 0);
        else if (strcmp (tests[i].action, "disconnect") == 0)
            irc_server_disconnect (ptr_server, 0, 0);
        else if (strcmp (tests[i].action, "option_modes") == 0)
        {
            config_file_option_set (irc_config_look_item_channel_modes_hide_args,
                                    "*", 1);
        }
        else if (strcmp (tests[i].action, "option_pv_buffer") == 0)
        {
            config_file_option_set (
                irc_config_look_pv_buffer,
                (strcmp (tests[i].signal, "buffer_merged") == 0) ?
                "merge_by_server" : "independent",
                1);
        }
        else if (tests[i].action[0] == '/')
        {
            server_input_data ("irc.server." IRC_FAKE_SERVER,
                               tests[i].action);
        }
        else
        {
            RECV(tests[i].action);
        }
        unhook (hook);
        LONGS_EQUAL(tests[i].count_close, test_irc_count_close);
        LONGS_EQUAL(4 - tests[i].count_close,
                    irc_server_get_channel_count (ptr_server)
                    + irc_server_get_pv_count (ptr_server));

        /* Restore the initial state. */
        if (strcmp (tests[i].action, "rename") == 0)
            irc_server_rename (ptr_server, IRC_FAKE_SERVER);
        else if (strncmp (tests[i].action, "multiline", 9) == 0)
            irc_server_set_buffer_input_multiline (ptr_server, 0);
        else if (strcmp (tests[i].action, "/away test") == 0)
            server_input_data ("irc.server." IRC_FAKE_SERVER, "/away");
        else if (strstr (tests[i].action, " NICK "))
            RECV(":alice2!user_a@host_a NICK alice");
        config_file_option_reset (irc_config_look_item_channel_modes_hide_args, 1);
        config_file_option_reset (irc_config_look_pv_buffer, 1);
        while (ptr_server->channels)
        {
            gui_buffer_close (ptr_server->channels->buffer);
        }
    }
}

/*
 * Signal callback: close all buffers of channels and privates on the server
 * ("pointer"), except the buffer received in signal data.
 */

int
test_irc_signal_close_other_channels_cb (const void *pointer, void *data,
                                         const char *signal,
                                         const char *type_data,
                                         void *signal_data)
{
    struct t_irc_channel *ptr_channel, *ptr_next_channel;

    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    ptr_channel = ((struct t_irc_server *)pointer)->channels;
    while (ptr_channel)
    {
        ptr_next_channel = ptr_channel->next_channel;
        if (ptr_channel->buffer != signal_data)
        {
            test_irc_count_close++;
            gui_buffer_close (ptr_channel->buffer);
        }
        ptr_channel = ptr_next_channel;
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_channel_free (buffer closed by a callback)
 *   irc_nick_free (buffer closed by a callback)
 *   irc_nick_free_all (buffer closed by a callback)
 *   irc_protocol_cb_join (buffer closed by a callback)
 *   irc_protocol_cb_kick (buffer closed by a callback)
 *   irc_protocol_cb_kill (buffer closed by a callback)
 *   irc_protocol_cb_part (buffer closed by a callback)
 *   irc_protocol_cb_quit (buffer closed by a callback)
 *   irc_server_disconnect (buffer closed by a callback)
 *
 * The buffers of channels are closed by a callback when the modes or the input
 * prompt are changed because our own nick is removed from the channel.
 */

TEST(IrcProtocolWithServer, close_buffer_nicks_removed)
{
    const char *signals[] = { "buffer_modes_changed", "input_prompt_changed",
                              NULL };
    const char *messages[] = {
        ":alice!user_a@host_a PART #test1 :bye",
        ":bob!user_b@host_b KICK #test1 alice :bye",
        ":bob!user_b@host_b KILL alice :bye",
        ":alice!user_a@host_a QUIT :bye",
        "disconnect",
        "close",
        NULL,
    };
    struct t_hook *hook;
    struct t_irc_channel *ptr_channel;
    int i, j, count_close;

    SRV_INIT;

    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_MSG_PART],
                            "bye", 1);

    for (i = 0; signals[i]; i++)
    {
        for (j = 0; messages[j]; j++)
        {
            RECV(":alice!user_a@host_a JOIN #test1");
            RECV(":server 353 alice = #test1 :@alice bob");
            RECV(":alice!user_a@host_a MODE #test1 +nt");
            RECV(":alice!user_a@host_a JOIN #test2");
            RECV(":server 353 alice = #test2 :@alice bob");
            RECV(":alice!user_a@host_a MODE #test2 +nt");
            LONGS_EQUAL(2, irc_server_get_channel_count (ptr_server));

            test_irc_count_close = 0;
            hook = hook_signal (NULL, signals[i],
                                (strcmp (messages[j], "close") == 0) ?
                                &test_irc_signal_close_other_channels_cb :
                                &test_irc_signal_close_channel_cb,
                                ptr_server, NULL);
            CHECK(hook);
            if (strcmp (messages[j], "disconnect") == 0)
            {
                irc_server_disconnect (ptr_server, 0, 0);
                count_close = 2;
            }
            else if (strcmp (messages[j], "close") == 0)
            {
                gui_buffer_close (ptr_server->channels->buffer);
                count_close = 1;
            }
            else
            {
                RECV(messages[j]);
                count_close = (strstr (messages[j], "#test1")) ? 1 : 2;
                /* Modes are not changed by a message QUIT. */
                if (strstr (messages[j], " QUIT ") && (i == 0))
                    count_close = 0;
            }
            unhook (hook);
            LONGS_EQUAL(count_close, test_irc_count_close);
            LONGS_EQUAL((strcmp (messages[j], "close") == 0) ?
                        0 : 2 - count_close,
                        irc_server_get_channel_count (ptr_server));

            while (ptr_server->channels)
            {
                gui_buffer_close (ptr_server->channels->buffer);
            }
            ptr_server->is_connected = 1;
            irc_server_set_nick (ptr_server, "alice");
        }

        /* Property changed by the user on a channel which is joined again. */
        RECV(":alice!user_a@host_a JOIN #test1");
        RECV(":alice!user_a@host_a PART #test1");
        ptr_channel = ptr_server->channels;
        CHECK(ptr_channel);
        gui_buffer_set (ptr_channel->buffer,
                        (i == 0) ? "modes" : "input_prompt", "test");
        test_irc_count_close = 0;
        hook = hook_signal (NULL, signals[i], &test_irc_signal_close_channel_cb,
                            ptr_server, NULL);
        CHECK(hook);
        RECV(":alice!user_a@host_a JOIN #test1");
        unhook (hook);
        LONGS_EQUAL(1, test_irc_count_close);
        POINTERS_EQUAL(NULL, ptr_server->channels);
        /* The channel is left on the server. */
        CHECK_SENT("PART #test1 :bye");
    }
}

/*
 * Signal callback: close all buffers of type "channel".
 */

int
test_irc_signal_close_type_channel_cb (const void *pointer, void *data,
                                       const char *signal,
                                       const char *type_data,
                                       void *signal_data)
{
    struct t_gui_buffer *ptr_buffer, *ptr_next_buffer;
    const char *ptr_type;

    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    ptr_buffer = gui_buffers;
    while (ptr_buffer)
    {
        ptr_next_buffer = ptr_buffer->next_buffer;
        ptr_type = gui_buffer_get_string (ptr_buffer, "localvar_type");
        if (ptr_type && (strcmp (ptr_type, "channel") == 0)
            && !ptr_buffer->closing)
        {
            test_irc_count_close++;
            gui_buffer_close (ptr_buffer);
        }
        ptr_buffer = ptr_next_buffer;
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_buffer_close_cb (buffer closed by a callback)
 *   irc_buffer_close_server_channels (buffer closed by a callback)
 *
 * When the server buffer is closed, the first channel buffer is closed by
 * the irc plugin and the other ones by a callback.
 */

TEST(IrcProtocolWithServer, close_buffer_server_closed)
{
    struct t_hook *hook;
    struct t_gui_buffer *buffer;
    char name[64];
    int i, j, buffers_count;

    SRV_INIT;

    for (i = 0; i < 2; i++)
    {
        if (!ptr_server->buffer)
            irc_server_create_buffer (ptr_server);
        CHECK(ptr_server->buffer);
        ptr_server->is_connected = 1;
        irc_server_set_nick (ptr_server, "alice");
        buffers_count = gui_buffers_count;
        for (j = 0; j < 3; j++)
        {
            snprintf (name, sizeof (name), "#test%d", j);
            if (i == 0)
            {
                irc_channel_new (ptr_server, IRC_CHANNEL_TYPE_CHANNEL,
                                 name, 0, 0);
            }
            else
            {
                /* Buffer which is not in the list of channels. */
                buffer = gui_buffer_new (ptr_server->buffer->plugin, name,
                                         NULL, NULL, NULL, NULL, NULL, NULL);
                CHECK(buffer);
                gui_buffer_set (buffer, "localvar_set_type", "channel");
                gui_buffer_set (buffer, "localvar_set_server",
                                ptr_server->name);
            }
        }
        LONGS_EQUAL(buffers_count + 3, gui_buffers_count);
        LONGS_EQUAL((i == 0) ? 3 : 0,
                    irc_server_get_channel_count (ptr_server));

        test_irc_count_close = 0;
        hook = hook_signal (NULL, "buffer_closed",
                            &test_irc_signal_close_type_channel_cb,
                            NULL, NULL);
        CHECK(hook);
        gui_buffer_close (ptr_server->buffer);
        unhook (hook);

        LONGS_EQUAL(2, test_irc_count_close);
        POINTERS_EQUAL(NULL, ptr_server->buffer);
        POINTERS_EQUAL(NULL, ptr_server->channels);
        LONGS_EQUAL(buffers_count - 1, gui_buffers_count);
    }

    irc_server_create_buffer (ptr_server);
}

/*
 * Signal callback: close the buffer received in "pointer".
 */

int
test_irc_signal_close_pointer_cb (const void *pointer, void *data,
                                  const char *signal, const char *type_data,
                                  void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    if (gui_buffer_valid ((struct t_gui_buffer *)pointer))
    {
        test_irc_count_close++;
        gui_buffer_close ((struct t_gui_buffer *)pointer);
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_protocol_cb_nick (channel of the nick closed by a callback)
 *
 * The last channel where the nick is renamed is closed by a callback when the
 * private buffer is renamed: the nick must be found in the other channel.
 */

TEST(IrcProtocolWithServer, close_buffer_nick_other_channel)
{
    struct t_hook *hook;
    struct t_irc_channel *ptr_channel;

    SRV_INIT;

    RECV(":alice!user_a@host_a JOIN #test1");
    RECV(":bob!user_b@host_b JOIN #test1");
    RECV(":alice!user_a@host_a JOIN #test2");
    RECV(":bob!user_b@host_b JOIN #test2");
    RECV(":bob!user_b@host_b PRIVMSG alice :hello");
    ptr_channel = irc_channel_search (ptr_server, "bob");
    CHECK(ptr_channel);
    ptr_channel->has_quit_server = 1;
    ptr_channel = irc_channel_search (ptr_server, "#test2");
    CHECK(ptr_channel);

    test_irc_count_close = 0;
    hook = hook_signal (NULL, "buffer_renamed",
                        &test_irc_signal_close_pointer_cb,
                        ptr_channel->buffer, NULL);
    CHECK(hook);
    RECV(":bob!user_b@host_b NICK bob2");
    unhook (hook);
    LONGS_EQUAL(1, test_irc_count_close);
    POINTERS_EQUAL(NULL, irc_channel_search (ptr_server, "#test2"));
    CHECK_PV("bob2", "-->", "bob2 (user_b@host_b) is back on server",
             "irc_nick_back,nick_bob2,host_user_b@host_b,log4");
}

/*
 * Signal callback: on the Nth signal received for the buffer of a channel
 * (N is in "pointer"), close the buffer if N is positive, or disconnect from
 * the server if N is negative.
 */

int
test_irc_signal_close_or_disconnect_cb (const void *pointer, void *data,
                                        const char *signal,
                                        const char *type_data,
                                        void *signal_data)
{
    struct t_irc_server *server;
    int number;

    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    server = irc_server_search (IRC_FAKE_SERVER);
    if (!server || !server->channels
        || (server->channels->buffer != signal_data))
    {
        return WEECHAT_RC_OK;
    }

    number = *((int *)pointer);
    test_irc_count_close++;
    if (test_irc_count_close == number)
        gui_buffer_close ((struct t_gui_buffer *)signal_data);
    else if (test_irc_count_close == -1 * number)
        irc_server_disconnect (server, 0, 0);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_nick_nicklist_add (nick or channel removed by a callback)
 *   irc_nick_new (nick or channel removed by a callback)
 *   irc_nick_change (nick or channel removed by a callback)
 *   irc_nick_set_mode (nick or channel removed by a callback)
 *   irc_mode_channel_set (nick or channel removed by a callback)
 *   irc_protocol_cb_324 (nick or channel removed by a callback)
 *   irc_protocol_cb_353 (nick or channel removed by a callback)
 *   irc_protocol_cb_join (nick or channel removed by a callback)
 *   irc_protocol_cb_mode (nick or channel removed by a callback)
 *   irc_protocol_cb_nick (nick or channel removed by a callback)
 *
 * The input prompt is changed when our own nick is added, renamed or when its
 * modes are changed: a callback then closes the buffer of the channel or
 * disconnects from the server.
 */

TEST(IrcProtocolWithServer, close_buffer_nick_self_updated)
{
    struct
    {
        const char *names;             /* Nicks on the channel (NULL = not  */
                                       /* on the channel).                  */
        const char *message;           /* Message received.                 */
        int number;                    /* Number of signal where the        */
                                       /* callback acts.                    */
    } tests[] = {
        { "alice bob", ":bob!user_b@host_b MODE #test1 +ov alice bob", 1 },
        { "alice bob", ":server 324 alice #test1 +ov alice bob", 1 },
        { "alice bob", ":server 353 alice = #test1 :@alice bob carol", 1 },
        /* First signal is sent when the nick is changed in the server. */
        { "@alice bob", ":alice!user_a@host_a NICK alice2", 2 },
        { NULL, ":alice!user_a@host_a JOIN #test1", 1 },
        { NULL, NULL, 0 },
    };
    struct t_hook *hook;
    char message[1024];
    int i, disconnect, number;

    SRV_INIT;

    for (i = 0; tests[i].message; i++)
    {
        for (disconnect = 0; disconnect < 2; disconnect++)
        {
            if (tests[i].names)
            {
                RECV(":alice!user_a@host_a JOIN #test1");
                snprintf (message, sizeof (message),
                          ":server 353 alice = #test1 :%s", tests[i].names);
                RECV(message);
            }
            else
            {
                config_file_option_set (irc_config_look_nick_mode_empty,
                                        "on", 1);
            }

            test_irc_count_close = 0;
            number = (disconnect) ? -1 * tests[i].number : tests[i].number;
            hook = hook_signal (NULL, "input_prompt_changed",
                                &test_irc_signal_close_or_disconnect_cb,
                                &number, NULL);
            CHECK(hook);
            RECV(tests[i].message);
            unhook (hook);

            CHECK(test_irc_count_close >= tests[i].number);
            if (disconnect)
            {
                LONGS_EQUAL(0, ptr_server->is_connected);
                CHECK(ptr_server->channels);
                POINTERS_EQUAL(NULL, ptr_server->channels->nicks);
            }
            else
            {
                POINTERS_EQUAL(NULL, ptr_server->channels);
            }

            /* Restore the initial state. */
            config_file_option_reset (irc_config_look_nick_mode_empty, 1);
            while (ptr_server->channels)
            {
                gui_buffer_close (ptr_server->channels->buffer);
            }
            ptr_server->is_connected = 1;
            irc_server_set_nick (ptr_server, "alice");
        }
    }
}

/*
 * Signal callback: disconnect from the server.
 */

int
test_irc_signal_disconnect_cb (const void *pointer, void *data,
                               const char *signal, const char *type_data,
                               void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    test_irc_count_close++;
    irc_server_disconnect ((struct t_irc_server *)pointer, 0, 0);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_channel_autorejoin_cb (buffer closed by a callback)
 *   irc_channel_check_whox (buffer closed by a callback)
 *   irc_command_invite (buffer closed by a callback)
 *   irc_command_kickban (buffer closed by a callback)
 *   irc_command_mode_channel (buffer closed by a callback)
 *   irc_command_mode_masks (buffer closed by a callback)
 *   irc_command_mode_nicks (buffer closed by a callback)
 *   irc_command_part (buffer closed by a callback)
 *   irc_protocol_cb_366 (buffer closed by a callback)
 *   irc_server_check_away (buffer closed by a callback)
 *   irc_typing_send_to_targets (buffer closed by a callback)
 *
 * All channels are closed by a callback when a message is sent to the server.
 */

TEST(IrcProtocolWithServer, close_buffer_message_sent)
{
    struct
    {
        const char *command;           /* Command on buffer #test1 or name  */
                                       /* of the function called.           */
        int count_sent;                /* Number of messages sent.          */
        const char *last_sent;         /* Last message sent.                */
    } tests[] = {
        { "autorejoin", 1, "JOIN #test1" },
        { "check_away", 1, "WHO #test1" },
        { "typing", 1, "@+typing=active TAGMSG #test1" },
        { "366", 1, "MODE #test1" },
        { "/op * -yes", 1, "MODE #test1 +o alice" },
        { "/ban bob carl alice", 3, "MODE #test1 +b alice" },
        { "/mode +bb nick1!*@* nick2!*@*", 2, "MODE #test1 +b nick2!*@*" },
        { "/kickban bob bye", 2, "KICK #test1 bob :bye" },
        { "/invite nick1 nick2", 2, "INVITE nick2 #test1" },
        { "/part", 1, "PART #test1" },
        { NULL, 0, NULL },
    };
    struct t_irc_channel *ptr_channel;
    struct t_hook *hook, *hook_timer_rejoin;
    int i;

    SRV_INIT;
    RECV(":server 005 alice MODES=1 CHANMODES=b,k,l,imnt :are supported");
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_AWAY_CHECK],
                            "5", 1);
    config_file_option_set (
        ptr_server->options[IRC_SERVER_OPTION_AUTOJOIN_DYNAMIC], "on", 1);
    config_file_option_set (
        ptr_server->options[IRC_SERVER_OPTION_MSG_PART], "", 1);
    config_file_option_set (irc_config_look_typing_status_self, "on", 1);

    for (i = 0; tests[i].command; i++)
    {
        test_irc_open_buffers (ptr_server);
        ptr_channel = irc_channel_search (ptr_server, "#test1");
        CHECK(ptr_channel);
        arraylist_clear (sent_messages);
        test_irc_count_close = 0;
        hook = hook_signal (NULL, IRC_FAKE_SERVER ",irc_out_*",
                            &test_irc_signal_close_all_cb, ptr_server, NULL);
        if (strcmp (tests[i].command, "autorejoin") == 0)
        {
            hook_timer_rejoin = hook_timer (NULL, 3600 * 1000, 0, 1,
                                            &irc_channel_autorejoin_cb,
                                            ptr_channel, NULL);
            ptr_channel->hook_autorejoin = hook_timer_rejoin;
            irc_channel_autorejoin_cb (ptr_channel, NULL, 0);
            unhook (hook_timer_rejoin);
        }
        else if (strcmp (tests[i].command, "check_away") == 0)
        {
            irc_server_check_away (ptr_server);
        }
        else if (strcmp (tests[i].command, "typing") == 0)
        {
            ptr_server->typing_allowed = 1;
            hashtable_set (ptr_server->cap_list, "message-tags", NULL);
            ptr_channel->typing_state = IRC_CHANNEL_TYPING_STATE_ACTIVE;
            ptr_channel->typing_active_received = time (NULL);
            irc_typing_send_to_targets (ptr_server);
        }
        else if (strcmp (tests[i].command, "366") == 0)
        {
            hashtable_remove (ptr_channel->join_msg_received, "366");
            RECV(":server 366 alice #test1 :End of /NAMES list");
        }
        else
        {
            server_input_data ("irc." IRC_FAKE_SERVER ".#test1",
                               tests[i].command);
        }
        unhook (hook);
        /* Messages PART sent when buffers are closed are not counted. */
        if ((test_irc_count_close != tests[i].count_sent)
            || !arraylist_search (sent_messages, (void *)tests[i].last_sent,
                                  NULL, NULL)
            || ptr_server->channels)
        {
            FAIL(tests[i].command);
        }
    }

    config_file_option_reset (irc_config_look_typing_status_self, 1);
}

/*
 * Test functions:
 *   irc_command_mode_nicks (disconnection by a callback)
 *   irc_command_wallchops (disconnection by a callback)
 *
 * The callback disconnects from the server when a message is sent: channels
 * are still opened, but all nicks are removed.
 */

TEST(IrcProtocolWithServer, disconnect_message_sent)
{
    const char *commands[] = { "/op * -yes", "/wallchops test", NULL };
    struct t_irc_channel *ptr_channel;
    struct t_irc_nick *ptr_nick;
    struct t_hook *hook;
    int i;

    SRV_INIT;
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);

    for (i = 0; commands[i]; i++)
    {
        test_irc_open_buffers (ptr_server);
        RECV(":server 005 alice MODES=1 PREFIX=(ov)@+ :are supported");
        ptr_channel = irc_channel_search (ptr_server, "#test1");
        CHECK(ptr_channel);
        if (i == 1)
        {
            /* Command /wallchops sends a message to each op. */
            for (ptr_nick = ptr_channel->nicks; ptr_nick;
                 ptr_nick = ptr_nick->next_nick)
            {
                irc_nick_set_mode (ptr_server, ptr_channel, ptr_nick, 1, 'o');
            }
        }
        test_irc_count_close = 0;
        hook = hook_signal (NULL, IRC_FAKE_SERVER ",irc_out_*",
                            &test_irc_signal_disconnect_cb, ptr_server, NULL);
        server_input_data ("irc." IRC_FAKE_SERVER ".#test1", commands[i]);
        unhook (hook);
        LONGS_EQUAL(1, test_irc_count_close);
        LONGS_EQUAL(1, arraylist_size (sent_messages));
        LONGS_EQUAL(0, ptr_server->is_connected);
        POINTERS_EQUAL(ptr_channel, irc_channel_search (ptr_server, "#test1"));
        POINTERS_EQUAL(NULL, ptr_channel->nicks);
    }
}

/*
 * Test functions:
 *   irc_protocol_privmsg_display_channel_context
 *   irc_protocol_cb_privmsg (with client tag "+channel-context")
 */

TEST(IrcProtocolWithServer, privmsg_channel_context)
{
    struct t_irc_channel *ptr_channel, *ptr_pv;
    struct t_irc_ignore *ptr_ignore;
    struct t_hook *ptr_hook;
    int count_irc_pv;

    SRV_INIT_JOIN2;

    ptr_channel = ptr_server->channels;

    /* Tag on a message to channel: ignored */
    RECV("@+channel-context=#other :bob!user@host PRIVMSG #test :the message ");
    CHECK_CHAN("bob", "the message ",
               "irc_privmsg,irc_tag_+channel-context=#other,notify_message,"
               "prefix_nick_248,nick_bob,host_user@host,log1");

    /* Invalid channel name: message displayed in private buffer */
    RECV("@+channel-context=test :bob!user@host PRIVMSG alice :the message ");
    CHECK_PV_CLOSE("bob", "bob", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=test,"
                   "notify_private,prefix_nick_248,nick_bob,host_user@host,"
                   "log1");

    /* Empty channel name: message displayed in private buffer */
    RECV("@+channel-context= :bob!user@host PRIVMSG alice :the message ");
    CHECK_PV_CLOSE("bob", "bob", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=,"
                   "notify_private,prefix_nick_248,nick_bob,host_user@host,"
                   "log1");

    /* Channel not joined: message displayed in private buffer */
    RECV("@+channel-context=#zzz :bob!user@host PRIVMSG alice :the message ");
    CHECK_PV_CLOSE("bob", "bob", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=#zzz,"
                   "notify_private,prefix_nick_248,nick_bob,host_user@host,"
                   "log1");

    /* Message not sent to my nick: message displayed in private buffer */
    RECV("@+channel-context=#test :bob!user@host PRIVMSG $*.net :the message ");
    CHECK_PV_CLOSE("bob", "bob", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=#test,"
                   "notify_private,prefix_nick_248,nick_bob,host_user@host,"
                   "log1");

    /* Sender not on channel: message displayed in private buffer */
    RECV("@+channel-context=#test :carol!user@host PRIVMSG alice "
         ":the message ");
    CHECK_PV_CLOSE("carol", "carol", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=#test,"
                   "notify_private,prefix_nick_184,nick_carol,"
                   "host_user@host,log1");

    /* Sender ignored on channel: message displayed in private buffer */
    ptr_ignore = irc_ignore_new ("^bob$", IRC_FAKE_SERVER, "#test");
    CHECK(ptr_ignore);
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :the message ");
    CHECK_PV_CLOSE("bob", "bob", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=#test,"
                   "notify_private,prefix_nick_248,nick_bob,host_user@host,"
                   "log1");
    irc_ignore_free (ptr_ignore);

    /*
     * Sender on channel: message displayed on channel, not highlighted,
     * signal "irc_pv" sent
     */
    count_irc_pv = 0;
    ptr_hook = hook_signal (NULL, "irc_pv",
                            &test_irc_protocol_signal_irc_pv_cb,
                            &count_irc_pv, NULL);
    CHECK(ptr_hook);
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :the message ");
    CHECK_CHAN("bob -> alice", "the message ",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,notify_private,"
               "nick_bob,host_user@host,log1");
    LONGS_EQUAL(0, ptr_channel->buffer->own_lines->last_line->data->highlight);
    POINTERS_EQUAL(NULL, irc_channel_search (ptr_server, "bob"));
    LONGS_EQUAL(1, count_irc_pv);
    unhook (ptr_hook);

    /*
     * Message to channel then private message with tag from same nick:
     * the prefix of private message is never hidden or replaced
     * (option weechat.look.prefix_same_nick)
     */
    RECV(":bob!user@host PRIVMSG #test :public message ");
    RECV(":bob!user@host PRIVMSG #test :public message ");
    LONGS_EQUAL(1, gui_line_prefix_is_same_nick (
                    ptr_channel->buffer->own_lines->last_line, -1));
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :the message ");
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (
                    ptr_channel->buffer->own_lines->last_line, -1));
    RECV(":bob!user@host PRIVMSG #test :public message ");
    LONGS_EQUAL(0, gui_line_prefix_is_same_nick (
                    ptr_channel->buffer->own_lines->last_line, -1));

    /* Sender on channel, with highlight: message highlighted */
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :hello alice ");
    CHECK_CHAN("bob -> alice", "hello alice ",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,notify_private,"
               "nick_bob,host_user@host,log1");
    LONGS_EQUAL(1, ptr_channel->buffer->own_lines->last_line->data->highlight);

    /* Smart filtered join unmasked and nick speaking added */
    RECV(":dave!user@host JOIN #test");
    CHECK(hashtable_has_key (ptr_channel->join_smart_filtered, "dave"));
    POINTERS_EQUAL(NULL,
                   irc_channel_nick_speaking_time_search (ptr_server,
                                                          ptr_channel,
                                                          "dave", 0));
    RECV("@+channel-context=#test :dave!user@host PRIVMSG alice :the message ");
    CHECK_CHAN("dave -> alice", "the message ",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,notify_private,"
               "nick_dave,host_user@host,log1");
    CHECK(!hashtable_has_key (ptr_channel->join_smart_filtered, "dave"));
    CHECK(irc_channel_nick_speaking_time_search (ptr_server, ptr_channel,
                                                 "dave", 0));
    CHECK(ptr_channel->nicks_speaking[0]);
    CHECK(weelist_search (ptr_channel->nicks_speaking[0], "dave"));

    /* Sender on channel, with option irc.look.pv_tags set */
    config_file_option_set (irc_config_look_pv_tags, "notify_highlight", 1);
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :the message ");
    CHECK_CHAN("bob -> alice", "the message ",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,notify_highlight,"
               "nick_bob,host_user@host,log1");
    config_file_option_reset (irc_config_look_pv_tags, 1);

    /*
     * Private buffer already open: message displayed on channel, and typing
     * status of nick removed in private buffer
     */
    RECV(":bob!user@host PRIVMSG alice :private message ");
    ptr_pv = irc_channel_search (ptr_server, "bob");
    CHECK(ptr_pv);
    config_file_option_set (irc_config_look_typing_status_nicks, "on", 1);
    config_file_option_set (typing_config_look_enabled_nicks, "on", 1);
    RECV("@+typing=active :bob!user@host TAGMSG alice");
    CHECK(typing_status_nick_search (ptr_pv->buffer, "bob"));
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :the message ");
    POINTERS_EQUAL(NULL, typing_status_nick_search (ptr_pv->buffer, "bob"));
    config_file_option_reset (typing_config_look_enabled_nicks, 1);
    config_file_option_reset (irc_config_look_typing_status_nicks, 1);
    CHECK_CHAN("bob -> alice", "the message ",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,notify_private,"
               "nick_bob,host_user@host,log1");
    STRCMP_EQUAL("private message ",
                 ptr_pv->buffer->own_lines->last_line->data->message);
    gui_buffer_close (ptr_pv->buffer);

    /* CTCP: not displayed on channel */
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice "
         ":\001ACTION is testing\001");
    CHECK_PV_CLOSE("bob", " *", "bob is testing",
                   "irc_privmsg,irc_tag_+channel-context=#test,irc_action,"
                   "notify_private,nick_bob,host_user@host,log1");

    /*
     * Message from self nick
     * (case of bouncer or if echo-message capability is enabled).
     */
    RECV("@+channel-context=#test :alice!user@host PRIVMSG bob :the message ");
    CHECK_CHAN("alice -> bob", "the message ",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,self_msg,"
               "notify_none,no_highlight,nick_alice,host_user@host,log1");
    RECV("@+channel-context=#test :alice!user@host PRIVMSG nickserv "
         ":identify secret");
    CHECK_CHAN("alice -> nickserv", "identify ******",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,self_msg,"
               "notify_none,no_highlight,nick_alice,host_user@host,log1");

    /* Message from self nick with capability "echo-message" enabled */
    hashtable_set (ptr_server->cap_list, "echo-message", NULL);
    RECV("@+channel-context=#test :alice!user@host PRIVMSG bob :the message ");
    CHECK_CHAN("alice -> bob", "the message ",
               "irc_privmsg,irc_tag_+channel-context=#test,"
               "irc_channel_context,self_msg,"
               "notify_none,no_highlight,nick_alice,host_user@host,log1");
    POINTERS_EQUAL(NULL, irc_channel_search (ptr_server, "bob"));
    hashtable_remove (ptr_server->cap_list, "echo-message");

    /* Kicked from channel: messages displayed in private buffer */
    RECV(":bob!user@host KICK #test alice :bye");
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :the message ");
    CHECK_PV_CLOSE("bob", "bob", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=#test,"
                   "notify_private,prefix_nick_248,nick_bob,host_user@host,"
                   "log1");
    RECV("@+channel-context=#test :alice!user@host PRIVMSG bob :the message ");
    CHECK_PV_CLOSE("bob", "alice", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=#test,self_msg,"
                   "notify_none,no_highlight,prefix_nick_white,nick_alice,"
                   "host_user@host,log1");

    /* Join channel again */
    RECV(":alice!user@host JOIN #test");
    RECV(":bob!user@host JOIN #test");

    /* Channel parted: message displayed in private buffer */
    RECV(":alice!user@host PART #test");
    RECV("@+channel-context=#test :bob!user@host PRIVMSG alice :the message ");
    CHECK_PV_CLOSE("bob", "bob", "the message ",
                   "irc_privmsg,irc_tag_+channel-context=#test,"
                   "notify_private,prefix_nick_248,nick_bob,host_user@host,"
                   "log1");
}

/*
 * Test functions:
 *   irc_protocol_cb_privmsg (CTCP with custom reply)
 */

TEST(IrcProtocolWithServer, privmsg_ctcp_custom_reply)
{
    struct t_config_option *ptr_option;

    SRV_INIT_JOIN2;

    config_file_option_set_with_string ("irc.ctcp.ping",
                                        "${ctcp_args} (${ctcp_nick})");
    config_file_option_set_with_string ("irc.ctcp.test",
                                        "[${ctcp_args}] [${ctcp_nick}]");

    /* CTCP PING with custom reply */
    RECV(":bob!user@host PRIVMSG alice :\001PING 1703496549 905284\001");
    CHECK_SENT("NOTICE bob :\001PING 1703496549 905284 (bob)\001");

    /* custom CTCP, without arguments */
    RECV(":bob!user@host PRIVMSG alice :\001TEST\001");
    CHECK_SENT("NOTICE bob :\001TEST [] [bob]\001");

    /* custom CTCP, with arguments */
    RECV(":bob!user@host PRIVMSG #test :\001TEST a b c\001");
    CHECK_SENT("NOTICE bob :\001TEST [a b c] [bob]\001");

    /* custom CTCP, arguments are not evaluated */
    RECV(":bob!user@host PRIVMSG alice :\001TEST ${version} ${ctcp_nick}\001");
    CHECK_SENT("NOTICE bob :\001TEST [${version} ${ctcp_nick}] [bob]\001");

    config_file_search_with_string ("irc.ctcp.ping", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.test", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
}

/*
 * Test functions:
 *   irc_protocol_cb_quit
 */

TEST(IrcProtocolWithServer, quit)
{
    struct t_irc_channel *ptr_channel;

    SRV_INIT_JOIN;

    /* Missing nick */
    RECV("QUIT");
    CHECK_ERROR_NICK("quit");

    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    CHECK_PV("bob", "bob", "hi Alice!",
             "irc_privmsg,notify_private,prefix_nick_248,nick_bob,"
             "host_user@host,log1");

    ptr_channel = ptr_server->channels;

    /* Without quit message */
    RECV(":bob!user@host JOIN #test");
    RECV(":bob!user@host QUIT");
    CHECK_CHAN("<--", "bob (user@host) has quit",
               "irc_quit,irc_smart_filter,nick_bob,host_user@host,log4");
    LONGS_EQUAL(1, ptr_channel->nicks_count);
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick);

    /* Without quit message (but empty trailing parameter) */
    RECV(":bob!user@host JOIN #test");
    RECV(":bob!user@host QUIT :");
    CHECK_CHAN("<--", "bob (user@host) has quit",
               "irc_quit,irc_smart_filter,nick_bob,host_user@host,log4");
    LONGS_EQUAL(1, ptr_channel->nicks_count);
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick);

    /* With quit message */
    RECV(":bob!user@host JOIN #test");
    RECV(":bob!user@host QUIT :\002quit message ");
    CHECK_CHAN("<--", "bob (user@host) has quit (quit message )",
               "irc_quit,irc_smart_filter,nick_bob,host_user@host,log4");
    LONGS_EQUAL(1, ptr_channel->nicks_count);
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick);

    /* With quit message */
    RECV(":bob!user_\00304red@host_\00304red JOIN #test");
    RECV(":bob!user_\00304red@host_\00304red QUIT :\002quit message ");
    CHECK_CHAN("<--", "bob (user_red@host_red) has quit (quit message )",
               "irc_quit,irc_smart_filter,nick_bob,host_user_\00304red@host_\00304red,log4");
    LONGS_EQUAL(1, ptr_channel->nicks_count);
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick);
    RECV(":bob!user_\00304red@host_\00304red JOIN #test");
    CHECK_PV("bob", "-->", "bob (user_red@host_red) is back on server",
             "irc_nick_back,nick_bob,host_user_\00304red@host_\00304red,log4");
    RECV(":bob!user_\00304red@host_\00304red QUIT :\002quit message ");

    /* Quit with option irc.look.display_host_quit set to off */
    config_file_option_set (irc_config_look_display_host_quit, "off", 1);
    RECV(":bob!user@host JOIN #test");
    RECV(":bob!user@host QUIT :\002quit message ");
    CHECK_CHAN("<--", "bob has quit (quit message )",
               "irc_quit,irc_smart_filter,nick_bob,host_user@host,log4");
    config_file_option_reset (irc_config_look_display_host_quit, 1);
}

/*
 * Test functions:
 *   irc_protocol_cb_setname (without setname capability)
 */

TEST(IrcProtocolWithServer, setname_without_setname_cap)
{
    struct t_irc_nick *ptr_nick;

    SRV_INIT_JOIN2;

    ptr_nick = ptr_server->channels->nicks;

    STRCMP_EQUAL(NULL, ptr_nick->realname);

    /* Not enough parameters */
    RECV(":alice!user@host SETNAME");
    CHECK_ERROR_PARAMS("setname", 0, 1);

    /* Missing nick */
    RECV("SETNAME :new bob realname");
    CHECK_ERROR_NICK("setname");

    STRCMP_EQUAL(NULL, ptr_nick->realname);

    /* Real name of "bob" has changed */
    RECV(":bob!user@host SETNAME :\002new bob realname ");
    CHECK_CHAN("--", "bob has changed real name to \"new bob realname \"",
               "irc_setname,irc_smart_filter,nick_bob,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->realname);

    /* Self real name has changed */
    RECV(":alice!user@host SETNAME :\002new alice realname ");
    CHECK_SRV("--", "Your real name has been set to \"new alice realname \"",
              "irc_setname,nick_alice,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_nick->realname);
}

/*
 * Test functions:
 *   irc_protocol_cb_setname (with setname capability)
 */

TEST(IrcProtocolWithServer, setname_with_setname_cap)
{
    struct t_irc_nick *ptr_nick, *ptr_nick2;

    /* Assume "setname" capability is enabled in server */
    hashtable_set (ptr_server->cap_list, "setname", NULL);

    SRV_INIT_JOIN2;

    ptr_nick = ptr_server->channels->nicks;
    ptr_nick2 = ptr_server->channels->last_nick;

    STRCMP_EQUAL(NULL, ptr_nick->realname);

    /* Real name of "bob" has changed */
    RECV(":bob!user@host SETNAME :\002new bob realname ");
    CHECK_CHAN("--", "bob has changed real name to \"new bob realname \"",
               "irc_setname,irc_smart_filter,nick_bob,host_user@host,log3");
    STRCMP_EQUAL("\002new bob realname ", ptr_nick2->realname);

    /* Self real name has changed */
    RECV(":alice!user@host SETNAME :new realname");
    CHECK_SRV("--", "Your real name has been set to \"new realname\"",
              "irc_setname,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("new realname", ptr_nick->realname);

    /* Self real name has changed */
    RECV(":alice!user@host SETNAME :new realname2");
    CHECK_SRV("--", "Your real name has been set to \"new realname2\"",
              "irc_setname,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("new realname2", ptr_nick->realname);

    hashtable_remove (ptr_server->cap_list, "setname");
}

/*
 * Test functions:
 *   irc_protocol_cb_tagmsg
 */

TEST(IrcProtocolWithServer, tagmsg)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_typing_status *ptr_typing_status;

    SRV_INIT_JOIN2;

    /* Not enough parameters */
    RECV(":bob!user@host TAGMSG");
    CHECK_ERROR_PARAMS("tagmsg", 0, 1);

    /* No tags */
    RECV(":bob!user@host TAGMSG #test");
    CHECK_NO_MSG;
    RECV(":bob!user@host TAGMSG :#test");
    CHECK_NO_MSG;

    /* With tags */
    RECV("@tag1=123;tag2=456 :bob!user@host TAGMSG #test ");
    CHECK_NO_MSG;
    RECV("@tag1=123;tag2=456 :bob!user@host TAGMSG :#test ");
    CHECK_NO_MSG;

    /* Check typing status */
    ptr_buffer = ptr_server->channels->buffer;

    config_file_option_set (irc_config_look_typing_status_nicks, "on", 1);
    config_file_option_set (typing_config_look_enabled_nicks, "on", 1);

    POINTERS_EQUAL(NULL, typing_status_nick_search (ptr_buffer, "bob"));

    RECV("@+typing=active :bob!user@host TAGMSG #test ");
    ptr_typing_status = typing_status_nick_search (ptr_buffer, "bob");
    CHECK(ptr_typing_status);
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, ptr_typing_status->state);

    RECV("@+typing=paused :bob!user@host TAGMSG : #test ");
    ptr_typing_status = typing_status_nick_search (ptr_buffer, "bob");
    CHECK(ptr_typing_status);
    LONGS_EQUAL(TYPING_STATUS_STATE_PAUSED, ptr_typing_status->state);

    RECV("@+typing=done :bob!user@host TAGMSG #test ");
    POINTERS_EQUAL(NULL, typing_status_nick_search (ptr_buffer, "bob"));

    config_file_option_reset (typing_config_look_enabled_nicks, 1);
    config_file_option_reset (irc_config_look_typing_status_nicks, 1);
}

/*
 * Test functions:
 *   irc_protocol_cb_topic
 */

TEST(IrcProtocolWithServer, topic)
{
    struct t_irc_channel *ptr_channel;

    SRV_INIT_JOIN;

    ptr_channel = ptr_server->channels;
    STRCMP_EQUAL(NULL, ptr_channel->topic);

    /* Not enough parameters */
    RECV(":alice!user@host TOPIC");
    CHECK_ERROR_PARAMS("topic", 0, 1);

    /* Missing nick */
    RECV("TOPIC #test :new topic");
    CHECK_ERROR_NICK("topic");

    STRCMP_EQUAL(NULL, ptr_channel->topic);

    /* Not a channel */
    RECV(":alice!user@host TOPIC bob");
    CHECK_SRV("=!=", "irc: \"topic\" command received without channel", "");

    /* Empty topic */
    RECV(":alice!user@host TOPIC #test");
    CHECK_CHAN("--", "alice has unset topic for #test",
               "irc_topic,nick_alice,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_channel->topic);

    /* Empty topic (with empty trailing parameter) */
    RECV(":alice!user@host TOPIC #test :");
    CHECK_CHAN("--", "alice has unset topic for #test",
               "irc_topic,nick_alice,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_channel->topic);

    /* New topic */
    RECV(":alice!user@host TOPIC #test :\002new topic ");
    CHECK_CHAN("--", "alice has changed topic for #test to \"new topic \"",
               "irc_topic,nick_alice,host_user@host,log3");
    STRCMP_EQUAL("\002new topic ", ptr_channel->topic);

    /* Another new topic */
    RECV(":alice!user_\00304red@host_\00304red TOPIC #test :\00304another new topic ");
    CHECK_CHAN("--",
               "alice has changed topic for #test from "
               "\"new topic \" to \"another new topic \"",
               "irc_topic,nick_alice,host_user_\00304red@host_\00304red,log3");
    STRCMP_EQUAL("\00304another new topic ", ptr_channel->topic);

    /* Empty topic */
    RECV(":alice!user@host TOPIC #test");
    CHECK_CHAN("--",
               "alice has unset topic for #test (old topic: "
               "\"another new topic \")",
               "irc_topic,nick_alice,host_user@host,log3");
    STRCMP_EQUAL(NULL, ptr_channel->topic);
}

/*
 * Test functions:
 *   irc_protocol_cb_wallops
 */

TEST(IrcProtocolWithServer, wallops)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":alice!user@host WALLOPS");
    CHECK_ERROR_PARAMS("wallops", 0, 1);

    RECV(":alice!user@host WALLOPS message ");
    CHECK_SRV("--", "Wallops from alice (user@host): message",
              "irc_wallops,notify_private,nick_alice,host_user@host,log3");

    RECV(":alice!user@host WALLOPS :\002message from admin ");
    CHECK_SRV("--", "Wallops from alice (user@host): message from admin ",
              "irc_wallops,notify_private,nick_alice,host_user@host,log3");

    /* Wallops with option irc.look.display_host_wallops set to off */
    config_file_option_set (irc_config_look_display_host_wallops, "off", 1);
    RECV(":alice!user@host WALLOPS :message from admin ");
    CHECK_SRV("--", "Wallops from alice: message from admin ",
              "irc_wallops,notify_private,nick_alice,host_user@host,log3");
    config_file_option_reset (irc_config_look_display_host_wallops, 1);
}

/*
 * Test functions:
 *   irc_protocol_cb_warn
 */

TEST(IrcProtocolWithServer, warn)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server WARN");
    CHECK_ERROR_PARAMS("warn", 0, 2);
    RECV(":server WARN *");
    CHECK_ERROR_PARAMS("warn", 1, 2);
    RECV(":server WARN COMMAND");
    CHECK_ERROR_PARAMS("warn", 1, 2);

    RECV(":server WARN * TEST");
    CHECK_SRV("=!=", "Warning: [] TEST", "irc_warn,nick_server,log3");
    RECV(":server WARN * TEST : \002the message ");
    CHECK_SRV("=!=", "Warning: [TEST]  the message ", "irc_warn,nick_server,log3");
    RECV(":server WARN * TEST TEST2");
    CHECK_SRV("=!=", "Warning: [TEST] TEST2", "irc_warn,nick_server,log3");
    RECV(":server WARN * TEST TEST2 :the message");
    CHECK_SRV("=!=", "Warning: [TEST TEST2] the message", "irc_warn,nick_server,log3");

    RECV(":server WARN COMMAND TEST");
    CHECK_SRV("=!=", "Warning: COMMAND [] TEST", "irc_warn,nick_server,log3");
    RECV(":server WARN COMMAND TEST :the message");
    CHECK_SRV("=!=", "Warning: COMMAND [TEST] the message", "irc_warn,nick_server,log3");
    RECV(":server WARN COMMAND TEST TEST2");
    CHECK_SRV("=!=", "Warning: COMMAND [TEST] TEST2", "irc_warn,nick_server,log3");
    RECV(":server WARN COMMAND TEST TEST2 :the message");
    CHECK_SRV("=!=", "Warning: COMMAND [TEST TEST2] the message",
              "irc_warn,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_001 (connected to IRC server, empty)
 */

TEST(IrcProtocolWithServer, 001_empty)
{
    LONGS_EQUAL(0, ptr_server->is_connected);
    STRCMP_EQUAL("nick1", ptr_server->nick);

    /* Not enough parameters */
    RECV(":server 001");
    CHECK_ERROR_PARAMS("001", 0, 1);

    /*
     * Connection timer removed, away message set again, user mode set,
     * command and auto-join delayed.
     */
    ptr_server->hook_timer_connection = hook_timer (
        NULL, 60000, 0, 1, &test_irc_protocol_timer_cb, NULL, NULL);
    ptr_server->away_message = strdup ("gone");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".usermode +iR");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".command "
                   "\"/query remote_nick\"");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".command_delay "
                   "30");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".autojoin "
                   "\"#autojoin1\"");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".autojoin_delay "
                   "30");

    RECV(":server 001 alice");
    CHECK_SRV("--", "", "irc_001,irc_numeric,nick_server,log3");
    LONGS_EQUAL(1, ptr_server->is_connected);
    STRCMP_EQUAL("alice", ptr_server->nick);
    POINTERS_EQUAL(NULL, ptr_server->hook_timer_connection);
    CHECK_SENT("AWAY :gone");
    CHECK_SENT("MODE alice +iR");
    CHECK(ptr_server->command_time > 0);
    CHECK(ptr_server->autojoin_time > 0);
    POINTERS_EQUAL(NULL, ptr_server->channels);
}

/*
 * Test functions:
 *   irc_protocol_cb_001 (connected to IRC server, welcome message)
 */

TEST(IrcProtocolWithServer, 001_welcome)
{
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".autojoin \"#autojoin1\"");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".command "
                   "\"/join #test1;/join #test2;/query remote_nick\"");
    LONGS_EQUAL(0, ptr_server->is_connected);
    STRCMP_EQUAL("nick1", ptr_server->nick);

    RECV(":server 001 alice : Welcome on this server, alice! ");
    CHECK_SRV("--", " Welcome on this server, alice! ",
              "irc_001,irc_numeric,nick_server,log3");

    LONGS_EQUAL(1, ptr_server->is_connected);
    STRCMP_EQUAL("alice", ptr_server->nick);
    CHECK(ptr_server->channels);
    STRCMP_EQUAL("remote_nick", ptr_server->channels->name);
}

/*
 * Test functions:
 *   irc_protocol_cb_005 (infos from server, empty)
 */

TEST(IrcProtocolWithServer, 005_empty)
{
    SRV_INIT;

    STRCMP_EQUAL(NULL, ptr_server->prefix_modes);
    STRCMP_EQUAL(NULL, ptr_server->prefix_chars);

    RECV(":server 005 alice TEST=A");
    CHECK_SRV("--", "TEST=A", "irc_005,irc_numeric,nick_server,log3");

    STRCMP_EQUAL(NULL, ptr_server->prefix_modes);
    STRCMP_EQUAL(NULL, ptr_server->prefix_chars);
}

/*
 * Test functions:
 *   irc_protocol_cb_005 (infos from server, full)
 */

TEST(IrcProtocolWithServer, 005_full)
{
    SRV_INIT;

    STRCMP_EQUAL(NULL, ptr_server->prefix_modes);
    STRCMP_EQUAL(NULL, ptr_server->prefix_chars);
    LONGS_EQUAL(0, ptr_server->msg_max_length);
    LONGS_EQUAL(0, ptr_server->nick_max_length);
    LONGS_EQUAL(0, ptr_server->user_max_length);
    LONGS_EQUAL(0, ptr_server->host_max_length);
    LONGS_EQUAL(0, ptr_server->casemapping);
    STRCMP_EQUAL(NULL, ptr_server->chantypes);
    STRCMP_EQUAL(NULL, ptr_server->chanmodes);
    LONGS_EQUAL(0, ptr_server->monitor);
    LONGS_EQUAL(IRC_SERVER_UTF8MAPPING_NONE, ptr_server->utf8mapping);
    LONGS_EQUAL(0, ptr_server->utf8only);
    STRCMP_EQUAL(NULL, ptr_server->isupport);

    RECV(":server 005 alice " IRC_MSG_005 " : are supported ");
    CHECK_SRV("--", IRC_MSG_005 "  are supported ",
              "irc_005,irc_numeric,nick_server,log3");

    STRCMP_EQUAL("ohv", ptr_server->prefix_modes);
    STRCMP_EQUAL("@%+", ptr_server->prefix_chars);
    LONGS_EQUAL(4096, ptr_server->msg_max_length);
    LONGS_EQUAL(30, ptr_server->nick_max_length);
    LONGS_EQUAL(16, ptr_server->user_max_length);
    LONGS_EQUAL(32, ptr_server->host_max_length);
    LONGS_EQUAL(1, ptr_server->casemapping);
    STRCMP_EQUAL("#", ptr_server->chantypes);
    STRCMP_EQUAL("eIbq,k,flj,CFLMPQScgimnprstuz", ptr_server->chanmodes);
    LONGS_EQUAL(100, ptr_server->monitor);
    LONGS_EQUAL(IRC_SERVER_UTF8MAPPING_RFC8265, ptr_server->utf8mapping);
    LONGS_EQUAL(1, ptr_server->utf8only);
    STRCMP_EQUAL(IRC_MSG_005, ptr_server->isupport);

    /* Check that realloc of info is OK if we receive the message again. */
    RECV(":server 005 alice " IRC_MSG_005 " :are supported");
    CHECK_SRV("--", IRC_MSG_005 " are supported",
              "irc_005,irc_numeric,nick_server,log3");

    STRCMP_EQUAL("ohv", ptr_server->prefix_modes);
    STRCMP_EQUAL("@%+", ptr_server->prefix_chars);
    LONGS_EQUAL(4096, ptr_server->msg_max_length);
    LONGS_EQUAL(30, ptr_server->nick_max_length);
    LONGS_EQUAL(16, ptr_server->user_max_length);
    LONGS_EQUAL(32, ptr_server->host_max_length);
    LONGS_EQUAL(1, ptr_server->casemapping);
    STRCMP_EQUAL("#", ptr_server->chantypes);
    STRCMP_EQUAL("eIbq,k,flj,CFLMPQScgimnprstuz", ptr_server->chanmodes);
    LONGS_EQUAL(100, ptr_server->monitor);
    LONGS_EQUAL(IRC_SERVER_UTF8MAPPING_RFC8265, ptr_server->utf8mapping);
    LONGS_EQUAL(1, ptr_server->utf8only);
    STRCMP_EQUAL(IRC_MSG_005 " " IRC_MSG_005, ptr_server->isupport);
}

/*
 * Test functions:
 *   irc_protocol_cb_005 (local variable "irc_clienttagdeny" in buffers)
 */

TEST(IrcProtocolWithServer, 005_clienttagdeny_localvar)
{
    struct t_irc_channel *ptr_channel;

    SRV_INIT_JOIN;

    ptr_channel = ptr_server->channels;
    CHECK(ptr_channel);

    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_server->buffer,
                                          "localvar_irc_clienttagdeny"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_irc_clienttagdeny"));

    RECV(":server 005 alice CLIENTTAGDENY=*,-draft/react :are supported");
    STRCMP_EQUAL("*,-draft/react",
                 gui_buffer_get_string (ptr_server->buffer,
                                        "localvar_irc_clienttagdeny"));
    STRCMP_EQUAL("*,-draft/react",
                 gui_buffer_get_string (ptr_channel->buffer,
                                        "localvar_irc_clienttagdeny"));

    RECV(":server 005 alice CLIENTTAGDENY= :are supported");
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_server->buffer,
                                          "localvar_irc_clienttagdeny"));
    POINTERS_EQUAL(NULL,
                   gui_buffer_get_string (ptr_channel->buffer,
                                          "localvar_irc_clienttagdeny"));
}

/*
 * Test functions:
 *   irc_protocol_cb_005 (accumulated ISUPPORT is bounded)
 */

TEST(IrcProtocolWithServer, 005_limit)
{
    char str_msg[4096], str_value[3500];
    size_t length1, length2;
    int i, count;

    SRV_INIT;

    memset (str_value, 'X', sizeof (str_value) - 1);
    str_value[sizeof (str_value) - 1] = '\0';
    snprintf (str_msg, sizeof (str_msg),
              ":server 005 alice TEST=%s :are supported", str_value);

    /*
     * Flood the server with "005" messages: send a bit more than needed to
     * reach the maximum length of the accumulated ISUPPORT data.
     */
    count = (IRC_SERVER_ISUPPORT_MAX_LENGTH / (sizeof (str_value) - 1)) + 2;
    for (i = 0; i < count; i++)
    {
        server_recv (str_msg);
    }
    CHECK(ptr_server->isupport);
    length1 = strlen (ptr_server->isupport);

    /* The accumulated ISUPPORT data must be bounded. */
    CHECK(length1 <= IRC_SERVER_ISUPPORT_MAX_LENGTH + sizeof (str_value));

    /* Receiving more "005" messages must not grow it any further. */
    for (i = 0; i < 5; i++)
    {
        server_recv (str_msg);
    }
    length2 = strlen (ptr_server->isupport);
    LONGS_EQUAL(length1, length2);
}

/*
 * Test functions:
 *   irc_protocol_cb_005 (infos from server, multiple messages)
 */

TEST(IrcProtocolWithServer, 005_multiple_messages)
{
    SRV_INIT;

    STRCMP_EQUAL(NULL, ptr_server->prefix_modes);
    STRCMP_EQUAL(NULL, ptr_server->prefix_chars);
    LONGS_EQUAL(0, ptr_server->host_max_length);
    STRCMP_EQUAL(NULL, ptr_server->isupport);

    RECV(":server 005 alice PREFIX=(ohv)@%+ :are supported");
    CHECK_SRV("--", "PREFIX=(ohv)@%+ are supported",
              "irc_005,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("ohv", ptr_server->prefix_modes);
    STRCMP_EQUAL("@%+", ptr_server->prefix_chars);
    STRCMP_EQUAL("PREFIX=(ohv)@%+", ptr_server->isupport);

    RECV(":server 005 alice HOSTLEN=24 :are supported");
    CHECK_SRV("--", "HOSTLEN=24 are supported",
              "irc_005,irc_numeric,nick_server,log3");
    LONGS_EQUAL(24, ptr_server->host_max_length);
    STRCMP_EQUAL("PREFIX=(ohv)@%+ HOSTLEN=24", ptr_server->isupport);
}

/*
 * Test functions:
 *   irc_protocol_cb_005 (empty PREFIX before a reconnection)
 */

TEST(IrcProtocolWithServer, 005_prefix_empty_reconnect)
{
    struct t_irc_channel *ptr_channel;
    struct t_irc_nick *ptr_nick;

    LONGS_EQUAL(0, ptr_server->is_connected);

    /* Join a channel before the message 001. */
    RECV(":nick1!user@host JOIN #test");
    ptr_channel = irc_channel_search (ptr_server, "#test");
    CHECK(ptr_channel);
    ptr_nick = irc_nick_search (ptr_server, ptr_channel, "nick1");
    CHECK(ptr_nick);
    STRCMP_EQUAL("  ", ptr_nick->prefixes);

    /* Empty PREFIX: nick prefixes are truncated. */
    RECV(":server 005 nick1 PREFIX=() :are supported");
    STRCMP_EQUAL("", ptr_server->prefix_modes);
    STRCMP_EQUAL("", ptr_server->prefix_chars);
    STRCMP_EQUAL("", ptr_nick->prefixes);

    /* Disconnection before the message 001: channels and nicks are kept. */
    irc_server_disconnect (ptr_server, 0, 0);
    LONGS_EQUAL(0, ptr_server->is_connected);
    STRCMP_EQUAL(NULL, ptr_server->prefix_modes);
    STRCMP_EQUAL(NULL, ptr_server->prefix_chars);
    POINTERS_EQUAL(ptr_channel, irc_channel_search (ptr_server, "#test"));
    POINTERS_EQUAL(ptr_nick, irc_nick_search (ptr_server, ptr_channel, "nick1"));
    STRCMP_EQUAL("  ", ptr_nick->prefixes);

    /* Reconnection: default prefixes are used. */
    LONGS_EQUAL(1, irc_server_connect (ptr_server));
    STRCMP_EQUAL(NULL, ptr_server->prefix_modes);
    STRCMP_EQUAL(NULL, ptr_server->prefix_chars);
    STRCMP_EQUAL("  ", ptr_nick->prefixes);

    RECV(":server 353 nick1 = #test :+nick1");
    ptr_nick = irc_nick_search (ptr_server, ptr_channel, "nick1");
    CHECK(ptr_nick);
    STRCMP_EQUAL(" +", ptr_nick->prefixes);
    STRCMP_EQUAL("+", ptr_nick->prefix);
}

/*
 * Test functions:
 *   irc_protocol_cb_008 (server notice mask)
 */

TEST(IrcProtocolWithServer, 008)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 008");
    CHECK_ERROR_PARAMS("008", 0, 2);
    RECV(":server 008 alice");
    CHECK_ERROR_PARAMS("008", 1, 2);

    RECV(":server 008 alice +Zbfkrsuy : \002Server notice mask ");
    CHECK_SRV("--",
              "Server notice mask for alice: +Zbfkrsuy  Server notice mask ",
              "irc_008,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_221 (user mode string)
 */

TEST(IrcProtocolWithServer, 221)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 221");
    CHECK_ERROR_PARAMS("221", 0, 2);
    RECV(":server 221 alice");
    CHECK_ERROR_PARAMS("221", 1, 2);

    STRCMP_EQUAL(NULL, ptr_server->nick_modes);

    RECV(":server 221 alice : +abc ");
    CHECK_SRV("--", "User mode for alice is [ +abc ]",
              "irc_221,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("abc", ptr_server->nick_modes);

    RECV(":server 221 alice :-abc");
    CHECK_SRV("--", "User mode for alice is [-abc]",
              "irc_221,irc_numeric,nick_server,log3");
    STRCMP_EQUAL(NULL, ptr_server->nick_modes);
}

/*
 * Test functions:
 *   irc_protocol_cb_whois_nick_msg
 *
 * Messages:
 *   223: whois (charset is)
 *   264: whois (is using encrypted connection)
 *   275: whois (secure connection)
 *   276: whois (has client certificate fingerprint)
 *   307: whois (registered nick)
 *   310: whois (help mode)
 *   313: whois (operator)
 *   318: whois (end)
 *   319: whois (channels)
 *   320: whois (identified user)
 *   326: whois (has oper privs)
 *   335: whois (is a bot on)
 *   337: whois ((is hiding idle time)
 *   378: whois (connecting from)
 *   379: whois (using modes)
 *   671: whois (secure connection)
 */

TEST(IrcProtocolWithServer, whois_nick_msg)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 223");
    CHECK_ERROR_PARAMS("223", 0, 2);
    RECV(":server 223 alice");
    CHECK_ERROR_PARAMS("223", 1, 2);
    RECV(":server 264");
    CHECK_ERROR_PARAMS("264", 0, 2);
    RECV(":server 264 alice");
    CHECK_ERROR_PARAMS("264", 1, 2);
    RECV(":server 275");
    CHECK_ERROR_PARAMS("275", 0, 2);
    RECV(":server 275 alice");
    CHECK_ERROR_PARAMS("275", 1, 2);
    RECV(":server 276");
    CHECK_ERROR_PARAMS("276", 0, 2);
    RECV(":server 276 alice");
    CHECK_ERROR_PARAMS("276", 1, 2);
    RECV(":server 307");
    CHECK_ERROR_PARAMS("307", 0, 2);
    RECV(":server 307 alice");
    CHECK_ERROR_PARAMS("307", 1, 2);
    RECV(":server 310");
    CHECK_ERROR_PARAMS("310", 0, 2);
    RECV(":server 310 alice");
    CHECK_ERROR_PARAMS("310", 1, 2);
    RECV(":server 313");
    CHECK_ERROR_PARAMS("313", 0, 2);
    RECV(":server 313 alice");
    CHECK_ERROR_PARAMS("313", 1, 2);
    RECV(":server 318");
    CHECK_ERROR_PARAMS("318", 0, 2);
    RECV(":server 318 alice");
    CHECK_ERROR_PARAMS("318", 1, 2);
    RECV(":server 319");
    CHECK_ERROR_PARAMS("319", 0, 2);
    RECV(":server 319 alice");
    CHECK_ERROR_PARAMS("319", 1, 2);
    RECV(":server 320");
    CHECK_ERROR_PARAMS("320", 0, 2);
    RECV(":server 320 alice");
    CHECK_ERROR_PARAMS("320", 1, 2);
    RECV(":server 326");
    CHECK_ERROR_PARAMS("326", 0, 2);
    RECV(":server 326 alice");
    CHECK_ERROR_PARAMS("326", 1, 2);
    RECV(":server 335");
    CHECK_ERROR_PARAMS("335", 0, 2);
    RECV(":server 335 alice");
    CHECK_ERROR_PARAMS("335", 1, 2);
    RECV(":server 337");
    CHECK_ERROR_PARAMS("337", 0, 2);
    RECV(":server 337 alice");
    CHECK_ERROR_PARAMS("337", 1, 2);
    RECV(":server 378");
    CHECK_ERROR_PARAMS("378", 0, 2);
    RECV(":server 378 alice");
    CHECK_ERROR_PARAMS("378", 1, 2);
    RECV(":server 379");
    CHECK_ERROR_PARAMS("379", 0, 2);
    RECV(":server 379 alice");
    CHECK_ERROR_PARAMS("379", 1, 2);
    RECV(":server 671");
    CHECK_ERROR_PARAMS("671", 0, 2);
    RECV(":server 671 alice");
    CHECK_ERROR_PARAMS("671", 1, 2);

    RECV(":server 223 alice bob UTF-8");
    CHECK_SRV("--", "[bob] UTF-8", "irc_223,irc_numeric,nick_server,log3");
    RECV(":server 223 alice bob :UTF-8");
    CHECK_SRV("--", "[bob] UTF-8", "irc_223,irc_numeric,nick_server,log3");
    RECV(":server 223 alice bob : UTF-8 ");
    CHECK_SRV("--", "[bob]  UTF-8 ", "irc_223,irc_numeric,nick_server,log3");
    RECV(":server 223 alice bob");
    CHECK_SRV("--", "bob", "irc_223,irc_numeric,nick_server,log3");
    RECV(":server 264 alice bob : \002is using encrypted connection ");
    CHECK_SRV("--", "[bob]  is using encrypted connection ",
              "irc_264,irc_numeric,nick_server,log3");
    RECV(":server 264 alice bob");
    CHECK_SRV("--", "bob", "irc_264,irc_numeric,nick_server,log3");
    RECV(":server 275 alice bob : is using secure connection ");
    CHECK_SRV("--", "[bob]  is using secure connection ",
              "irc_275,irc_numeric,nick_server,log3");
    RECV(":server 275 alice bob");
    CHECK_SRV("--", "bob", "irc_275,irc_numeric,nick_server,log3");
    RECV(":server 276 alice bob : has client certificate fingerprint ");
    CHECK_SRV("--", "[bob]  has client certificate fingerprint ",
              "irc_276,irc_numeric,nick_server,log3");
    RECV(":server 276 alice bob");
    CHECK_SRV("--", "bob", "irc_276,irc_numeric,nick_server,log3");
    RECV(":server 307 alice bob : registered nick ");
    CHECK_SRV("--", "[bob]  registered nick ", "irc_307,irc_numeric,nick_server,log3");
    RECV(":server 307 alice bob");
    CHECK_SRV("--", "bob", "irc_307,irc_numeric,nick_server,log3");
    RECV(":server 310 alice bob : help mode ");
    CHECK_SRV("--", "[bob]  help mode ", "irc_310,irc_numeric,nick_server,log3");
    RECV(":server 310 alice bob");
    CHECK_SRV("--", "bob", "irc_310,irc_numeric,nick_server,log3");
    RECV(":server 313 alice bob : operator ");
    CHECK_SRV("--", "[bob]  operator ", "irc_313,irc_numeric,nick_server,log3");
    RECV(":server 313 alice bob");
    CHECK_SRV("--", "bob", "irc_313,irc_numeric,nick_server,log3");
    RECV(":server 318 alice bob : end ");
    CHECK_SRV("--", "[bob]  end ", "irc_318,irc_numeric,nick_server,log3");
    RECV(":server 318 alice bob");
    CHECK_SRV("--", "bob", "irc_318,irc_numeric,nick_server,log3");
    RECV(":server 319 alice bob : channels ");
    CHECK_SRV("--", "[bob]  channels ", "irc_319,irc_numeric,nick_server,log3");
    RECV(":server 319 alice bob");
    CHECK_SRV("--", "bob", "irc_319,irc_numeric,nick_server,log3");
    RECV(":server 320 alice bob : identified user ");
    CHECK_SRV("--", "[bob]  identified user ", "irc_320,irc_numeric,nick_server,log3");
    RECV(":server 320 alice bob");
    CHECK_SRV("--", "bob", "irc_320,irc_numeric,nick_server,log3");
    RECV(":server 326 alice bob : has oper privs ");
    CHECK_SRV("--", "[bob]  has oper privs ", "irc_326,irc_numeric,nick_server,log3");
    RECV(":server 326 alice bob");
    CHECK_SRV("--", "bob", "irc_326,irc_numeric,nick_server,log3");
    RECV(":server 335 alice bob : is a bot ");
    CHECK_SRV("--", "[bob]  is a bot ", "irc_335,irc_numeric,nick_server,log3");
    RECV(":server 335 alice bob");
    CHECK_SRV("--", "bob", "irc_335,irc_numeric,nick_server,log3");
    RECV(":server 337 alice bob : is hiding their idle time ");
    CHECK_SRV("--", "[bob]  is hiding their idle time ", "irc_337,irc_numeric,nick_server,log3");
    RECV(":server 337 alice bob");
    CHECK_SRV("--", "bob", "irc_337,irc_numeric,nick_server,log3");
    RECV(":server 378 alice bob");
    CHECK_SRV("--", "bob", "irc_378,irc_numeric,nick_server,log3");
    RECV(":server 378 alice bob : connecting from ");
    CHECK_SRV("--", "[bob]  connecting from ", "irc_378,irc_numeric,nick_server,log3");
    RECV(":server 378 alice bob");
    CHECK_SRV("--", "bob", "irc_378,irc_numeric,nick_server,log3");
    RECV(":server 379 alice bob : using modes ");
    CHECK_SRV("--", "[bob]  using modes ", "irc_379,irc_numeric,nick_server,log3");
    RECV(":server 379 alice bob");
    CHECK_SRV("--", "bob", "irc_379,irc_numeric,nick_server,log3");
    RECV(":server 671 alice bob : secure connection ");
    CHECK_SRV("--", "[bob]  secure connection ", "irc_671,irc_numeric,nick_server,log3");
    RECV(":server 671 alice bob");
    CHECK_SRV("--", "bob", "irc_671,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_whowas_nick_msg
 *
 * Messages:
 *   369: whowas (end)
 */

TEST(IrcProtocolWithServer, whowas_nick_msg)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 369");
    CHECK_ERROR_PARAMS("369", 0, 2);
    RECV(":server 369 alice");
    CHECK_ERROR_PARAMS("369", 1, 2);

    RECV(":server 369 alice bob end");
    CHECK_SRV("--", "[bob] end", "irc_369,irc_numeric,nick_server,log3");
    RECV(":server 369 alice bob : \002end ");
    CHECK_SRV("--", "[bob]  end ", "irc_369,irc_numeric,nick_server,log3");
    RECV(":server 369 alice bob");
    CHECK_SRV("--", "bob", "irc_369,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_301 (away message)
 */

TEST(IrcProtocolWithServer, 301)
{
    SRV_INIT;

    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    CHECK_PV("bob", "bob", "hi Alice!",
             "irc_privmsg,notify_private,prefix_nick_248,nick_bob,"
             "host_user@host,log1");

    /* Not enough parameters */
    RECV(":server 301");
    CHECK_ERROR_PARAMS("301", 0, 1);

    STRCMP_EQUAL(NULL, ptr_server->channels->away_message);

    RECV(":server 301 alice bob");
    CHECK_NO_MSG;
    STRCMP_EQUAL(NULL, ptr_server->channels->away_message);

    RECV(":server 301 alice bob : \002I am away ");
    CHECK_PV("bob", "--", "[bob] is away:  I am away ",
             "irc_301,irc_numeric,nick_server,log3");
    STRCMP_EQUAL(" \002I am away ", ptr_server->channels->away_message);
}

/*
 * Test functions:
 *   irc_protocol_cb_303 (ison)
 */

TEST(IrcProtocolWithServer, 303)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 303");
    CHECK_ERROR_PARAMS("303", 0, 2);
    RECV(":server 303 alice");
    CHECK_ERROR_PARAMS("303", 1, 2);

    RECV(":server 303 alice : nick1 nick2 ");
    CHECK_SRV("--", "Users online:  nick1 nick2 ",
              "irc_303,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_305 (unaway)
 *   irc_protocol_cb_306 (away)
 */

TEST(IrcProtocolWithServer, 305_306)
{
    SRV_INIT;

    /* Disable anti-flood so that all WHOIS are sent immediately. */
    config_file_option_set (ptr_server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                            "0", 1);

    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    CHECK_PV("bob", "bob", "hi Alice!",
             "irc_privmsg,notify_private,prefix_nick_248,nick_bob,"
             "host_user@host,log1");

    /* Not enough parameters */
    RECV(":server 305");
    CHECK_ERROR_PARAMS("305", 0, 1);
    RECV(":server 306");
    CHECK_ERROR_PARAMS("306", 0, 1);

    STRCMP_EQUAL(NULL, ptr_server->channels->away_message);

    RECV(":server 306 alice");  /* Now away */
    CHECK_NO_MSG;
    CHECK_SENT("WHOIS :alice");
    LONGS_EQUAL(1, ptr_server->is_away);
    STRCMP_EQUAL(NULL, ptr_server->away_message);

    /* Reply to WHOIS (redirected, not displayed) */
    RECV(":server 311 alice alice user host * :real name");
    CHECK_NO_MSG;
    RECV(":server 301 alice alice :gone for lunch");
    CHECK_NO_MSG;
    RECV(":server 318 alice alice :End of /WHOIS list.");
    CHECK_NO_MSG;
    LONGS_EQUAL(1, ptr_server->is_away);
    STRCMP_EQUAL("gone for lunch", ptr_server->away_message);
    STRCMP_EQUAL("gone for lunch",
                 (const char *)hashtable_get (
                     ptr_server->buffer->local_variables, "away"));

    /* Away message known: no WHOIS sent */
    RECV(":server 306 alice");
    CHECK_NO_MSG;
    CHECK_SENT(NULL);
    LONGS_EQUAL(1, ptr_server->is_away);
    STRCMP_EQUAL("gone for lunch", ptr_server->away_message);

    RECV(":server 305 alice");
    CHECK_NO_MSG;
    LONGS_EQUAL(0, ptr_server->is_away);
    STRCMP_EQUAL(NULL, ptr_server->away_message);
    POINTERS_EQUAL(NULL,
                   hashtable_get (ptr_server->buffer->local_variables, "away"));

    RECV(":server 306 alice : \002We'll miss you ");  /* Now away */
    CHECK_SRV("--", " We'll miss you ", "irc_306,irc_numeric,nick_server,log3");
    CHECK_SENT("WHOIS :alice");
    LONGS_EQUAL(1, ptr_server->is_away);

    /* Reply to WHOIS with away message without colon */
    RECV(":server 311 alice alice user host * :real name");
    CHECK_NO_MSG;
    RECV(":server 301 alice alice lunch");
    CHECK_NO_MSG;
    RECV(":server 318 alice alice :End of /WHOIS list.");
    CHECK_NO_MSG;
    STRCMP_EQUAL("lunch", ptr_server->away_message);

    RECV(":server 305 alice : \002Does this mean you're really back? ");
    CHECK_SRV("--", " Does this mean you're really back? ",
              "irc_305,irc_numeric,nick_server,log3");
    LONGS_EQUAL(0, ptr_server->is_away);
    STRCMP_EQUAL(NULL, ptr_server->away_message);

    config_file_option_reset (ptr_server->options[IRC_SERVER_OPTION_ANTI_FLOOD],
                              1);
}

/*
 * Test functions:
 *   irc_protocol_cb_311 (whois, user)
 */

TEST(IrcProtocolWithServer, 311)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 311");
    CHECK_ERROR_PARAMS("311", 0, 3);
    RECV(":server 311 alice");
    CHECK_ERROR_PARAMS("311", 1, 3);
    RECV(":server 311 alice bob");
    CHECK_ERROR_PARAMS("311", 2, 3);
    RECV(":server 311 alice bob user");

    /* Non-standard parameters (using default whois callback) */
    RECV(":server 311 alice bob user");
    CHECK_SRV("--", "[bob] user", "irc_311,irc_numeric,nick_server,log3");

    /* Standard parameters */
    RECV(":server 311 alice bob user_\00304red host_\00302blue * : \002real name ");
    CHECK_SRV("--", "[bob] (user_red@host_blue):  real name ",
              "irc_311,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_312 (whois, server)
 */

TEST(IrcProtocolWithServer, 312)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 312");
    CHECK_ERROR_PARAMS("312", 0, 3);
    RECV(":server 312 alice");
    CHECK_ERROR_PARAMS("312", 1, 3);
    RECV(":server 312 alice bob");
    CHECK_ERROR_PARAMS("312", 2, 3);

    /* Non-standard parameters (using default whois callback) */
    RECV(":server 312 alice bob server");
    CHECK_SRV("--", "[bob] server", "irc_312,irc_numeric,nick_server,log3");

    /* Standard parameters */
    RECV(":server 312 alice bob server : \002https://example.com/ ");
    CHECK_SRV("--", "[bob] server ( https://example.com/ )",
              "irc_312,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_314 (whowas)
 */

TEST(IrcProtocolWithServer, 314)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 314");
    CHECK_ERROR_PARAMS("314", 0, 3);
    RECV(":server 314 alice");
    CHECK_ERROR_PARAMS("314", 1, 3);
    RECV(":server 314 alice bob");
    CHECK_ERROR_PARAMS("314", 2, 3);

    /* Non-standard parameters (using default whowas callback) */
    RECV(":server 314 alice bob user");
    CHECK_SRV("--", "[bob] user", "irc_314,irc_numeric,nick_server,log3");

    /* Standard parameters */
    RECV(":server 314 alice bob user host * : \002real name ");
    CHECK_SRV("--", "[bob] (user@host) was  real name ",
              "irc_314,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_315 (end of /who)
 */

TEST(IrcProtocolWithServer, 315)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 315");
    CHECK_ERROR_PARAMS("315", 0, 3);
    RECV(":server 315 alice");
    CHECK_ERROR_PARAMS("315", 1, 3);
    RECV(":server 315 alice #test");
    CHECK_ERROR_PARAMS("315", 2, 3);

    RECV(":server 315 alice #test end");
    CHECK_SRV("--", "[#test] end",
              "irc_315,irc_numeric,nick_server,log3");

    RECV(":server 315 alice #test : \002End of /WHO list. ");
    CHECK_SRV("--", "[#test]  End of /WHO list. ",
              "irc_315,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_317 (whois, idle)
 */

TEST(IrcProtocolWithServer, 317)
{
    time_t time;
    char message[1024];

    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 317");
    CHECK_ERROR_PARAMS("317", 0, 4);
    RECV(":server 317 alice");
    CHECK_ERROR_PARAMS("317", 1, 4);
    RECV(":server 317 alice bob");
    CHECK_ERROR_PARAMS("317", 2, 4);
    RECV(":server 317 alice bob 122877");
    CHECK_ERROR_PARAMS("317", 3, 4);

    /* Signon at 03/12/2008 @ 1:18pm (UTC) */
    RECV(":server 317 alice bob 122877 1205327880");
    CHECK_SRV("--",
              "[bob] idle: 1 day, 10 hours 07 minutes 57 seconds, "
              "signon at: Wed, 12 Mar 2008 13:18:00",
              "irc_317,irc_numeric,nick_server,log3");
    RECV(":server 317 alice bob 122877 1205327880 :\002seconds idle, signon time ");
    CHECK_SRV("--",
              "[bob] idle: 1 day, 10 hours 07 minutes 57 seconds, "
              "signon at: Wed, 12 Mar 2008 13:18:00",
              "irc_317,irc_numeric,nick_server,log3");

    /* Signon 2 minutes ago */
    time = time_t (NULL);
    time -= 120;
    snprintf (message, sizeof (message),
              ":server 317 alice bob 30 %lld :seconds idle, signon time",
              (long long)time);
    RECV(message);
}

/*
 * Test functions:
 *   irc_protocol_cb_321 (/list start)
 */

TEST(IrcProtocolWithServer, 321)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 321");
    CHECK_ERROR_PARAMS("321", 0, 2);
    RECV(":server 321 alice");
    CHECK_ERROR_PARAMS("321", 1, 2);

    RECV(":server 321 alice #test");
    CHECK_SRV("--", "#test", "irc_321,irc_numeric,nick_server,log3");
    RECV(":server 321 alice #test Users");
    CHECK_SRV("--", "#test Users", "irc_321,irc_numeric,nick_server,log3");
    RECV(":server 321 alice #test : \002Users  Name ");
    CHECK_SRV("--", "#test  Users  Name ", "irc_321,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_322 (channel for /list)
 */

TEST(IrcProtocolWithServer, 322)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 322");
    CHECK_ERROR_PARAMS("322", 0, 3);
    RECV(":server 322 alice");
    CHECK_ERROR_PARAMS("322", 1, 3);
    RECV(":server 322 alice #test");
    CHECK_ERROR_PARAMS("322", 2, 3);

    RECV(":server 322 alice #test 3");
    CHECK_SRV("--", "#test(3)", "irc_322,irc_numeric,nick_server,log3");
    RECV(":server 322 alice #test 3 :\002topic of channel ");
    CHECK_SRV("--", "#test(3): topic of channel ",
              "irc_322,irc_numeric,nick_server,log3");

    run_cmd_quiet ("/list -server " IRC_FAKE_SERVER " -raw #test.*");
    CHECK_SRV("--", "#test(3): topic of channel ",
              "irc_322,irc_numeric,nick_server,log3");

    RECV(":server 322 alice #test 3");
    CHECK_SRV("--", "#test(3)",
              "irc_322,irc_numeric,nick_server,log3");
    RECV(":server 322 alice #test 3 :topic of channel ");
    CHECK_SRV("--", "#test(3): topic of channel ",
              "irc_322,irc_numeric,nick_server,log3");

    RECV(":server 322 alice #xyz 3");
    CHECK_NO_MSG;
    RECV(":server 322 alice #xyz 3 :topic of channel ");
    CHECK_NO_MSG;
}

/*
 * Test functions:
 *   irc_protocol_cb_323 (end of /list)
 */

TEST(IrcProtocolWithServer, 323)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 323");
    CHECK_ERROR_PARAMS("323", 0, 1);

    RECV(":server 323 alice");
    CHECK_SRV("--", "", "irc_323,irc_numeric,nick_server,log3");
    RECV(":server 323 alice end");
    CHECK_SRV("--", "end", "irc_323,irc_numeric,nick_server,log3");
    RECV(":server 323 alice : \002End of /LIST ");
    CHECK_SRV("--", " End of /LIST ", "irc_323,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_324 (channel mode)
 */

TEST(IrcProtocolWithServer, 324)
{
    SRV_INIT_JOIN;

    STRCMP_EQUAL(NULL, ptr_server->channels->modes);

    /* Not enough parameters */
    RECV(":server 324");
    CHECK_ERROR_PARAMS("324", 0, 2);
    RECV(":server 324 alice");
    CHECK_ERROR_PARAMS("324", 1, 2);

    RECV(":server 324 alice #test +nt");
    CHECK_NO_MSG;
    STRCMP_EQUAL("+nt", ptr_server->channels->modes);

    RECV(":server 324 alice #test +nst ");
    CHECK_CHAN("--", "Mode #test [+nst]", "irc_324,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("+nst", ptr_server->channels->modes);

    RECV(":server 324 alice #test");
    CHECK_CHAN("--", "Mode #test []", "irc_324,irc_numeric,nick_server,log3");
    STRCMP_EQUAL(NULL, ptr_server->channels->modes);
}

/*
 * Test functions:
 *   irc_protocol_cb_327 (whois, host)
 */

TEST(IrcProtocolWithServer, 327)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 327");
    CHECK_ERROR_PARAMS("327", 0, 3);
    RECV(":server 327 alice");
    CHECK_ERROR_PARAMS("327", 1, 3);
    RECV(":server 327 alice bob");
    CHECK_ERROR_PARAMS("327", 2, 3);

    /* Non-standard parameters (using default whois callback) */
    RECV(":server 327 alice bob host");
    CHECK_SRV("--", "[bob] host", "irc_327,irc_numeric,nick_server,log3");

    /* Standard parameters */
    RECV(":server 327 alice bob host 1.2.3.4");
    CHECK_SRV("--", "[bob] host 1.2.3.4", "irc_327,irc_numeric,nick_server,log3");
    RECV(":server 327 alice bob host_\00304red 1.2.3.4 : \002real name ");
    CHECK_SRV("--", "[bob] host_red 1.2.3.4 ( real name )",
              "irc_327,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_328 (channel URL)
 */

TEST(IrcProtocolWithServer, 328)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 328");
    CHECK_ERROR_PARAMS("328", 0, 3);
    RECV(":server 328 alice");
    CHECK_ERROR_PARAMS("328", 1, 3);
    RECV(":server 328 alice #test");
    CHECK_ERROR_PARAMS("328", 2, 3);

    RECV(":server 328 alice #test :https://example.com/");
    CHECK_CHAN("--", "URL for #test: https://example.com/",
               "irc_328,irc_numeric,nick_server,log3");
    RECV(":server 328 alice #test : \002URL is https://example.com/ ");
    CHECK_CHAN("--", "URL for #test:  URL is https://example.com/ ",
               "irc_328,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_329 (channel creation date)
 */

TEST(IrcProtocolWithServer, 329)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 329");
    CHECK_ERROR_PARAMS("329", 0, 3);
    RECV(":server 329 alice");
    CHECK_ERROR_PARAMS("329", 1, 3);
    RECV(":server 329 alice #test");
    CHECK_ERROR_PARAMS("329", 2, 3);

    RECV(":server 329 alice #test 1205327894");
    CHECK_CHAN("--", "Channel created on Wed, 12 Mar 2008 13:18:14",
               "irc_329,irc_numeric,nick_server,log3");
    RECV(":server 329 alice #test :1205327894");
    CHECK_CHAN("--", "Channel created on Wed, 12 Mar 2008 13:18:14",
               "irc_329,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 329 alice #xyz 1205327894");
    CHECK_SRV("--", "Channel #xyz created on Wed, 12 Mar 2008 13:18:14",
              "irc_329,irc_numeric,nick_server,log3");
    RECV(":server 329 alice #xyz :1205327894 ");
    CHECK_SRV("--", "Channel #xyz created on Wed, 12 Mar 2008 13:18:14",
              "irc_329,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_330 (whois, is logged in as)
 *   irc_protocol_cb_343 (whois, is opered as)
 */

TEST(IrcProtocolWithServer, 330_343)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 330");
    CHECK_ERROR_PARAMS("330", 0, 3);
    RECV(":server 330 alice");
    CHECK_ERROR_PARAMS("330", 1, 3);
    RECV(":server 330 alice bob");
    CHECK_ERROR_PARAMS("330", 2, 3);

    /* Not enough parameters */
    RECV(":server 343");
    CHECK_ERROR_PARAMS("343", 0, 3);
    RECV(":server 343 alice");
    CHECK_ERROR_PARAMS("343", 1, 3);
    RECV(":server 343 alice bob");
    CHECK_ERROR_PARAMS("343", 2, 3);

    RECV(":server 330 alice bob bob2");
    CHECK_SRV("--", "[bob] bob2", "irc_330,irc_numeric,nick_server,log3");
    RECV(":server 330 alice bob bob2 : \002is logged in as ");
    CHECK_SRV("--", "[bob]  is logged in as  bob2",
              "irc_330,irc_numeric,nick_server,log3");

    RECV(":server 343 alice bob bob2");
    CHECK_SRV("--", "[bob] bob2", "irc_343,irc_numeric,nick_server,log3");
    RECV(":server 343 alice bob bob2 :\002is opered as ");
    CHECK_SRV("--", "[bob] is opered as  bob2",
              "irc_343,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_331 (no topic for channel)
 */

TEST(IrcProtocolWithServer, 331)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 331");
    CHECK_ERROR_PARAMS("331", 0, 2);
    RECV(":server 331 alice");
    CHECK_ERROR_PARAMS("331", 1, 2);

    RECV(":server 331 alice #test");
    CHECK_CHAN("--", "No topic set for channel #test",
               "irc_331,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 331 alice #xyz ");
    CHECK_SRV("--", "No topic set for channel #xyz",
              "irc_331,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_332 (topic of channel)
 */

TEST(IrcProtocolWithServer, 332)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 332");
    CHECK_ERROR_PARAMS("332", 0, 2);
    RECV(":server 332 alice");
    CHECK_ERROR_PARAMS("332", 1, 2);

    STRCMP_EQUAL(NULL, ptr_server->channels->topic);

    RECV(":server 332 alice #test");
    CHECK_CHAN("--", "Topic for #test is \"\"",
               "irc_332,irc_numeric,nick_server,log3");

    RECV(":server 332 alice #test :\002the new topic ");
    CHECK_CHAN("--", "Topic for #test is \"the new topic \"",
               "irc_332,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("\002the new topic ",
                 ptr_server->channels->topic);
}

/*
 * Test functions:
 *   irc_protocol_cb_333 (infos about topic (nick / date))
 */

TEST(IrcProtocolWithServer, 333)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 333");
    CHECK_ERROR_PARAMS("333", 0, 3);
    RECV(":server 333 alice");
    CHECK_ERROR_PARAMS("333", 1, 3);
    RECV(":server 333 alice #test");
    CHECK_ERROR_PARAMS("333", 2, 3);

    RECV(":server 333 alice #test nick!user_\00304red@host_\00304red");
    CHECK_NO_MSG;
    RECV(":server 333 alice #test nick!user_\00304red@host_\00304red 1205428096");
    CHECK_CHAN("--",
               "Topic set by nick (user_red@host_red) on Thu, 13 Mar 2008 17:08:16",
               "irc_333,irc_numeric,nick_server,log3");
    RECV(":server 333 alice #test 1205428096 ");
    CHECK_CHAN("--", "Topic set on Thu, 13 Mar 2008 17:08:16",
               "irc_333,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 333 alice #xyz nick!user_\00304red@host_\00304red");
    CHECK_NO_MSG;
    RECV(":server 333 alice #xyz nick!user_\00304red@host_\00304red 1205428096");
    CHECK_SRV("--",
              "Topic for #xyz set by nick (user_red@host_red) on "
              "Thu, 13 Mar 2008 17:08:16",
              "irc_333,irc_numeric,nick_server,log3");
    RECV(":server 333 alice #xyz 1205428096");
    CHECK_SRV("--", "Topic for #xyz set on Thu, 13 Mar 2008 17:08:16",
              "irc_333,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_338 (whois, host)
 */

TEST(IrcProtocolWithServer, 338)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 338");
    CHECK_ERROR_PARAMS("338", 0, 3);
    RECV(":server 338 alice");
    CHECK_ERROR_PARAMS("338", 1, 3);
    RECV(":server 338 alice bob");
    CHECK_ERROR_PARAMS("338", 2, 3);

    RECV(":server 338 alice bob host_\00304red : \002actually using host ");
    CHECK_SRV("--", "[bob]  actually using host  host_red",
              "irc_338,irc_numeric,nick_server,log3");

    /* On Rizon server */
    RECV(":server 338 alice bob :\002is actually bob_\00304red@example_\00304red.com [1.2.3.4]");
    CHECK_SRV("--", "[bob] is actually bob_red@example_red.com [1.2.3.4]",
              "irc_338,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_341 (inviting)
 */

TEST(IrcProtocolWithServer, 341)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 341");
    CHECK_ERROR_PARAMS("341", 0, 3);
    RECV(":server 341 alice");
    CHECK_ERROR_PARAMS("341", 1, 3);
    RECV(":server 341 alice bob");
    CHECK_ERROR_PARAMS("341", 2, 3);

    RECV(":server 341 alice bob #test");
    CHECK_SRV("--", "alice has invited bob to #test",
              "irc_341,irc_numeric,nick_alice,log3");
    RECV(":server 341 alice bob : #test ");
    CHECK_SRV("--", "alice has invited bob to  #test ",
              "irc_341,irc_numeric,nick_alice,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_344 (channel reop / whois (geo info))
 */

TEST(IrcProtocolWithServer, 344)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 344");
    CHECK_ERROR_PARAMS("344", 0, 3);
    RECV(":server 344 alice");
    CHECK_ERROR_PARAMS("344", 1, 3);
    RECV(":server 344 alice #test");
    CHECK_ERROR_PARAMS("344", 2, 3);

    /* Channel reop (IRCnet) */
    RECV(":server 344 alice #test nick!user@host");
    CHECK_SRV("--", "Channel reop #test: nick!user@host",
              "irc_344,irc_numeric,nick_server,log3");
    RECV(":server 344 alice #test : nick!user@host ");
    CHECK_SRV("--", "Channel reop #test:  nick!user@host ",
              "irc_344,irc_numeric,nick_server,log3");

    /* Channel reop (IRCnet), channel not found */
    RECV(":server 344 alice #xyz nick!user@host");
    CHECK_SRV("--", "Channel reop #xyz: nick!user@host",
              "irc_344,irc_numeric,nick_server,log3");
    RECV(":server 344 alice #xyz : nick!user@host ");
    CHECK_SRV("--", "Channel reop #xyz:  nick!user@host ",
              "irc_344,irc_numeric,nick_server,log3");

    /* Whois, geo info (UnrealIRCd) */
    RECV(":server 344 alice bob FR : \002is connecting from France ");
    CHECK_SRV("--", "[bob]  is connecting from France  (FR)",
              "irc_344,irc_numeric,nick_server,log3");

    /* Whois, geo info (UnrealIRCd), no country code */
    RECV(":server 344 alice bob : \002is connecting from France ");
    CHECK_SRV("--", "[bob]  is connecting from France ",
              "irc_344,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_345 (end of channel reop)
 */

TEST(IrcProtocolWithServer, 345)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 345");
    CHECK_ERROR_PARAMS("345", 0, 3);
    RECV(":server 345 alice");
    CHECK_ERROR_PARAMS("345", 1, 3);
    RECV(":server 345 alice #test");
    CHECK_ERROR_PARAMS("345", 2, 3);

    RECV(":server 345 alice #test end");
    CHECK_SRV("--", "#test: end", "irc_345,irc_numeric,nick_server,log3");
    RECV(":server 345 alice #test : \002End of Channel Reop List ");
    CHECK_SRV("--", "#test:  End of Channel Reop List ",
              "irc_345,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 345 alice #xyz end");
    CHECK_SRV("--", "#xyz: end", "irc_345,irc_numeric,nick_server,log3");
    RECV(":server 345 alice #xyz :\002End of Channel Reop List");
    CHECK_SRV("--", "#xyz: End of Channel Reop List",
              "irc_345,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_346 (channel invite list)
 */

TEST(IrcProtocolWithServer, 346)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 346");
    CHECK_ERROR_PARAMS("346", 0, 3);
    RECV(":server 346 alice");
    CHECK_ERROR_PARAMS("346", 1, 3);
    RECV(":server 346 alice #test");
    CHECK_ERROR_PARAMS("346", 2, 3);

    RECV(":server 346 alice #test invitemask");
    CHECK_CHAN("--", "[#test] [1] invitemask invited",
               "irc_346,irc_numeric,nick_server,log3");
    RECV(":server 346 alice #test invitemask nick!user_\00304red@host_\00304red");
    CHECK_CHAN("--", "[#test] [2] invitemask invited by nick (user_red@host_red)",
               "irc_346,irc_numeric,nick_server,log3");
    RECV(":server 346 alice #test invitemask nick!user_\00304red@host_\00304red 1205590879 ");
    CHECK_CHAN("--",
               "[#test] [3] invitemask invited by nick (user_red@host_red) "
               "on Sat, 15 Mar 2008 14:21:19",
               "irc_346,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 346 alice #xyz invitemask");
    CHECK_SRV("--", "[#xyz] invitemask invited",
              "irc_346,irc_numeric,nick_server,log3");
    RECV(":server 346 alice #xyz invitemask nick!user_\00304red@host_\00304red");
    CHECK_SRV("--", "[#xyz] invitemask invited by nick (user_red@host_red)",
              "irc_346,irc_numeric,nick_server,log3");
    RECV(":server 346 alice #xyz invitemask nick!user_\00304red@host_\00304red 1205590879");
    CHECK_SRV("--",
              "[#xyz] invitemask invited by nick (user_red@host_red) "
              "on Sat, 15 Mar 2008 14:21:19",
              "irc_346,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_347 (end of channel invite list)
 */

TEST(IrcProtocolWithServer, 347)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 347");
    CHECK_ERROR_PARAMS("347", 0, 2);
    RECV(":server 347 alice");
    CHECK_ERROR_PARAMS("347", 1, 2);

    RECV(":server 347 alice #test");
    CHECK_CHAN("--", "[#test]", "irc_347,irc_numeric,nick_server,log3");
    RECV(":server 347 alice #test end");
    CHECK_CHAN("--", "[#test] end", "irc_347,irc_numeric,nick_server,log3");
    RECV(":server 347 alice #test : \002End of Channel Invite List ");
    CHECK_CHAN("--", "[#test]  End of Channel Invite List ",
               "irc_347,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 347 alice #xyz");
    CHECK_SRV("--", "[#xyz]", "irc_347,irc_numeric,nick_server,log3");
    RECV(":server 347 alice #xyz end");
    CHECK_SRV("--", "[#xyz] end", "irc_347,irc_numeric,nick_server,log3");
    RECV(":server 347 alice #xyz :\002End of Channel Invite List");
    CHECK_SRV("--", "[#xyz] End of Channel Invite List",
              "irc_347,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_348 (channel exception list)
 */

TEST(IrcProtocolWithServer, 348)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 348");
    CHECK_ERROR_PARAMS("348", 0, 3);
    RECV(":server 348 alice");
    CHECK_ERROR_PARAMS("348", 1, 3);
    RECV(":server 348 alice #test");
    CHECK_ERROR_PARAMS("348", 2, 3);

    RECV(":server 348 alice #test nick1!user1@host1");
    CHECK_CHAN("--", "[#test] [1] exception nick1!user1@host1",
               "irc_348,irc_numeric,nick_server,log3");
    RECV(":server 348 alice #test nick1!user_\00304red@host_\00304red "
         "nick2!user_\00302blue@host_\00302blue");
    CHECK_CHAN("--",
               "[#test] [2] exception nick1!user_red@host_red "
               "by nick2 (user_blue@host_blue)",
               "irc_348,irc_numeric,nick_server,log3");
    RECV(":server 348 alice #test nick1!user_\00304red@host_\00304red "
         "nick2!user_\00302blue@host_\00302blue 1205585109 ");
    CHECK_CHAN("--",
               "[#test] [3] exception nick1!user_red@host_red "
               "by nick2 (user_blue@host_blue) on Sat, 15 Mar 2008 12:45:09",
               "irc_348,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 348 alice #xyz nick1!user_\00304red@host_\00304red");
    CHECK_SRV("--", "[#xyz] exception nick1!user_red@host_red",
              "irc_348,irc_numeric,nick_server,log3");
    RECV(":server 348 alice #xyz nick1!user_\00304red@host_\00304red "
         "nick2!user_\00302blue@host_\00302blue");
    CHECK_SRV("--",
              "[#xyz] exception nick1!user_red@host_red "
              "by nick2 (user_blue@host_blue)",
              "irc_348,irc_numeric,nick_server,log3");
    RECV(":server 348 alice #xyz nick1!user_\00304red@host_\00304red "
         "nick2!user_\00302blue@host_\00302blue 1205585109");
    CHECK_SRV("--",
              "[#xyz] exception nick1!user_red@host_red "
              "by nick2 (user_blue@host_blue) on Sat, 15 Mar 2008 12:45:09",
              "irc_348,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_349 (end of channel exception list)
 */

TEST(IrcProtocolWithServer, 349)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 349");
    CHECK_ERROR_PARAMS("349", 0, 2);
    RECV(":server 349 alice");
    CHECK_ERROR_PARAMS("349", 1, 2);

    RECV(":server 349 alice #test");
    CHECK_CHAN("--", "[#test]", "irc_349,irc_numeric,nick_server,log3");
    RECV(":server 349 alice #test end");
    CHECK_CHAN("--", "[#test] end", "irc_349,irc_numeric,nick_server,log3");
    RECV(":server 349 alice #test :\002End of Channel Exception List ");
    CHECK_CHAN("--", "[#test] End of Channel Exception List ",
               "irc_349,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 349 alice #xyz");
    CHECK_SRV("--", "[#xyz]", "irc_349,irc_numeric,nick_server,log3");
    RECV(":server 349 alice #xyz end");
    CHECK_SRV("--", "[#xyz] end", "irc_349,irc_numeric,nick_server,log3");
    RECV(":server 349 alice #xyz :\002End of Channel Exception List");
    CHECK_SRV("--", "[#xyz] End of Channel Exception List",
              "irc_349,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_350 (whois, gateway)
 */

TEST(IrcProtocolWithServer, 350)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 350");
    CHECK_ERROR_PARAMS("350", 0, 2);
    RECV(":server 350 alice");
    CHECK_ERROR_PARAMS("350", 1, 2);

    /* Non-standard parameters (using whois_nick_msg callback) */
    RECV(":server 350 alice bob : \002something here ");
    CHECK_SRV("--", "[bob]  something here ",
              "irc_350,irc_numeric,nick_server,log3");
    RECV(":server 350 alice bob * : something here ");
    CHECK_SRV("--", "[bob]  something here ",
              "irc_350,irc_numeric,nick_server,log3");

    /* Non-standard parameters (using default whois callback) */
    RECV(":server 350 alice bob");
    CHECK_SRV("--", "bob", "irc_350,irc_numeric,nick_server,log3");

    /* Standard parameters */
    RECV(":server 350 alice bob * * : \002is connected via the WebIRC gateway ");
    CHECK_SRV("--", "[bob]  is connected via the WebIRC gateway ",
              "irc_350,irc_numeric,nick_server,log3");
    RECV(":server 350 alice bob example.com * :is connected via the WebIRC gateway");
    CHECK_SRV("--", "[bob] (example.com) is connected via the WebIRC gateway",
              "irc_350,irc_numeric,nick_server,log3");
    RECV(":server 350 alice bob * 1.2.3.4 :is connected via the WebIRC gateway");
    CHECK_SRV("--", "[bob] (1.2.3.4) is connected via the WebIRC gateway",
              "irc_350,irc_numeric,nick_server,log3");
    RECV(":server 350 alice bob example.com 1.2.3.4 :is connected via the WebIRC gateway");
    CHECK_SRV("--",
              "[bob] (example.com, 1.2.3.4) is connected via the WebIRC gateway",
              "irc_350,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_351 (server version)
 */

TEST(IrcProtocolWithServer, 351)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 351");
    CHECK_ERROR_PARAMS("351", 0, 3);
    RECV(":server 351 alice");
    CHECK_ERROR_PARAMS("351", 1, 3);
    RECV(":server 351 alice dancer-ircd-1.0");
    CHECK_ERROR_PARAMS("351", 2, 3);

    RECV(":server 351 alice dancer-ircd-1.0 server");
    CHECK_SRV("--", "dancer-ircd-1.0 server",
              "irc_351,irc_numeric,nick_server,log3");
    RECV(":server 351 alice dancer-ircd-1.0 server : iMZ \002dncrTS/v4 ");
    CHECK_SRV("--", "dancer-ircd-1.0 server ( iMZ dncrTS/v4 )",
              "irc_351,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_352 (who)
 */

TEST(IrcProtocolWithServer, 352)
{
    struct t_irc_nick *ptr_nick, *ptr_nick2;

    SRV_INIT_JOIN2;

    /* Not enough parameters */
    RECV(":server 352");
    CHECK_ERROR_PARAMS("352", 0, 3);
    RECV(":server 352 alice");
    CHECK_ERROR_PARAMS("352", 1, 3);
    RECV(":server 352 alice #test");
    CHECK_ERROR_PARAMS("352", 2, 3);

    /* Not enough parameters, but silently ignored */
    RECV(":server 352 alice #test user");
    CHECK_NO_MSG;
    RECV(":server 352 alice #test user host");
    CHECK_NO_MSG;
    RECV(":server 352 alice #test user host server");
    CHECK_NO_MSG;

    ptr_nick = ptr_server->channels->nicks;
    ptr_nick2 = ptr_server->channels->last_nick;

    STRCMP_EQUAL("user_a@host_a", ptr_nick->host);
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick->away);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick->realname);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 352 alice #test user_\00304red host_\00304red server bob");
    CHECK_SRV("--", "[#test] bob (user_red@host_red) ()",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_\00304red@host_\00304red", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 352 alice #test user3 host3 server bob *");
    CHECK_SRV("--", "[#test] bob (user3@host3) * ()",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user3@host3", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 352 alice #test user4 host4 server bob * :0  \002real name 1 ");
    CHECK_SRV("--", "[#test] bob (user4@host4) * 0 (real name 1 )",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user4@host4", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("\002real name 1 ", ptr_nick2->realname);

    RECV(":server 352 alice #test user5 host5 server bob H@ :0 real name 2");
    CHECK_SRV("--", "[#test] bob (user5@host5) H@ 0 (real name 2)",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user5@host5", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("real name 2", ptr_nick2->realname);

    RECV(":server 352 alice #test user6 host6 server bob G@ :0 real name 3");
    CHECK_SRV("--", "[#test] bob (user6@host6) G@ 0 (real name 3)",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user6@host6", ptr_nick2->host);
    LONGS_EQUAL(1, ptr_nick2->away);
    STRCMP_EQUAL("real name 3", ptr_nick2->realname);

    RECV(":server 352 alice #test user7 host7 server bob * :0 real name 4");
    CHECK_SRV("--", "[#test] bob (user7@host7) * 0 (real name 4)",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user7@host7", ptr_nick2->host);
    LONGS_EQUAL(1, ptr_nick2->away);
    STRCMP_EQUAL("real name 4", ptr_nick2->realname);

    RECV(":server 352 alice #test user_\00304red host_\00304red server bob H@ :0 real name \00302blue");
    CHECK_SRV("--", "[#test] bob (user_red@host_red) H@ 0 (real name blue)",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_\00304red@host_\00304red", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("real name \00302blue", ptr_nick2->realname);

    RECV(":server 352 alice #test user8 host8 server bob H@ :0");
    CHECK_SRV("--", "[#test] bob (user8@host8) H@ 0 ()",
              "irc_352,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user8@host8", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("real name \00302blue", ptr_nick2->realname);

    /* Nothing should have changed in the first nick */
    STRCMP_EQUAL("user_a@host_a", ptr_nick->host);
    LONGS_EQUAL(0, ptr_nick->away);
    STRCMP_EQUAL(NULL, ptr_nick->realname);

    /* Channel not found */
    RECV(":server 352 alice #xyz user");
    CHECK_NO_MSG;
    RECV(":server 352 alice #xyz user host");
    CHECK_NO_MSG;
    RECV(":server 352 alice #xyz user host server");
    CHECK_NO_MSG;
    RECV(":server 352 alice #xyz user host server bob");
    CHECK_SRV("--", "[#xyz] bob (user@host) ()",
              "irc_352,irc_numeric,nick_server,log3");
    RECV(":server 352 alice #xyz user host server bob *");
    CHECK_SRV("--", "[#xyz] bob (user@host) * ()",
              "irc_352,irc_numeric,nick_server,log3");
    RECV(":server 352 alice #xyz user host server bob * :0 nick");
    CHECK_SRV("--", "[#xyz] bob (user@host) * 0 (nick)",
              "irc_352,irc_numeric,nick_server,log3");
    RECV(":server 352 alice #xyz user host server bob H@ :0 nick");
    CHECK_SRV("--", "[#xyz] bob (user@host) H@ 0 (nick)",
              "irc_352,irc_numeric,nick_server,log3");
    RECV(":server 352 alice #xyz user host server bob G@ :0 nick");
    CHECK_SRV("--", "[#xyz] bob (user@host) G@ 0 (nick)",
              "irc_352,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_353 (list of users on a channel)
 */

TEST(IrcProtocolWithServer, 353)
{
    struct t_irc_channel *ptr_channel;
    char *prompt;

    SRV_INIT_JOIN2;

    ptr_channel = ptr_server->channels;

    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick->next_nick);

    /* Not enough parameters */
    RECV(":server 353");
    CHECK_ERROR_PARAMS("353", 0, 3);
    RECV(":server 353 alice");
    CHECK_ERROR_PARAMS("353", 1, 3);
    RECV(":server 353 alice #test");
    CHECK_ERROR_PARAMS("353", 2, 3);
    RECV(":server 353 alice =");
    CHECK_ERROR_PARAMS("353", 2, 3);
    RECV(":server 353 alice = #test");
    CHECK_ERROR_PARSE("353", ":server 353 alice = #test");

    RECV(":server 353 alice #test :alice");
    CHECK_NO_MSG;
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);
    POINTERS_EQUAL(NULL, ptr_channel->nicks->next_nick->next_nick);

    RECV(":server 353 alice #test :alice bob @carol  +dan!user_\00304red@host_\00304red ");
    CHECK_NO_MSG;
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);
    STRCMP_EQUAL("carol", ptr_channel->nicks->next_nick->next_nick->name);
    STRCMP_EQUAL("@", ptr_channel->nicks->next_nick->next_nick->prefix);
    STRCMP_EQUAL("dan",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->name);
    STRCMP_EQUAL("+",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->prefix);
    STRCMP_EQUAL("user_\00304red@host_\00304red",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->host);
    POINTERS_EQUAL(NULL,
                   ptr_channel->nicks->next_nick->next_nick->next_nick->next_nick);

    RECV(":server 353 alice = #test :alice");
    CHECK_NO_MSG;
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);
    STRCMP_EQUAL("carol", ptr_channel->nicks->next_nick->next_nick->name);
    STRCMP_EQUAL("@", ptr_channel->nicks->next_nick->next_nick->prefix);
    STRCMP_EQUAL("dan",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->name);
    STRCMP_EQUAL("+",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->prefix);
    STRCMP_EQUAL("user_\00304red@host_\00304red",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->host);
    POINTERS_EQUAL(NULL,
                   ptr_channel->nicks->next_nick->next_nick->next_nick->next_nick);

    RECV(":server 353 alice = #test :alice bob @carol +dan!user_\00304red@host_\00304red");
    CHECK_NO_MSG;
    STRCMP_EQUAL("alice", ptr_channel->nicks->name);
    STRCMP_EQUAL("bob", ptr_channel->nicks->next_nick->name);
    STRCMP_EQUAL("carol", ptr_channel->nicks->next_nick->next_nick->name);
    STRCMP_EQUAL("@", ptr_channel->nicks->next_nick->next_nick->prefix);
    STRCMP_EQUAL("dan",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->name);
    STRCMP_EQUAL("+",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->prefix);
    STRCMP_EQUAL("user_\00304red@host_\00304red",
                 ptr_channel->nicks->next_nick->next_nick->next_nick->host);
    POINTERS_EQUAL(NULL,
                   ptr_channel->nicks->next_nick->next_nick->next_nick->next_nick);

    /* Input prompt updated with our own nick prefix */
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("alice", prompt);
    free (prompt);
    RECV(":server 353 alice = #test :@alice");
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("@alice", prompt);
    free (prompt);
    RECV(":server 353 alice = #test :alice");
    prompt = gui_color_decode (ptr_channel->buffer->input_prompt, NULL);
    STRCMP_EQUAL("alice", prompt);
    free (prompt);

    /* With option irc.look.color_nicks_in_names enabled */
    config_file_option_set (irc_config_look_color_nicks_in_names, "on", 1);
    RECV(":server 353 alice = #test :alice bob @carol +dan!user@host");
    config_file_option_unset (irc_config_look_color_nicks_in_names);

    /* Channel not found */
    RECV(":server 353 alice #xyz :alice");
    CHECK_SRV("--", "Nicks #xyz: [alice]",
              "irc_353,irc_numeric,nick_server,log3");
    RECV(":server 353 alice #xyz :alice bob @carol +dan!user@host");
    CHECK_SRV("--", "Nicks #xyz: [alice bob @carol +dan]",
              "irc_353,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 353 alice = #xyz :alice");
    CHECK_SRV("--", "Nicks #xyz: [alice]",
              "irc_353,irc_numeric,nick_server,log3");
    RECV(":server 353 alice = #xyz :alice bob @carol +dan!user@host");
    CHECK_SRV("--", "Nicks #xyz: [alice bob @carol +dan]",
              "irc_353,irc_numeric,nick_server,log3");

    /* Channel not found, multiple prefixes */
    RECV(":server 353 alice = #xyz :alice @+bob");
    CHECK_SRV("--", "Nicks #xyz: [alice @bob]",
              "irc_353,irc_numeric,nick_server,log3");
    RECV(":server 353 alice = #xyz :alice +@bob");
    CHECK_SRV("--", "Nicks #xyz: [alice @bob]",
              "irc_353,irc_numeric,nick_server,log3");
    hashtable_set (ptr_server->cap_list, "multi-prefix", NULL);
    RECV(":server 353 alice = #xyz :alice @+bob");
    CHECK_SRV("--", "Nicks #xyz: [alice @+bob]",
              "irc_353,irc_numeric,nick_server,log3");
    RECV(":server 353 alice = #xyz :alice +@bob");
    CHECK_SRV("--", "Nicks #xyz: [alice @+bob]",
              "irc_353,irc_numeric,nick_server,log3");
    config_file_option_set (irc_config_look_multi_prefix_in_names, "off", 1);
    RECV(":server 353 alice = #xyz :alice @+bob");
    CHECK_SRV("--", "Nicks #xyz: [alice @bob]",
              "irc_353,irc_numeric,nick_server,log3");
    config_file_option_unset (irc_config_look_multi_prefix_in_names);
    hashtable_remove (ptr_server->cap_list, "multi-prefix");
}

/*
 * Test functions:
 *   irc_protocol_cb_354 (WHOX output)
 */

TEST(IrcProtocolWithServer, 354)
{
    struct t_irc_nick *ptr_nick, *ptr_nick2;

    /* Assume "account-notify" capability is enabled in server. */
    hashtable_set (ptr_server->cap_list, "account-notify", NULL);

    SRV_INIT_JOIN2;

    /* Not enough parameters */
    RECV(":server 354");
    CHECK_ERROR_PARAMS("354", 0, 2);
    RECV(":server 354 alice");
    CHECK_ERROR_PARAMS("354", 1, 2);

    ptr_nick = ptr_server->channels->nicks;
    ptr_nick2 = ptr_server->channels->last_nick;

    STRCMP_EQUAL("user_a@host_a", ptr_nick->host);
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick->away);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick->account);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick->realname);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test");
    CHECK_SRV("--", "[#test]", "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2");
    CHECK_SRV("--", "[#test] user2", "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2 :trailing parameter");
    CHECK_SRV("--", "[#test] user2 trailing parameter",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2 host2");
    CHECK_SRV("--", "[#test] user2 host2", "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2 host2 server");
    CHECK_SRV("--", "[#test] user2 host2 server",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2 host2 server bob");
    CHECK_SRV("--", "[#test] user2 host2 server bob",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2 host2 server bob *");
    CHECK_SRV("--", "[#test] user2 host2 server bob *",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2 host2 server bob H@ 0");
    CHECK_SRV("--", "[#test] user2 host2 server bob H@ 0",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_b@host_b", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL(NULL, ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user2 host2 server bob * 0 \002account2");
    CHECK_SRV("--", "[#test] bob [account2] (user2@host2) * 0 ()",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user2@host2", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("\002account2", ptr_nick2->account);
    STRCMP_EQUAL(NULL, ptr_nick2->realname);

    RECV(":server 354 alice #test user3 host3 server bob * 0 \002account3 "
         ": \002real name 2 ");
    CHECK_SRV("--", "[#test] bob [account3] (user3@host3) * 0 ( real name 2 )",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user3@host3", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("\002account3", ptr_nick2->account);
    STRCMP_EQUAL(" \002real name 2 ", ptr_nick2->realname);

    RECV(":server 354 alice #test user4 host4 server bob H@ 0 account4 "
         ":real name 3");
    CHECK_SRV("--",
              "[#test] bob [account4] (user4@host4) H@ 0 (real name 3)",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user4@host4", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("account4", ptr_nick2->account);
    STRCMP_EQUAL("real name 3", ptr_nick2->realname);

    RECV(":server 354 alice #test user5 host5 server bob G@ 0 account5 "
         ":real name 4");
    CHECK_SRV("--",
              "[#test] bob [account5] (user5@host5) G@ 0 (real name 4)",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user5@host5", ptr_nick2->host);
    LONGS_EQUAL(1, ptr_nick2->away);
    STRCMP_EQUAL("account5", ptr_nick2->account);
    STRCMP_EQUAL("real name 4", ptr_nick2->realname);

    RECV(":server 354 alice #test user6 host6 server bob * 0 account6 "
         ":real name 5");
    CHECK_SRV("--",
              "[#test] bob [account6] (user6@host6) * 0 (real name 5)",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user6@host6", ptr_nick2->host);
    LONGS_EQUAL(1, ptr_nick2->away);
    STRCMP_EQUAL("account6", ptr_nick2->account);
    STRCMP_EQUAL("real name 5", ptr_nick2->realname);

    RECV(":server 354 alice #test user_\00304red host_\00304red server bob "
         "H@ 0 account_\00304red :real name \00302blue");
    CHECK_SRV("--",
              "[#test] bob [account_red] (user_red@host_red) H@ 0 "
              "(real name blue)",
              "irc_354,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("user_\00304red@host_\00304red", ptr_nick2->host);
    LONGS_EQUAL(0, ptr_nick2->away);
    STRCMP_EQUAL("account_\00304red", ptr_nick2->account);
    STRCMP_EQUAL("real name \00302blue", ptr_nick2->realname);

    /* Nothing should have changed in the first nick. */
    STRCMP_EQUAL("user_a@host_a", ptr_nick->host);
    LONGS_EQUAL(0, ptr_nick->away);
    STRCMP_EQUAL(NULL, ptr_nick->account);
    STRCMP_EQUAL(NULL, ptr_nick->realname);

    /* Channel not found */
    RECV(":server 354 alice #xyz");
    CHECK_SRV("--", "[#xyz]", "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2");
    CHECK_SRV("--", "[#xyz] user2", "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2 host2");
    CHECK_SRV("--", "[#xyz] user2 host2", "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2 host2 server");
    CHECK_SRV("--", "[#xyz] user2 host2 server",
              "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2 host2 server bob");
    CHECK_SRV("--", "[#xyz] user2 host2 server bob",
              "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2 host2 server bob *");
    CHECK_SRV("--", "[#xyz] user2 host2 server bob *",
              "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2 host2 server bob G@ 0");
    CHECK_SRV("--", "[#xyz] user2 host2 server bob G@ 0",
              "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2 host2 server bob H@ 0 account");
    CHECK_SRV("--", "[#xyz] bob [account] (user2@host2) H@ 0 ()",
              "irc_354,irc_numeric,nick_server,log3");
    RECV(":server 354 alice #xyz user2 host2 server bob G@ 0 account "
         ":real name");
    CHECK_SRV("--", "[#xyz] bob [account] (user2@host2) G@ 0 (real name)",
              "irc_354,irc_numeric,nick_server,log3");

    hashtable_remove (ptr_server->cap_list, "account-notify");
}

/*
 * Test functions:
 *   irc_protocol_get_string_channel_nicks
 *   irc_protocol_get_string_channel_nicks_count
 *   irc_protocol_cb_366 (end of /names list)
 */

TEST(IrcProtocolWithServer, 366)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 366");
    CHECK_ERROR_PARAMS("366", 0, 3);
    RECV(":server 366 alice");
    CHECK_ERROR_PARAMS("366", 1, 3);
    RECV(":server 366 alice #test");
    CHECK_ERROR_PARAMS("366", 2, 3);

    RECV(":server 366 alice #test end");
    CHECK_CHAN("--", "Channel #test: 1 nick (0 ops, 0 voiced, 1 regular)",
               "irc_366,irc_numeric,nick_server,log3");
    RECV(":server 366 alice #test : \002End of /NAMES list ");
    CHECK_CHAN("--", "Channel #test: 1 nick (0 ops, 0 voiced, 1 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :bob");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Channel #test: 2 nicks (0 ops, 0 voiced, 2 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :@carol");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Channel #test: 3 nicks (1 op, 0 voiced, 2 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :+dan!user@host");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Channel #test: 4 nicks (1 op, 1 voiced, 2 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :@evans");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Channel #test: 5 nicks (2 ops, 1 voiced, 2 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :+fred");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Channel #test: 6 nicks (2 ops, 2 voiced, 2 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :greg");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Channel #test: 7 nicks (2 ops, 2 voiced, 3 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 005 alice " IRC_MSG_005 " :are supported");

    RECV(":server 353 alice = #test :%harry");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--",
               "Channel #test: 8 nicks (2 ops, 1 halfop, 2 voiced, 3 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :%ian");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--",
               "Channel #test: 9 nicks (2 ops, 2 halfops, 2 voiced, 3 regular)",
               "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 005 alice PREFIX=(qaohv)~&@%+ :are supported");

    RECV(":server 353 alice = #test :~jessica");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN(
        "--",
        "Channel #test: 10 nicks (1 owner, 0 admins, 2 ops, 2 halfops, 2 voiced, 3 regular)",
        "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :&karl");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN(
        "--",
        "Channel #test: 11 nicks (1 owner, 1 admin, 2 ops, 2 halfops, 2 voiced, 3 regular)",
        "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :&mike");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN(
        "--",
        "Channel #test: 12 nicks (1 owner, 2 admins, 2 ops, 2 halfops, 2 voiced, 3 regular)",
        "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :~olivia");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN(
        "--",
        "Channel #test: 13 nicks (2 owners, 2 admins, 2 ops, 2 halfops, 2 voiced, 3 regular)",
        "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 005 alice PREFIX=(zqaohv)?~&@%+ :are supported");

    RECV(":server 353 alice = #test :?peggy");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN(
        "--",
        "Channel #test: 14 nicks (1 +z, 2 owners, 2 admins, 2 ops, 2 halfops, 2 voiced, 3 regular)",
        "irc_366,irc_numeric,nick_server,log3");

    RECV(":server 353 alice = #test :?robert");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN(
        "--",
        "Channel #test: 15 nicks (2 +z, 2 owners, 2 admins, 2 ops, 2 halfops, 2 voiced, 3 regular)",
        "irc_366,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 366 alice #xyz end");
    CHECK_SRV("--", "#xyz: end", "irc_366,irc_numeric,nick_server,log3");
    RECV(":server 366 alice #xyz : End of /NAMES list ");
    CHECK_SRV("--", "#xyz:  End of /NAMES list ",
              "irc_366,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_get_string_channel_nicks
 *   irc_protocol_cb_366 (end of /names list), with multiple prefixes
 */

TEST(IrcProtocolWithServer, 366_multi_prefix)
{
    SRV_INIT_JOIN;

    config_file_option_set (irc_config_look_display_join_message, "353", 1);

    RECV(":server 353 alice = #test :alice @+bob +carol");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test: [@bob +carol alice]",
               "irc_353,irc_numeric,nick_server,log3");

    /* Capability enabled: nicklist refreshed, all prefixes in nicklist */
    hashtable_set (ptr_server->cap_list, "multi-prefix", NULL);
    irc_nick_nicklist_set_prefix_all ();
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test: [@+bob +carol alice]",
               "irc_353,irc_numeric,nick_server,log3");

    /* Only the highest prefix in nicklist: prefixes read in IRC nicks */
    config_file_option_set (irc_config_look_multi_prefix_in_nicklist, "off", 1);
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test: [@+bob +carol alice]",
               "irc_353,irc_numeric,nick_server,log3");
    hashtable_set (ptr_server->names_channel_filter, "#test", "v");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test (filter: v): [@+bob +carol]",
               "irc_353,irc_numeric,nick_server,log3");
    config_file_option_unset (irc_config_look_multi_prefix_in_nicklist);

    /* Filter on voiced nicks: all prefixes are checked */
    hashtable_set (ptr_server->names_channel_filter, "#test", "v");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test (filter: v): [@+bob +carol]",
               "irc_353,irc_numeric,nick_server,log3");

    config_file_option_set (irc_config_look_multi_prefix_in_names, "off", 1);
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test: [@bob +carol alice]",
               "irc_353,irc_numeric,nick_server,log3");

    /* Filter on voiced nicks: only the highest prefix is checked */
    hashtable_set (ptr_server->names_channel_filter, "#test", "v");
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test (filter: v): [+carol]",
               "irc_353,irc_numeric,nick_server,log3");

    config_file_option_unset (irc_config_look_multi_prefix_in_names);
    hashtable_remove (ptr_server->cap_list, "multi-prefix");
    irc_nick_nicklist_set_prefix_all ();

    /* Nick in nicklist but not in IRC nicks: nicklist prefix is used */
    CHECK(gui_nicklist_add_nick (ptr_server->channels->buffer, NULL, "zed",
                                 NULL, "@", NULL, 1));
    RECV(":server 366 alice #test :End of /NAMES list");
    CHECK_CHAN("--", "Nicks #test: [@bob +carol alice @zed]",
               "irc_353,irc_numeric,nick_server,log3");

    config_file_option_unset (irc_config_look_display_join_message);
}

/*
 * Test functions:
 *   irc_protocol_cb_367 (banlist)
 */

TEST(IrcProtocolWithServer, 367)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 367");
    CHECK_ERROR_PARAMS("367", 0, 3);
    RECV(":server 367 alice");
    CHECK_ERROR_PARAMS("367", 1, 3);
    RECV(":server 367 alice #test");
    CHECK_ERROR_PARAMS("367", 2, 3);

    RECV(":server 367 alice #test nick1!user1@host1_\00304red");
    CHECK_CHAN("--", "[#test] [1] nick1!user1@host1_red banned",
               "irc_367,irc_numeric,nick_server,log3");
    RECV(":server 367 alice #test nick1!user1_\00304red@host1_\00304red "
         "nick2!user2_\00304red@host2_\00304red ");
    CHECK_CHAN("--",
               "[#test] [2] nick1!user1_red@host1_red banned by nick2 (user2_red@host2_red)",
               "irc_367,irc_numeric,nick_server,log3");
    RECV(":server 367 alice #test nick1!user1_\00304red@host1_\00304red "
         "nick2!user2_\00304red@host2_\00304red 1205585109 ");
    CHECK_CHAN("--",
               "[#test] [3] nick1!user1_red@host1_red banned "
               "by nick2 (user2_red@host2_red) on Sat, 15 Mar 2008 12:45:09",
               "irc_367,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 367 alice #xyz nick1!user1_\00304red@host1_\00304red");
    CHECK_SRV("--", "[#xyz] nick1!user1_red@host1_red banned",
              "irc_367,irc_numeric,nick_server,log3");
    RECV(":server 367 alice #xyz nick1!user1_\00304red@host1_\00304red "
         "nick2!user2_\00304red@host2_\00304red");
    CHECK_SRV("--", "[#xyz] nick1!user1_red@host1_red banned by nick2 (user2_red@host2_red)",
              "irc_367,irc_numeric,nick_server,log3");
    RECV(":server 367 alice #xyz nick1!user1_\00304red@host1_\00304red "
         "nick2!user2_\00304red@host2_\00304red 1205585109");
    CHECK_SRV("--", "[#xyz] nick1!user1_red@host1_red banned by nick2 (user2_red@host2_red) "
              "on Sat, 15 Mar 2008 12:45:09",
              "irc_367,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_368 (end of banlist)
 */

TEST(IrcProtocolWithServer, 368)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 368");
    CHECK_ERROR_PARAMS("368", 0, 2);
    RECV(":server 368 alice");
    CHECK_ERROR_PARAMS("368", 1, 2);

    RECV(":server 368 alice #test");
    CHECK_CHAN("--", "[#test]", "irc_368,irc_numeric,nick_server,log3");
    RECV(":server 368 alice #test end");
    CHECK_CHAN("--", "[#test] end", "irc_368,irc_numeric,nick_server,log3");
    RECV(":server 368 alice #test : \002End of Channel Ban List ");
    CHECK_CHAN("--", "[#test]  End of Channel Ban List ",
               "irc_368,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 368 alice #xyz");
    CHECK_SRV("--", "[#xyz]", "irc_368,irc_numeric,nick_server,log3");
    RECV(":server 368 alice #xyz end");
    CHECK_SRV("--", "[#xyz] end", "irc_368,irc_numeric,nick_server,log3");
    RECV(":server 368 alice #xyz :\002End of Channel Ban List");
    CHECK_SRV("--", "[#xyz] End of Channel Ban List",
              "irc_368,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_401 (no such nick/channel)
 */

TEST(IrcProtocolWithServer, 401)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 401");
    CHECK_ERROR_PARAMS("401", 0, 2);
    RECV(":server 401 alice");
    CHECK_ERROR_PARAMS("401", 1, 2);

    RECV(":server 401 alice bob");
    CHECK_SRV("--", "bob", "irc_401,irc_numeric,nick_server,log3");
    RECV(":server 401 alice bob : \002No such nick/channel ");
    CHECK_SRV("--", "bob:  No such nick/channel ",
              "irc_401,irc_numeric,nick_server,log3");

    RECV(":server 401 alice #unknown :\002No such nick/channel");
    CHECK_SRV("--", "#unknown: No such nick/channel",
              "irc_401,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_402 (no such server)
 */

TEST(IrcProtocolWithServer, 402)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 402");
    CHECK_ERROR_PARAMS("402", 0, 2);
    RECV(":server 402 alice");
    CHECK_ERROR_PARAMS("402", 1, 2);

    RECV(":server 402 alice server");
    CHECK_SRV("--", "server", "irc_402,irc_numeric,nick_server,log3");
    RECV(":server 402 alice server : \002No such server ");
    CHECK_SRV("--", "server:  No such server ",
              "irc_402,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_403 (no such channel)
 */

TEST(IrcProtocolWithServer, 403)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 403");
    CHECK_ERROR_PARAMS("403", 0, 2);
    RECV(":server 403 alice");
    CHECK_ERROR_PARAMS("403", 1, 2);

    RECV(":server 403 alice #test2");
    CHECK_SRV("--", "#test2", "irc_403,irc_numeric,nick_server,log3");
    RECV(":server 403 alice #test2 : \002No such channel ");
    CHECK_SRV("--", "#test2:  No such channel ",
              "irc_403,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_404 (cannot send to channel)
 */

TEST(IrcProtocolWithServer, 404)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 404");
    CHECK_ERROR_PARAMS("404", 0, 2);
    RECV(":server 404 alice");
    CHECK_ERROR_PARAMS("404", 1, 2);

    RECV(":server 404 alice #test");
    CHECK_SRV("--", "#test", "irc_404,irc_numeric,nick_server,log3");
    RECV(":server 404 alice #test : \002Cannot send to channel ");
    CHECK_CHAN("--", "#test:  Cannot send to channel ",
               "irc_404,irc_numeric,nick_server,log3");
    RECV(":server 404 alice #test2 :\002Cannot send to channel");
    CHECK_SRV("--", "#test2: Cannot send to channel",
              "irc_404,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_405 (too many channels)
 */

TEST(IrcProtocolWithServer, 405)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 405");
    CHECK_ERROR_PARAMS("405", 0, 2);
    RECV(":server 405 alice");
    CHECK_ERROR_PARAMS("405", 1, 2);

    RECV(":server 405 alice #test2");
    CHECK_SRV("--", "#test2", "irc_405,irc_numeric,nick_server,log3");
    RECV(":server 405 alice #test2 : \002You have joined too many channels ");
    CHECK_SRV("--", "#test2:  You have joined too many channels ",
              "irc_405,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_406 (was no such nick)
 */

TEST(IrcProtocolWithServer, 406)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 406");
    CHECK_ERROR_PARAMS("406", 0, 2);
    RECV(":server 406 alice");
    CHECK_ERROR_PARAMS("406", 1, 2);

    RECV(":server 406 alice bob");
    CHECK_SRV("--", "bob", "irc_406,irc_numeric,nick_server,log3");
    RECV(":server 406 alice bob : \002There was no such nick ");
    CHECK_SRV("--", "bob:  There was no such nick ",
              "irc_406,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_407 (too many targets)
 */

TEST(IrcProtocolWithServer, 407)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 407");
    CHECK_ERROR_PARAMS("407", 0, 2);
    RECV(":server 407 alice");
    CHECK_ERROR_PARAMS("407", 1, 2);

    RECV(":server 407 alice bob@host");
    CHECK_SRV("--", "bob@host", "irc_407,irc_numeric,nick_server,log3");
    RECV(":server 407 alice bob@host : \002Duplicate recipients. No message delivered ");
    CHECK_SRV("--", "bob@host:  Duplicate recipients. No message delivered ",
              "irc_407,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_409 (no origin)
 */

TEST(IrcProtocolWithServer, 409)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 409");
    CHECK_ERROR_PARAMS("409", 0, 2);
    RECV(":server 409 alice");
    CHECK_ERROR_PARAMS("409", 1, 2);

    RECV(":server 409 alice : \002No origin specified ");
    CHECK_SRV("--", " No origin specified ",
              "irc_409,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_411 (no recipient)
 */

TEST(IrcProtocolWithServer, 411)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 411");
    CHECK_ERROR_PARAMS("411", 0, 2);
    RECV(":server 411 alice");
    CHECK_ERROR_PARAMS("411", 1, 2);

    RECV(":server 411 alice : \002No recipient given (PRIVMSG) ");
    CHECK_SRV("--", " No recipient given (PRIVMSG) ",
              "irc_411,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_412 (no text to send)
 */

TEST(IrcProtocolWithServer, 412)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 412");
    CHECK_ERROR_PARAMS("412", 0, 2);
    RECV(":server 412 alice");
    CHECK_ERROR_PARAMS("412", 1, 2);

    RECV(":server 412 alice : \002No text to send ");
    CHECK_SRV("--", " No text to send ",
              "irc_412,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_413 (no toplevel)
 */

TEST(IrcProtocolWithServer, 413)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 413");
    CHECK_ERROR_PARAMS("413", 0, 2);
    RECV(":server 413 alice");
    CHECK_ERROR_PARAMS("413", 1, 2);

    RECV(":server 413 alice mask");
    CHECK_SRV("--", "mask", "irc_413,irc_numeric,nick_server,log3");
    RECV(":server 413 alice mask : \002No toplevel domain specified ");
    CHECK_SRV("--", "mask:  No toplevel domain specified ",
              "irc_413,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_414 (wildcard in toplevel domain)
 */

TEST(IrcProtocolWithServer, 414)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 414");
    CHECK_ERROR_PARAMS("414", 0, 2);
    RECV(":server 414 alice");
    CHECK_ERROR_PARAMS("414", 1, 2);

    RECV(":server 414 alice mask");
    CHECK_SRV("--", "mask", "irc_414,irc_numeric,nick_server,log3");
    RECV(":server 414 alice mask : \002Wildcard in toplevel domain ");
    CHECK_SRV("--", "mask:  Wildcard in toplevel domain ",
              "irc_414,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_415 (cannot send to channel)
 */

TEST(IrcProtocolWithServer, 415)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 415");
    CHECK_ERROR_PARAMS("415", 0, 2);
    RECV(":server 415 alice");
    CHECK_ERROR_PARAMS("415", 1, 2);

    RECV(":server 415 alice #test");
    CHECK_SRV("--", "#test", "irc_415,irc_numeric,nick_server,log3");
    RECV(":server 415 alice #test : \002Cannot send message to channel (+R) ");
    CHECK_CHAN("--", "#test:  Cannot send message to channel (+R) ",
               "irc_415,irc_numeric,nick_server,log3");
    RECV(":server 415 alice #test2 :\002Cannot send message to channel (+R)");
    CHECK_SRV("--", "#test2: Cannot send message to channel (+R)",
              "irc_415,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_421 (unknown command)
 */

TEST(IrcProtocolWithServer, 421)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 421");
    CHECK_ERROR_PARAMS("421", 0, 2);
    RECV(":server 421 alice");
    CHECK_ERROR_PARAMS("421", 1, 2);

    RECV(":server 421 alice UNKNOWN");
    CHECK_SRV("--", "UNKNOWN", "irc_421,irc_numeric,nick_server,log3");
    RECV(":server 421 alice UNKNOWN : \002Unknown command ");
    CHECK_SRV("--", "UNKNOWN:  Unknown command ",
              "irc_421,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_422 (MOTD is missing)
 */

TEST(IrcProtocolWithServer, 422)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 422");
    CHECK_ERROR_PARAMS("422", 0, 2);
    RECV(":server 422 alice");
    CHECK_ERROR_PARAMS("422", 1, 2);

    RECV(":server 422 alice : \002MOTD file is missing ");
    CHECK_SRV("--", " MOTD file is missing ",
              "irc_422,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_423 (no administrative info)
 */

TEST(IrcProtocolWithServer, 423)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 423");
    CHECK_ERROR_PARAMS("423", 0, 2);
    RECV(":server 423 alice");
    CHECK_ERROR_PARAMS("423", 1, 2);

    RECV(":server 423 alice server");
    CHECK_SRV("--", "server", "irc_423,irc_numeric,nick_server,log3");
    RECV(":server 423 alice server : \002No administrative info available ");
    CHECK_SRV("--", "server:  No administrative info available ",
              "irc_423,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_424 (file error)
 */

TEST(IrcProtocolWithServer, 424)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 424");
    CHECK_ERROR_PARAMS("424", 0, 2);
    RECV(":server 424 alice");
    CHECK_ERROR_PARAMS("424", 1, 2);

    RECV(":server 424 alice : \002File error doing read on /path/to/file ");
    CHECK_SRV("--", " File error doing read on /path/to/file ",
              "irc_424,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_431 (no nickname given)
 */

TEST(IrcProtocolWithServer, 431)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 431");
    CHECK_ERROR_PARAMS("431", 0, 2);
    RECV(":server 431 alice");
    CHECK_ERROR_PARAMS("431", 1, 2);

    RECV(":server 431 alice : \002No nickname given ");
    CHECK_SRV("--", " No nickname given ",
              "irc_431,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_432 (erroneous nickname, not connected)
 */

TEST(IrcProtocolWithServer, 432_not_connected)
{
    RECV(":server 432 * alice error");
    CHECK_SRV("--", "* alice error", "");
    CHECK_SRV("=!=",
              "irc: nickname \"nick1\" is invalid, trying nickname \"nick2\"",
              "");

    RECV(":server 432 * :alice error");
    CHECK_SRV("--", "* alice error", "");
    CHECK_SRV("=!=",
              "irc: nickname \"nick2\" is invalid, trying nickname \"nick3\"",
              "");

    RECV(":server 432 * alice : \002Erroneous Nickname ");
    CHECK_SRV("--", "* alice  Erroneous Nickname ", "");
    CHECK_SRV("=!=",
              "irc: nickname \"nick3\" is invalid, trying nickname \"nick1_\"",
              "");

    RECV(":server 432 * alice1 :\002Erroneous Nickname");
    CHECK_SRV("--", "* alice1 Erroneous Nickname", "");
    CHECK_SRV("=!=",
              "irc: nickname \"nick1_\" is invalid, "
              "trying nickname \"nick1__\"",
              "");
}

/*
 * Test functions:
 *   irc_protocol_cb_432 (erroneous nickname, connected)
 */

TEST(IrcProtocolWithServer, 432_connected)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 432");
    CHECK_ERROR_PARAMS("432", 0, 2);
    RECV(":server 432 alice");
    CHECK_ERROR_PARAMS("432", 1, 2);

    RECV(":server 432 alice test%+");
    CHECK_SRV("--", "test%+", "irc_432,irc_numeric,nick_server,log3");
    RECV(":server 432 alice test%+ error");
    CHECK_SRV("--", "test%+: error", "irc_432,irc_numeric,nick_server,log3");
    RECV(":server 432 alice test%+ : \002Erroneous Nickname ");
    CHECK_SRV("--", "test%+:  Erroneous Nickname ",
              "irc_432,irc_numeric,nick_server,log3");

    /*
     * Special case: erroneous nick is a channel: check that the message is
     * still displayed on the server buffer.
     */
    RECV(":server 432 alice #test : \002Erroneous Nickname ");
    CHECK_SRV("--", "#test:  Erroneous Nickname ",
              "irc_432,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_433 (nickname already in use, not connected)
 */

TEST(IrcProtocolWithServer, 433_not_connected)
{
    RECV(":server 433 * alice error");
    CHECK_SRV("--",
              "irc: nickname \"nick1\" is already in use, "
              "trying nickname \"nick2\"",
              "");

    RECV(":server 433 * alice : Nickname is already in use. ");
    CHECK_SRV("--",
              "irc: nickname \"nick2\" is already in use, "
              "trying nickname \"nick3\"",
              "");

    RECV(":server 433 * alice1 :Nickname is already in use.");
    CHECK_SRV("--",
              "irc: nickname \"nick3\" is already in use, "
              "trying nickname \"nick1_\"",
              "");
}

/*
 * Test functions:
 *   irc_protocol_cb_433 (nickname already in use, connected)
 */

TEST(IrcProtocolWithServer, 433_connected)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 433");
    CHECK_ERROR_PARAMS("433", 0, 2);
    RECV(":server 433 alice");
    CHECK_ERROR_PARAMS("433", 1, 2);

    RECV(":server 433 alice test");
    CHECK_SRV("--", "test", "irc_433,irc_numeric,nick_server,log3");
    RECV(":server 433 alice test error");
    CHECK_SRV("--", "test: error", "irc_433,irc_numeric,nick_server,log3");
    RECV(":server 433 alice test : \002Nickname is already in use. ");
    CHECK_SRV("--", "test:  Nickname is already in use. ",
              "irc_433,irc_numeric,nick_server,log3");

    /*
     * Special case: nickname already used looks like a channel (it should
     * never happen in practice): check that the message is still displayed
     * on the server buffer.
     */
    RECV(":server 433 alice #test : \002Nickname is already in use. ");
    CHECK_SRV("--", "#test:  Nickname is already in use. ",
              "irc_433,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_436 (nickname collision)
 */

TEST(IrcProtocolWithServer, 436)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 436");
    CHECK_ERROR_PARAMS("436", 0, 2);
    RECV(":server 436 alice");
    CHECK_ERROR_PARAMS("436", 1, 2);

    RECV(":server 436 alice bob");
    CHECK_SRV("--", "bob", "irc_436,irc_numeric,nick_server,log3");
    RECV(":server 436 alice bob error");
    CHECK_SRV("--", "bob: error", "irc_436,irc_numeric,nick_server,log3");
    RECV(":server 436 alice bob : \002Nickname collision KILL ");
    CHECK_SRV("--", "bob:  Nickname collision KILL ",
              "irc_436,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_437 (nick/channel temporarily unavailable, not connected)
 */

TEST(IrcProtocolWithServer, 437_not_connected)
{
    RECV(":server 437 * alice error");
    CHECK_SRV("--", "* alice error", "irc_437,irc_numeric,nick_server,log3");
    RECV(":server 437 * alice : \002Nick/channel is temporarily unavailable ");
    CHECK_SRV("--", "* alice  Nick/channel is temporarily unavailable ",
              "irc_437,irc_numeric,nick_server,log3");
    RECV(":server 437 * alice1 :\002Nick/channel is temporarily unavailable");
    CHECK_SRV("--", "* alice1 Nick/channel is temporarily unavailable",
              "irc_437,irc_numeric,nick_server,log3");

    /* Current nick unavailable: next nicks tried. */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".nicks_alternate "
                   "off");
    RECV(":server 437 * nick1 :Nick/channel is temporarily unavailable");
    CHECK_SRV("=!=",
              "irc: nickname \"nick1\" is unavailable, trying nickname "
              "\"nick2\"",
              "");
    CHECK_SENT("NICK nick2");
    STRCMP_EQUAL("nick2", ptr_server->nick);
    RECV(":server 437 * nick2 :Nick/channel is temporarily unavailable");
    CHECK_SENT("NICK nick3");
    STRCMP_EQUAL("nick3", ptr_server->nick);

    /* All nicks unavailable: disconnection. */
    RECV(":server 437 * nick3 :Nick/channel is temporarily unavailable");
    CHECK_SRV("=!=",
              "irc: all declared nicknames are already in use or invalid, "
              "closing connection with server",
              "");
    CHECK_SENT(NULL);
    POINTERS_EQUAL(NULL, ptr_server->hook_fd);
}

/*
 * Test functions:
 *   irc_protocol_cb_437 (nick/channel temporarily unavailable, connected)
 */

TEST(IrcProtocolWithServer, 437_connected)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 437");
    CHECK_ERROR_PARAMS("437", 0, 2);
    RECV(":server 437 alice");
    CHECK_ERROR_PARAMS("437", 1, 2);

    RECV(":server 437 * alice");
    CHECK_SRV("--", "* alice", "irc_437,irc_numeric,nick_server,log3");
    RECV(":server 437 * alice error");
    CHECK_SRV("--", "* alice error", "irc_437,irc_numeric,nick_server,log3");
    RECV(":server 437 * alice : \002Nick/channel is temporarily unavailable ");
    CHECK_SRV("--", "* alice  Nick/channel is temporarily unavailable ",
              "irc_437,irc_numeric,nick_server,log3");
    RECV(":server 437 alice #test :\002Cannot change nickname while banned on channel");
    CHECK_SRV("--", "#test: Cannot change nickname while banned on channel",
              "irc_437,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_438 (not authorized to change nickname)
 */

TEST(IrcProtocolWithServer, 438)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 438");
    CHECK_ERROR_PARAMS("438", 0, 2);
    RECV(":server 438 alice");
    CHECK_ERROR_PARAMS("438", 1, 2);

    RECV(":server 438 alice alice2");
    CHECK_SRV("--", "alice alice2", "irc_438,irc_numeric,nick_server,log3");
    RECV(":server 438 alice alice2 error");
    CHECK_SRV("--", "error (alice => alice2)",
              "irc_438,irc_numeric,nick_server,log3");
    RECV(":server 438 alice alice2 : \002Nick change too fast. "
         "Please wait 30 seconds. ");
    CHECK_SRV("--",
              " Nick change too fast. Please wait 30 seconds.  (alice => alice2)",
              "irc_438,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_441 (user not in channel)
 */

TEST(IrcProtocolWithServer, 441)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 441");
    CHECK_ERROR_PARAMS("441", 0, 2);
    RECV(":server 441 alice");
    CHECK_ERROR_PARAMS("441", 1, 2);

    RECV(":server 441 alice bob");
    CHECK_SRV("--", "bob", "irc_441,irc_numeric,nick_server,log3");
    RECV(":server 441 alice bob #test2");
    CHECK_SRV("--", "bob: #test2", "irc_441,irc_numeric,nick_server,log3");
    RECV(":server 441 alice bob #test2 : \002They aren't on that channel ");
    CHECK_SRV("--", "bob: #test2  They aren't on that channel ",
              "irc_441,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_442 (not on channel)
 */

TEST(IrcProtocolWithServer, 442)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 442");
    CHECK_ERROR_PARAMS("442", 0, 2);
    RECV(":server 442 alice");
    CHECK_ERROR_PARAMS("442", 1, 2);

    RECV(":server 442 alice #test2");
    CHECK_SRV("--", "#test2", "irc_442,irc_numeric,nick_server,log3");
    RECV(":server 442 alice #test2 : \002You're not on that channel ");
    CHECK_SRV("--", "#test2:  You're not on that channel ",
              "irc_442,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_443 (user already on channel)
 */

TEST(IrcProtocolWithServer, 443)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 443");
    CHECK_ERROR_PARAMS("443", 0, 2);
    RECV(":server 443 alice");
    CHECK_ERROR_PARAMS("443", 1, 2);

    RECV(":server 443 alice bob");
    CHECK_SRV("--", "bob", "irc_443,irc_numeric,nick_server,log3");
    RECV(":server 443 alice bob #test2");
    CHECK_SRV("--", "bob: #test2", "irc_443,irc_numeric,nick_server,log3");
    RECV(":server 443 alice bob #test2 : \002is already on channel ");
    CHECK_SRV("--", "bob: #test2  is already on channel ",
              "irc_443,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_444 (user not logged in)
 */

TEST(IrcProtocolWithServer, 444)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 444");
    CHECK_ERROR_PARAMS("444", 0, 2);
    RECV(":server 444 alice");
    CHECK_ERROR_PARAMS("444", 1, 2);

    RECV(":server 444 alice bob");
    CHECK_SRV("--", "bob", "irc_444,irc_numeric,nick_server,log3");
    RECV(":server 444 alice bob error");
    CHECK_SRV("--", "bob: error", "irc_444,irc_numeric,nick_server,log3");
    RECV(":server 444 alice bob : \002User not logged in ");
    CHECK_SRV("--", "bob:  User not logged in ",
              "irc_444,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_445 (SUMMON has been disabled)
 */

TEST(IrcProtocolWithServer, 445)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 445");
    CHECK_ERROR_PARAMS("445", 0, 2);
    RECV(":server 445 alice");
    CHECK_ERROR_PARAMS("445", 1, 2);

    RECV(":server 445 alice : \002SUMMON has been disabled ");
    CHECK_SRV("--", " SUMMON has been disabled ",
              "irc_445,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_446 (USERS has been disabled)
 */

TEST(IrcProtocolWithServer, 446)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 446");
    CHECK_ERROR_PARAMS("446", 0, 2);
    RECV(":server 446 alice");
    CHECK_ERROR_PARAMS("446", 1, 2);

    RECV(":server 446 alice : \002USERS has been disabled ");
    CHECK_SRV("--", " USERS has been disabled ",
              "irc_446,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_451 (you are not registered)
 */

TEST(IrcProtocolWithServer, 451)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 451");
    CHECK_ERROR_PARAMS("451", 0, 2);
    RECV(":server 451 alice");
    CHECK_ERROR_PARAMS("451", 1, 2);

    RECV(":server 451 alice : \002You have not registered ");
    CHECK_SRV("--", " You have not registered ",
              "irc_451,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_461 (not enough parameters)
 */

TEST(IrcProtocolWithServer, 461)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 461");
    CHECK_ERROR_PARAMS("461", 0, 2);
    RECV(":server 461 alice");
    CHECK_ERROR_PARAMS("461", 1, 2);

    RECV(":server 461 alice PRIVMSG");
    CHECK_SRV("--", "PRIVMSG", "irc_461,irc_numeric,nick_server,log3");
    RECV(":server 461 alice PRIVMSG : \002Not enough parameters ");
    CHECK_SRV("--", "PRIVMSG:  Not enough parameters ",
              "irc_461,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_462 (you may not register)
 */

TEST(IrcProtocolWithServer, 462)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 462");
    CHECK_ERROR_PARAMS("462", 0, 2);
    RECV(":server 462 alice");
    CHECK_ERROR_PARAMS("462", 1, 2);

    RECV(":server 462 alice : \002You may not reregister ");
    CHECK_SRV("--", " You may not reregister ",
              "irc_462,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_463 (host not privileged)
 */

TEST(IrcProtocolWithServer, 463)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 463");
    CHECK_ERROR_PARAMS("463", 0, 2);
    RECV(":server 463 alice");
    CHECK_ERROR_PARAMS("463", 1, 2);

    RECV(":server 463 alice : \002Your host isn't among the privileged ");
    CHECK_SRV("--", " Your host isn't among the privileged ",
              "irc_463,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_464 (password incorrect)
 */

TEST(IrcProtocolWithServer, 464)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 464");
    CHECK_ERROR_PARAMS("464", 0, 2);
    RECV(":server 464 alice");
    CHECK_ERROR_PARAMS("464", 1, 2);

    RECV(":server 464 alice : \002Password incorrect ");
    CHECK_SRV("--", " Password incorrect ",
              "irc_464,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_465 (banned from this server)
 */

TEST(IrcProtocolWithServer, 465)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 465");
    CHECK_ERROR_PARAMS("465", 0, 2);
    RECV(":server 465 alice");
    CHECK_ERROR_PARAMS("465", 1, 2);

    RECV(":server 465 alice : \002You are banned from this server ");
    CHECK_SRV("--", " You are banned from this server ",
              "irc_465,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_467 (channel key already set)
 */

TEST(IrcProtocolWithServer, 467)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 467");
    CHECK_ERROR_PARAMS("467", 0, 2);
    RECV(":server 467 alice");
    CHECK_ERROR_PARAMS("467", 1, 2);

    RECV(":server 467 alice #test2");
    CHECK_SRV("--", "#test2", "irc_467,irc_numeric,nick_server,log3");
    RECV(":server 467 alice #test2 : \002Channel key already set ");
    CHECK_SRV("--", "#test2:  Channel key already set ",
              "irc_467,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_470 (forwarding to another channel)
 */

TEST(IrcProtocolWithServer, 470)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_hook *hook;
    time_t time_join;

    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 470");
    CHECK_ERROR_PARAMS("470", 0, 2);
    RECV(":server 470 alice");
    CHECK_ERROR_PARAMS("470", 1, 2);

    RECV(":server 470 alice #test");
    CHECK_SRV("--", "#test", "irc_470,irc_numeric,nick_server,log3");
    RECV(":server 470 alice #test #test2");
    CHECK_SRV("--", "#test: #test2", "irc_470,irc_numeric,nick_server,log3");
    RECV(":server 470 alice #test #test2 forwarding");
    CHECK_SRV("--", "#test: #test2 forwarding",
              "irc_470,irc_numeric,nick_server,log3");
    RECV(":server 470 alice #test #test2 : \002Forwarding to another channel ");
    CHECK_SRV("--", "#test: #test2  Forwarding to another channel ",
              "irc_470,irc_numeric,nick_server,log3");

    /*
     * Buffer of channel not joined (opened before the join): buffer,
     * autojoin and joins (manual, noswitch) renamed with the new channel.
     */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".autojoin_dynamic "
                   "on");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".autojoin "
                   "\"#chan1,#other\"");
    ptr_buffer = irc_channel_create_buffer (ptr_server,
                                            IRC_CHANNEL_TYPE_CHANNEL,
                                            "#chan1", 0, 0);
    CHECK(ptr_buffer);
    time_join = time (NULL);
    hashtable_set (ptr_server->join_manual, "#chan1", &time_join);
    hashtable_set (ptr_server->join_noswitch, "#chan1", &time_join);
    RECV(":server 470 alice #chan1 ##chan1 :Forwarding to another channel");
    CHECK_SRV("--", "#chan1: ##chan1 Forwarding to another channel",
              "irc_470,irc_numeric,nick_server,log3");
    STRCMP_EQUAL("irc." IRC_FAKE_SERVER ".##chan1",
                 gui_buffer_get_string (ptr_buffer, "full_name"));
    STRCMP_EQUAL("##chan1", gui_buffer_get_string (ptr_buffer, "short_name"));
    STRCMP_EQUAL("##chan1",
                 gui_buffer_get_string (ptr_buffer, "localvar_channel"));
    STRCMP_EQUAL("##chan1,#other",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    CHECK(!hashtable_has_key (ptr_server->join_manual, "#chan1"));
    CHECK(hashtable_has_key (ptr_server->join_manual, "##chan1"));
    CHECK(!hashtable_has_key (ptr_server->join_noswitch, "#chan1"));
    CHECK(hashtable_has_key (ptr_server->join_noswitch, "##chan1"));

    /* Short name changed by the user: not updated. */
    gui_buffer_set (ptr_buffer, "short_name", "custom");
    RECV(":server 470 alice ##chan1 #chan3 :Forwarding to another channel");
    STRCMP_EQUAL("irc." IRC_FAKE_SERVER ".#chan3",
                 gui_buffer_get_string (ptr_buffer, "full_name"));
    STRCMP_EQUAL("custom", gui_buffer_get_string (ptr_buffer, "short_name"));
    STRCMP_EQUAL("#chan3",
                 gui_buffer_get_string (ptr_buffer, "localvar_channel"));
    gui_buffer_close (ptr_buffer);

    /* Buffer closed by a callback when it is renamed. */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".autojoin "
                   "\"#chan1,#other\"");
    ptr_buffer = irc_channel_create_buffer (ptr_server,
                                            IRC_CHANNEL_TYPE_CHANNEL,
                                            "#chan1", 0, 0);
    CHECK(ptr_buffer);
    hashtable_set (ptr_server->join_manual, "#chan1", &time_join);
    hook = hook_signal (NULL, "buffer_renamed",
                        &test_irc_signal_close_buffer_cb, NULL, NULL);
    CHECK(hook);
    RECV(":server 470 alice #chan1 ##chan1 :Forwarding to another channel");
    unhook (hook);
    LONGS_EQUAL(0, gui_buffer_valid (ptr_buffer));
    STRCMP_EQUAL("##chan1,#other",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_AUTOJOIN]));
    CHECK(!hashtable_has_key (ptr_server->join_manual, "#chan1"));
    CHECK(hashtable_has_key (ptr_server->join_manual, "##chan1"));
}

/*
 * Test functions:
 *   irc_protocol_cb_471 (channel is already full)
 */

TEST(IrcProtocolWithServer, 471)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 471");
    CHECK_ERROR_PARAMS("471", 0, 2);
    RECV(":server 471 alice");
    CHECK_ERROR_PARAMS("471", 1, 2);

    RECV(":server 471 alice #test2");
    CHECK_SRV("--", "#test2", "irc_471,irc_numeric,nick_server,log3");
    RECV(":server 471 alice #test2 : \002Cannot join channel (+l) ");
    CHECK_SRV("--", "#test2:  Cannot join channel (+l) ",
              "irc_471,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_472 (unknown mode char to me)
 */

TEST(IrcProtocolWithServer, 472)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 472");
    CHECK_ERROR_PARAMS("472", 0, 2);
    RECV(":server 472 alice");
    CHECK_ERROR_PARAMS("472", 1, 2);

    RECV(":server 472 alice x");
    CHECK_SRV("--", "x", "irc_472,irc_numeric,nick_server,log3");
    RECV(":server 472 alice x : \002is unknown mode char to me ");
    CHECK_SRV("--", "x:  is unknown mode char to me ",
              "irc_472,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_473 (cannot join (invite only))
 */

TEST(IrcProtocolWithServer, 473)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 473");
    CHECK_ERROR_PARAMS("473", 0, 2);
    RECV(":server 473 alice");
    CHECK_ERROR_PARAMS("473", 1, 2);

    RECV(":server 473 alice #test2");
    CHECK_SRV("--", "#test2", "irc_473,irc_numeric,nick_server,log3");
    RECV(":server 473 alice #test2 : \002Cannot join channel (+i) ");
    CHECK_SRV("--", "#test2:  Cannot join channel (+i) ",
              "irc_473,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_474 (cannot join (banned))
 */

TEST(IrcProtocolWithServer, 474)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 474");
    CHECK_ERROR_PARAMS("474", 0, 2);
    RECV(":server 474 alice");
    CHECK_ERROR_PARAMS("474", 1, 2);

    RECV(":server 474 alice #test2");
    CHECK_SRV("--", "#test2", "irc_474,irc_numeric,nick_server,log3");
    RECV(":server 474 alice #test2 : \002Cannot join channel (+b) ");
    CHECK_SRV("--", "#test2:  Cannot join channel (+b) ",
              "irc_474,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_475 (cannot join (bad key))
 */

TEST(IrcProtocolWithServer, 475)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 475");
    CHECK_ERROR_PARAMS("475", 0, 2);
    RECV(":server 475 alice");
    CHECK_ERROR_PARAMS("475", 1, 2);

    RECV(":server 475 alice #test2");
    CHECK_SRV("--", "#test2", "irc_475,irc_numeric,nick_server,log3");
    RECV(":server 475 alice #test2 : \002Cannot join channel (+k) ");
    CHECK_SRV("--", "#test2:  Cannot join channel (+k) ",
              "irc_475,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_476 (bad channel mask)
 */

TEST(IrcProtocolWithServer, 476)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 476");
    CHECK_ERROR_PARAMS("476", 0, 2);
    RECV(":server 476 alice");
    CHECK_ERROR_PARAMS("476", 1, 2);

    RECV(":server 476 alice #test2");
    CHECK_SRV("--", "#test2", "irc_476,irc_numeric,nick_server,log3");
    RECV(":server 476 alice #test2 : \002Bad Channel Mask ");
    CHECK_SRV("--", "#test2:  Bad Channel Mask ",
              "irc_476,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_477 (channel doesn't support modes)
 */

TEST(IrcProtocolWithServer, 477)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 477");
    CHECK_ERROR_PARAMS("477", 0, 2);
    RECV(":server 477 alice");
    CHECK_ERROR_PARAMS("477", 1, 2);

    RECV(":server 477 alice #test2");
    CHECK_SRV("--", "#test2", "irc_477,irc_numeric,nick_server,log3");
    RECV(":server 477 alice #test2 : \002Channel doesn't support modes ");
    CHECK_SRV("--", "#test2:  Channel doesn't support modes ",
              "irc_477,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_481 (you're not an IRC operator)
 */

TEST(IrcProtocolWithServer, 481)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 481");
    CHECK_ERROR_PARAMS("481", 0, 2);
    RECV(":server 481 alice");
    CHECK_ERROR_PARAMS("481", 1, 2);

    RECV(":server 481 alice : \002Permission Denied- You're not an IRC operator ");
    CHECK_SRV("--", " Permission Denied- You're not an IRC operator ",
              "irc_481,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_482 (you're not channel operator)
 */

TEST(IrcProtocolWithServer, 482)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 482");
    CHECK_ERROR_PARAMS("482", 0, 2);
    RECV(":server 482 alice");
    CHECK_ERROR_PARAMS("482", 1, 2);

    RECV(":server 482 alice #test2");
    CHECK_SRV("--", "#test2", "irc_482,irc_numeric,nick_server,log3");
    RECV(":server 482 alice #test2 : \002You're not channel operator ");
    CHECK_SRV("--", "#test2:  You're not channel operator ",
              "irc_482,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_483 (you can't kill a server!)
 */

TEST(IrcProtocolWithServer, 483)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 483");
    CHECK_ERROR_PARAMS("483", 0, 2);
    RECV(":server 483 alice");
    CHECK_ERROR_PARAMS("483", 1, 2);

    RECV(":server 483 alice : \002You cant kill a server! ");
    CHECK_SRV("--", " You cant kill a server! ",
              "irc_483,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_484 (your connection is restricted!)
 */

TEST(IrcProtocolWithServer, 484)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 484");
    CHECK_ERROR_PARAMS("484", 0, 2);
    RECV(":server 484 alice");
    CHECK_ERROR_PARAMS("484", 1, 2);

    RECV(":server 484 alice : \002Your connection is restricted! ");
    CHECK_SRV("--", " Your connection is restricted! ",
              "irc_484,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_485 (not the original channel operator)
 */

TEST(IrcProtocolWithServer, 485)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 485");
    CHECK_ERROR_PARAMS("485", 0, 2);
    RECV(":server 485 alice");
    CHECK_ERROR_PARAMS("485", 1, 2);

    RECV(":server 485 alice : \002You're not the original channel operator ");
    CHECK_SRV("--", " You're not the original channel operator ",
              "irc_485,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_491 (no O-lines for your host)
 */

TEST(IrcProtocolWithServer, 491)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 491");
    CHECK_ERROR_PARAMS("491", 0, 2);
    RECV(":server 491 alice");
    CHECK_ERROR_PARAMS("491", 1, 2);

    RECV(":server 491 alice : \002No O-lines for your host ");
    CHECK_SRV("--", " No O-lines for your host ",
              "irc_491,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_501 (unknown mode flag)
 */

TEST(IrcProtocolWithServer, 501)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 501");
    CHECK_ERROR_PARAMS("501", 0, 2);
    RECV(":server 501 alice");
    CHECK_ERROR_PARAMS("501", 1, 2);

    RECV(":server 501 alice : \002Unknown MODE flag ");
    CHECK_SRV("--", " Unknown MODE flag ",
              "irc_501,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_502 (can't change mode for other users)
 */

TEST(IrcProtocolWithServer, 502)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 502");
    CHECK_ERROR_PARAMS("502", 0, 2);
    RECV(":server 502 alice");
    CHECK_ERROR_PARAMS("502", 1, 2);

    RECV(":server 502 alice : \002Cant change mode for other users ");
    CHECK_SRV("--", " Cant change mode for other users ",
              "irc_502,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_524 (help not found)
 */

TEST(IrcProtocolWithServer, 524)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 524");
    CHECK_ERROR_PARAMS("524", 0, 2);
    RECV(":server 524 alice");
    CHECK_ERROR_PARAMS("524", 1, 2);

    RECV(":server 524 alice UNKNOWN");
    CHECK_SRV("--", "UNKNOWN", "irc_524,irc_numeric,nick_server,log3");
    RECV(":server 524 alice UNKNOWN : \002Help not found ");
    CHECK_SRV("--", "UNKNOWN:  Help not found ",
              "irc_524,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_569 (whois, connecting from)
 */

TEST(IrcProtocolWithServer, 569)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 569");
    CHECK_ERROR_PARAMS("569", 0, 2);
    RECV(":server 569 alice");
    CHECK_ERROR_PARAMS("569", 1, 2);

    /* Whois, connecting from (UnrealIRCd) */
    RECV(":server 569 alice bob 12345 : \002is connecting from AS12345 [Hoster] ");
    CHECK_SRV("--", "[bob]  is connecting from AS12345 [Hoster]  (12345)",
              "irc_569,irc_numeric,nick_server,log3");

    /* Whois, connecting from (UnrealIRCd), no ASN */
    RECV(":server 569 alice bob :\002is connecting from AS12345 [Hoster]");
    CHECK_SRV("--", "[bob] is connecting from AS12345 [Hoster]",
              "irc_569,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_704 (start of HELP/HELPOP)
 */

TEST(IrcProtocolWithServer, 704)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 704");
    CHECK_ERROR_PARAMS("704", 0, 2);
    RECV(":server 704 alice");
    CHECK_ERROR_PARAMS("704", 1, 2);

    RECV(":server 704 alice MODE");
    CHECK_SRV("--", "MODE", "irc_704,irc_numeric,nick_server,log3");
    RECV(":server 704 alice MODE "
         ": MODE <target> [<modestring> [<mode arguments>...]] ");
    CHECK_SRV("--", "MODE:  MODE <target> [<modestring> [<mode arguments>...]] ",
              "irc_704,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_705 (body of HELP/HELPOP)
 */

TEST(IrcProtocolWithServer, 705)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 705");
    CHECK_ERROR_PARAMS("705", 0, 2);
    RECV(":server 705 alice");
    CHECK_ERROR_PARAMS("705", 1, 2);

    RECV(":server 705 alice MODE");
    CHECK_SRV("--", "MODE", "irc_705,irc_numeric,nick_server,log3");
    RECV(":server 705 alice MODE : \002Sets and removes modes from the given target. ");
    CHECK_SRV("--", "MODE:  Sets and removes modes from the given target. ",
              "irc_705,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_706 (end of HELP/HELPOP)
 */

TEST(IrcProtocolWithServer, 706)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 706");
    CHECK_ERROR_PARAMS("706", 0, 2);
    RECV(":server 706 alice");
    CHECK_ERROR_PARAMS("706", 1, 2);

    RECV(":server 706 alice MODE");
    CHECK_SRV("--", "MODE", "irc_706,irc_numeric,nick_server,log3");
    RECV(":server 706 alice MODE : \002End of /HELPOP ");
    CHECK_SRV("--", "MODE:  End of /HELPOP ",
              "irc_706,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_710 (knock: has asked for an invite)
 */

TEST(IrcProtocolWithServer, 710)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 710");
    CHECK_ERROR_PARAMS("710", 0, 3);
    RECV(":server 710 #test");
    CHECK_ERROR_PARAMS("710", 1, 3);
    RECV(":server 710 #test #test");
    CHECK_ERROR_PARAMS("710", 2, 3);

    RECV(":server 710 #test #test nick1!user1@host1");
    CHECK_CHAN("--", "nick1 (user1@host1) has asked for an invite",
               "irc_710,irc_numeric,notify_message,nick_nick1,host_user1@host1,log3");
    RECV(":server 710 #test #test nick1!user1@host1 : \002has asked for an invite. ");
    CHECK_CHAN("--", "nick1 (user1@host1)  has asked for an invite. ",
               "irc_710,irc_numeric,notify_message,nick_nick1,host_user1@host1,log3");

    /* Channel not found */
    RECV(":server 710 #xyz #xyz nick1!user1@host1");
    CHECK_ERROR_PARSE("710", ":server 710 #xyz #xyz nick1!user1@host1");
    RECV(":server 710 #xyz #xyz nick1!user1@host1 : \002has asked for an invite. ");
    CHECK_ERROR_PARSE("710", ":server 710 #xyz #xyz nick1!user1@host1 : \002has asked for an invite. ");
}

/*
 * Test functions:
 *   irc_protocol_cb_711 (knock: has been delivered)
 */

TEST(IrcProtocolWithServer, 711)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 711");
    CHECK_ERROR_PARAMS("711", 0, 3);
    RECV(":server 711 alice");
    CHECK_ERROR_PARAMS("711", 1, 3);
    RECV(":server 711 alice #test");
    CHECK_ERROR_PARAMS("711", 2, 3);

    RECV(":server 711 alice #test : \002Your KNOCK has been delivered. ");
    CHECK_SRV("--", "#test:  Your KNOCK has been delivered. ",
              "irc_711,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_712 (knock: too many knocks)
 */

TEST(IrcProtocolWithServer, 712)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 712");
    CHECK_ERROR_PARAMS("712", 0, 3);
    RECV(":server 712 alice");
    CHECK_ERROR_PARAMS("712", 1, 3);
    RECV(":server 712 alice #test");
    CHECK_ERROR_PARAMS("712", 2, 3);

    RECV(":server 712 alice #test : \002Too many KNOCKs (channel). ");
    CHECK_SRV("--", "#test:  Too many KNOCKs (channel). ",
              "irc_712,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_713 (knock: channel is open)
 */

TEST(IrcProtocolWithServer, 713)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 713");
    CHECK_ERROR_PARAMS("713", 0, 3);
    RECV(":server 713 alice");
    CHECK_ERROR_PARAMS("713", 1, 3);
    RECV(":server 713 alice #test");
    CHECK_ERROR_PARAMS("713", 2, 3);

    RECV(":server 713 alice #test : \002Channel is open. ");
    CHECK_SRV("--", "#test:  Channel is open. ",
              "irc_713,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_714 (knock: already on that channel)
 */

TEST(IrcProtocolWithServer, 714)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 714");
    CHECK_ERROR_PARAMS("714", 0, 3);
    RECV(":server 714 alice");
    CHECK_ERROR_PARAMS("714", 1, 3);
    RECV(":server 714 alice #test");
    CHECK_ERROR_PARAMS("714", 2, 3);

    RECV(":server 714 alice #test : \002You are already on that channel. ");
    CHECK_SRV("--", "#test:  You are already on that channel. ",
              "irc_714,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_716 (nick is in +g mode)
 */

TEST(IrcProtocolWithServer, 716)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 716");
    CHECK_ERROR_PARAMS("716", 0, 2);
    RECV(":server 716 alice");
    CHECK_ERROR_PARAMS("716", 1, 2);

    RECV(":server 716 alice bob : \002is in +g mode and must manually allow you to "
         "message them. Your message was discarded. ");
    CHECK_SRV("--",
              "bob:  is in +g mode and must manually allow you to message them. "
              "Your message was discarded. ",
              "irc_716,irc_numeric,nick_server,log3");

    /* Open private buffer. */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");

    RECV(":server 716 alice bob : \002is in +g mode and must manually allow you to "
         "message them. Your message was discarded. ");
    CHECK_PV("bob", "--",
             "bob:  is in +g mode and must manually allow you to message them. "
             "Your message was discarded. ",
             "irc_716,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_717 (nick has been informed that you messaged them)
 */

TEST(IrcProtocolWithServer, 717)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 717");
    CHECK_ERROR_PARAMS("717", 0, 2);
    RECV(":server 717 alice");
    CHECK_ERROR_PARAMS("717", 1, 2);

    RECV(":server 717 alice bob : \002has been informed that you messaged them. ");
    CHECK_SRV("--", "bob:  has been informed that you messaged them. ",
              "irc_717,irc_numeric,nick_server,log3");

    /* Open private buffer. */
    RECV(":bob!user@host PRIVMSG alice :hi Alice!");
    RECV(":server 717 alice bob : \002has been informed that you messaged them. ");
    CHECK_PV("bob", "--",
             "bob:  has been informed that you messaged them. ",
             "irc_717,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_728 (quietlist)
 */

TEST(IrcProtocolWithServer, 728)
{
    struct t_irc_channel *ptr_channel;
    struct t_irc_modelist *ptr_modelist;

    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 728");
    CHECK_ERROR_PARAMS("728", 0, 4);
    RECV(":server 728 alice");
    CHECK_ERROR_PARAMS("728", 1, 4);
    RECV(":server 728 alice #test");
    CHECK_ERROR_PARAMS("728", 2, 4);
    RECV(":server 728 alice #test q");
    CHECK_ERROR_PARAMS("728", 3, 4);

    RECV(":server 728 alice #test q nick1!user1_\00304red@host1_\00304red");
    CHECK_CHAN("--", "[#test] nick1!user1_red@host1_red quieted",
               "irc_728,irc_numeric,nick_server,log3");
    RECV(":server 728 alice #test q nick1!user1_\00304red@host1_\00304red "
         "alice!user_\00304red@host_\00304red");
    CHECK_CHAN("--", "[#test] nick1!user1_red@host1_red quieted by alice (user_red@host_red)",
               "irc_728,irc_numeric,nick_server,log3");
    RECV(":server 728 alice #test q nick1!user1_\00304red@host1_\00304red "
         "alice!user_\00304red@host_\00304red 1351350090 ");
    CHECK_CHAN("--",
               "[#test] nick1!user1_red@host1_red quieted by alice (user_red@host_red) "
               "on Sat, 27 Oct 2012 15:01:30",
               "irc_728,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 728 alice #xyz q nick1!user1_\00304red@host1_\00304red");
    CHECK_SRV("--", "[#xyz] nick1!user1_red@host1_red quieted",
              "irc_728,irc_numeric,nick_server,log3");
    RECV(":server 728 alice #xyz q nick1!user1_\00304red@host1_\00304red alice!user_\00304red@host_\00304red");
    CHECK_SRV("--", "[#xyz] nick1!user1_red@host1_red quieted by alice (user_red@host_red)",
              "irc_728,irc_numeric,nick_server,log3");
    RECV(":server 728 alice #xyz q nick1!user1_\00304red@host1_\00304red alice!user_\00304red@host_\00304red "
         "1351350090 ");
    CHECK_SRV("--", "[#xyz] nick1!user1_red@host1_red quieted by alice (user_red@host_red) "
              "on Sat, 27 Oct 2012 15:01:30",
              "irc_728,irc_numeric,nick_server,log3");

    /* Channel with a list for mode "q": items numbered and saved. */
    RECV(":server 005 alice CHANMODES=beIq,k,l,imnpst :are supported");
    RECV(":alice!user_a@host_a JOIN #quiet");
    RECV(":server 728 alice #quiet q nick1!user1@host1");
    CHECK(record_search ("irc." IRC_FAKE_SERVER ".#quiet", "--",
                        "[#quiet] [1] nick1!user1@host1 quieted",
                        "irc_728,irc_numeric,nick_server,log3"));
    RECV(":server 728 alice #quiet q nick2!user2@host2 alice!user@host");
    CHECK(record_search ("irc." IRC_FAKE_SERVER ".#quiet", "--",
                        "[#quiet] [2] nick2!user2@host2 quieted by alice "
                        "(user@host)",
                        "irc_728,irc_numeric,nick_server,log3"));
    RECV(":server 728 alice #quiet q nick3!user3@host3 alice!user@host "
         "1351350090");
    CHECK(record_search ("irc." IRC_FAKE_SERVER ".#quiet", "--",
                        "[#quiet] [3] nick3!user3@host3 quieted by alice "
                        "(user@host) on Sat, 27 Oct 2012 15:01:30",
                        "irc_728,irc_numeric,nick_server,log3"));
    ptr_channel = irc_channel_search (ptr_server, "#quiet");
    CHECK(ptr_channel);
    ptr_modelist = irc_modelist_search (ptr_channel, 'q');
    CHECK(ptr_modelist);
    LONGS_EQUAL(IRC_MODELIST_STATE_RECEIVING, ptr_modelist->state);
    CHECK(ptr_modelist->items);
    STRCMP_EQUAL("nick1!user1@host1", ptr_modelist->items->mask);
    POINTERS_EQUAL(NULL, ptr_modelist->items->setter);
    CHECK(ptr_modelist->last_item);
    STRCMP_EQUAL("nick3!user3@host3", ptr_modelist->last_item->mask);
    STRCMP_EQUAL("alice!user@host", ptr_modelist->last_item->setter);
    LONGS_EQUAL(1351350090, ptr_modelist->last_item->datetime);
}

/*
 * Test functions:
 *   irc_protocol_cb_729 (end of quietlist)
 */

TEST(IrcProtocolWithServer, 729)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 729");
    CHECK_ERROR_PARAMS("729", 0, 3);
    RECV(":server 729 alice");
    CHECK_ERROR_PARAMS("729", 1, 3);
    RECV(":server 729 alice #test");
    CHECK_ERROR_PARAMS("729", 2, 3);

    RECV(":server 729 alice #test q");
    CHECK_CHAN("--", "[#test]", "irc_729,irc_numeric,nick_server,log3");
    RECV(":server 729 alice #test q end");
    CHECK_CHAN("--", "[#test] end", "irc_729,irc_numeric,nick_server,log3");
    RECV(":server 729 alice #test q : \002End of Channel Quiet List ");
    CHECK_CHAN("--", "[#test]  End of Channel Quiet List ",
               "irc_729,irc_numeric,nick_server,log3");

    /* Channel not found */
    RECV(":server 729 alice #xyz q");
    CHECK_SRV("--", "[#xyz]", "irc_729,irc_numeric,nick_server,log3");
    RECV(":server 729 alice #xyz q end");
    CHECK_SRV("--", "[#xyz] end", "irc_729,irc_numeric,nick_server,log3");
    RECV(":server 729 alice #xyz q : \002End of Channel Quiet List ");
    CHECK_SRV("--", "[#xyz]  End of Channel Quiet List ",
              "irc_729,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_730 (monitored nicks are online (RPL_MONONLINE))
 *   irc_protocol_cb_731 (monitored nicks are offline (RPL_MONOFFLINE))
 */

TEST(IrcProtocolWithServer, 730)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 730");
    CHECK_ERROR_PARAMS("730", 0, 2);
    RECV(":server 730 alice");
    CHECK_ERROR_PARAMS("730", 1, 2);
    RECV(":server 731");
    CHECK_ERROR_PARAMS("731", 0, 2);
    RECV(":server 731 alice");
    CHECK_ERROR_PARAMS("731", 1, 2);

    /* Without notify */
    RECV(":server 730 alice : nick1!user1@host1,nick2!user2@host2 ");
    CHECK_SRV("--", "notify: nick1 (user1@host1) is connected",
              "irc_notify,irc_notify_join,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is connected",
              "irc_notify,irc_notify_join,nick_nick2,notify_message,log3");
    RECV(":server 730 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick1 (user1@host1) is connected",
              "irc_notify,irc_notify_join,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is connected",
              "irc_notify,irc_notify_join,nick_nick2,notify_message,log3");

    RECV(":server 731 alice : nick1!user1@host1,nick2!user2@host2 ");
    CHECK_SRV("--", "notify: nick1 (user1@host1) is offline",
              "irc_notify,irc_notify_quit,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is offline",
              "irc_notify,irc_notify_quit,nick_nick2,notify_message,log3");
    RECV(":server 731 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick1 (user1@host1) is offline",
              "irc_notify,irc_notify_quit,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is offline",
              "irc_notify,irc_notify_quit,nick_nick2,notify_message,log3");

    /* With notify on nick1 */
    run_cmd_quiet ("/notify add nick1 " IRC_FAKE_SERVER);

    RECV(":server 730 alice : nick1!user1@host1,nick2!user2@host2 ");
    CHECK_SRV("--", "notify: nick1 (user1@host1) is connected",
              "irc_notify,irc_notify_join,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is connected",
              "irc_notify,irc_notify_join,nick_nick2,notify_message,log3");
    RECV(":server 730 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is connected",
              "irc_notify,irc_notify_join,nick_nick2,notify_message,log3");

    RECV(":server 731 alice : nick1!user1@host1,nick2!user2@host2 ");
    CHECK_SRV("--", "notify: nick1 (user1@host1) has quit",
              "irc_notify,irc_notify_quit,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is offline",
              "irc_notify,irc_notify_quit,nick_nick2,notify_message,log3");
    RECV(":server 731 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is offline",
              "irc_notify,irc_notify_quit,nick_nick2,notify_message,log3");

    RECV(":server 730 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick1 (user1@host1) has connected",
              "irc_notify,irc_notify_join,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is connected",
              "irc_notify,irc_notify_join,nick_nick2,notify_message,log3");

    run_cmd_quiet ("/mute /notify del nick1 " IRC_FAKE_SERVER);

    /* With notify on nick1 and nick2 */
    run_cmd_quiet ("/notify add nick1 " IRC_FAKE_SERVER);
    run_cmd_quiet ("/notify add nick2 " IRC_FAKE_SERVER);

    RECV(":server 730 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick1 (user1@host1) is connected",
              "irc_notify,irc_notify_join,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) is connected",
              "irc_notify,irc_notify_join,nick_nick2,notify_message,log3");

    RECV(":server 731 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick1 (user1@host1) has quit",
              "irc_notify,irc_notify_quit,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) has quit",
              "irc_notify,irc_notify_quit,nick_nick2,notify_message,log3");

    RECV(":server 730 alice :nick1!user1@host1,nick2!user2@host2");
    CHECK_SRV("--", "notify: nick1 (user1@host1) has connected",
              "irc_notify,irc_notify_join,nick_nick1,notify_message,log3");
    CHECK_SRV("--", "notify: nick2 (user2@host2) has connected",
              "irc_notify,irc_notify_join,nick_nick2,notify_message,log3");

    run_cmd_quiet ("/mute /notify del nick1 " IRC_FAKE_SERVER);
    run_cmd_quiet ("/mute /notify del nick2 " IRC_FAKE_SERVER);
}

/*
 * Test functions:
 *   irc_protocol_cb_732 (list of monitored nicks (RPL_MONLIST))
 */

TEST(IrcProtocolWithServer, 732)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 732");
    CHECK_ERROR_PARAMS("732", 0, 1);

    RECV(":server 732 alice");
    CHECK_SRV("--", "", "irc_732,irc_numeric,nick_server,log3");
    RECV(":server 732 alice : nick1!user1@host1,nick2!user2@host2 ");
    CHECK_SRV("--", "nick1!user1@host1,nick2!user2@host2",
              "irc_732,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_733 (end of a monitor list (RPL_ENDOFMONLIST))
 */

TEST(IrcProtocolWithServer, 733)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 733");
    CHECK_ERROR_PARAMS("733", 0, 1);

    RECV(":server 733 alice");
    CHECK_SRV("--", "", "irc_733,irc_numeric,nick_server,log3");
    RECV(":server 733 alice end");
    CHECK_SRV("--", "end", "irc_733,irc_numeric,nick_server,log3");
    RECV(":server 733 alice : End of MONITOR list ");
    CHECK_SRV("--", " End of MONITOR list ", "irc_733,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_734 (monitor list is full (ERR_MONLISTFULL))
 */

TEST(IrcProtocolWithServer, 734)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 734");
    CHECK_ERROR_PARAMS("734", 0, 3);
    RECV(":server 734 alice");
    CHECK_ERROR_PARAMS("734", 1, 3);
    RECV(":server 734 alice 10");
    CHECK_ERROR_PARAMS("734", 2, 3);

    RECV(":server 734 alice 10 nick1,nick2");
    CHECK_SRV("=!=", " (10)", "irc_734,irc_numeric,nick_server,log3");
    RECV(":server 734 alice 10 nick1,nick2 full");
    CHECK_SRV("=!=", "full (10)", "irc_734,irc_numeric,nick_server,log3");
    RECV(":server 734 alice 10 nick1,nick2 : \002Monitor list is full ");
    CHECK_SRV("=!=", " Monitor list is full  (10)",
              "irc_734,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_742 (mode cannot be set)
 */

TEST(IrcProtocolWithServer, 742)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 742");
    CHECK_ERROR_PARAMS("742", 0, 2);
    RECV(":server 742 alice");
    CHECK_ERROR_PARAMS("742", 1, 2);

    RECV(":server 742 alice #test");
    CHECK_SRV("--", "#test", "irc_742,irc_numeric,nick_server,log3");
    RECV(":server 742 alice #test n nstlk : \002MODE cannot be set due to channel "
         "having an active MLOCK restriction policy ");
    CHECK_CHAN("--",
               "#test: n nstlk  MODE cannot be set due to channel having "
               "an active MLOCK restriction policy ",
               "irc_742,irc_numeric,nick_server,log3");
    RECV(":server 742 alice #test2 n nstlk :\002MODE cannot be set due to channel "
         "having an active MLOCK restriction policy");
    CHECK_SRV("--",
              "#test2: n nstlk MODE cannot be set due to channel having "
               "an active MLOCK restriction policy",
              "irc_742,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_900 (logged in as (SASL))
 */

TEST(IrcProtocolWithServer, 900)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 900");
    CHECK_ERROR_PARAMS("900", 0, 4);
    RECV(":server 900 alice");
    CHECK_ERROR_PARAMS("900", 1, 4);
    RECV(":server 900 alice alice!user@host");
    CHECK_ERROR_PARAMS("900", 2, 4);
    RECV(":server 900 alice alice!user@host alice");
    CHECK_ERROR_PARAMS("900", 3, 4);

    RECV(":server 900 alice alice!user@host alice logged");
    CHECK_SRV("--", "logged (alice!user@host)",
              "irc_900,irc_numeric,nick_server,log3");
    RECV(":server 900 alice alice!user@host alice : "
         "\002You are now logged in as mynick ");
    CHECK_SRV("--", " You are now logged in as mynick  (alice!user@host)",
              "irc_900,irc_numeric,nick_server,log3");
    RECV(":server 900 * * alice : \002You are now logged in as mynick ");
    CHECK_SRV("--", " You are now logged in as mynick ",
              "irc_900,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_901 (you are now logged out)
 */

TEST(IrcProtocolWithServer, 901)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 901");
    CHECK_ERROR_PARAMS("901", 0, 3);
    RECV(":server 901 alice");
    CHECK_ERROR_PARAMS("901", 1, 3);
    RECV(":server 901 alice nick!user@host");
    CHECK_ERROR_PARAMS("901", 2, 3);

    RECV(":server 901 alice nick!user@host logged");
    CHECK_SRV("--", "logged", "irc_901,irc_numeric,nick_server,log3");
    RECV(":server 901 alice nick!user@host : \002You are now logged out ");
    CHECK_SRV("--", " You are now logged out ",
              "irc_901,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_903 (SASL OK)
 *   irc_protocol_cb_907 (SASL OK)
 */

TEST(IrcProtocolWithServer, 903_907)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 903");
    CHECK_ERROR_PARAMS("903", 0, 1);

    /* Not enough parameters */
    RECV(":server 907");
    CHECK_ERROR_PARAMS("907", 0, 1);

    RECV(":server 903 alice ok");
    CHECK_SRV("--", "ok", "irc_903,irc_numeric,nick_server,log3");
    RECV(":server 903 alice : \002SASL authentication successful ");
    CHECK_SRV("--", " SASL authentication successful ",
              "irc_903,irc_numeric,nick_server,log3");
    RECV(":server 903 * : SASL authentication successful ");
    CHECK_SRV("--", " SASL authentication successful ",
              "irc_903,irc_numeric,nick_server,log3");


    RECV(":server 907 alice ok");
    CHECK_SRV("--", "ok", "irc_907,irc_numeric,nick_server,log3");
    RECV(":server 907 alice : \002SASL authentication successful ");
    CHECK_SRV("--", " SASL authentication successful ",
              "irc_907,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_903 (SASL OK with SCRAM)
 *   irc_protocol_cb_907 (SASL OK with SCRAM)
 */

TEST(IrcProtocolWithServer, 903_907_scram)
{
    SRV_INIT;

    /* SCRAM: server signature not verified: success is refused */
    ptr_server->authentication_method = IRC_SERVER_AUTH_METHOD_NONE;
    ptr_server->sasl_mechanism_used = IRC_SASL_MECHANISM_SCRAM_SHA_256;
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_PENDING;
    RECV(":server 903 alice ok");
    CHECK_SRV("=!=", "irc: SASL error: server signature not verified", "");
    CHECK_SRV("--", "ok", "irc_903,irc_numeric,nick_server,log3");
    LONGS_EQUAL(IRC_SERVER_AUTH_METHOD_NONE,
                ptr_server->authentication_method);
    LONGS_EQUAL(-1, ptr_server->sasl_mechanism_used);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);

    /* SCRAM: exchange not started: success is refused */
    ptr_server->sasl_mechanism_used = IRC_SASL_MECHANISM_SCRAM_SHA_256;
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_REQUESTED;
    RECV(":server 903 alice ok");
    CHECK_SRV("=!=", "irc: SASL error: server signature not verified", "");
    CHECK_SRV("--", "ok", "irc_903,irc_numeric,nick_server,log3");
    LONGS_EQUAL(IRC_SERVER_AUTH_METHOD_NONE,
                ptr_server->authentication_method);
    LONGS_EQUAL(-1, ptr_server->sasl_mechanism_used);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);

    /* SCRAM: "907" received when connected: authentication unchanged */
    ptr_server->sasl_mechanism_used = IRC_SASL_MECHANISM_SCRAM_SHA_256;
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_PENDING;
    RECV(":server 907 alice ok");
    CHECK_SRV("--", "ok", "irc_907,irc_numeric,nick_server,log3");
    LONGS_EQUAL(IRC_SERVER_AUTH_METHOD_SASL,
                ptr_server->authentication_method);
    LONGS_EQUAL(IRC_SASL_MECHANISM_SCRAM_SHA_256,
                ptr_server->sasl_mechanism_used);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);

    /* SCRAM: server signature verified, "900" then "903": success */
    ptr_server->authentication_method = IRC_SERVER_AUTH_METHOD_NONE;
    ptr_server->sasl_mechanism_used = IRC_SASL_MECHANISM_SCRAM_SHA_256;
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_VERIFIED;
    RECV(":server 900 alice alice!user@host alice :logged in");
    CHECK_SRV("--", "logged in (alice!user@host)",
              "irc_900,irc_numeric,nick_server,log3");
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_VERIFIED,
                ptr_server->sasl_scram_status);
    RECV(":server 903 alice ok");
    CHECK_SRV("--", "ok", "irc_903,irc_numeric,nick_server,log3");
    LONGS_EQUAL(IRC_SERVER_AUTH_METHOD_SASL,
                ptr_server->authentication_method);
    LONGS_EQUAL(IRC_SASL_MECHANISM_SCRAM_SHA_256,
                ptr_server->sasl_mechanism_used);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);
}

/*
 * Test functions:
 *   irc_protocol_cb_902 (SASL failed)
 *   irc_protocol_cb_904 (SASL failed)
 *   irc_protocol_cb_905 (SASL failed)
 *   irc_protocol_cb_906 (SASL failed)
 */

TEST(IrcProtocolWithServer, 902_904_905_906)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 902");
    CHECK_ERROR_PARAMS("902", 0, 1);

    /* Not enough parameters */
    RECV(":server 904");
    CHECK_ERROR_PARAMS("904", 0, 1);

    /* Not enough parameters */
    RECV(":server 905");
    CHECK_ERROR_PARAMS("905", 0, 1);

    /* Not enough parameters */
    RECV(":server 906");
    CHECK_ERROR_PARAMS("906", 0, 1);

    RECV(":server 902 alice error");
    CHECK_SRV("--", "error", "irc_902,irc_numeric,nick_server,log3");
    RECV(":server 902 alice : \002SASL authentication failed ");
    CHECK_SRV("--", " SASL authentication failed ",
              "irc_902,irc_numeric,nick_server,log3");

    RECV(":server 904 alice error");
    CHECK_SRV("--", "error", "irc_904,irc_numeric,nick_server,log3");
    RECV(":server 904 alice : \002SASL authentication failed ");
    CHECK_SRV("--", " SASL authentication failed ",
              "irc_904,irc_numeric,nick_server,log3");

    RECV(":server 905 alice error");
    CHECK_SRV("--", "error", "irc_905,irc_numeric,nick_server,log3");
    RECV(":server 905 alice : \002SASL authentication failed ");
    CHECK_SRV("--", " SASL authentication failed ",
              "irc_905,irc_numeric,nick_server,log3");

    RECV(":server 906 alice error");
    CHECK_SRV("--", "error", "irc_906,irc_numeric,nick_server,log3");
    RECV(":server 906 alice : \002SASL authentication failed ");
    CHECK_SRV("--", " SASL authentication failed ",
              "irc_906,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_cap (SASL requested, not connected)
 *   irc_protocol_cap_sync
 *   irc_protocol_cb_sasl_end_fail (SASL failed, not connected)
 */

TEST(IrcProtocolWithServer, sasl_not_connected)
{
    LONGS_EQUAL(0, ptr_server->is_connected);
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_username "
                   "alice");
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_password "
                   "secret");

    /* SASL supported by the server: capability requested. */
    RECV("CAP * LS :multi-prefix sasl");
    CHECK_SENT("CAP REQ :multi-prefix sasl");
    if (arraylist_search (sent_messages, (void *)"CAP END", NULL, NULL))
        FAIL("Unexpected CAP END sent");
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_PENDING, ptr_server->cap_req_sasl);

    /* SASL not supported by the server: disconnection and reconnection. */
    RECV("CAP * LS :multi-prefix");
    CHECK_SRV("--", "irc: client capability: SASL not supported",
              "irc_cap,log3");
    CHECK_SENT("CAP END");
    CHECK_SRV("--", "irc: disconnected from server", "");
    CHECK(ptr_server->reconnect_start > 0);
    LONGS_EQUAL(IRC_SERVER_CAP_REQ_SASL_NONE, ptr_server->cap_req_sasl);

    /* SASL failed with option sasl_fail = continue: end of negotiation. */
    run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);
    LONGS_EQUAL(0, ptr_server->is_connected);
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_fail "
                   "continue");
    ptr_server->hook_timer_sasl = hook_timer (
        NULL, 60000, 0, 1, &test_irc_protocol_timer_cb, NULL, NULL);
    ptr_server->authentication_method = IRC_SERVER_AUTH_METHOD_SASL;
    ptr_server->sasl_mechanism_used = IRC_SASL_MECHANISM_PLAIN;
    ptr_server->sasl_scram_status = IRC_SASL_SCRAM_STATUS_PENDING;
    ptr_server->sasl_temp_username = strdup ("alice");
    RECV(":server 904 nick1 :SASL authentication failed");
    CHECK_SRV("--", "SASL authentication failed",
              "irc_904,irc_numeric,nick_server,log3");
    CHECK_SENT("CAP END");
    POINTERS_EQUAL(NULL, ptr_server->hook_timer_sasl);
    LONGS_EQUAL(IRC_SERVER_AUTH_METHOD_NONE,
                ptr_server->authentication_method);
    LONGS_EQUAL(-1, ptr_server->sasl_mechanism_used);
    LONGS_EQUAL(IRC_SASL_SCRAM_STATUS_NONE, ptr_server->sasl_scram_status);
    POINTERS_EQUAL(NULL, ptr_server->sasl_temp_username);

    /* SASL failed with option sasl_fail = reconnect. */
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_fail "
                   "reconnect");
    RECV(":server 904 nick1 :SASL authentication failed");
    CHECK_SRV("--", "irc: disconnected from server", "");
    CHECK_SRV("--", "irc: reconnecting to server in 10 seconds", "");
    CHECK_SENT(NULL);
    CHECK(ptr_server->reconnect_start > 0);

    /* SASL failed with option sasl_fail = disconnect (no reconnection). */
    run_cmd_quiet ("/mute /connect " IRC_FAKE_SERVER);
    run_cmd_quiet ("/mute /set irc.server." IRC_FAKE_SERVER ".sasl_fail "
                   "disconnect");
    RECV(":server 904 nick1 :SASL authentication failed");
    CHECK_SRV("--", "irc: disconnected from server", "");
    if (record_search ("irc.server." IRC_FAKE_SERVER, "--",
                       "irc: reconnecting to server in 10 seconds", ""))
    {
        FAIL("Unexpected reconnection");
    }
    CHECK_SENT(NULL);
    LONGS_EQUAL(0, ptr_server->reconnect_start);
}

/*
 * Test functions:
 *   irc_protocol_cb_936 (censored word)
 */

TEST(IrcProtocolWithServer, 936)
{
    SRV_INIT_JOIN;

    /* Not enough parameters */
    RECV(":server 936");
    CHECK_ERROR_PARAMS("936", 0, 2);
    RECV(":server 936 alice");
    CHECK_ERROR_PARAMS("936", 1, 2);

    RECV(":server 936 alice #test");
    CHECK_SRV("--", "#test", "irc_936,irc_numeric,nick_server,log3");
    RECV(":server 936 alice #test CENSORED_WORD "
         ": \002Your message contained a censored word, and was blocked ");
    CHECK_CHAN("--",
               "#test: CENSORED_WORD  Your message contained a censored word, "
               "and was blocked ",
               "irc_936,irc_numeric,nick_server,log3");
}

/*
 * Test functions:
 *   irc_protocol_cb_server_mode_reason
 *
 * Messages:
 *   973: whois (secure connection)
 *   974: whois (secure connection)
 *   975: whois (secure connection)
 */

TEST(IrcProtocolWithServer, server_mode_reason)
{
    SRV_INIT;

    /* Not enough parameters */
    RECV(":server 973");
    CHECK_ERROR_PARAMS("973", 0, 1);

    RECV(":server 973 alice");
    CHECK_NO_MSG;
    RECV(":server 973 alice mode");
    CHECK_SRV("--", "mode", "irc_973,irc_numeric,nick_server,log3");
    RECV(":server 973 alice mode test");
    CHECK_SRV("--", "mode: test", "irc_973,irc_numeric,nick_server,log3");
    RECV(":server 973 alice mode : test ");
    CHECK_SRV("--", "mode:  test ", "irc_973,irc_numeric,nick_server,log3");

    RECV(":server 974 alice");
    CHECK_NO_MSG;
    RECV(":server 974 alice mode");
    CHECK_SRV("--", "mode", "irc_974,irc_numeric,nick_server,log3");
    RECV(":server 974 alice mode test");
    CHECK_SRV("--", "mode: test", "irc_974,irc_numeric,nick_server,log3");
    RECV(":server 974 alice mode : test ");
    CHECK_SRV("--", "mode:  test ", "irc_974,irc_numeric,nick_server,log3");

    RECV(":server 975 alice");
    CHECK_NO_MSG;
    RECV(":server 975 alice mode");
    CHECK_SRV("--", "mode", "irc_975,irc_numeric,nick_server,log3");
    RECV(":server 975 alice mode test");
    CHECK_SRV("--", "mode: test", "irc_975,irc_numeric,nick_server,log3");
    RECV(":server 975 alice mode : test ");
    CHECK_SRV("--", "mode:  test ", "irc_975,irc_numeric,nick_server,log3");

    RECV(":server 973 bob");
    CHECK_SRV("--", "bob", "irc_973,irc_numeric,nick_server,log3");
    RECV(":server 973 bob mode");
    CHECK_SRV("--", "bob: mode", "irc_973,irc_numeric,nick_server,log3");
    RECV(":server 973 bob mode test");
    CHECK_SRV("--", "bob: mode test", "irc_973,irc_numeric,nick_server,log3");
    RECV(":server 973 bob mode : test ");
    CHECK_SRV("--", "bob: mode  test ", "irc_973,irc_numeric,nick_server,log3");

    RECV(":server 974 bob");
    CHECK_SRV("--", "bob", "irc_974,irc_numeric,nick_server,log3");
    RECV(":server 974 bob mode");
    CHECK_SRV("--", "bob: mode", "irc_974,irc_numeric,nick_server,log3");
    RECV(":server 974 bob mode test");
    CHECK_SRV("--", "bob: mode test", "irc_974,irc_numeric,nick_server,log3");
    RECV(":server 974 bob mode : test ");
    CHECK_SRV("--", "bob: mode  test ", "irc_974,irc_numeric,nick_server,log3");

    RECV(":server 975 bob");
    CHECK_SRV("--", "bob", "irc_975,irc_numeric,nick_server,log3");
    RECV(":server 975 bob mode");
    CHECK_SRV("--", "bob: mode", "irc_975,irc_numeric,nick_server,log3");
    RECV(":server 975 bob mode test");
    CHECK_SRV("--", "bob: mode test", "irc_975,irc_numeric,nick_server,log3");
    RECV(":server 975 bob mode : test ");
    CHECK_SRV("--", "bob: mode  test ", "irc_975,irc_numeric,nick_server,log3");
}
