/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay API protocol (protocol) */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <unistd.h>
#include <locale.h>
#include <limits.h>
#include <string.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/core/core-util.h"
#include "src/core/core-version.h"
#include "src/core/hook/hook-config.h"
#include "src/core/weechat.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-nicklist.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-filter.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-line.h"
#include "src/plugins/plugin-config.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-buffer.h"
#include "src/plugins/relay/relay-client.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-json.h"
#include "src/plugins/relay/relay-raw.h"
#include "src/plugins/relay/relay-server.h"
#include "src/plugins/relay/api/relay-api.h"
#include "src/plugins/relay/api/relay-api-protocol.h"

extern void relay_client_recv_text (struct t_relay_client *client,
                                    const char *data);
extern int relay_api_protocol_command_delay;
extern int relay_api_protocol_buffer_is_list_or_raw (struct t_gui_buffer *buffer);
extern int relay_api_protocol_sync_filtered_lines (struct t_relay_client *client,
                                                   struct t_gui_buffer *buffer);
extern int relay_api_protocol_get_request_buffer (struct t_relay_client *client,
                                                  struct t_relay_json *json_body,
                                                  struct t_gui_buffer **buffer);
}

/*
 * Return value of a JSON integer number, LLONG_MIN if the item is not an
 * integer number.
 */

long long
test_relay_api_protocol_json_number (struct t_relay_json *json)
{
    long long value;

    return (relay_json_get_number (json, &value)) ? value : LLONG_MIN;
}

#define WEE_CHECK_HTTP_CODE(__code, __message)                          \
    STRNCMP_EQUAL("HTTP/1.1 " #__code " " __message "\r\n",             \
                  data_sent[0],                                         \
                  strlen ("HTTP/1.1 " #__code " " __message "\r\n"));

#define WEE_CHECK_TEXT(__code, __message, __request, __request_body,    \
                       __body)                                          \
    STRCMP_EQUAL("{\"code\":" #__code ","                               \
                 "\"message\":\"" __message "\","                       \
                 "\"request\":\"" __request "\","                       \
                 "\"request_body\":" __request_body ","                 \
                 "\"request_id\":null,"                                 \
                 "\"body_type\":null,"                                  \
                 "\"body\":" __body                                     \
                 "}",                                                   \
                 data_sent[0]);

#define WEE_CHECK_OBJ_STR(__expected, __json, __name)                   \
    json_obj = relay_json_object_get (__json, __name);                  \
    CHECK(json_obj);                                                    \
    CHECK(relay_json_is_string (json_obj));                             \
    STRCMP_EQUAL(__expected, relay_json_get_string (json_obj));

#define WEE_CHECK_OBJ_STRN(__expected, __length, __json, __name)        \
    json_obj = relay_json_object_get (__json, __name);                  \
    CHECK(json_obj);                                                    \
    CHECK(relay_json_is_string (json_obj));                             \
    STRNCMP_EQUAL(__expected, relay_json_get_string (json_obj),         \
                  __length);

#define WEE_CHECK_OBJ_NUM(__expected, __json, __name)                   \
    json_obj = relay_json_object_get (__json, __name);                  \
    CHECK(json_obj);                                                    \
    CHECK(relay_json_is_number (json_obj));                             \
    CHECK((long long)(__expected)                                       \
          == test_relay_api_protocol_json_number (json_obj));

#define WEE_CHECK_OBJ_BOOL(__expected, __json, __name)                  \
    json_obj = relay_json_object_get (__json, __name);                  \
    CHECK(json_obj);                                                    \
    CHECK(relay_json_is_bool (json_obj));                               \
    LONGS_EQUAL(__expected, relay_json_is_true (json_obj) ? 1 : 0);

struct t_relay_server *ptr_relay_server = NULL;
struct t_relay_client *ptr_relay_client = NULL;
int data_sent_index = 0;
char *data_sent[4] = { NULL, NULL, NULL, NULL };
struct t_relay_json *json_body_sent[4] = { NULL, NULL, NULL, NULL };
char test_relay_api_protocol_typing_signal[128];
void *test_relay_api_protocol_typing_signal_data = NULL;

/*
 * Callback for signals "typing_self_*": save the signal name and data.
 */

int
test_relay_api_protocol_typing_signal_cb (const void *pointer, void *data,
                                          const char *signal,
                                          const char *type_data,
                                          void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) type_data;

    snprintf (test_relay_api_protocol_typing_signal,
              sizeof (test_relay_api_protocol_typing_signal),
              "%s", signal);
    test_relay_api_protocol_typing_signal_data = signal_data;

    return WEECHAT_RC_OK;
}

TEST_GROUP(RelayApiProtocol)
{
};

TEST_GROUP(RelayApiProtocolWithClient)
{
    void free_data_sent ()
    {
        int i;

        for (i = 0; i < 4; i++)
        {
            free (data_sent[i]);
            data_sent[i] = NULL;
            relay_json_free (json_body_sent[i]);
            json_body_sent[i] = NULL;
        }
        data_sent_index = 0;
    }

    void test_client_recv_http_raw (const char *http_request)
    {
        free_data_sent ();
        relay_client_recv_buffer (ptr_relay_client,
                                  http_request, strlen (http_request));
    }

    void test_client_recv_http (const char *method_path,
                                const char *headers,
                                const char *body)
    {
        char http_request[4096];

        if (body)
        {
            snprintf (http_request, sizeof (http_request),
                      "%s HTTP/1.1\r\n"
                      "%s%s"
                      "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
                      "Content-Length: %d\r\n"
                      "Content-Type: application/x-www-form-urlencoded\r\n"
                      "\r\n"
                      "%s",
                      method_path,
                      (headers && headers[0]) ? headers : "",
                      (headers && headers[0]) ? "\r\n" : "",
                      (int)strlen (body),
                      body);
        }
        else
        {
            snprintf (http_request, sizeof (http_request),
                      "%s HTTP/1.1\r\n"
                      "%s%s"
                      "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
                      "\r\n",
                      method_path,
                      (headers && headers[0]) ? headers : "",
                      (headers && headers[0]) ? "\r\n" : "");
        }
        test_client_recv_http_raw (http_request);
    }

    void test_client_recv_text (const char *data)
    {
        free_data_sent ();
        relay_client_recv_text (ptr_relay_client, data);
    }

    static void fake_send_func (void *client, const char *data, int data_size)
    {
        char *pos_body;

        (void) client;

        /* Only the first messages sent are saved. */
        if (data_sent_index >= (int)(sizeof (data_sent) / sizeof (data_sent[0])))
        {
            data_sent_index++;
            return;
        }

        data_sent[data_sent_index] = (char *)malloc (data_size + 1);
        memcpy (data_sent[data_sent_index], data, data_size);
        data_sent[data_sent_index][data_size] = '\0';

        pos_body = strstr (data_sent[data_sent_index], "\r\n\r\n");
        if (pos_body)
            json_body_sent[data_sent_index] = relay_json_parse(pos_body + 4);

        data_sent_index++;
    }

    void setup ()
    {
        int i;

        /* Disable auto-open of relay buffer. */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);

        /* Set relay password. */
        config_file_option_set (relay_config_network_password, "secret", 1);

        /* Create a relay server. */
        ptr_relay_server = relay_server_new (
            "api",
            RELAY_PROTOCOL_API,
            "test",
            9000,
            NULL,  /* path */
            1,  /* ipv4 */
            0,  /* ipv6 */
            0,  /* tls */
            0);  /* unix_socket */

        /* Create a relay client. */
        ptr_relay_client = relay_client_new (-1, "test", ptr_relay_server);
        ptr_relay_client->fake_send_func = &fake_send_func;

        for (i = 0; i < 4; i++)
        {
            data_sent[i] = NULL;
            json_body_sent[i] = NULL;
        }
        data_sent_index = 0;
    }

    void teardown ()
    {
        relay_client_free (ptr_relay_client);
        ptr_relay_client = NULL;

        relay_server_free (ptr_relay_server);
        ptr_relay_server = NULL;

        free_data_sent ();

        /* Restore auto-open of relay buffer. */
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);

        /* Restore relay password. */
        config_file_option_reset (relay_config_network_password, 1);
    }
};

/*
 * Test functions:
 *   relay_api_protocol_buffer_is_list_or_raw
 */

