/*
 * SPDX-FileCopyrightText: 2021-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test typing functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "src/core/hook/hook-info.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/typing/typing.h"
#include "src/plugins/typing/typing-config.h"
#include "src/plugins/typing/typing-status.h"

extern struct t_hook *typing_signal_buffer_closing;
extern struct t_hook *typing_signal_input_text_changed;
extern struct t_hook *typing_modifier_input_text_for_buffer;
extern struct t_hook *typing_timer;
extern struct t_hook *typing_signal_typing_set_nick;
extern struct t_hook *typing_signal_typing_reset_buffer;
extern int typing_update_item;

extern int typing_send_signal (struct t_gui_buffer *buffer,
                               const char *signal_name);
extern int typing_buffer_closing_signal_cb (const void *pointer, void *data,
                                            const char *signal,
                                            const char *type_data,
                                            void *signal_data);
extern int typing_input_text_changed_signal_cb (const void *pointer,
                                                void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data);
extern char *typing_input_text_for_buffer_modifier_cb (const void *pointer,
                                                       void *data,
                                                       const char *modifier,
                                                       const char *modifier_data,
                                                       const char *string);
extern void typing_status_self_status_map_cb (void *data,
                                              struct t_hashtable *hashtable,
                                              const void *key,
                                              const void *value);
extern void typing_status_nicks_status_map_cb (void *data,
                                               struct t_hashtable *hashtable,
                                               const void *key,
                                               const void *value);
extern void typing_status_nicks_hash_map_cb (void *data,
                                             struct t_hashtable *hashtable,
                                             const void *key,
                                             const void *value);
extern int typing_timer_cb (const void *pointer, void *data,
                            int remaining_calls);
extern int typing_typing_set_nick_signal_cb (const void *pointer, void *data,
                                             const char *signal,
                                             const char *type_data,
                                             void *signal_data);
extern int typing_typing_reset_buffer_signal_cb (const void *pointer,
                                                 void *data,
                                                 const char *signal,
                                                 const char *type_data,
                                                 void *signal_data);
}

/* Names of signals "typing_self_*" received, separated by commas. */
char **typing_test_signals = NULL;

/*
 * Callback for signals "typing_self_*": add the signal name to the list of
 * signals received.
 */

int
typing_test_signal_cb (const void *pointer, void *data,
                       const char *signal, const char *type_data,
                       void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) type_data;
    (void) signal_data;

    if ((*typing_test_signals)[0])
        string_dyn_concat (typing_test_signals, ",", -1);
    string_dyn_concat (typing_test_signals, signal, -1);

    return WEECHAT_RC_OK;
}

#define WEE_CHECK_SIGNALS(__signals)                                    \
    STRCMP_EQUAL(__signals, *typing_test_signals);                      \
    string_dyn_copy (typing_test_signals, NULL);

TEST_GROUP(Typing)
{
    struct t_gui_buffer *buffer = NULL;
    struct t_hook *hook_signals = NULL;
    char str_buffer[64];

    /* Send signal "input_text_changed" to the typing callback. */
    void
    input_text_changed (const char *input)
    {
        gui_buffer_set (buffer, "input", input);
        LONGS_EQUAL(WEECHAT_RC_OK,
                    typing_input_text_changed_signal_cb (
                        NULL, NULL, "input_text_changed",
                        WEECHAT_HOOK_SIGNAL_POINTER, buffer));
    }

    /* Return the state of self typing status, -1 if not found. */
    int
    self_state ()
    {
        struct t_typing_status *ptr_typing_status;

        ptr_typing_status = typing_status_self_search (buffer);
        return (ptr_typing_status) ? ptr_typing_status->state : -1;
    }

    /* Return the state of typing status for a nick, -1 if not found. */
    int
    nick_state (const char *nick)
    {
        struct t_typing_status *ptr_typing_status;

        ptr_typing_status = typing_status_nick_search (buffer, nick);
        return (ptr_typing_status) ? ptr_typing_status->state : -1;
    }

    void setup ()
    {
        buffer = gui_buffer_new (NULL, "test",
                                 NULL, NULL, NULL,
                                 NULL, NULL, NULL);
        CHECK(buffer);
        snprintf (str_buffer, sizeof (str_buffer),
                  "0x%lx", (unsigned long)buffer);
        typing_test_signals = string_dyn_alloc (256);
        CHECK(typing_test_signals);
        hook_signals = hook_signal (NULL, "typing_self_*",
                                    &typing_test_signal_cb, NULL, NULL);
        CHECK(hook_signals);
    }

    void teardown ()
    {
        record_stop ();
        unhook (hook_signals);
        hook_signals = NULL;
        string_dyn_free (typing_test_signals, 1);
        typing_test_signals = NULL;
        typing_buffer_closing_signal_cb (NULL, NULL, "buffer_closing",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         buffer);
        gui_buffer_close (buffer);
        buffer = NULL;
        weechat_typing_plugin->debug = 0;
        run_cmd_quiet ("/mute /unset -mask typing.look.*");
    }
};

