/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/plugins/plugin.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-remote.h"

extern int relay_debug_dump_cb (const void *pointer, void *data,
                                const char *signal, const char *type_data,
                                void *signal_data);
extern char *relay_modifier_input_text_display_cb (const void *pointer,
                                                   void *data,
                                                   const char *modifier,
                                                   const char *modifier_data,
                                                   const char *string);
extern int relay_signal_typing_self_cb (const void *pointer, void *data,
                                        const char *signal,
                                        const char *type_data,
                                        void *signal_data);
extern int relay_timer_cb (const void *pointer, void *data,
                           int remaining_calls);
}

#define WEE_CHECK_INPUT_TEXT_DISPLAY(__result, __buffer, __string)      \
    snprintf (str_buffer, sizeof (str_buffer), "%lx",                   \
              (unsigned long)(__buffer));                               \
    str = relay_modifier_input_text_display_cb (                        \
        NULL, NULL, "input_text_display", str_buffer, __string);        \
    STRCMP_EQUAL(__result, str);                                        \
    free (str);

TEST_GROUP(Relay)
{
};

TEST_GROUP(RelayWithRemote)
{
    struct t_relay_remote *remote = NULL;
    struct t_gui_buffer *buffer = NULL;

    void setup ()
    {
        remote = relay_remote_new ("test", "https://localhost:9000",
                                   NULL, NULL, NULL, NULL, NULL, NULL);
        CHECK(remote);
        buffer = gui_buffer_new (weechat_relay_plugin, "test_remote",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
        CHECK(buffer);
        gui_buffer_set (buffer, "localvar_set_relay_remote", "test");
    }

    void teardown ()
    {
        gui_buffer_close (buffer);
        buffer = NULL;
        relay_remote_free_all ();
        remote = NULL;
        config_file_option_reset (relay_config_api_remote_input_cmd_local, 1);
        config_file_option_reset (relay_config_api_remote_input_cmd_remote, 1);
    }
};

/*
 * Test functions:
 *   relay_protocol_search
 */

TEST(Relay, ProtocolSearch)
{
    LONGS_EQUAL(-1, relay_protocol_search (NULL));
    LONGS_EQUAL(-1, relay_protocol_search (""));
    LONGS_EQUAL(-1, relay_protocol_search ("xxx"));
    LONGS_EQUAL(-1, relay_protocol_search ("WEECHAT"));
    LONGS_EQUAL(-1, relay_protocol_search ("irc."));

    LONGS_EQUAL(RELAY_PROTOCOL_WEECHAT, relay_protocol_search ("weechat"));
    LONGS_EQUAL(RELAY_PROTOCOL_IRC, relay_protocol_search ("irc"));
    LONGS_EQUAL(RELAY_PROTOCOL_API, relay_protocol_search ("api"));
}

/*
 * Test functions:
 *   relay_status_search
 */

TEST(Relay, StatusSearch)
{
    LONGS_EQUAL(-1, relay_status_search (NULL));
    LONGS_EQUAL(-1, relay_status_search (""));
    LONGS_EQUAL(-1, relay_status_search ("xxx"));
    LONGS_EQUAL(-1, relay_status_search ("CONNECTED"));
    LONGS_EQUAL(-1, relay_status_search ("authenticating"));

    LONGS_EQUAL(RELAY_STATUS_CONNECTING,
                relay_status_search ("connecting"));
    LONGS_EQUAL(RELAY_STATUS_AUTHENTICATING,
                relay_status_search ("waiting_auth"));
    LONGS_EQUAL(RELAY_STATUS_CONNECTED, relay_status_search ("connected"));
    LONGS_EQUAL(RELAY_STATUS_AUTH_FAILED,
                relay_status_search ("auth_failed"));
    LONGS_EQUAL(RELAY_STATUS_DISCONNECTED,
                relay_status_search ("disconnected"));
}

/*
 * Test functions:
 *   relay_debug_dump_cb
 *   relay_timer_cb
 */

TEST(Relay, Callbacks)
{
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_debug_dump_cb (NULL, NULL, "debug_dump",
                                     WEECHAT_HOOK_SIGNAL_STRING,
                                     (void *)"irc"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_debug_dump_cb (NULL, NULL, "debug_dump",
                                     WEECHAT_HOOK_SIGNAL_STRING,
                                     (void *)"relay"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_debug_dump_cb (NULL, NULL, "debug_dump",
                                     WEECHAT_HOOK_SIGNAL_STRING, NULL));

    LONGS_EQUAL(WEECHAT_RC_OK, relay_timer_cb (NULL, NULL, 0));
}

/*
 * Test functions:
 *   relay_modifier_input_text_display_cb
 */

TEST(Relay, ModifierInputTextDisplayCb)
{
    char str_buffer[64], *str;

    /* No remotes. */
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, gui_buffers, NULL);
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, gui_buffers, "test");
}