TEST(RelayApiProtocol, BufferIsListOrRaw)
{
    struct t_gui_buffer *ptr_buffer;

    LONGS_EQUAL(0, relay_api_protocol_buffer_is_list_or_raw (NULL));
    LONGS_EQUAL(0, relay_api_protocol_buffer_is_list_or_raw (gui_buffers));

    ptr_buffer = gui_buffer_new (weechat_relay_plugin, RELAY_BUFFER_NAME,
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    LONGS_EQUAL(1, relay_api_protocol_buffer_is_list_or_raw (ptr_buffer));
    gui_buffer_close (ptr_buffer);

    ptr_buffer = gui_buffer_new (weechat_relay_plugin, RELAY_RAW_BUFFER_NAME,
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    LONGS_EQUAL(1, relay_api_protocol_buffer_is_list_or_raw (ptr_buffer));
    gui_buffer_close (ptr_buffer);

    /* Other relay buffer (like a buffer of a remote). */
    ptr_buffer = gui_buffer_new (weechat_relay_plugin, "remote.test",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    LONGS_EQUAL(0, relay_api_protocol_buffer_is_list_or_raw (ptr_buffer));
    gui_buffer_close (ptr_buffer);

    /* Buffer with same name but another plugin. */
    ptr_buffer = gui_buffer_new (NULL, RELAY_BUFFER_NAME,
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    LONGS_EQUAL(0, relay_api_protocol_buffer_is_list_or_raw (ptr_buffer));
    gui_buffer_close (ptr_buffer);
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb
 */

TEST(RelayApiProtocol, SignalBufferCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb (relay buffers)
 */

TEST(RelayApiProtocolWithClient, SignalBufferCbRelayBuffers)
{
    struct t_gui_buffer *ptr_list, *ptr_raw, *ptr_remote, *ptr_buffer;
    struct t_relay_json *json, *json_obj;

    ptr_list = gui_buffer_new (weechat_relay_plugin, RELAY_BUFFER_NAME,
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_list);
    ptr_raw = gui_buffer_new (weechat_relay_plugin, RELAY_RAW_BUFFER_NAME,
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_raw);
    ptr_remote = gui_buffer_new (weechat_relay_plugin, "remote.test",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_remote);
    ptr_buffer = gui_buffer_new (NULL, "test",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    gui_chat_printf (ptr_raw, "test raw line");
    CHECK(ptr_raw->own_lines->last_line);
    gui_chat_printf (ptr_buffer, "test line");
    CHECK(ptr_buffer->own_lines->last_line);

    /* Relay raw buffer opened: buffer info is sent, without lines/nicks. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_opened",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_raw);
    LONGS_EQUAL(1, data_sent_index);
    json = json_body_sent[0];
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_NUM(ptr_raw->id, json, "id");
    WEE_CHECK_OBJ_STR("relay." RELAY_RAW_BUFFER_NAME, json, "name");
    POINTERS_EQUAL(NULL, relay_json_object_get (json, "lines"));
    POINTERS_EQUAL(NULL, relay_json_object_get (json, "nicklist_root"));

    /* Relay list buffer: buffer info is sent. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_title_changed",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_list);
    LONGS_EQUAL(1, data_sent_index);
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_STR("relay." RELAY_BUFFER_NAME, json, "name");

    /* Relay list buffer cleared: nothing is sent. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_cleared",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_list);
    LONGS_EQUAL(0, data_sent_index);

    /* Line added in relay raw buffer: nothing is sent. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_line_added",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_raw->own_lines->last_line);
    LONGS_EQUAL(0, data_sent_index);

    /* Line data changed in relay raw buffer: nothing is sent. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_line_data_changed",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_raw->own_lines->last_line->data);
    LONGS_EQUAL(0, data_sent_index);

    /* Line removed in relay raw buffer: nothing is sent. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_line_removed",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_raw->own_lines->last_line->data);
    LONGS_EQUAL(0, data_sent_index);

    /* Input changed in relay list buffer: buffer info is sent. */
    free_data_sent ();
    relay_api_protocol_signal_input_cb (ptr_relay_client, NULL,
                                        "input_text_changed",
                                        WEECHAT_HOOK_SIGNAL_POINTER,
                                        ptr_list);
    LONGS_EQUAL(1, data_sent_index);

    /* Other relay buffer (like a buffer of a remote): nothing is sent. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_opened",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_remote);
    LONGS_EQUAL(0, data_sent_index);
    relay_api_protocol_signal_input_cb (ptr_relay_client, NULL,
                                        "input_text_changed",
                                        WEECHAT_HOOK_SIGNAL_POINTER,
                                        ptr_remote);
    LONGS_EQUAL(0, data_sent_index);

    /* Other buffer opened: buffer info is sent, with lines. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_opened",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer);
    LONGS_EQUAL(1, data_sent_index);
    json = json_body_sent[0];
    CHECK(json);
    CHECK(relay_json_object_get (json, "lines"));

    /* Line added in other buffer: line is sent. */
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_line_added",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer->own_lines->last_line);
    LONGS_EQUAL(1, data_sent_index);

    gui_buffer_close (ptr_buffer);
    gui_buffer_close (ptr_remote);
    gui_buffer_close (ptr_raw);
    gui_buffer_close (ptr_list);
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb (buffer closing/closed)
 */

TEST(RelayApiProtocolWithClient, SignalBufferCbClosed)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_relay_json *json, *json_obj;
    long long buffer_id;

    /* Other buffer: events "buffer_closing" and "buffer_closed" are sent. */
    ptr_buffer = gui_buffer_new (NULL, "test",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    buffer_id = ptr_buffer->id;
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_closing",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer);
    LONGS_EQUAL(1, data_sent_index);
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_NUM(buffer_id, json, "id");
    gui_buffer_close (ptr_buffer);
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_closed",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer);
    LONGS_EQUAL(1, data_sent_index);
    LONGS_EQUAL(0, hashtable_get_integer (
                    RELAY_API_DATA(ptr_relay_client, buffers_closing),
                    "items_count"));

    /* Relay list buffer: events "buffer_closing" and "buffer_closed" are sent. */
    ptr_buffer = gui_buffer_new (weechat_relay_plugin, RELAY_BUFFER_NAME,
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    buffer_id = ptr_buffer->id;
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_closing",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer);
    LONGS_EQUAL(1, data_sent_index);
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_NUM(buffer_id, json, "id");
    gui_buffer_close (ptr_buffer);
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_closed",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer);
    LONGS_EQUAL(1, data_sent_index);
    LONGS_EQUAL(0, hashtable_get_integer (
                    RELAY_API_DATA(ptr_relay_client, buffers_closing),
                    "items_count"));

    /* Ignored relay buffer: nothing is sent. */
    ptr_buffer = gui_buffer_new (weechat_relay_plugin, "remote.test",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(ptr_buffer);
    free_data_sent ();
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_closing",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer);
    LONGS_EQUAL(0, data_sent_index);
    gui_buffer_close (ptr_buffer);
    relay_api_protocol_signal_buffer_cb (ptr_relay_client, NULL,
                                         "buffer_closed",
                                         WEECHAT_HOOK_SIGNAL_POINTER,
                                         ptr_buffer);
    LONGS_EQUAL(0, data_sent_index);
}

/*
 * Test functions:
 *   relay_api_protocol_sync_filtered_lines
 */

TEST(RelayApiProtocolWithClient, SyncFilteredLines)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);

    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_filtered_lines));
    LONGS_EQUAL(1, relay_api_protocol_sync_filtered_lines (ptr_relay_client,
                                                           gui_buffers));
    LONGS_EQUAL(1, relay_api_protocol_sync_filtered_lines (ptr_relay_client,
                                                           buffer));

    RELAY_API_DATA(ptr_relay_client, sync_filtered_lines) = 0;
    LONGS_EQUAL(0, relay_api_protocol_sync_filtered_lines (ptr_relay_client,
                                                           gui_buffers));
    LONGS_EQUAL(1, relay_api_protocol_sync_filtered_lines (ptr_relay_client,
                                                           buffer));
    RELAY_API_DATA(ptr_relay_client, sync_filtered_lines) = 1;

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   relay_api_protocol_get_request_buffer
 */

TEST(RelayApiProtocolWithClient, GetRequestBuffer)
{
    struct t_relay_json *json;
    struct t_gui_buffer *buffer;
    char str_json[256];

    json = relay_json_parse ("{}");
    CHECK(json);
    LONGS_EQUAL(-1, relay_api_protocol_get_request_buffer (NULL, NULL, NULL));
    LONGS_EQUAL(-1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                           json, NULL));
    buffer = gui_buffers;
    LONGS_EQUAL(-1, relay_api_protocol_get_request_buffer (NULL, json,
                                                           &buffer));
    POINTERS_EQUAL(NULL, buffer);
    buffer = gui_buffers;
    LONGS_EQUAL(-1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                           NULL, &buffer));
    POINTERS_EQUAL(NULL, buffer);

    /* No buffer name/id: core buffer. */
    LONGS_EQUAL(1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                          json, &buffer));
    POINTERS_EQUAL(gui_buffers, buffer);
    relay_json_free (json);

    /* Buffer name. */
    json = relay_json_parse ("{\"buffer_name\": \"core.weechat\"}");
    CHECK(json);
    buffer = NULL;
    LONGS_EQUAL(1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                          json, &buffer));
    POINTERS_EQUAL(gui_buffers, buffer);
    relay_json_free (json);

    /* Buffer name is not a string: ignored (core buffer). */
    json = relay_json_parse ("{\"buffer_name\": 123}");
    CHECK(json);
    buffer = NULL;
    LONGS_EQUAL(1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                          json, &buffer));
    POINTERS_EQUAL(gui_buffers, buffer);
    relay_json_free (json);

    /* Buffer name not found. */
    json = relay_json_parse ("{\"buffer_name\": \"invalid\"}");
    CHECK(json);
    free_data_sent ();
    LONGS_EQUAL(0, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                          json, &buffer));
    POINTERS_EQUAL(NULL, buffer);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 40\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"invalid\\\" not found\"}",
                 data_sent[0]);
    relay_json_free (json);

    /* Buffer id. */
    snprintf (str_json, sizeof (str_json),
              "{\"buffer_id\": %lld}", gui_buffers->id);
    json = relay_json_parse (str_json);
    CHECK(json);
    buffer = NULL;
    LONGS_EQUAL(1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                          json, &buffer));
    POINTERS_EQUAL(gui_buffers, buffer);
    relay_json_free (json);

    /* Buffer id is not a number. */
    json = relay_json_parse ("{\"buffer_id\": \"abc\"}");
    CHECK(json);
    LONGS_EQUAL(-1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                           json, &buffer));
    POINTERS_EQUAL(NULL, buffer);
    relay_json_free (json);

    /* Buffer id not found. */
    json = relay_json_parse ("{\"buffer_id\": 123}");
    CHECK(json);
    free_data_sent ();
    LONGS_EQUAL(0, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                          json, &buffer));
    POINTERS_EQUAL(NULL, buffer);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 36\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"123\\\" not found\"}",
                 data_sent[0]);
    relay_json_free (json);

    /* Buffer name has priority over buffer id. */
    json = relay_json_parse ("{\"buffer_name\": \"core.weechat\", "
                             "\"buffer_id\": 123}");
    CHECK(json);
    buffer = NULL;
    LONGS_EQUAL(1, relay_api_protocol_get_request_buffer (ptr_relay_client,
                                                          json, &buffer));
    POINTERS_EQUAL(gui_buffers, buffer);
    relay_json_free (json);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_preflight
 */