/*
 * Test functions:
 *   typing_info_self_last_typed_cb
 */

TEST(Typing, InfoSelfLastTyped)
{
    struct t_typing_status *ptr_typing_status;
    char *str, timestamp[32];
    time_t current_time;

    WEE_TEST_STR(NULL, hook_info_get (NULL, "typing_self_last_typed", ""));
    WEE_TEST_STR(NULL, hook_info_get (NULL, "typing_self_last_typed", "core.unknown"));
    WEE_TEST_STR(NULL, hook_info_get (NULL, "typing_self_last_typed", buffer->full_name));

    input_text_changed ("hello");
    ptr_typing_status = typing_status_self_search (buffer);
    CHECK(ptr_typing_status);
    ptr_typing_status->last_typed = 1234567890;
    current_time = ptr_typing_status->last_typed + 2;
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, ptr_typing_status);
    WEE_CHECK_SIGNALS("typing_self_typing");
    WEE_TEST_STR("1234567890", hook_info_get (NULL, "typing_self_last_typed", buffer->full_name));

    input_text_changed ("hello!");
    CHECK(ptr_typing_status->last_typed > 1234567890);
    snprintf (timestamp, sizeof (timestamp), "%lld", (long long)ptr_typing_status->last_typed);
    WEE_TEST_STR(timestamp, hook_info_get (NULL, "typing_self_last_typed", buffer->full_name));

    input_text_changed ("");
    WEE_TEST_STR(NULL, hook_info_get (NULL, "typing_self_last_typed", buffer->full_name));
}

/*
 * Test functions:
 *   typing_send_signal
 */

TEST(Typing, SendSignal)
{
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_send_signal (buffer, "typing_self_typing"));
    WEE_CHECK_SIGNALS("typing_self_typing");

    /* With debug. */
    weechat_typing_plugin->debug = 1;
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_send_signal (buffer, "typing_self_paused"));
    RECORD_CHECK_MSG("core.weechat", "",
                     "typing: sending signal \"typing_self_paused\" for "
                     "buffer core.test",
                     NULL);
    WEE_CHECK_SIGNALS("typing_self_paused");
}

/*
 * Test functions:
 *   typing_buffer_closing_signal_cb
 */

TEST(Typing, BufferClosingSignalCb)
{
    CHECK(typing_status_self_add (buffer, TYPING_STATUS_STATE_TYPING, 0));
    CHECK(typing_status_nick_add (buffer, "alice",
                                  TYPING_STATUS_STATE_TYPING, 0));

    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_buffer_closing_signal_cb (
                    NULL, NULL, "buffer_closing",
                    WEECHAT_HOOK_SIGNAL_POINTER, buffer));
    POINTERS_EQUAL(NULL, typing_status_self_search (buffer));
    POINTERS_EQUAL(NULL, typing_status_nick_search (buffer, "alice"));
}

/*
 * Test functions:
 *   typing_input_text_changed_signal_cb
 */

