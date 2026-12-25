/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC notify functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-hdata.h"
#include "src/core/hook/hook-print.h"
#include "src/core/hook/hook-signal.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-notify.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/logger/logger-config.h"

extern struct t_arraylist *irc_notify_get_list (struct t_irc_server *server);
extern void irc_notify_set_away_message (struct t_irc_notify *notify,
                                         const char *away_message);
extern int irc_notify_hsignal_cb (const void *pointer, void *data,
                                  const char *signal,
                                  struct t_hashtable *hashtable);
}

#define IRC_FAKE_SERVER "fake_notify"
#define SRV_BUFFER "irc.server." IRC_FAKE_SERVER

#define RECV(__irc_msg)                                                 \
    server_recv (__irc_msg);

#define CHECK_SENT(__message)                                           \
    if (!arraylist_search (sent_messages, (void *)__message,            \
                           NULL, NULL))                                 \
    {                                                                   \
        char **msg = string_dyn_alloc (1024);                           \
        string_dyn_concat (msg, "Message not sent: ", -1);              \
        string_dyn_concat (msg, __message, -1);                         \
        string_dyn_concat (msg, "\nMessages sent:\n", -1);              \
        dump_sent (msg);                                                \
        FAIL(string_dyn_free (msg, 0));                                 \
    }

#define CHECK_NO_MSG_SENT                                               \
    LONGS_EQUAL(0, arraylist_size (sent_messages));

TEST_GROUP(IrcNotifyWithServer)
{
    struct t_irc_server *server = NULL;
    struct t_arraylist *sent_messages = NULL;
    struct t_hook *hook_signal_irc_out = NULL;
    struct t_hook *hook_signal_notify = NULL;
    char signal_received[1024];

    static int signal_irc_out_cb (const void *pointer, void *data,
                                  const char *signal, const char *type_data,
                                  void *signal_data)
    {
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

    static int signal_notify_cb (const void *pointer, void *data,
                                 const char *signal, const char *type_data,
                                 void *signal_data)
    {
        (void) data;
        (void) type_data;

        snprintf ((char *)pointer, 1024, "%s:%s",
                  signal, (signal_data) ? (const char *)signal_data : "");
        return WEECHAT_RC_OK;
    }

    static int sent_msg_cmp_cb (void *data, struct t_arraylist *arraylist,
                                void *pointer1, void *pointer2)
    {
        (void) data;
        (void) arraylist;

        return strcmp ((char *)pointer1, (char *)pointer2);
    }

    static void sent_msg_free_cb (void *data, struct t_arraylist *arraylist,
                                  void *pointer)
    {
        (void) data;
        (void) arraylist;

        free (pointer);
    }

    void dump_sent (char **msg)
    {
        int i;

        for (i = 0; i < arraylist_size (sent_messages); i++)
        {
            string_dyn_concat (msg, "  \"", -1);
            string_dyn_concat (
                msg, (const char *)arraylist_get (sent_messages, i), -1);
            string_dyn_concat (msg, "\"\n", -1);
        }
    }

    void server_recv (const char *command)
    {
        char str_command[8192];

        record_start ();
        arraylist_clear (sent_messages);
        snprintf (str_command, sizeof (str_command),
                  "/command -buffer " SRV_BUFFER " irc "
                  "/server fakerecv \"%s\"",
                  command);
        run_cmd_quiet (str_command);
        record_stop ();
    }

    void setup ()
    {
        sent_messages = arraylist_new (16, 0, 1,
                                       &sent_msg_cmp_cb, NULL,
                                       &sent_msg_free_cb, NULL);
        hook_signal_irc_out = hook_signal (NULL,
                                           IRC_FAKE_SERVER ",irc_out1_*",
                                           &signal_irc_out_cb, sent_messages,
                                           NULL);
        signal_received[0] = '\0';
        hook_signal_notify = hook_signal (NULL, "irc_notify_*",
                                          &signal_notify_cb, signal_received,
                                          NULL);

        config_file_option_set (logger_config_look_backlog, "0", 1);

        /* create a fake server (no I/O), not connected */
        run_cmd_quiet ("/mute /server add " IRC_FAKE_SERVER " fake:127.0.0.1 "
                       "-nicks=alice -anti_flood=0");
        server = irc_server_search (IRC_FAKE_SERVER);
        CHECK(server);
    }

    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /disconnect " IRC_FAKE_SERVER);
        run_cmd_quiet ("/mute /server del " IRC_FAKE_SERVER);
        server = NULL;
        unhook (hook_signal_irc_out);
        unhook (hook_signal_notify);
        arraylist_free (sent_messages);
        config_file_option_reset (logger_config_look_backlog, 1);
    }

    /* connect to the fake server */
    void connect ()
    {
        run_cmd_quiet ("/connect " IRC_FAKE_SERVER);
        RECV(":server 001 alice :Welcome");
        LONGS_EQUAL(1, server->is_connected);
        arraylist_clear (sent_messages);
    }
};