TEST(RelayApiProtocolWithClient, CbPreflight)
{
    test_client_recv_http ("OPTIONS /api/buffers", NULL,
                           "{\"password_hash_algo\": [\"invalid\"]}");
    STRCMP_EQUAL(
        "HTTP/1.1 204 No Content\r\n"
        "Access-Control-Allow-Methods: GET, POST, PUT, DELETE\r\n"
        "Access-Control-Allow-Headers: origin, content-type, accept, authorization, x-weechat-totp\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Content-Type: application/json; charset=utf-8\r\n"
        "Content-Length: 0\r\n"
        "\r\n",
        data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_handshake
 */

TEST(RelayApiProtocolWithClient, CbHandshake)
{
    /* No body */
    test_client_recv_http ("POST /api/handshake", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 200 OK\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 74\r\n"
                 "\r\n"
                 "{\"password_hash_algo\":null,"
                 "\"password_hash_iterations\":100000,"
                 "\"totp\":false}",
                 data_sent[0]);

    /* Empty body */
    test_client_recv_http ("POST /api/handshake", NULL, "{}");
    STRCMP_EQUAL("HTTP/1.1 200 OK\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 74\r\n"
                 "\r\n"
                 "{\"password_hash_algo\":null,"
                 "\"password_hash_iterations\":100000,"
                 "\"totp\":false}",
                 data_sent[0]);

    /* Unknown password hash algorithm */
    test_client_recv_http ("POST /api/handshake", NULL,
                           "{\"password_hash_algo\": [\"invalid\"]}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 48\r\n"
                 "\r\n"
                 "{\"error\":\"Hash algorithm \\\"invalid\\\" not found\"}",
                 data_sent[0]);

    /* Invalid password hash algorithm */
    test_client_recv_http ("POST /api/handshake", NULL,
                           "{\"password_hash_algo\": [{}]}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 34\r\n"
                 "\r\n"
                 "{\"error\":\"Invalid hash algorithm\"}",
                 data_sent[0]);

    /* Two supported hash algorithms */
    test_client_recv_http (
        "POST /api/handshake",
        NULL,
        "{\"password_hash_algo\": [\"sha256\", \"pbkdf2+sha512\"]}");
    STRCMP_EQUAL("HTTP/1.1 200 OK\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 85\r\n"
                 "\r\n"
                 "{\"password_hash_algo\":\"pbkdf2+sha512\","
                 "\"password_hash_iterations\":100000,"
                 "\"totp\":false}",
                 data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_version
 */

TEST(RelayApiProtocolWithClient, CbVersion)
{
    struct t_relay_json *json, *json_obj;

    test_client_recv_http ("GET /api/version", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    WEE_CHECK_OBJ_STR(version_get_version (), json, "weechat_version");
    WEE_CHECK_OBJ_STR(version_get_git (), json, "weechat_version_git");
    WEE_CHECK_OBJ_NUM(util_version_number (version_get_version ()),
                      json, "weechat_version_number");
    WEE_CHECK_OBJ_STR(RELAY_API_VERSION_STR, json, "relay_api_version");
    WEE_CHECK_OBJ_NUM(RELAY_API_VERSION_NUMBER, json, "relay_api_version_number");
}

/*
 * Test functions:
 *   relay_api_protocol_info_language
 *   relay_api_protocol_info_locale
 *   relay_api_protocol_cb_info
 */

TEST(RelayApiProtocolWithClient, CbInfo)
{
    struct t_relay_json *json, *json_obj, *json_info;
    const char *locale;

    /* List of infos */
    test_client_recv_http ("GET /api/info", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    CHECK(relay_json_is_array (json));
    LONGS_EQUAL(2, relay_json_array_size (json));
    json_info = relay_json_array_get (json, 0);
    CHECK(json_info);
    WEE_CHECK_OBJ_STR("language", json_info, "name");
    WEE_CHECK_OBJ_STR("Language of WeeChat translated messages",
                      json_info, "description");
    POINTERS_EQUAL(NULL, relay_json_object_get (json_info, "value"));
    json_info = relay_json_array_get (json, 1);
    CHECK(json_info);
    WEE_CHECK_OBJ_STR("locale", json_info, "name");
    WEE_CHECK_OBJ_STR("WeeChat locale used for translated messages",
                      json_info, "description");
    POINTERS_EQUAL(NULL, relay_json_object_get (json_info, "value"));

    /* Info "language" (tests run with English locale) */
    test_client_recv_http ("GET /api/info/language", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_STR("language", json, "name");
    WEE_CHECK_OBJ_STR("en", json, "value");

    /* Info "locale" */
    test_client_recv_http ("GET /api/info/locale", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_STR("locale", json, "name");
    locale = setlocale (LC_MESSAGES, NULL);
    if (locale)
    {
        WEE_CHECK_OBJ_STR(locale, json, "value");
    }
    else
    {
        json_obj = relay_json_object_get (json, "value");
        CHECK(json_obj);
        CHECK(relay_json_is_null (json_obj));
    }

    /* Error: unknown info */
    test_client_recv_http ("GET /api/info/xxx", NULL, NULL);
    WEE_CHECK_HTTP_CODE(404, "Not Found");
    WEE_CHECK_OBJ_STR("Info \"xxx\" not found", json_body_sent[0], "error");

    /* Error: info name is case-sensitive */
    test_client_recv_http ("GET /api/info/LOCALE", NULL, NULL);
    WEE_CHECK_HTTP_CODE(404, "Not Found");

    /* Error: too many path parameters */
    test_client_recv_http ("GET /api/info/locale/xxx", NULL, NULL);
    WEE_CHECK_HTTP_CODE(400, "Bad Request");

    /* Error: method not allowed */
    test_client_recv_http ("POST /api/info/locale", NULL, NULL);
    WEE_CHECK_HTTP_CODE(405, "Method Not Allowed");
}

/*
 * Test functions:
 *   relay_api_protocol_cb_info (websocket)
 */

TEST(RelayApiProtocolWithClient, CbInfoWebsocket)
{
    struct t_relay_json *json, *json_obj, *json_body;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    /* List of infos */
    test_client_recv_text ("{\"request\": \"GET /api/info\"}");
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_NUM(200, json, "code");
    WEE_CHECK_OBJ_STR("infos", json, "body_type");
    json_body = relay_json_object_get (json, "body");
    CHECK(json_body);
    CHECK(relay_json_is_array (json_body));
    LONGS_EQUAL(2, relay_json_array_size (json_body));
    relay_json_free (json);

    /* Info "language" */
    test_client_recv_text ("{\"request\": \"GET /api/info/language\"}");
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_NUM(200, json, "code");
    WEE_CHECK_OBJ_STR("info", json, "body_type");
    json_body = relay_json_object_get (json, "body");
    CHECK(json_body);
    WEE_CHECK_OBJ_STR("language", json_body, "name");
    WEE_CHECK_OBJ_STR("en", json_body, "value");
    relay_json_free (json);

    /* Info "locale" */
    test_client_recv_text ("{\"request\": \"GET /api/info/locale\"}");
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_NUM(200, json, "code");
    WEE_CHECK_OBJ_STR("info", json, "body_type");
    json_body = relay_json_object_get (json, "body");
    CHECK(json_body);
    WEE_CHECK_OBJ_STR("locale", json_body, "name");
    CHECK(relay_json_object_get (json_body, "value"));
    relay_json_free (json);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_buffers
 */

TEST(RelayApiProtocolWithClient, CbBuffers)
{
    struct t_relay_json *json, *json_obj, *json_var, *json_groups;
    struct t_gui_filter *ptr_filter;
    char str_http[256];

    /* Error: invalid buffer name */
    test_client_recv_http ("GET /api/buffers/invalid", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 40\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"invalid\\\" not found\"}",
                 data_sent[0]);

    /* Error: invalid buffer id */
    test_client_recv_http ("GET /api/buffers/123", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 36\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"123\\\" not found\"}",
                 data_sent[0]);

    /* Error: invalid sub-resource */
    test_client_recv_http ("GET /api/buffers/core.weechat/invalid", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 58\r\n"
                 "\r\n"
                 "{\"error\":\"Sub-resource of buffers not found: \\\"invalid\\\"\"}",
                 data_sent[0]);

    /* Error: empty value for "rgb_colors" */
    test_client_recv_http ("GET /api/buffers?colors=weechat&rgb_colors=",
                           NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 44\r\n"
                 "\r\n"
                 "{\"error\":\"Invalid parameter \\\"rgb_colors\\\"\"}",
                 data_sent[0]);

    /* Error: too many parameters in path */
    test_client_recv_http ("GET /api/buffers/core.weechat/too/many/parameters",
                           NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 58\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request: too many path parameters (max: 3)\"}",
                 data_sent[0]);

    /* Get all buffers. */
    test_client_recv_http ("GET /api/buffers", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    json = relay_json_array_get (json_body_sent[0], 0);
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_NUM(gui_buffers->id, json, "id");
    WEE_CHECK_OBJ_STR("core.weechat", json, "name");
    WEE_CHECK_OBJ_STR("weechat", json, "short_name");
    WEE_CHECK_OBJ_NUM(1, json, "number");
    WEE_CHECK_OBJ_STR("formatted", json, "type");
    WEE_CHECK_OBJ_STRN("WeeChat", 7, json, "title");
    WEE_CHECK_OBJ_STR("", json, "modes");
    WEE_CHECK_OBJ_STR("", json, "input_prompt");
    WEE_CHECK_OBJ_STR("", json, "input");
    WEE_CHECK_OBJ_NUM(0, json, "input_position");
    WEE_CHECK_OBJ_BOOL(0, json, "input_multiline");
    json_var = relay_json_object_get (json, "local_variables");
    CHECK(json_var);
    CHECK(relay_json_is_object (json_var));
    WEE_CHECK_OBJ_STR("core", json_var, "plugin");
    WEE_CHECK_OBJ_STR("weechat", json_var, "name");

    /* Get one buffer by name. */
    gui_buffer_set (gui_buffers, "input_prompt", "test_prompt");
    gui_buffer_set (gui_buffers, "input", "test");
    gui_buffer_set (gui_buffers, "input_pos", "4");
    gui_buffer_set (gui_buffers, "input_multiline", "1");
    test_client_recv_http ("GET /api/buffers/core.weechat", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_object (json_body_sent[0]));
    json = json_body_sent[0];
    WEE_CHECK_OBJ_NUM(gui_buffers->id, json, "id");
    WEE_CHECK_OBJ_STR("core.weechat", json, "name");
    WEE_CHECK_OBJ_STR("weechat", json, "short_name");
    WEE_CHECK_OBJ_NUM(1, json, "number");
    WEE_CHECK_OBJ_STR("formatted", json, "type");
    WEE_CHECK_OBJ_STRN("WeeChat", 7, json, "title");
    WEE_CHECK_OBJ_STR("", json, "modes");
    WEE_CHECK_OBJ_STR("test_prompt", json, "input_prompt");
    WEE_CHECK_OBJ_STR("test", json, "input");
    WEE_CHECK_OBJ_NUM(4, json, "input_position");
    WEE_CHECK_OBJ_BOOL(1, json, "input_multiline");
    json_var = relay_json_object_get (json, "local_variables");
    CHECK(json_var);
    CHECK(relay_json_is_object (json_var));
    WEE_CHECK_OBJ_STR("core", json_var, "plugin");
    WEE_CHECK_OBJ_STR("weechat", json_var, "name");
    gui_buffer_set (gui_buffers, "input_prompt", "");
    gui_buffer_set (gui_buffers, "input", "");
    gui_buffer_set (gui_buffers, "input_multiline", "0");

    /* Get one buffer by id. */
    snprintf (str_http, sizeof (str_http),
              "GET /api/buffers/%lld", gui_buffers->id);
    test_client_recv_http (str_http, NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_object (json_body_sent[0]));
    json = json_body_sent[0];
    WEE_CHECK_OBJ_NUM(gui_buffers->id, json, "id");
    WEE_CHECK_OBJ_STR("core.weechat", json, "name");
    WEE_CHECK_OBJ_STR("weechat", json, "short_name");
    WEE_CHECK_OBJ_NUM(1, json, "number");
    WEE_CHECK_OBJ_STR("formatted", json, "type");
    WEE_CHECK_OBJ_STRN("WeeChat", 7, json, "title");
    WEE_CHECK_OBJ_STR("", json, "modes");
    WEE_CHECK_OBJ_STR("", json, "input_prompt");
    WEE_CHECK_OBJ_STR("", json, "input");
    WEE_CHECK_OBJ_NUM(0, json, "input_position");
    WEE_CHECK_OBJ_BOOL(0, json, "input_multiline");
    json_var = relay_json_object_get (json, "local_variables");
    CHECK(json_var);
    CHECK(relay_json_is_object (json_var));
    WEE_CHECK_OBJ_STR("core", json_var, "plugin");
    WEE_CHECK_OBJ_STR("weechat", json_var, "name");

    /* Get the 2 last lines of core buffer. */
    gui_chat_printf (NULL, "test line 1");
    gui_chat_printf (NULL, "test line 2");
    test_client_recv_http ("GET /api/buffers/core.weechat/lines?lines=-2", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    json = relay_json_array_get (json_body_sent[0], 0);
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_NUM(gui_buffers->own_lines->last_line->prev_line->data->id, json, "id");
    WEE_CHECK_OBJ_NUM(-1, json, "y");
    CHECK(relay_json_is_string (relay_json_object_get (json, "date")));
    CHECK(!relay_json_object_get (json, "date_printed"));
    WEE_CHECK_OBJ_BOOL(0, json, "highlight");
    WEE_CHECK_OBJ_STR("", json, "prefix");
    WEE_CHECK_OBJ_STR("test line 1", json, "message");
    json = relay_json_array_get (json_body_sent[0], 1);
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_NUM(gui_buffers->own_lines->last_line->data->id, json, "id");
    WEE_CHECK_OBJ_NUM(-1, json, "y");
    CHECK(relay_json_is_string (relay_json_object_get (json, "date")));
    CHECK(!relay_json_object_get (json, "date_printed"));
    WEE_CHECK_OBJ_BOOL(0, json, "highlight");
    WEE_CHECK_OBJ_STR("", json, "prefix");
    WEE_CHECK_OBJ_STR("test line 2", json, "message");

    /* Error: invalid value for parameter "filtered". */
    test_client_recv_http ("GET /api/buffers/core.weechat/lines?filtered=xxx",
                           NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 42\r\n"
                 "\r\n"
                 "{\"error\":\"Invalid parameter \\\"filtered\\\"\"}",
                 data_sent[0]);

    /* Get the last line not filtered (line 1 filtered). */
    gui_chat_printf (NULL, "test line 1");
    gui_chat_printf_date_tags (NULL, 0, "tag_test_filtered", "test line 2");
    ptr_filter = gui_filter_new (1, "test_filtered", "core.weechat",
                                 "tag_test_filtered", "*");
    CHECK(ptr_filter);
    gui_filter_buffer (gui_buffers, NULL);
    test_client_recv_http (
        "GET /api/buffers/core.weechat/lines?lines=-1&filtered=exclude",
        NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    LONGS_EQUAL(1, relay_json_array_size (json_body_sent[0]));
    json = relay_json_array_get (json_body_sent[0], 0);
    WEE_CHECK_OBJ_STR("test line 1", json, "message");
    WEE_CHECK_OBJ_BOOL(1, json, "displayed");
    test_client_recv_http (
        "GET /api/buffers/core.weechat/lines?lines=-1&filtered=between",
        NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    LONGS_EQUAL(2, relay_json_array_size (json_body_sent[0]));
    json = relay_json_array_get (json_body_sent[0], 1);
    WEE_CHECK_OBJ_STR("test line 2", json, "message");
    WEE_CHECK_OBJ_BOOL(0, json, "displayed");
    test_client_recv_http (
        "GET /api/buffers/core.weechat?lines=-1&filtered=exclude",
        NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    json = relay_json_object_get (json_body_sent[0], "lines");
    CHECK(json);
    LONGS_EQUAL(1, relay_json_array_size (json));
    json = relay_json_array_get (json, 0);
    WEE_CHECK_OBJ_STR("test line 1", json, "message");

    /* Get a filtered line by id: always returned. */
    snprintf (str_http, sizeof (str_http),
              "GET /api/buffers/core.weechat/lines/%lld?filtered=exclude",
              gui_buffers->own_lines->last_line->data->id);
    test_client_recv_http (str_http, NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    WEE_CHECK_OBJ_STR("test line 2", json_body_sent[0], "message");
    WEE_CHECK_OBJ_BOOL(0, json_body_sent[0], "displayed");
    gui_filter_free (ptr_filter);
    gui_filter_buffer (gui_buffers, NULL);

    /* Get nicks. */
    test_client_recv_http ("GET /api/buffers/core.weechat/nicks", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_object (json_body_sent[0]));
    json = json_body_sent[0];
    WEE_CHECK_OBJ_STR("root", json, "name");
    WEE_CHECK_OBJ_STR("", json, "color");
    json_groups = relay_json_object_get (json, "groups");
    CHECK(json_groups);
    CHECK(relay_json_is_array (json_groups));
    LONGS_EQUAL(0, relay_json_array_size (json_groups));
}

/*
 * Test functions:
 *   relay_api_protocol_cb_hotlist
 */

TEST(RelayApiProtocolWithClient, CbHotlist)
{
    struct t_relay_json *json, *json_obj, *json_count;

    /* Get hotlist (empty). */
    test_client_recv_http ("GET /api/hotlist", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    LONGS_EQUAL(0, relay_json_array_size (json_body_sent[0]));

    gui_hotlist_add (gui_buffers, GUI_HOTLIST_LOW, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_MESSAGE, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_MESSAGE, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_PRIVATE, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_PRIVATE, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_PRIVATE, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_HIGHLIGHT, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_HIGHLIGHT, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_HIGHLIGHT, NULL, 0);
    gui_hotlist_add (gui_buffers, GUI_HOTLIST_HIGHLIGHT, NULL, 0);

    /* Get hotlist (one buffer). */
    test_client_recv_http ("GET /api/hotlist", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    LONGS_EQUAL(1, relay_json_array_size (json_body_sent[0]));
    json = relay_json_array_get (json_body_sent[0], 0);
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_NUM(int(GUI_HOTLIST_HIGHLIGHT), json, "priority");
    CHECK(relay_json_is_string (relay_json_object_get (json, "date")));
    WEE_CHECK_OBJ_NUM(gui_buffers->id, json, "buffer_id");
    json_count = relay_json_object_get (json, "count");
    CHECK(json_count);
    CHECK(relay_json_is_array (json_count));
    json_obj = relay_json_array_get (json_count, 0);
    CHECK(json_obj);
    CHECK(relay_json_is_number (json_obj));
    CHECK(1 == test_relay_api_protocol_json_number (json_obj));
    json_obj = relay_json_array_get (json_count, 1);
    CHECK(json_obj);
    CHECK(relay_json_is_number (json_obj));
    CHECK(2 == test_relay_api_protocol_json_number (json_obj));
    json_obj = relay_json_array_get (json_count, 2);
    CHECK(json_obj);
    CHECK(relay_json_is_number (json_obj));
    CHECK(3 == test_relay_api_protocol_json_number (json_obj));
    json_obj = relay_json_array_get (json_count, 3);
    CHECK(json_obj);
    CHECK(relay_json_is_number (json_obj));
    CHECK(4 == test_relay_api_protocol_json_number (json_obj));

    gui_hotlist_remove_buffer (gui_buffers, 1);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_scripts
 */

#if defined(HAVE_PYTHON) && defined(HAVE_SCRIPT)
TEST(RelayApiProtocolWithClient, CbScripts)
{
    struct t_relay_json *json, *json_obj;
    char path_testapigen[PATH_MAX];
    char str_command[(PATH_MAX * 2) + 128];
    const char *ptr_test_scripts_dir;

    /* Get scripts (no scripts loaded). */
    test_client_recv_http ("GET /api/scripts", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    LONGS_EQUAL(0, relay_json_array_size (json_body_sent[0]));

    /* Load a python script for this test. */
    ptr_test_scripts_dir = getenv ("WEECHAT_TESTS_SCRIPTS_DIR");
    if (!ptr_test_scripts_dir)
        ptr_test_scripts_dir = "./scripts/python";
    snprintf (path_testapigen, sizeof (path_testapigen),
              "%s%s%s",
              ptr_test_scripts_dir,
              DIR_SEPARATOR,
              "testapigen.py");
    snprintf (str_command, sizeof (str_command),
              "/script load %s", path_testapigen);
    run_cmd (str_command);

    /* Get scripts (one loaded). */
    test_client_recv_http ("GET /api/scripts", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    LONGS_EQUAL(1, relay_json_array_size (json_body_sent[0]));
    json = relay_json_array_get (json_body_sent[0], 0);
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_STR("testapigen.py", json, "name");
    WEE_CHECK_OBJ_STR("0.1", json, "version");
    WEE_CHECK_OBJ_STR("Generate scripting API test scripts", json, "description");
    WEE_CHECK_OBJ_STR("Sébastien Helleu <flashcode@flashtux.org>", json, "author");
    WEE_CHECK_OBJ_STR("GPL3", json, "license");

    /* Unload script. */
    snprintf (str_command, sizeof (str_command),
              "/script unload -q testapigen.py");
    run_cmd (str_command);

    /* Get scripts (no scripts loaded). */
    test_client_recv_http ("GET /api/scripts", NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    CHECK(json_body_sent[0]);
    CHECK(relay_json_is_array (json_body_sent[0]));
    LONGS_EQUAL(0, relay_json_array_size (json_body_sent[0]));
}
#endif /* defined(HAVE_PYTHON) && defined(HAVE_SCRIPT) */

/*
 * Test functions:
 *   relay_api_protocol_cb_completion
 */

TEST(RelayApiProtocolWithClient, CbCompletion)
{
    struct t_relay_json *json, *json_obj, *json_array;

    /* Error: no body */
    test_client_recv_http ("POST /api/completion", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* Error: invalid buffer name */
    test_client_recv_http ("POST /api/completion",
                           NULL,
                           "{\"buffer_name\": \"invalid\", "
                           "\"command\": \"test\"}");
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 40\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"invalid\\\" not found\"}",
                 data_sent[0]);

    /* Error: buffer id is a not an integer */
    test_client_recv_http ("POST /api/completion",
                           NULL,
                           "{\"buffer_id\": 1.5, "
                           "\"command\": \"test\"}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* Error: buffer id is a integer with exponent */
    test_client_recv_http ("POST /api/completion",
                           NULL,
                           "{\"buffer_id\": 1.70993282323864e+15, "
                           "\"command\": \"test\"}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* Error: buffer id is a string */
    test_client_recv_http ("POST /api/completion",
                           NULL,
                           "{\"buffer_id\": \"123\", "
                           "\"command\": \"test\"}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* On core buffer, with buffer name */

    /* Completion core.weechat -1 /help fi */
    test_client_recv_http ("POST /api/completion",
                           NULL,
                           "{\"buffer_name\": \"core.weechat\", "
                           "\"command\": \"/help fi\"}");
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_STR("command_arg", json, "context");
    WEE_CHECK_OBJ_STR("fi", json, "base_word");
    WEE_CHECK_OBJ_NUM(6, json, "position_replace");
    WEE_CHECK_OBJ_BOOL(0, json, "add_space");
    json_array = relay_json_object_get (json, "list");
    CHECK(json_array);
    CHECK(relay_json_is_array (json_array));
    CHECK(relay_json_array_size (json_array) == 4);
    STRCMP_EQUAL("fifo", relay_json_get_string (relay_json_array_get (json_array, 0)));
    STRCMP_EQUAL("fifo.file.enabled", relay_json_get_string (relay_json_array_get (json_array, 1)));
    STRCMP_EQUAL("fifo.file.path", relay_json_get_string (relay_json_array_get (json_array, 2)));
    STRCMP_EQUAL("filter", relay_json_get_string (relay_json_array_get (json_array, 3)));

    /* Completion core.weechat 5 /quernick */
    test_client_recv_http ("POST /api/completion",
                           NULL,
                           "{\"buffer_name\": \"core.weechat\", "
                           "\"command\": \"/quernick\", "
                           "\"position\": 5}");
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    CHECK(relay_json_is_object (json));
    WEE_CHECK_OBJ_STR("command", json, "context");
    WEE_CHECK_OBJ_STR("quer", json, "base_word");
    WEE_CHECK_OBJ_NUM(1, json, "position_replace");
    WEE_CHECK_OBJ_BOOL(1, json, "add_space");
    json_array = relay_json_object_get (json, "list");
    CHECK(json_array);
    CHECK(relay_json_is_array (json_array));
    CHECK(relay_json_array_size (json_array) == 1);
    STRCMP_EQUAL("query", relay_json_get_string (relay_json_array_get (json_array, 0)));
}

/*
 * Test functions:
 *   relay_api_protocol_cb_options
 */

TEST(RelayApiProtocolWithClient, CbOptions)
{
    struct t_relay_json *json, *json_obj;

    /* Error: missing option name */
    test_client_recv_http ("GET /api/options", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 60\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request: not enough path parameters (min: 1)\"}",
                 data_sent[0]);

    /* Error: unknown option */
    test_client_recv_http ("GET /api/options/xxx.yyy.zzz", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 44\r\n"
                 "\r\n"
                 "{\"error\":\"Option \\\"xxx.yyy.zzz\\\" not found\"}",
                 data_sent[0]);

    /* Error: method not allowed */
    test_client_recv_http ("POST /api/options/weechat.look.scroll_amount",
                           NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 405 Method Not Allowed\r\n"
                 "Allow: GET, POST, PUT, DELETE\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Method Not Allowed\"}",
                 data_sent[0]);

    /* Integer option */
    test_client_recv_http ("GET /api/options/weechat.look.scroll_amount",
                           NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_STR("weechat.look.scroll_amount", json, "name");
    WEE_CHECK_OBJ_STR("integer", json, "type");
    WEE_CHECK_OBJ_NUM(3, json, "value");
    WEE_CHECK_OBJ_NUM(3, json, "default_value");
    WEE_CHECK_OBJ_NUM(1, json, "min");
    WEE_CHECK_OBJ_NUM(INT_MAX, json, "max");

    /* Enum option, name URL-encoded */
    test_client_recv_http ("GET /api/options/weechat%2Elook%2Ebuffer_notify_default",
                           NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_STR("weechat.look.buffer_notify_default", json, "name");
    WEE_CHECK_OBJ_STR("enum", json, "type");
    WEE_CHECK_OBJ_STR("all", json, "value");
    json_obj = relay_json_object_get (json, "string_values");
    CHECK(json_obj);
    LONGS_EQUAL(4, relay_json_array_size (json_obj));

    /* Color option with a RGB value (parameter "rgb_colors") */
    run_cmd_quiet ("/mute /set weechat.color.chat_nick_self #ff8800");
    test_client_recv_http ("GET /api/options/weechat.color.chat_nick_self",
                           NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_STR("208", json, "value");
    test_client_recv_http ("GET /api/options/weechat.color.chat_nick_self"
                           "?rgb_colors=true",
                           NULL, NULL);
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    CHECK(json);
    WEE_CHECK_OBJ_STR("#ff8800", json, "value");
    test_client_recv_http ("GET /api/options/weechat.color.chat_nick_self"
                           "?rgb_colors=",
                           NULL, NULL);
    WEE_CHECK_HTTP_CODE(400, "Bad Request");
    run_cmd_quiet ("/mute /unset weechat.color.chat_nick_self");
}

/*
 * Test functions:
 *   relay_api_protocol_cb_options (websocket)
 */

TEST(RelayApiProtocolWithClient, CbOptionsWebsocket)
{
    struct t_relay_json *json, *json_obj, *json_body;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));
    test_client_recv_text ("{\"request\": "
                           "\"GET /api/options/weechat.look.day_change\"}");
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_NUM(200, json, "code");
    WEE_CHECK_OBJ_STR("option", json, "body_type");
    json_body = relay_json_object_get (json, "body");
    CHECK(json_body);
    WEE_CHECK_OBJ_STR("weechat.look.day_change", json_body, "name");
    WEE_CHECK_OBJ_STR("boolean", json_body, "type");
    WEE_CHECK_OBJ_BOOL(1, json_body, "value");
    WEE_CHECK_OBJ_BOOL(1, json_body, "default_value");
    relay_json_free (json);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_input
 */

TEST(RelayApiProtocolWithClient, CbInput)
{
    char str_body[1024];
    int old_delay;

    /* Error: no body */
    test_client_recv_http ("POST /api/input", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* Error: invalid buffer name */
    test_client_recv_http ("POST /api/input",
                           NULL,
                           "{\"buffer_name\": \"invalid\", "
                           "\"command\": \"/print test\"}");
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 40\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"invalid\\\" not found\"}",
                 data_sent[0]);

    /* Error: buffer id is a not an integer */
    test_client_recv_http ("POST /api/input",
                           NULL,
                           "{\"buffer_id\": 1.5, "
                           "\"command\": \"/print test\"}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* Error: buffer id is a integer with exponent */
    test_client_recv_http ("POST /api/input",
                           NULL,
                           "{\"buffer_id\": 1.70993282323864e+15, "
                           "\"command\": \"/print test\"}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* Error: buffer id is a string */
    test_client_recv_http ("POST /api/input",
                           NULL,
                           "{\"buffer_id\": \"123\", "
                           "\"command\": \"/print test\"}");
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* On core buffer, without buffer name */
    record_start ();
    old_delay = relay_api_protocol_command_delay;
    relay_api_protocol_command_delay = 0;
    test_client_recv_http ("POST /api/input",
                           NULL,
                           "{\"command\": \"/print test from relay 1\"}");
    relay_api_protocol_command_delay = old_delay;
    record_stop ();
    WEE_CHECK_HTTP_CODE(204, "No Content");
    CHECK(record_search ("core.weechat", "", "test from relay 1", NULL));

    /* On core buffer, with buffer name */
    record_start ();
    old_delay = relay_api_protocol_command_delay;
    relay_api_protocol_command_delay = 0;
    test_client_recv_http ("POST /api/input",
                           NULL,
                           "{\"buffer_name\": \"core.weechat\", "
                           "\"command\": \"/print test from relay 2\"}");
    relay_api_protocol_command_delay = old_delay;
    record_stop ();
    WEE_CHECK_HTTP_CODE(204, "No Content");
    CHECK(record_search ("core.weechat", "", "test from relay 2", NULL));

    /* On core buffer, with buffer id */
    record_start ();
    old_delay = relay_api_protocol_command_delay;
    relay_api_protocol_command_delay = 0;
    snprintf (str_body, sizeof (str_body),
              "{\"buffer_id\": %lld, "
              "\"command\": \"/print test from relay 3\"}",
              gui_buffers->id);
    test_client_recv_http ("POST /api/input", NULL, str_body);
    relay_api_protocol_command_delay = old_delay;
    record_stop ();
    WEE_CHECK_HTTP_CODE(204, "No Content");
    CHECK(record_search ("core.weechat", "", "test from relay 3", NULL));
}

/*
 * Test functions:
 *   relay_api_protocol_cb_typing
 */

TEST(RelayApiProtocolWithClient, CbTyping)
{
    struct t_hook *hook;
    char body[256];

    test_relay_api_protocol_typing_signal[0] = '\0';
    test_relay_api_protocol_typing_signal_data = NULL;
    hook = hook_signal (NULL, "typing_self_*",
                        &test_relay_api_protocol_typing_signal_cb,
                        NULL, NULL);

    /* Error: no body. */
    test_client_recv_http ("POST /api/typing", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 400 Bad Request\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 23\r\n"
                 "\r\n"
                 "{\"error\":\"Bad request\"}",
                 data_sent[0]);

    /* Error: body is not an object. */
    test_client_recv_http ("POST /api/typing", NULL, "[]");
    WEE_CHECK_HTTP_CODE(400, "Bad Request");

    /* Error: buffer not found (by name). */
    test_client_recv_http ("POST /api/typing", NULL,
                           "{\"buffer_name\": \"invalid\", "
                           "\"state\": \"active\"}");
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 40\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"invalid\\\" not found\"}",
                 data_sent[0]);

    /* Error: buffer id is not a number. */
    test_client_recv_http ("POST /api/typing", NULL,
                           "{\"buffer_id\": \"abc\", \"state\": \"active\"}");
    WEE_CHECK_HTTP_CODE(400, "Bad Request");

    /* Error: buffer not found (by id). */
    test_client_recv_http ("POST /api/typing", NULL,
                           "{\"buffer_id\": 123, \"state\": \"active\"}");
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 36\r\n"
                 "\r\n"
                 "{\"error\":\"Buffer \\\"123\\\" not found\"}",
                 data_sent[0]);

    /* Error: missing state. */
    test_client_recv_http ("POST /api/typing", NULL,
                           "{\"buffer_name\": \"core.weechat\"}");
    WEE_CHECK_HTTP_CODE(400, "Bad Request");

    /* Error: state is not a string. */
    test_client_recv_http ("POST /api/typing", NULL, "{\"state\": 1}");
    WEE_CHECK_HTTP_CODE(400, "Bad Request");

    /* Error: invalid state. */
    test_client_recv_http ("POST /api/typing", NULL,
                           "{\"state\": \"unknown\"}");
    WEE_CHECK_HTTP_CODE(400, "Bad Request");

    /* No signal sent on errors. */
    STRCMP_EQUAL("", test_relay_api_protocol_typing_signal);
    POINTERS_EQUAL(NULL, test_relay_api_protocol_typing_signal_data);

    /* State "active" on buffer (by name). */
    test_client_recv_http ("POST /api/typing", NULL,
                           "{\"buffer_name\": \"core.weechat\", "
                           "\"state\": \"active\"}");
    WEE_CHECK_HTTP_CODE(204, "No Content");
    STRCMP_EQUAL("typing_self_typing", test_relay_api_protocol_typing_signal);
    POINTERS_EQUAL(gui_buffers, test_relay_api_protocol_typing_signal_data);

    /* State "paused" on buffer (by id). */
    test_relay_api_protocol_typing_signal_data = NULL;
    snprintf (body, sizeof (body),
              "{\"buffer_id\": %lld, \"state\": \"paused\"}",
              gui_buffers->id);
    test_client_recv_http ("POST /api/typing", NULL, body);
    WEE_CHECK_HTTP_CODE(204, "No Content");
    STRCMP_EQUAL("typing_self_paused", test_relay_api_protocol_typing_signal);
    POINTERS_EQUAL(gui_buffers, test_relay_api_protocol_typing_signal_data);

    /* State "done" on default buffer. */
    test_relay_api_protocol_typing_signal_data = NULL;
    test_client_recv_http ("POST /api/typing", NULL, "{\"state\": \"done\"}");
    WEE_CHECK_HTTP_CODE(204, "No Content");
    STRCMP_EQUAL("typing_self_cleared", test_relay_api_protocol_typing_signal);
    POINTERS_EQUAL(gui_buffers, test_relay_api_protocol_typing_signal_data);

    /* State "sent" on default buffer. */
    test_relay_api_protocol_typing_signal_data = NULL;
    test_client_recv_http ("POST /api/typing", NULL, "{\"state\": \"sent\"}");
    WEE_CHECK_HTTP_CODE(204, "No Content");
    STRCMP_EQUAL("typing_self_sent", test_relay_api_protocol_typing_signal);
    POINTERS_EQUAL(gui_buffers, test_relay_api_protocol_typing_signal_data);

    unhook (hook);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_ping
 */

TEST(RelayApiProtocolWithClient, CbPing)
{
    struct t_relay_json *json, *json_obj;

    /* Ping without body */
    test_client_recv_http ("POST /api/ping", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 204 No Content\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 0\r\n"
                 "\r\n",
                 data_sent[0]);

    /* Ping with a body */
    test_client_recv_http ("POST /api/ping", NULL, "{\"data\": \"abcdef\"}");
    WEE_CHECK_HTTP_CODE(200, "OK");
    json = json_body_sent[0];
    WEE_CHECK_OBJ_STR("abcdef", json, "data");
}

/*
 * Test functions:
 *   relay_api_protocol_cb_sync
 */

TEST(RelayApiProtocolWithClient, CbSync)
{
    test_client_recv_http ("POST /api/sync", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 403 Forbidden\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 71\r\n"
                 "\r\n"
                 "{\"error\":\"Sync resource is available only with "
                 "a websocket connection\"}",
                 data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_cb_sync (websocket)
 */

TEST(RelayApiProtocolWithClient, CbSyncWebsocket)
{
    char **request, str_option[64];
    struct t_relay_json *json, *json_obj;
    int i;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n"
                 "Upgrade: websocket\r\n"
                 "Connection: Upgrade\r\n"
                 "Sec-WebSocket-Accept: Z5uTZwvwYNDm9w4HFGk26ijp/p0=\r\n"
                 "\r\n",
                 data_sent[0]);

    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");

    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_enabled));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_nicks));
    LONGS_EQUAL(RELAY_API_COLORS_ANSI, RELAY_API_DATA(ptr_relay_client, sync_colors));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": false}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"sync\":false}", "null");

    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_enabled));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_nicks));
    LONGS_EQUAL(RELAY_API_COLORS_ANSI, RELAY_API_DATA(ptr_relay_client, sync_colors));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": true, \"nicks\": false}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"sync\":true,\"nicks\":false}", "null");

    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_enabled));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_nicks));
    LONGS_EQUAL(RELAY_API_COLORS_ANSI, RELAY_API_DATA(ptr_relay_client, sync_colors));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": true, \"nicks\": true, \"colors\": \"weechat\"}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"sync\":true,\"nicks\":true,\"colors\":\"weechat\"}", "null");

    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_enabled));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_nicks));
    LONGS_EQUAL(RELAY_API_COLORS_WEECHAT, RELAY_API_DATA(ptr_relay_client, sync_colors));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_rgb_colors));

    /* WeeChat colors with RGB colors */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"colors\": \"weechat\", \"rgb_colors\": true}}");
    LONGS_EQUAL(RELAY_API_COLORS_WEECHAT,
                RELAY_API_DATA(ptr_relay_client, sync_colors));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_rgb_colors));
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"colors\": \"weechat\", \"rgb_colors\": false}}");
    LONGS_EQUAL(RELAY_API_COLORS_WEECHAT,
                RELAY_API_DATA(ptr_relay_client, sync_colors));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_rgb_colors));

    /* ANSI colors with RGB colors */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"colors\": \"ansi\", \"rgb_colors\": true}}");
    LONGS_EQUAL(RELAY_API_COLORS_ANSI,
                RELAY_API_DATA(ptr_relay_client, sync_colors));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_rgb_colors));

    /* Without "rgb_colors", RGB colors are not kept */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"colors\": \"strip\"}}");
    LONGS_EQUAL(RELAY_API_COLORS_STRIP,
                RELAY_API_DATA(ptr_relay_client, sync_colors));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_rgb_colors));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": true, \"nicks\": true, \"colors\": \"weechat\"}}");
    LONGS_EQUAL(RELAY_API_COLORS_WEECHAT, RELAY_API_DATA(ptr_relay_client, sync_colors));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": true, \"nicks\": true, \"colors\": \"strip\"}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"sync\":true,\"nicks\":true,\"colors\":\"strip\"}", "null");

    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_enabled));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_nicks));
    LONGS_EQUAL(RELAY_API_COLORS_STRIP, RELAY_API_DATA(ptr_relay_client, sync_colors));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_notify_only));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_filtered_lines));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_buffer));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_hsignal_nicklist));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_input));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_upgrade));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_day_changed));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"notify_only\": true}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"notify_only\":true}", "null");

    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_enabled));
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_notify_only));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_buffer));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_hsignal_nicklist));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_signal_input));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_signal_typing));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_upgrade));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_signal_day_changed));

    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");

    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_enabled));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_notify_only));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_buffer));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_hsignal_nicklist));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_input));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_upgrade));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_day_changed));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, sync_options));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_config_options));

    /* Options: invalid type (not an array). */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"options\": \"weechat.look.*\"}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"options\":\"weechat.look.*\"}", "null");
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, sync_options));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_config_options));

    /* Options: invalid items, empty strings and duplicates are ignored. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"options\": [\"weechat.look.day_change*\", "
                           "123, \"\", \"a\\nb\", \"weechat.look.day_change*\", "
                           "\"weechat.look.highlight\"]}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"options\":[\"weechat.look.day_change*\",123,\"\",\"a\\nb\","
                   "\"weechat.look.day_change*\",\"weechat.look.highlight\"]}",
                   "null");
    LONGS_EQUAL(2, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    STRCMP_EQUAL("weechat.look.day_change*",
                 RELAY_API_DATA(ptr_relay_client, sync_options)[0]);
    STRCMP_EQUAL("weechat.look.highlight",
                 RELAY_API_DATA(ptr_relay_client, sync_options)[1]);
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, sync_options)[2]);
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_config_options));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_config_options)[0]);
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_config_options)[1]);

    /* Options are kept but not hooked with "notify_only". */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"notify_only\": true, "
                           "\"options\": [\"weechat.look.*\"]}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"notify_only\":true,\"options\":[\"weechat.look.*\"]}",
                   "null");
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    STRCMP_EQUAL("weechat.look.*",
                 RELAY_API_DATA(ptr_relay_client, sync_options)[0]);
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_config_options));

    /* Options are hooked without "notify_only". */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"options\": [\"weechat.look.*\"]}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"options\":[\"weechat.look.*\"]}", "null");
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_config_options));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_config_options)[0]);
    LONGS_EQUAL(1000,
                RELAY_API_DATA(ptr_relay_client, hook_config_options)[0]->priority);
    STRCMP_EQUAL(
        "weechat.look.*",
        HOOK_CONFIG(RELAY_API_DATA(ptr_relay_client, hook_config_options)[0],
                    option));

    /* Priority in option name is not used (name is used as-is). */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"options\": [\"5000|weechat.look.*\"]}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"options\":[\"5000|weechat.look.*\"]}", "null");
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_config_options));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_config_options)[0]);
    LONGS_EQUAL(1000,
                RELAY_API_DATA(ptr_relay_client, hook_config_options)[0]->priority);
    STRCMP_EQUAL(
        "5000|weechat.look.*",
        HOOK_CONFIG(RELAY_API_DATA(ptr_relay_client, hook_config_options)[0],
                    option));

    /* Options are not hooked when sync is disabled. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": false, \"options\": [\"weechat.look.*\"]}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"sync\":false,\"options\":[\"weechat.look.*\"]}", "null");
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_config_options));

    /* Options: only the first items are read. */
    request = string_dyn_alloc (256);
    CHECK(request);
    string_dyn_concat (request,
                       "{\"request\": \"POST /api/sync\", "
                       "\"body\": {\"sync\": false, \"options\": [",
                       -1);
    for (i = 0; i < RELAY_API_SYNC_MAX_OPTIONS + 10; i++)
    {
        snprintf (str_option, sizeof (str_option),
                  "%s\"test.option.%d\"", (i > 0) ? ", " : "", i);
        string_dyn_concat (request, str_option, -1);
    }
    string_dyn_concat (request, "]}}", -1);
    test_client_recv_text (*request);
    string_dyn_free (request, 1);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_NUM(204, json, "code");
    relay_json_free (json);
    LONGS_EQUAL(RELAY_API_SYNC_MAX_OPTIONS,
                RELAY_API_DATA(ptr_relay_client, num_sync_options));
    STRCMP_EQUAL("test.option.0",
                 RELAY_API_DATA(ptr_relay_client, sync_options)[0]);
    snprintf (str_option, sizeof (str_option),
              "test.option.%d", RELAY_API_SYNC_MAX_OPTIONS - 1);
    STRCMP_EQUAL(
        str_option,
        RELAY_API_DATA(ptr_relay_client,
                       sync_options)[RELAY_API_SYNC_MAX_OPTIONS - 1]);
    POINTERS_EQUAL(
        NULL,
        RELAY_API_DATA(ptr_relay_client,
                       sync_options)[RELAY_API_SYNC_MAX_OPTIONS]);
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_config_options));

    /* Options are reset when not given. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, sync_options));
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, num_sync_options));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_config_options));
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb (with "notify_only")
 */