TEST(Typing, InputTextChangedSignalCb)
{
    struct t_typing_status *ptr_typing_status;
    time_t time_before;

    /* Invalid type of data or buffer. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_input_text_changed_signal_cb (
                    NULL, NULL, "input_text_changed",
                    WEECHAT_HOOK_SIGNAL_STRING, buffer));
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_input_text_changed_signal_cb (
                    NULL, NULL, "input_text_changed",
                    WEECHAT_HOOK_SIGNAL_POINTER, NULL));
    LONGS_EQUAL(-1, self_state ());

    /* Text search in buffer: ignored. */
    buffer->text_search = GUI_BUFFER_SEARCH_LINES;
    input_text_changed ("hello");
    LONGS_EQUAL(-1, self_state ());
    buffer->text_search = GUI_BUFFER_SEARCH_DISABLED;

    /* Not enough chars, or command: ignored. */
    input_text_changed ("abc");
    LONGS_EQUAL(-1, self_state ());
    input_text_changed ("/print test");
    LONGS_EQUAL(-1, self_state ());

    /* Input cleared without typing status: nothing done. */
    input_text_changed ("");
    LONGS_EQUAL(-1, self_state ());

    /* Typing. */
    time_before = time (NULL);
    input_text_changed ("hello");
    ptr_typing_status = typing_status_self_search (buffer);
    CHECK(ptr_typing_status);
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, ptr_typing_status->state);
    CHECK(ptr_typing_status->last_typed >= time_before);

    /* Command char escaped: not a command. */
    ptr_typing_status->state = TYPING_STATUS_STATE_PAUSED;
    input_text_changed ("//path");
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, self_state ());

    /* Input cleared or too short: state "cleared". */
    input_text_changed ("");
    LONGS_EQUAL(TYPING_STATUS_STATE_CLEARED, self_state ());
    input_text_changed ("hello");
    ptr_typing_status = typing_status_self_search (buffer);
    ptr_typing_status->state = TYPING_STATUS_STATE_PAUSED;
    input_text_changed ("abc");
    LONGS_EQUAL(TYPING_STATUS_STATE_CLEARED, self_state ());

    /* Input cleared again: state unchanged. */
    ptr_typing_status = typing_status_self_search (buffer);
    ptr_typing_status->state = TYPING_STATUS_STATE_OFF;
    input_text_changed ("");
    LONGS_EQUAL(TYPING_STATUS_STATE_OFF, self_state ());

    /* Min chars changed. */
    run_cmd_quiet ("/set typing.look.input_min_chars 2");
    input_text_changed ("ab");
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, self_state ());

    WEE_CHECK_SIGNALS("");
}

/*
 * Test functions:
 *   typing_input_text_for_buffer_modifier_cb
 */

TEST(Typing, InputTextForBufferModifierCb)
{
    /* Invalid buffer. */
    POINTERS_EQUAL(NULL,
                   typing_input_text_for_buffer_modifier_cb (
                       NULL, NULL, "input_text_for_buffer", "xyz",
                       "hello"));

    /* Text search in buffer: ignored. */
    buffer->text_search = GUI_BUFFER_SEARCH_LINES;
    POINTERS_EQUAL(NULL,
                   typing_input_text_for_buffer_modifier_cb (
                       NULL, NULL, "input_text_for_buffer", str_buffer,
                       "hello"));
    buffer->text_search = GUI_BUFFER_SEARCH_DISABLED;

    /* Command: ignored. */
    POINTERS_EQUAL(NULL,
                   typing_input_text_for_buffer_modifier_cb (
                       NULL, NULL, "input_text_for_buffer", str_buffer,
                       "/print test"));
    WEE_CHECK_SIGNALS("");

    /* Text sent without typing status. */
    POINTERS_EQUAL(NULL,
                   typing_input_text_for_buffer_modifier_cb (
                       NULL, NULL, "input_text_for_buffer", str_buffer,
                       "hello"));
    WEE_CHECK_SIGNALS("typing_self_sent");
    LONGS_EQUAL(-1, self_state ());

    /* Text sent while typing. */
    CHECK(typing_status_self_add (buffer, TYPING_STATUS_STATE_TYPING,
                                  time (NULL)));
    POINTERS_EQUAL(NULL,
                   typing_input_text_for_buffer_modifier_cb (
                       NULL, NULL, "input_text_for_buffer", str_buffer,
                       "hello"));
    WEE_CHECK_SIGNALS("typing_self_sent");
    LONGS_EQUAL(-1, self_state ());
}