/*
 * Test functions:
 *   relay_modifier_input_text_display_cb
 */

TEST(RelayWithRemote, ModifierInputTextDisplayCb)
{
    char str_buffer[64], *str, expected[256];

    /* NULL string. */
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, buffer, NULL);

    /* Invalid modifier data. */
    str = relay_modifier_input_text_display_cb (
        NULL, NULL, "input_text_display", "", "test");
    POINTERS_EQUAL(NULL, str);
    str = relay_modifier_input_text_display_cb (
        NULL, NULL, "input_text_display", "xyz", "test");
    POINTERS_EQUAL(NULL, str);

    /* Buffer not created by relay plugin. */
    gui_buffer_set (gui_buffers, "input", "/test");
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, gui_buffers, "/test");
    gui_buffer_set (gui_buffers, "input", "");

    /* Input is not a command. */
    gui_buffer_set (buffer, "input", "test");
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, buffer, "test");
    gui_buffer_set (buffer, "input", "//test");
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, buffer, "//test");

    /* Command executed locally. */
    gui_buffer_set (buffer, "input", "/test");
    config_file_option_set (relay_config_api_remote_input_cmd_local,
                            " <local>", 1);
    snprintf (expected, sizeof (expected), "/test%s <local>",
              gui_color_get_custom ("reset"));
    WEE_CHECK_INPUT_TEXT_DISPLAY(expected, buffer, "/test");

    /* Command executed on remote. */
    gui_buffer_set (buffer, "input_get_any_user_data", "1");
    config_file_option_set (relay_config_api_remote_input_cmd_remote,
                            " <remote>", 1);
    snprintf (expected, sizeof (expected), "/test%s <remote>",
              gui_color_get_custom ("reset"));
    WEE_CHECK_INPUT_TEXT_DISPLAY(expected, buffer, "/test");

    /* Empty texts: nothing done. */
    config_file_option_set (relay_config_api_remote_input_cmd_local, "", 1);
    config_file_option_set (relay_config_api_remote_input_cmd_remote, "", 1);
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, buffer, "/test");

    /* Remote not found. */
    config_file_option_reset (relay_config_api_remote_input_cmd_local, 1);
    gui_buffer_set (buffer, "localvar_set_relay_remote", "xxx");
    WEE_CHECK_INPUT_TEXT_DISPLAY(NULL, buffer, "/test");
}

/*
 * Test functions:
 *   relay_signal_typing_self_cb
 */

TEST(Relay, SignalTypingSelfCb)
{
    /* No remotes: nothing done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_signal_typing_self_cb (NULL, NULL,
                                             "typing_self_typing",
                                             WEECHAT_HOOK_SIGNAL_POINTER,
                                             gui_buffers));
}

/*
 * Test functions:
 *   relay_signal_typing_self_cb
 */

TEST(RelayWithRemote, SignalTypingSelfCb)
{
    const char *signals[] = {
        "typing_self_typing", "typing_self_paused", "typing_self_cleared",
        "typing_self_sent", "typing_self_xxx", NULL,
    };
    int i;

    /* NULL buffer or buffer not created by relay plugin. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_signal_typing_self_cb (NULL, NULL,
                                             "typing_self_typing",
                                             WEECHAT_HOOK_SIGNAL_POINTER,
                                             NULL));
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_signal_typing_self_cb (NULL, NULL,
                                             "typing_self_typing",
                                             WEECHAT_HOOK_SIGNAL_POINTER,
                                             gui_buffers));

    /* Remote buffer (remote not connected: nothing sent). */
    for (i = 0; signals[i]; i++)
    {
        LONGS_EQUAL(WEECHAT_RC_OK,
                    relay_signal_typing_self_cb (NULL, NULL, signals[i],
                                                 WEECHAT_HOOK_SIGNAL_POINTER,
                                                 buffer));
    }
}