TEST(RelayApiProtocolWithClient, SignalBufferCbNotifyOnly)
{
    struct t_gui_buffer *buffer;
    struct t_relay_json *json, *json_obj;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"notify_only\": true}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"notify_only\":true}", "null");

    /* No event sent for a new buffer. */
    free_data_sent ();
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* No event sent for lines with notify level lower than "private". */
    free_data_sent ();
    gui_chat_printf_date_tags (buffer, 0, "notify_none", "test none");
    gui_chat_printf_date_tags (buffer, 0, NULL, "test low");
    gui_chat_printf_date_tags (buffer, 0, "notify_message", "test message");
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* Event sent for a private message. */
    free_data_sent ();
    gui_chat_printf_date_tags (buffer, 0, "notify_private", "test private");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_added", json, "event_name");
    WEE_CHECK_OBJ_NUM(buffer->id, json, "buffer_id");
    WEE_CHECK_OBJ_STR("line", json, "body_type");
    WEE_CHECK_OBJ_NUM(2, relay_json_object_get (json, "body"), "notify_level");
    WEE_CHECK_OBJ_STR("test private", relay_json_object_get (json, "body"), "message");
    relay_json_free (json);

    /* Event sent for a highlight. */
    free_data_sent ();
    gui_chat_printf_date_tags (buffer, 0, "notify_highlight", "test highlight");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_added", json, "event_name");
    WEE_CHECK_OBJ_NUM(3, relay_json_object_get (json, "body"), "notify_level");
    WEE_CHECK_OBJ_STR("test highlight", relay_json_object_get (json, "body"), "message");
    relay_json_free (json);

    /* No event sent for other signals. */
    free_data_sent ();
    gui_buffer_set (buffer, "title", "new title");
    (void) hook_signal_send ("day_changed",
                             WEECHAT_HOOK_SIGNAL_STRING, (void *)"2026-10-05");
    gui_buffer_close (buffer);
    POINTERS_EQUAL(NULL, data_sent[0]);

    /*
     * Events "upgrade*" and "quit" are sent (signal "quit" is not sent
     * because it would have side effects in irc plugin).
     */
    free_data_sent ();
    (void) hook_signal_send ("upgrade_ended", WEECHAT_HOOK_SIGNAL_STRING, NULL);
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"upgrade_ended\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":null,"
                 "\"body\":null}",
                 data_sent[0]);

    /* All events are sent again after a sync without "notify_only". */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");
    free_data_sent ();
    gui_chat_printf_date_tags (buffer, 0, NULL, "test low");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_added", json, "event_name");
    WEE_CHECK_OBJ_NUM(0, relay_json_object_get (json, "body"), "notify_level");
    WEE_CHECK_OBJ_STR("test low", relay_json_object_get (json, "body"), "message");
    relay_json_free (json);
    free_data_sent ();
    (void) hook_signal_send ("day_changed",
                             WEECHAT_HOOK_SIGNAL_STRING, (void *)"2026-10-05");
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"day_changed\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":null,"
                 "\"body\":null}",
                 data_sent[0]);

    /* Close the buffer with "notify_only" (no event sent). */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"notify_only\": true}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"notify_only\":true}", "null");
    free_data_sent ();
    gui_buffer_close (buffer);
    POINTERS_EQUAL(NULL, data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb (with "filtered_lines")
 */

TEST(RelayApiProtocolWithClient, SignalBufferCbFilteredLines)
{
    struct t_gui_buffer *buffer;
    struct t_gui_filter *ptr_filter;
    struct t_relay_json *json, *json_obj, *json_lines;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    ptr_filter = gui_filter_new (1, "test_filtered", "core.test",
                                 "tag_test_filtered", "*");
    CHECK(ptr_filter);

    /* Default: filtered lines are sent. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_filtered_lines));
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    free_data_sent ();
    gui_chat_printf_date_tags (buffer, 0, "tag_test_filtered", "test filtered");
    CHECK(data_sent[0]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_added", json, "event_name");
    WEE_CHECK_OBJ_STR("test filtered", relay_json_object_get (json, "body"), "message");
    WEE_CHECK_OBJ_BOOL(0, relay_json_object_get (json, "body"), "displayed");
    relay_json_free (json);
    gui_buffer_close (buffer);

    /* Filtered lines are not sent. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"filtered_lines\": false}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"filtered_lines\":false}", "null");
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_filtered_lines));
    free_data_sent ();
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    CHECK(data_sent[0]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_opened", json, "event_name");
    relay_json_free (json);
    free_data_sent ();
    gui_chat_printf_date_tags (buffer, 0, "tag_test_filtered", "test filtered");
    POINTERS_EQUAL(NULL, data_sent[0]);
    gui_chat_printf_date_tags (buffer, 0, NULL, "test not filtered");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_added", json, "event_name");
    WEE_CHECK_OBJ_STR("test not filtered", relay_json_object_get (json, "body"), "message");
    relay_json_free (json);

    /* Buffer opened: only lines not filtered are sent. */
    free_data_sent ();
    (void) hook_signal_send ("buffer_opened",
                             WEECHAT_HOOK_SIGNAL_POINTER, buffer);
    CHECK(data_sent[0]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_opened", json, "event_name");
    json_lines = relay_json_object_get (relay_json_object_get (json, "body"),
                                        "lines");
    CHECK(json_lines);
    LONGS_EQUAL(1, relay_json_array_size (json_lines));
    WEE_CHECK_OBJ_STR("test not filtered", relay_json_array_get (json_lines, 0),
                      "message");
    relay_json_free (json);

    free_data_sent ();
    gui_buffer_close (buffer);
    free_data_sent ();

    /* Buffer with free content: line replaced by a filtered line is sent. */
    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);
    free_data_sent ();
    gui_chat_printf_y (buffer, 0, "test not filtered");
    free_data_sent ();
    gui_chat_printf_y_date_tags (buffer, 0, 0, "tag_test_filtered",
                                 "test filtered");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_added", json, "event_name");
    WEE_CHECK_OBJ_NUM(0, relay_json_object_get (json, "body"), "y");
    WEE_CHECK_OBJ_STR("test filtered", relay_json_object_get (json, "body"), "message");
    WEE_CHECK_OBJ_BOOL(0, relay_json_object_get (json, "body"), "displayed");
    relay_json_free (json);

    /* Buffer with free content opened: filtered lines are sent. */
    free_data_sent ();
    (void) hook_signal_send ("buffer_opened",
                             WEECHAT_HOOK_SIGNAL_POINTER, buffer);
    CHECK(data_sent[0]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_opened", json, "event_name");
    json_lines = relay_json_object_get (relay_json_object_get (json, "body"),
                                        "lines");
    CHECK(json_lines);
    LONGS_EQUAL(1, relay_json_array_size (json_lines));
    WEE_CHECK_OBJ_STR("test filtered", relay_json_array_get (json_lines, 0),
                      "message");
    relay_json_free (json);

    free_data_sent ();
    gui_buffer_close (buffer);
    gui_filter_free (ptr_filter);
}

/*
 * Callback for signal "buffer_line_removed": close the buffer of the line.
 */

int
test_relay_api_protocol_close_buffer_cb (const void *pointer, void *data,
                                         const char *signal,
                                         const char *type_data,
                                         void *signal_data)
{
    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    gui_buffer_close (((struct t_gui_line_data *)signal_data)->buffer);

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "buffer_line_removed": print another line at the same
 * position.
 */

int
test_relay_api_protocol_replace_line_cb (const void *pointer, void *data,
                                         const char *signal,
                                         const char *type_data,
                                         void *signal_data)
{
    struct t_gui_line_data *ptr_line_data;

    /* make C++ compiler happy */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    ptr_line_data = (struct t_gui_line_data *)signal_data;
    gui_chat_printf_y (ptr_line_data->buffer, ptr_line_data->y, "replaced");

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb (signal "buffer_line_removed")
 */

TEST(RelayApiProtocolWithClient, SignalBufferCbLineRemoved)
{
    struct t_gui_buffer *buffer;
    struct t_relay_json *json, *json_body, *json_obj;
    struct t_hook *hook;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FREE);
    CHECK(buffer);
    gui_chat_printf_y (buffer, 0, "line 0");
    gui_chat_printf_y (buffer, 1, "line 1");

    /* Line in the middle deleted: line is cleared. */
    free_data_sent ();
    gui_chat_printf_y (buffer, 0, "");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_data_changed", json, "event_name");
    WEE_CHECK_OBJ_STR("line", json, "body_type");
    json_body = relay_json_object_get (json, "body");
    WEE_CHECK_OBJ_NUM(0, json_body, "y");
    WEE_CHECK_OBJ_STR("", json_body, "message");
    relay_json_free (json);

    /* Last line deleted: line is removed. */
    free_data_sent ();
    gui_chat_printf_y (buffer, 1, "");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_removed", json, "event_name");
    WEE_CHECK_OBJ_NUM(buffer->id, json, "buffer_id");
    WEE_CHECK_OBJ_STR("line", json, "body_type");
    json_body = relay_json_object_get (json, "body");
    WEE_CHECK_OBJ_NUM(1, json_body, "y");
    WEE_CHECK_OBJ_STR("line 1", json_body, "message");
    relay_json_free (json);
    LONGS_EQUAL(1, buffer->own_lines->lines_count);

    /*
     * Line replaced by a callback before relay: only the new line is sent
     * (with the same id).
     */
    hook = hook_signal (NULL, "2000|buffer_line_removed",
                        &test_relay_api_protocol_replace_line_cb, NULL, NULL);
    gui_chat_printf_y (buffer, 1, "line 1");
    free_data_sent ();
    gui_chat_printf_y (buffer, 1, "");
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_line_added", json, "event_name");
    json_body = relay_json_object_get (json, "body");
    WEE_CHECK_OBJ_NUM(1, json_body, "id");
    WEE_CHECK_OBJ_NUM(1, json_body, "y");
    WEE_CHECK_OBJ_STR("replaced", json_body, "message");
    relay_json_free (json);
    unhook (hook);
    LONGS_EQUAL(2, buffer->own_lines->lines_count);
    STRCMP_EQUAL("replaced", buffer->own_lines->last_line->data->message);
    gui_chat_printf_y (buffer, 1, "");

    /* Buffer closed by a callback before relay: event not sent. */
    hook = hook_signal (NULL, "2000|buffer_line_removed",
                        &test_relay_api_protocol_close_buffer_cb, NULL, NULL);
    gui_chat_printf_y (buffer, 1, "line 1");
    free_data_sent ();
    gui_chat_printf_y (buffer, 1, "");
    CHECK(data_sent[0]);
    CHECK(data_sent[1]);
    CHECK(data_sent[2]);
    POINTERS_EQUAL(NULL, data_sent[3]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_closing", json, "event_name");
    relay_json_free (json);
    json = relay_json_parse (data_sent[1]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_localvar_removed", json, "event_name");
    relay_json_free (json);
    json = relay_json_parse (data_sent[2]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_closed", json, "event_name");
    relay_json_free (json);
    unhook (hook);

    free_data_sent ();
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb (signal "buffer_lines_filtered")
 */

TEST(RelayApiProtocolWithClient, SignalBufferCbLinesFiltered)
{
    struct t_gui_buffer *buffer;
    struct t_gui_filter *ptr_filter;
    struct t_relay_json *json, *json_obj, *json_body;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_chat_printf_date_tags (buffer, 0, "tag_test_filtered", "test filtered");
    ptr_filter = gui_filter_new (1, "test_filtered", "core.test",
                                 "tag_test_filtered", "*");
    CHECK(ptr_filter);

    /* Line filtered: event sent, without lines. */
    free_data_sent ();
    gui_filter_buffer (buffer, NULL);
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    json = relay_json_parse (data_sent[0]);
    CHECK(json);
    WEE_CHECK_OBJ_STR("buffer_lines_filtered", json, "event_name");
    WEE_CHECK_OBJ_NUM(buffer->id, json, "buffer_id");
    WEE_CHECK_OBJ_STR("buffer", json, "body_type");
    json_body = relay_json_object_get (json, "body");
    CHECK(json_body);
    WEE_CHECK_OBJ_STR("core.test", json_body, "name");
    POINTERS_EQUAL(NULL, relay_json_object_get (json_body, "lines"));
    relay_json_free (json);

    /* No line changed: no event. */
    free_data_sent ();
    gui_filter_buffer (buffer, NULL);
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* No event with "notify_only". */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"notify_only\": true}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "{\"notify_only\":true}", "null");
    gui_filter_free (ptr_filter);
    free_data_sent ();
    gui_filter_buffer (buffer, NULL);
    POINTERS_EQUAL(NULL, data_sent[0]);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   relay_api_protocol_signal_day_changed_cb
 */

TEST(RelayApiProtocolWithClient, SignalDayChangedCb)
{
    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    /* No event sent if the client is not synchronized. */
    free_data_sent ();
    (void) hook_signal_send ("day_changed",
                             WEECHAT_HOOK_SIGNAL_STRING, (void *)"2026-10-05");
    POINTERS_EQUAL(NULL, data_sent[0]);

    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");

    /* Event sent to the client synchronized. */
    free_data_sent ();
    (void) hook_signal_send ("day_changed",
                             WEECHAT_HOOK_SIGNAL_STRING, (void *)"2026-10-05");
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"day_changed\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":null,"
                 "\"body\":null}",
                 data_sent[0]);

    /* No event sent after the client is desynchronized. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": false}}");
    free_data_sent ();
    (void) hook_signal_send ("day_changed",
                             WEECHAT_HOOK_SIGNAL_STRING, (void *)"2026-10-05");
    POINTERS_EQUAL(NULL, data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_signal_typing_cb
 */

TEST(RelayApiProtocolWithClient, SignalTypingCb)
{
    char signal_data[128], expected[1024];

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    /* Typing not synchronized by default. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\"}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync", "null", "null");
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_typing));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_signal_typing));
    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;typing;alice", (unsigned long)gui_buffers);
    free_data_sent ();
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* Typing ignored with "notify_only". */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"typing\": true, "
                           "\"notify_only\": true}}");
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_typing));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_signal_typing));

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"typing\": true}}");
    LONGS_EQUAL(1, RELAY_API_DATA(ptr_relay_client, sync_typing));
    CHECK(RELAY_API_DATA(ptr_relay_client, hook_signal_typing));

    /* Invalid signal data: no event sent. */
    free_data_sent ();
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, NULL);
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, (void *)"");
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, (void *)"invalid");
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING,
                             (void *)"0x0;typing;alice");
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING,
                             (void *)"0x1;typing;alice");
    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;typing", (unsigned long)gui_buffers);
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;unknown;alice", (unsigned long)gui_buffers);
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;typing;", (unsigned long)gui_buffers);
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    (void) hook_signal_send ("typing_reset_buffer",
                             WEECHAT_HOOK_SIGNAL_POINTER, NULL);
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* Typing states. */
    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;typing;alice", (unsigned long)gui_buffers);
    free_data_sent ();
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    snprintf (expected, sizeof (expected),
              "{\"code\":0,"
              "\"message\":\"Event\","
              "\"event_name\":\"typing_nick_changed\","
              "\"buffer_id\":%lld,"
              "\"body_type\":\"typing\","
              "\"body\":{\"nick\":\"alice\",\"state\":\"active\"}}",
              gui_buffers->id);
    STRCMP_EQUAL(expected, data_sent[0]);

    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;paused;bob", (unsigned long)gui_buffers);
    free_data_sent ();
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    snprintf (expected, sizeof (expected),
              "{\"code\":0,"
              "\"message\":\"Event\","
              "\"event_name\":\"typing_nick_changed\","
              "\"buffer_id\":%lld,"
              "\"body_type\":\"typing\","
              "\"body\":{\"nick\":\"bob\",\"state\":\"paused\"}}",
              gui_buffers->id);
    STRCMP_EQUAL(expected, data_sent[0]);

    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;off;alice", (unsigned long)gui_buffers);
    free_data_sent ();
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    snprintf (expected, sizeof (expected),
              "{\"code\":0,"
              "\"message\":\"Event\","
              "\"event_name\":\"typing_nick_changed\","
              "\"buffer_id\":%lld,"
              "\"body_type\":\"typing\","
              "\"body\":{\"nick\":\"alice\",\"state\":\"done\"}}",
              gui_buffers->id);
    STRCMP_EQUAL(expected, data_sent[0]);

    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;cleared;bob", (unsigned long)gui_buffers);
    free_data_sent ();
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    snprintf (expected, sizeof (expected),
              "{\"code\":0,"
              "\"message\":\"Event\","
              "\"event_name\":\"typing_nick_changed\","
              "\"buffer_id\":%lld,"
              "\"body_type\":\"typing\","
              "\"body\":{\"nick\":\"bob\",\"state\":\"done\"}}",
              gui_buffers->id);
    STRCMP_EQUAL(expected, data_sent[0]);

    /* Reset of buffer. */
    free_data_sent ();
    (void) hook_signal_send ("typing_reset_buffer",
                             WEECHAT_HOOK_SIGNAL_POINTER, gui_buffers);
    snprintf (expected, sizeof (expected),
              "{\"code\":0,"
              "\"message\":\"Event\","
              "\"event_name\":\"typing_buffer_reset\","
              "\"buffer_id\":%lld,"
              "\"body_type\":null,"
              "\"body\":null}",
              gui_buffers->id);
    STRCMP_EQUAL(expected, data_sent[0]);

    /* No event sent after typing is disabled. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"typing\": false}}");
    LONGS_EQUAL(0, RELAY_API_DATA(ptr_relay_client, sync_typing));
    POINTERS_EQUAL(NULL, RELAY_API_DATA(ptr_relay_client, hook_signal_typing));
    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;typing;alice", (unsigned long)gui_buffers);
    free_data_sent ();
    (void) hook_signal_send ("typing_set_nick",
                             WEECHAT_HOOK_SIGNAL_STRING, signal_data);
    (void) hook_signal_send ("typing_reset_buffer",
                             WEECHAT_HOOK_SIGNAL_POINTER, gui_buffers);
    POINTERS_EQUAL(NULL, data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_config_option_cb
 */