/*
 * Signal callback: remove all notify of the server.
 */

int
test_irc_notify_signal_free_all_cb (const void *pointer, void *data,
                                    const char *signal, const char *type_data,
                                    void *signal_data)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    irc_notify_free_all ((struct t_irc_server *)pointer);

    return WEECHAT_RC_OK;
}

/*
 * Print callback: remove all notify of the server.
 */

int
test_irc_notify_print_free_all_cb (const void *pointer, void *data,
                                   struct t_gui_buffer *buffer,
                                   time_t date, int date_usec,
                                   int tags_count, const char **tags,
                                   int displayed, int highlight,
                                   const char *prefix, const char *message)
{
    /* make C++ compiler happy */
    (void) data;
    (void) buffer;
    (void) date;
    (void) date_usec;
    (void) tags_count;
    (void) tags;
    (void) displayed;
    (void) highlight;
    (void) prefix;
    (void) message;

    irc_notify_free_all ((struct t_irc_server *)pointer);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_notify_get_list
 *   irc_notify_check_now (notify removed by a callback)
 *   irc_notify_free (notify removed by a callback)
 *   irc_notify_timer_whois_cb (notify removed by a callback)
 *
 * All notify are removed by a callback when a message is sent.
 */

TEST(IrcNotifyWithServer, RemovedMessageSent)
{
    struct t_arraylist *list;
    struct t_irc_notify *notify;
    struct t_hook *hook;

    POINTERS_EQUAL(NULL, irc_notify_get_list (NULL));

    connect ();

    hook = hook_signal (NULL, IRC_FAKE_SERVER ",irc_out_*",
                        &test_irc_notify_signal_free_all_cb, server, NULL);
    CHECK(hook);

    /* check with ISON: WHOIS is not sent */
    notify = irc_notify_new (server, "bob", 1);
    list = irc_notify_get_list (server);
    LONGS_EQUAL(1, arraylist_size (list));
    POINTERS_EQUAL(notify, arraylist_get (list, 0));
    arraylist_free (list);
    irc_notify_check_now (notify);
    POINTERS_EQUAL(NULL, server->notify_list);
    CHECK_SENT("ISON :bob");
    LONGS_EQUAL(1, arraylist_size (sent_messages));

    /* timer: WHOIS is sent only for the first nick */
    arraylist_clear (sent_messages);
    irc_notify_new (server, "bob", 1);
    irc_notify_new (server, "carol", 1);
    irc_notify_timer_whois_cb (NULL, NULL, 0);
    POINTERS_EQUAL(NULL, server->notify_list);
    CHECK_SENT("WHOIS :bob");
    LONGS_EQUAL(1, arraylist_size (sent_messages));

    /* notify removed, with MONITOR */
    server->monitor = 100;
    arraylist_clear (sent_messages);
    notify = irc_notify_new (server, "bob", 0);
    irc_notify_new (server, "carol", 0);
    irc_notify_free (server, notify, 1);
    POINTERS_EQUAL(NULL, server->notify_list);
    POINTERS_EQUAL(NULL, server->last_notify);
    LONGS_EQUAL(0, server->notify_count);
    CHECK_SENT("MONITOR - bob");
    server->monitor = 0;

    unhook (hook);

    /* notify removed by the signal sent when it is removed */
    hook = hook_signal (NULL, "irc_notify_removing",
                        &test_irc_notify_signal_free_all_cb, server, NULL);
    CHECK(hook);
    notify = irc_notify_new (server, "bob", 0);
    irc_notify_free (server, notify, 0);
    POINTERS_EQUAL(NULL, server->notify_list);
    LONGS_EQUAL(0, server->notify_count);
    unhook (hook);
}

/*
 * Signal callback: disconnect from the server.
 */

int
test_irc_notify_signal_disconnect_cb (const void *pointer, void *data,
                                      const char *signal,
                                      const char *type_data,
                                      void *signal_data)
{
    /* make C++ compiler happy */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    irc_server_disconnect ((struct t_irc_server *)pointer, 0, 0);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   irc_notify_check_now (disconnection by a callback)
 *   irc_notify_timer_ison_cb (disconnection by a callback)
 *   irc_notify_timer_whois_cb (disconnection by a callback)
 *
 * A callback disconnects from the server when the first message is sent.
 */

TEST(IrcNotifyWithServer, DisconnectMessageSent)
{
    struct t_irc_notify *notify;
    struct t_hook *hook;
    char nick[256];
    int i, j;

    /* long nicks, so that they are sent in two messages ISON */
    memset (nick, 'a', sizeof (nick));
    nick[sizeof (nick) - 1] = '\0';
    notify = irc_notify_new (server, nick, 1);
    for (i = 0; i < 2; i++)
    {
        nick[0]++;
        irc_notify_new (server, nick, 1);
    }

    for (i = 0; i < 3; i++)
    {
        /* first without the callback: many messages are sent */
        for (j = 0; j < 2; j++)
        {
            connect ();
            hook = (j == 0) ?
                NULL : hook_signal (NULL, IRC_FAKE_SERVER ",irc_out_*",
                                    &test_irc_notify_signal_disconnect_cb,
                                    server, NULL);
            record_start ();
            switch (i)
            {
                case 0:
                    irc_notify_check_now (notify);
                    break;
                case 1:
                    irc_notify_timer_ison_cb (NULL, NULL, 0);
                    break;
                case 2:
                    irc_notify_timer_whois_cb (NULL, NULL, 0);
                    break;
            }
            record_stop ();
            if (j == 0)
            {
                CHECK(arraylist_size (sent_messages) > 1);
                irc_server_disconnect (server, 0, 0);
            }
            else
            {
                LONGS_EQUAL(1, arraylist_size (sent_messages));
                LONGS_EQUAL(0, server->is_connected);
                POINTERS_EQUAL(NULL, server->redirects);
                unhook (hook);
            }
        }
    }
}

/*
 * Test functions:
 *   irc_notify_display_list (notify removed by a callback)
 *   irc_notify_set_is_on_server (notify removed by a callback)
 *   irc_notify_set_away_message (notify removed by a callback)
 *   irc_notify_ison_nick_received (notify removed by a callback)
 *   irc_notify_hsignal_cb (notify removed by a callback)
 *   irc_command_notify (notify removed by a callback)
 *
 * All notify are removed by a callback when a message is displayed, or when
 * the signal "irc_notify_xxx" is sent.
 */

TEST(IrcNotifyWithServer, RemovedMessageDisplayed)
{
    struct t_irc_notify *notify;
    struct t_hook *hook;
    int i;

    connect ();

    for (i = 0; i < 2; i++)
    {
        /* nick is connected */
        irc_notify_new (server, "bob", 1);
        irc_notify_new (server, "carol", 1);
        irc_notify_timer_ison_cb (NULL, NULL, 0);
        hook = (i == 0) ?
            hook_print (NULL, server->buffer, "irc_notify", NULL, 1,
                        &test_irc_notify_print_free_all_cb, server, NULL) :
            hook_signal (NULL, "irc_notify_join;irc_notify_quit;"
                         "irc_notify_away",
                         &test_irc_notify_signal_free_all_cb, server, NULL);
        CHECK(hook);
        RECV(":server 303 alice :bob carol");
        POINTERS_EQUAL(NULL, server->notify_list);

        /* nick is offline */
        irc_notify_new (server, "bob", 1);
        irc_notify_new (server, "carol", 1);
        irc_notify_timer_ison_cb (NULL, NULL, 0);
        RECV(":server 303 alice :");
        POINTERS_EQUAL(NULL, server->notify_list);

        /* nick is away */
        irc_notify_new (server, "bob", 1);
        irc_notify_timer_whois_cb (NULL, NULL, 0);
        RECV(":server 311 alice bob user host * :Bob");
        RECV(":server 301 alice bob :gone");
        RECV(":server 301 alice bob :gone again");
        RECV(":server 318 alice bob :End of /WHOIS list.");
        POINTERS_EQUAL(NULL, server->notify_list);
        unhook (hook);
    }

    /* display of list */
    notify = irc_notify_new (server, "bob", 0);
    CHECK(notify);
    irc_notify_new (server, "carol", 0);
    hook = hook_print (NULL, server->buffer, NULL, "bob", 1,
                       &test_irc_notify_print_free_all_cb, server, NULL);
    record_start ();
    irc_notify_display_list (server);
    record_stop ();
    POINTERS_EQUAL(NULL, server->notify_list);
    unhook (hook);

    /* same test with all servers (list displayed on core buffer) */
    irc_notify_new (server, "bob", 0);
    irc_notify_new (server, "carol", 0);
    hook = hook_print (NULL, NULL, NULL, "bob", 1,
                       &test_irc_notify_print_free_all_cb, server, NULL);
    record_start ();
    irc_notify_display_list (NULL);
    record_stop ();
    POINTERS_EQUAL(NULL, server->notify_list);

    /* command /notify */
    run_cmd_quiet ("/notify add bob " IRC_FAKE_SERVER);
    POINTERS_EQUAL(NULL, server->notify_list);
    irc_notify_new (server, "bob", 0);
    run_cmd_quiet ("/notify del bob " IRC_FAKE_SERVER);
    POINTERS_EQUAL(NULL, server->notify_list);
    unhook (hook);
}