/*
 * Test functions:
 *   typing_status_self_status_map_cb
 */

TEST(Typing, StatusSelfStatusMapCb)
{
    struct t_typing_status *ptr_typing_status;
    time_t current_time;

    current_time = time (NULL);

    /* Missing buffer or status. */
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      NULL, NULL);
    WEE_CHECK_SIGNALS("");

    /* Typing (recently). */
    gui_buffer_set (buffer, "input", "hello");
    ptr_typing_status = typing_status_self_add (
        buffer, TYPING_STATUS_STATE_TYPING, current_time);
    CHECK(ptr_typing_status);
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, NULL);
    WEE_CHECK_SIGNALS("");
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, ptr_typing_status);
    WEE_CHECK_SIGNALS("typing_self_typing");
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, self_state ());

    /* Typing, but paused. */
    ptr_typing_status->last_typed = current_time - 11;
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, ptr_typing_status);
    WEE_CHECK_SIGNALS("typing_self_paused");
    LONGS_EQUAL(-1, self_state ());

    /* Typing, but input is now a command. */
    gui_buffer_set (buffer, "input", "/print test");
    ptr_typing_status = typing_status_self_add (
        buffer, TYPING_STATUS_STATE_TYPING, current_time);
    CHECK(ptr_typing_status);
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, ptr_typing_status);
    WEE_CHECK_SIGNALS("typing_self_cleared");
    LONGS_EQUAL(-1, self_state ());

    /* Cleared. */
    ptr_typing_status = typing_status_self_add (
        buffer, TYPING_STATUS_STATE_CLEARED, current_time);
    CHECK(ptr_typing_status);
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, ptr_typing_status);
    WEE_CHECK_SIGNALS("typing_self_cleared");
    LONGS_EQUAL(-1, self_state ());

    /* Off or paused: nothing done. */
    ptr_typing_status = typing_status_self_add (
        buffer, TYPING_STATUS_STATE_OFF, current_time);
    CHECK(ptr_typing_status);
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, ptr_typing_status);
    ptr_typing_status->state = TYPING_STATUS_STATE_PAUSED;
    typing_status_self_status_map_cb (&current_time, typing_status_self,
                                      buffer, ptr_typing_status);
    WEE_CHECK_SIGNALS("");
    LONGS_EQUAL(TYPING_STATUS_STATE_PAUSED, self_state ());
}

/*
 * Test functions:
 *   typing_status_nicks_status_map_cb
 *   typing_status_nicks_hash_map_cb
 */