TEST(RelayApiProtocolWithClient, ConfigOptionCb)
{
    struct t_config_option *ptr_option;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    /* No event sent if the client is not synchronized. */
    free_data_sent ();
    config_file_option_set (config_look_day_change, "off", 1);
    POINTERS_EQUAL(NULL, data_sent[0]);
    config_file_option_reset (config_look_day_change, 1);

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"options\": [\"weechat.look.day_change*\", "
                           "\"plugins.var.relay.test_*\"]}}");

    /* No event sent for an option not synchronized. */
    free_data_sent ();
    config_file_option_set (config_look_highlight, "test", 1);
    POINTERS_EQUAL(NULL, data_sent[0]);
    config_file_option_reset (config_look_highlight, 1);
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* No event sent if the value does not change. */
    free_data_sent ();
    config_file_option_set (config_look_day_change, "on", 1);
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* Event sent for a changed option. */
    free_data_sent ();
    config_file_option_set (config_look_day_change, "off", 1);
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"option_changed\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":\"option\","
                 "\"body\":{\"name\":\"weechat.look.day_change\",\"value\":false}}",
                 data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    config_file_option_reset (config_look_day_change, 1);

    /* Event sent for a new option, then for the removed option. */
    free_data_sent ();
    plugin_config_set ("relay", "test_option", "value");
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"option_changed\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":\"option\","
                 "\"body\":{\"name\":\"plugins.var.relay.test_option\","
                 "\"value\":\"value\"}}",
                 data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);

    /* Events sent for a renamed option: old name removed, new name changed. */
    free_data_sent ();
    config_file_search_with_string ("plugins.var.relay.test_option",
                                    NULL, NULL, &ptr_option, NULL);
    CHECK(ptr_option);
    config_file_option_rename (ptr_option, "relay.test_option2");
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"option_removed\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":\"option\","
                 "\"body\":{\"name\":\"plugins.var.relay.test_option\"}}",
                 data_sent[0]);
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"option_changed\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":\"option\","
                 "\"body\":{\"name\":\"plugins.var.relay.test_option2\","
                 "\"value\":\"value\"}}",
                 data_sent[1]);
    POINTERS_EQUAL(NULL, data_sent[2]);
    free_data_sent ();
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_UNSET_OK_REMOVED,
                config_file_option_unset (ptr_option));
    STRCMP_EQUAL("{\"code\":0,"
                 "\"message\":\"Event\","
                 "\"event_name\":\"option_removed\","
                 "\"buffer_id\":-1,"
                 "\"body_type\":\"option\","
                 "\"body\":{\"name\":\"plugins.var.relay.test_option2\"}}",
                 data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);

    /* No event sent after the client is desynchronized. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": false, "
                           "\"options\": [\"weechat.look.day_change*\"]}}");
    free_data_sent ();
    config_file_option_set (config_look_day_change, "off", 1);
    POINTERS_EQUAL(NULL, data_sent[0]);
    config_file_option_reset (config_look_day_change, 1);
}

/*
 * Test functions:
 *   relay_api_protocol_recv_json_request
 *   relay_api_protocol_recv_json
 */

TEST(RelayApiProtocolWithClient, RecvJson)
{
    char **request;
    int i;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n"
                 "Upgrade: websocket\r\n"
                 "Connection: Upgrade\r\n"
                 "Sec-WebSocket-Accept: Z5uTZwvwYNDm9w4HFGk26ijp/p0=\r\n"
                 "\r\n",
                 data_sent[0]);

    /* Error: empty string */
    test_client_recv_text ("");
    WEE_CHECK_TEXT(400, "Bad Request", "", "null", "{\"error\":\"Bad request: invalid JSON\"}");

    /* Error: empty body */
    test_client_recv_text ("{}");
    WEE_CHECK_TEXT(400, "Bad Request", "", "null", "{\"error\":\"Bad request\"}");

    /* Error: empty request */
    test_client_recv_text ("{\"request\": \"\"}");
    WEE_CHECK_TEXT(400, "Bad Request", "", "null", "{\"error\":\"Bad request\"}");

    /* Error: invalid request (number) */
    test_client_recv_text ("{\"request\": 123}");
    WEE_CHECK_TEXT(400, "Bad Request", "", "null", "{\"error\":\"Bad request\"}");

    /* Error: invalid request (string, not a valid request) */
    test_client_recv_text ("{\"request\": \"abc\"}");
    WEE_CHECK_TEXT(400, "Bad Request", "", "null", "{\"error\":\"Bad request\"}");

    /* Error: invalid request (string, resource not found) */
    test_client_recv_text ("{\"request\": \"GET /api/unknown\"}");
    WEE_CHECK_TEXT(404, "Not Found", "GET /api/unknown", "null", "{\"error\":\"Resource not found\"}");

    /* Error: invalid request (string, resource not found) */
    test_client_recv_text ("{\"request\": \"GET /api/unknown\", \"body\": {\"test\": 123}}");
    WEE_CHECK_TEXT(404, "Not Found", "GET /api/unknown", "{\"test\":123}",
                   "{\"error\":\"Resource not found\"}");

    /* Ping */
    test_client_recv_text ("{\"request\": \"POST /api/ping\", \"request_id\": \"ping\"}");
    STRCMP_EQUAL("{\"code\":204,"
                 "\"message\":\"No Content\","
                 "\"request\":\"POST /api/ping\","
                 "\"request_body\":null,"
                 "\"request_id\":\"ping\","
                 "\"body_type\":null,"
                 "\"body\":null"
                 "}",
                 data_sent[0]);

    /* 2 ping */
    test_client_recv_text ("["
                           "{\"request\": \"POST /api/ping\", "
                           "\"request_id\": \"ping1\", "
                           "\"body\": {\"data\": \"p1\"}}, "
                           "{\"request\": \"POST /api/ping\", "
                           "\"request_id\": \"ping2\", "
                           "\"body\": {\"data\": \"p2\"}}"
                           "]");
    STRCMP_EQUAL("{\"code\":200,"
                 "\"message\":\"OK\","
                 "\"request\":\"POST /api/ping\","
                 "\"request_body\":{\"data\":\"p1\"},"
                 "\"request_id\":\"ping1\","
                 "\"body_type\":\"ping\","
                 "\"body\":{\"data\":\"p1\"}"
                 "}",
                 data_sent[0]);
    STRCMP_EQUAL("{\"code\":200,"
                 "\"message\":\"OK\","
                 "\"request\":\"POST /api/ping\","
                 "\"request_body\":{\"data\":\"p2\"},"
                 "\"request_id\":\"ping2\","
                 "\"body_type\":\"ping\","
                 "\"body\":{\"data\":\"p2\"}"
                 "}",
                 data_sent[1]);

    /* Error: invalid JSON after a request (previous request not returned) */
    test_client_recv_text ("[");
    WEE_CHECK_TEXT(400, "Bad Request", "", "null",
                   "{\"error\":\"Bad request: invalid JSON\"}");

    /* Error: too many requests */
    request = string_dyn_alloc (256);
    CHECK(request);
    string_dyn_concat (request, "[", -1);
    for (i = 0; i < RELAY_API_MAX_REQUESTS + 1; i++)
    {
        string_dyn_concat (request, (i > 0) ? ", " : "", -1);
        string_dyn_concat (request, "{\"request\": \"POST /api/ping\"}", -1);
    }
    string_dyn_concat (request, "]", -1);
    test_client_recv_text (*request);
    string_dyn_free (request, 1);
    LONGS_EQUAL(1, data_sent_index);
    WEE_CHECK_TEXT(400, "Bad Request", "", "null",
                   "{\"error\":\"Bad request: too many requests "
                   "(max: 100)\"}");
}