TEST(Typing, StatusNicksMapCb)
{
    struct t_hashtable *ptr_nicks;
    time_t current_time;

    current_time = time (NULL);

    CHECK(typing_status_nick_add (buffer, "alice",
                                  TYPING_STATUS_STATE_TYPING,
                                  current_time));
    CHECK(typing_status_nick_add (buffer, "bob",
                                  TYPING_STATUS_STATE_TYPING,
                                  current_time - 7));
    CHECK(typing_status_nick_add (buffer, "carol",
                                  TYPING_STATUS_STATE_PAUSED,
                                  current_time - 20));
    CHECK(typing_status_nick_add (buffer, "dave",
                                  TYPING_STATUS_STATE_PAUSED,
                                  current_time - 31));
    ptr_nicks = (struct t_hashtable *)hashtable_get (typing_status_nicks,
                                                     buffer);
    CHECK(ptr_nicks);

    /* Missing buffer or status. */
    typing_update_item = 0;
    typing_status_nicks_status_map_cb (&current_time, ptr_nicks, NULL, NULL);
    typing_status_nicks_hash_map_cb (&current_time, typing_status_nicks,
                                     buffer, NULL);
    LONGS_EQUAL(0, typing_update_item);
    LONGS_EQUAL(4, ptr_nicks->items_count);

    /* Purge nicks typing (6 seconds) and paused (30 seconds). */
    typing_status_nicks_hash_map_cb (&current_time, typing_status_nicks,
                                     buffer, ptr_nicks);
    LONGS_EQUAL(1, typing_update_item);
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, nick_state ("alice"));
    LONGS_EQUAL(-1, nick_state ("bob"));
    LONGS_EQUAL(TYPING_STATUS_STATE_PAUSED, nick_state ("carol"));
    LONGS_EQUAL(-1, nick_state ("dave"));
    POINTERS_EQUAL(ptr_nicks, hashtable_get (typing_status_nicks, buffer));

    /* No more nicks: buffer is removed. */
    current_time += 60;
    typing_status_nicks_hash_map_cb (&current_time, typing_status_nicks,
                                     buffer, ptr_nicks);
    POINTERS_EQUAL(NULL, hashtable_get (typing_status_nicks, buffer));
}

/*
 * Test functions:
 *   typing_timer_cb
 */

TEST(Typing, TimerCb)
{
    gui_buffer_set (buffer, "input", "hello");
    CHECK(typing_status_self_add (buffer, TYPING_STATUS_STATE_TYPING,
                                  time (NULL)));
    CHECK(typing_status_nick_add (buffer, "alice",
                                  TYPING_STATUS_STATE_TYPING,
                                  time (NULL) - 60));

    LONGS_EQUAL(WEECHAT_RC_OK, typing_timer_cb (NULL, NULL, 0));
    CHECK(strstr (*typing_test_signals, "typing_self_typing"));
    string_dyn_copy (typing_test_signals, NULL);
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, self_state ());
    LONGS_EQUAL(-1, nick_state ("alice"));
    LONGS_EQUAL(1, typing_update_item);
}

/*
 * Test functions:
 *   typing_typing_set_nick_signal_cb
 */