/*
 * Test functions:
 *   relay_api_protocol_recv_http (error 404)
 */

TEST(RelayApiProtocolWithClient, RecvHttp404)
{
    /* Resource not found: error 404 */
    test_client_recv_http ("GET /", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Resource not found\"}",
                 data_sent[0]);

    /* Resource not found: error 404 */
    test_client_recv_http ("GET /unknown", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Resource not found\"}",
                 data_sent[0]);

    /* Resource not found: error 404 */
    test_client_recv_http ("GET /unknown/abc", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Resource not found\"}",
                 data_sent[0]);

    /* Resource not found: error 404 */
    test_client_recv_http ("GET /api", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Resource not found\"}",
                 data_sent[0]);

    /* Resource not found: error 404 */
    test_client_recv_http ("GET /api/unknown", NULL, NULL);
    STRCMP_EQUAL("HTTP/1.1 404 Not Found\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Resource not found\"}",
                 data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_recv_http (missing password)
 */

TEST(RelayApiProtocolWithClient, RecvHttpMissingPassword)
{
    /* Unauthorized: missing password */
    test_client_recv_http_raw ("GET /api/version\r\n"
                               "\r\n");
    STRCMP_EQUAL("HTTP/1.1 401 Unauthorized\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 28\r\n"
                 "\r\n"
                 "{\"error\":\"Missing password\"}",
                 data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_recv_http (invalid password)
 */

TEST(RelayApiProtocolWithClient, RecvHttpInvalidPassword)
{
    /* Unauthorized: invalid password: "plain:invalid" */
    test_client_recv_http_raw ("GET /api/version\r\n"
                               "Authorization: Basic cGxhaW46aW52YWxpZA==\r\n"
                               "\r\n");
    STRCMP_EQUAL("HTTP/1.1 401 Unauthorized\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 28\r\n"
                 "\r\n"
                 "{\"error\":\"Invalid password\"}",
                 data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_recv_http (method not allowed)
 */

TEST(RelayApiProtocolWithClient, RecvHttpMethodNotAllowed)
{
    /* Method not allowed (PATCH) with existing resource (/api/ping) */
    test_client_recv_http ("PATCH /api/ping", NULL, "{\"data\": \"abcdef\"}");
    STRCMP_EQUAL("HTTP/1.1 405 Method Not Allowed\r\n"
                 "Allow: GET, POST, PUT, DELETE\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Method Not Allowed\"}",
                 data_sent[0]);

    /* Method not allowed (PATCH) with unknown resource (/api/unknown) */
    test_client_recv_http ("PATCH /api/unknown", NULL, "{\"data\": \"abcdef\"}");
    STRCMP_EQUAL("HTTP/1.1 405 Method Not Allowed\r\n"
                 "Allow: GET, POST, PUT, DELETE\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Method Not Allowed\"}",
                 data_sent[0]);

    /* Method not allowed (PATCH) with unknown resource (/unknown). */
    test_client_recv_http ("PATCH /unknown", NULL, "{\"data\": \"abcdef\"}");
    STRCMP_EQUAL("HTTP/1.1 405 Method Not Allowed\r\n"
                 "Allow: GET, POST, PUT, DELETE\r\n"
                 "Access-Control-Allow-Origin: *\r\n"
                 "Content-Type: application/json; charset=utf-8\r\n"
                 "Content-Length: 30\r\n"
                 "\r\n"
                 "{\"error\":\"Method Not Allowed\"}",
                 data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_hsignal_nicklist_cb
 */

TEST(RelayApiProtocolWithClient, HsignalNicklistCb)
{
    struct t_gui_buffer *buffer;
    struct t_gui_nick_group *group;
    struct t_gui_nick *nick;
    struct t_hashtable *hashtable;
    char str_event[256];

    /* Invalid client. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_hsignal_nicklist_cb (
                    NULL, NULL, "nicklist_nick_added", NULL));
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_hsignal_nicklist_cb (
                    (void *)0x1, NULL, "nicklist_nick_added", NULL));

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    buffer = gui_buffer_new_user ("test_nicklist", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_buffer_set (buffer, "nicklist", "1");

    /* No event sent if the client is not synchronized. */
    free_data_sent ();
    group = gui_nicklist_add_group (buffer, NULL, "group1", "blue", 1);
    CHECK(group);
    POINTERS_EQUAL(NULL, data_sent[0]);

    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"colors\": \"strip\"}}");
    WEE_CHECK_TEXT(204, "No Content", "POST /api/sync",
                   "{\"colors\":\"strip\"}", "null");

    /* Group added. */
    free_data_sent ();
    CHECK(gui_nicklist_add_group (buffer, group, "group2", "red", 1));
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    snprintf (str_event, sizeof (str_event),
              "{\"code\":0,\"message\":\"Event\","
              "\"event_name\":\"nicklist_group_added\","
              "\"buffer_id\":%lld,\"body_type\":\"nick_group\",\"body\":{",
              buffer->id);
    STRNCMP_EQUAL(str_event, data_sent[0], strlen (str_event));
    STRCMP_CONTAINS("\"name\":\"group2\",\"color_name\":\"red\"",
                    data_sent[0]);

    /* Nick added. */
    free_data_sent ();
    nick = gui_nicklist_add_nick (buffer, group, "nick1", "green", "@",
                                  "lightgreen", 1);
    CHECK(nick);
    CHECK(data_sent[0]);
    POINTERS_EQUAL(NULL, data_sent[1]);
    snprintf (str_event, sizeof (str_event),
              "{\"code\":0,\"message\":\"Event\","
              "\"event_name\":\"nicklist_nick_added\","
              "\"buffer_id\":%lld,\"body_type\":\"nick\",\"body\":{",
              buffer->id);
    STRNCMP_EQUAL(str_event, data_sent[0], strlen (str_event));
    STRCMP_CONTAINS("\"prefix\":\"@\"", data_sent[0]);
    STRCMP_CONTAINS("\"name\":\"nick1\",\"color_name\":\"green\"",
                    data_sent[0]);

    /* Nick changed. */
    free_data_sent ();
    gui_nicklist_nick_set (buffer, nick, "color", "red");
    CHECK(data_sent[0]);
    STRCMP_CONTAINS("\"event_name\":\"nicklist_nick_changed\"",
                    data_sent[0]);
    STRCMP_CONTAINS("\"name\":\"nick1\",\"color_name\":\"red\"",
                    data_sent[0]);

    /* Nick removed. */
    free_data_sent ();
    gui_nicklist_remove_nick (buffer, nick);
    CHECK(data_sent[0]);
    STRCMP_CONTAINS("\"event_name\":\"nicklist_nick_removing\"",
                    data_sent[0]);
    STRCMP_CONTAINS("\"name\":\"nick1\"", data_sent[0]);

    /* Group changed. */
    free_data_sent ();
    gui_nicklist_group_set (buffer, group, "color", "yellow");
    CHECK(data_sent[0]);
    STRCMP_CONTAINS("\"event_name\":\"nicklist_group_changed\"",
                    data_sent[0]);
    STRCMP_CONTAINS("\"name\":\"group1\",\"color_name\":\"yellow\"",
                    data_sent[0]);

    hashtable = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_POINTER, NULL, NULL);
    CHECK(hashtable);

    /* No parent group: ignored. */
    free_data_sent ();
    hashtable_set (hashtable, "buffer", buffer);
    hashtable_set (hashtable, "group", group);
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_hsignal_nicklist_cb (
                    ptr_relay_client, NULL, "nicklist_group_added",
                    hashtable));
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* No buffer: ignored. */
    hashtable_remove (hashtable, "buffer");
    hashtable_set (hashtable, "parent_group", buffer->nicklist_root);
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_hsignal_nicklist_cb (
                    ptr_relay_client, NULL, "nicklist_group_added",
                    hashtable));
    POINTERS_EQUAL(NULL, data_sent[0]);

    /* Unknown signal: ignored. */
    hashtable_set (hashtable, "buffer", buffer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_hsignal_nicklist_cb (
                    ptr_relay_client, NULL, "nicklist_other", hashtable));
    POINTERS_EQUAL(NULL, data_sent[0]);

    hashtable_free (hashtable);

    /* No event sent if nicks are not synchronized. */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"nicks\": false}}");
    free_data_sent ();
    CHECK(gui_nicklist_add_nick (buffer, group, "nick2", NULL, NULL, NULL,
                                 1));
    POINTERS_EQUAL(NULL, data_sent[0]);

    gui_buffer_close (buffer);
    free_data_sent ();
}

/*
 * Test functions:
 *   relay_api_protocol_signal_upgrade_cb
 */

TEST(RelayApiProtocolWithClient, SignalUpgradeCb)
{
    const char *signals[] = { "upgrade", "upgrade_ended", "quit", NULL };
    char str_event[256];
    int i;

    /* Invalid client. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_signal_upgrade_cb (
                    NULL, NULL, "upgrade", NULL, NULL));
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_signal_upgrade_cb (
                    (void *)0x1, NULL, "upgrade", NULL, NULL));

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    for (i = 0; signals[i]; i++)
    {
        free_data_sent ();
        LONGS_EQUAL(WEECHAT_RC_OK,
                    relay_api_protocol_signal_upgrade_cb (
                        ptr_relay_client, NULL, signals[i], NULL, NULL));
        snprintf (str_event, sizeof (str_event),
                  "{\"code\":0,"
                  "\"message\":\"Event\","
                  "\"event_name\":\"%s\","
                  "\"buffer_id\":-1,"
                  "\"body_type\":null,"
                  "\"body\":null}",
                  signals[i]);
        STRCMP_EQUAL(str_event, data_sent[0]);
    }

    /* Other signal: nothing sent. */
    free_data_sent ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                relay_api_protocol_signal_upgrade_cb (
                    ptr_relay_client, NULL, "upgrade_other", NULL, NULL));
    POINTERS_EQUAL(NULL, data_sent[0]);
}

/*
 * Test functions:
 *   relay_api_protocol_signal_buffer_cb (RGB colors)
 *   relay_api_protocol_hsignal_nicklist_cb (RGB colors)
 *   relay_api_protocol_signal_input_cb (RGB colors)
 */

TEST(RelayApiProtocolWithClient, SignalCbRgbColors)
{
    struct t_gui_buffer *buffer;
    struct t_gui_nick_group *group;
    struct t_gui_nick *nick;
    struct t_hashtable *hashtable;
    struct t_relay_json *json, *json_obj;
    int rgb_colors;

    test_client_recv_http_raw (
        "GET /api HTTP/1.1\r\n"
        "Authorization: Basic cGxhaW46c2VjcmV0\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Sec-WebSocket-Key: dbKbsCX3CxFBmQo09ah1OQ==\r\n"
        "Connection: Upgrade\r\n"
        "Upgrade: websocket\r\n"
        "Host: 127.0.0.1:9000\r\n"
        "\r\n");
    STRNCMP_EQUAL("HTTP/1.1 101 Switching Protocols\r\n", data_sent[0],
                  strlen ("HTTP/1.1 101 Switching Protocols\r\n"));

    buffer = gui_buffer_new_user ("test_rgb", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_buffer_set (buffer, "nicklist", "1");
    group = gui_nicklist_add_group (buffer, NULL, "test_group", "#ff8800", 1);
    CHECK(group);
    nick = gui_nicklist_add_nick (buffer, group, "test_nick", "#ff8800", "@",
                                  "#ff8800", 1);
    CHECK(nick);
    gui_chat_printf (buffer, "\x19" "F@#ff8800" "line");

    hashtable = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_POINTER, NULL, NULL);
    CHECK(hashtable);
    hashtable_set (hashtable, "buffer", buffer);
    hashtable_set (hashtable, "parent_group", buffer->nicklist_root);
    hashtable_set (hashtable, "group", group);
    hashtable_set (hashtable, "nick", nick);

    for (rgb_colors = 0; rgb_colors <= 1; rgb_colors++)
    {
        test_client_recv_text (
            (rgb_colors) ?
            "{\"request\": \"POST /api/sync\", "
            "\"body\": {\"colors\": \"weechat\", \"rgb_colors\": true}}" :
            "{\"request\": \"POST /api/sync\", "
            "\"body\": {\"colors\": \"weechat\"}}");

        /* Line changed. */
        free_data_sent ();
        relay_api_protocol_signal_buffer_cb (
            ptr_relay_client, NULL, "buffer_line_data_changed",
            WEECHAT_HOOK_SIGNAL_POINTER, buffer->own_lines->last_line->data);
        CHECK(data_sent[0]);
        LONGS_EQUAL(rgb_colors, (strstr (data_sent[0], "@#ff8800")) ? 1 : 0);

        /* Group and nick of nicklist. */
        free_data_sent ();
        relay_api_protocol_hsignal_nicklist_cb (ptr_relay_client, NULL,
                                                "nicklist_group_changed",
                                                hashtable);
        CHECK(data_sent[0]);
        json = relay_json_parse (data_sent[0]);
        CHECK(json);
        WEE_CHECK_OBJ_STR("nicklist_group_changed", json, "event_name");
        WEE_CHECK_OBJ_STR((rgb_colors) ? "#ff8800" : "208",
                          relay_json_object_get (json, "body"), "color_name");
        relay_json_free (json);
        free_data_sent ();
        relay_api_protocol_hsignal_nicklist_cb (ptr_relay_client, NULL,
                                                "nicklist_nick_changed",
                                                hashtable);
        CHECK(data_sent[0]);
        json = relay_json_parse (data_sent[0]);
        CHECK(json);
        WEE_CHECK_OBJ_STR("nicklist_nick_changed", json, "event_name");
        WEE_CHECK_OBJ_STR((rgb_colors) ? "#ff8800" : "208",
                          relay_json_object_get (json, "body"), "color_name");
        relay_json_free (json);

        /* Input text changed. */
        free_data_sent ();
        relay_api_protocol_signal_input_cb (ptr_relay_client, NULL,
                                            "input_text_changed",
                                            WEECHAT_HOOK_SIGNAL_POINTER,
                                            buffer);
        CHECK(data_sent[0]);
        json = relay_json_parse (data_sent[0]);
        CHECK(json);
        WEE_CHECK_OBJ_STR("input_text_changed", json, "event_name");
        WEE_CHECK_OBJ_STR("test_rgb", relay_json_object_get (json, "body"),
                          "short_name");
        relay_json_free (json);
    }

    /* Stop sync before closing the buffer (no events sent). */
    test_client_recv_text ("{\"request\": \"POST /api/sync\", "
                           "\"body\": {\"sync\": false}}");
    free_data_sent ();

    hashtable_free (hashtable);
    gui_buffer_close (buffer);
    POINTERS_EQUAL(NULL, data_sent[0]);
}