TEST(Typing, TypingSetNickSignalCb)
{
    char str_signal[256];

    /* Invalid data. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, NULL));
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, (void *)"abc"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, (void *)"xyz;typing;alice"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, (void *)"0x0;typing;alice"));
    snprintf (str_signal, sizeof (str_signal), "%s;xxx;alice", str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    snprintf (str_signal, sizeof (str_signal), "%s;typing;", str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(-1, nick_state ("alice"));

    /* Nick typing, then paused. */
    snprintf (str_signal, sizeof (str_signal), "%s;typing;alice", str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, nick_state ("alice"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, nick_state ("alice"));
    snprintf (str_signal, sizeof (str_signal), "%s;paused;alice", str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(TYPING_STATUS_STATE_PAUSED, nick_state ("alice"));

    /* Extra items are ignored. */
    snprintf (str_signal, sizeof (str_signal), "%s;typing;bob;x", str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(TYPING_STATUS_STATE_TYPING, nick_state ("bob"));

    /* Nick removed with any other state. */
    snprintf (str_signal, sizeof (str_signal), "%s;off;alice", str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(-1, nick_state ("alice"));
    snprintf (str_signal, sizeof (str_signal), "%s;cleared;bob;x",
              str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(-1, nick_state ("bob"));
    snprintf (str_signal, sizeof (str_signal), "%s;off;carol", str_buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_set_nick_signal_cb (
                    NULL, NULL, "typing_set_nick",
                    WEECHAT_HOOK_SIGNAL_STRING, str_signal));
    LONGS_EQUAL(-1, nick_state ("carol"));
}

/*
 * Test functions:
 *   typing_typing_reset_buffer_signal_cb
 */

TEST(Typing, TypingResetBufferSignalCb)
{
    struct t_hashtable *old_typing_status_nicks;

    /* No nicks at all. */
    old_typing_status_nicks = typing_status_nicks;
    typing_status_nicks = NULL;
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_reset_buffer_signal_cb (
                    NULL, NULL, "typing_reset_buffer",
                    WEECHAT_HOOK_SIGNAL_POINTER, buffer));
    typing_status_nicks = old_typing_status_nicks;

    CHECK(typing_status_nick_add (buffer, "alice",
                                  TYPING_STATUS_STATE_TYPING, time (NULL)));
    CHECK(typing_status_nick_add (buffer, "bob",
                                  TYPING_STATUS_STATE_PAUSED, time (NULL)));
    LONGS_EQUAL(WEECHAT_RC_OK,
                typing_typing_reset_buffer_signal_cb (
                    NULL, NULL, "typing_reset_buffer",
                    WEECHAT_HOOK_SIGNAL_POINTER, buffer));
    POINTERS_EQUAL(NULL, hashtable_get (typing_status_nicks, buffer));
    LONGS_EQUAL(-1, nick_state ("alice"));
    LONGS_EQUAL(-1, nick_state ("bob"));
}

/*
 * Test functions:
 *   typing_setup_hooks
 */

TEST(Typing, SetupHooks)
{
    /* Default: typing disabled. */
    POINTERS_EQUAL(NULL, typing_signal_buffer_closing);
    POINTERS_EQUAL(NULL, typing_signal_typing_set_nick);
    POINTERS_EQUAL(NULL, typing_timer);

    weechat_typing_plugin->debug = 2;
    record_start ();

    /* Enable self typing. */
    run_cmd_quiet ("/set typing.look.enabled_self on");
    RECORD_CHECK_MSG("core.weechat", "", "typing: creating hooks (self)",
                     NULL);
    CHECK(typing_signal_buffer_closing);
    CHECK(typing_signal_input_text_changed);
    CHECK(typing_modifier_input_text_for_buffer);
    POINTERS_EQUAL(NULL, typing_signal_typing_set_nick);
    POINTERS_EQUAL(NULL, typing_signal_typing_reset_buffer);
    CHECK(typing_timer);

    /* Enable nicks typing. */
    run_cmd_quiet ("/set typing.look.enabled_nicks on");
    RECORD_CHECK_MSG("core.weechat", "", "typing: creating hooks (nicks)",
                     NULL);
    CHECK(typing_signal_buffer_closing);
    CHECK(typing_signal_typing_set_nick);
    CHECK(typing_signal_typing_reset_buffer);
    CHECK(typing_timer);

    /* Disable self typing. */
    run_cmd_quiet ("/set typing.look.enabled_self off");
    RECORD_CHECK_MSG("core.weechat", "", "typing: removing hooks (self)",
                     NULL);
    POINTERS_EQUAL(NULL, typing_signal_buffer_closing);
    POINTERS_EQUAL(NULL, typing_signal_input_text_changed);
    POINTERS_EQUAL(NULL, typing_modifier_input_text_for_buffer);
    CHECK(typing_signal_typing_set_nick);
    CHECK(typing_timer);

    /* Disable nicks typing. */
    run_cmd_quiet ("/set typing.look.enabled_nicks off");
    RECORD_CHECK_MSG("core.weechat", "", "typing: removing hooks (nicks)",
                     NULL);
    POINTERS_EQUAL(NULL, typing_signal_typing_set_nick);
    POINTERS_EQUAL(NULL, typing_signal_typing_reset_buffer);
    POINTERS_EQUAL(NULL, typing_timer);

    /* Enable and disable self typing only. */
    run_cmd_quiet ("/set typing.look.enabled_self on");
    CHECK(typing_signal_buffer_closing);
    CHECK(typing_timer);
    run_cmd_quiet ("/set typing.look.enabled_self off");
    POINTERS_EQUAL(NULL, typing_signal_buffer_closing);
    POINTERS_EQUAL(NULL, typing_timer);
}
