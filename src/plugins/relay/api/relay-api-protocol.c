/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* API protocol for relay to client */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>

#include "../../weechat-plugin.h"
#include "../relay.h"
#include "../relay-auth.h"
#include "../relay-buffer.h"
#include "../relay-client.h"
#include "../relay-config.h"
#include "../relay-http.h"
#include "../relay-json.h"
#include "../relay-raw.h"
#include "../relay-websocket.h"
#include "relay-api.h"
#include "relay-api-msg.h"
#include "relay-api-protocol.h"

int relay_api_protocol_command_delay = 1; /* delay to execute command (ms)  */

/*
 * Infos returned by resource "info" (no pointer must ever be returned).
 * The description is not translated: it is always returned in English to
 * clients with "GET /api/info".
 */
struct t_relay_api_protocol_info relay_api_protocol_infos[] =
{
    { "language", "Language of WeeChat translated messages",
      &relay_api_protocol_info_language },
    { "locale", "WeeChat locale used for translated messages",
      &relay_api_protocol_info_locale },
    { NULL, NULL, NULL },
};


/*
 * Search buffer by id or full name.
 */

struct t_gui_buffer *
relay_api_protocol_search_buffer_id_name (const char *string)
{
    struct t_gui_buffer *ptr_buffer;

    ptr_buffer = weechat_buffer_search ("==id", string);
    if (ptr_buffer)
        return ptr_buffer;
    return weechat_buffer_search ("==", string);
}

/*
 * Search buffer of a request, using fields "buffer_name" (string) and
 * "buffer_id" (number) of the JSON body.
 *
 * Field "buffer_name" is used first (it is ignored if it is not a string),
 * then field "buffer_id"; if none of these fields is set, the WeeChat core
 * buffer is used.
 *
 * If the buffer is not found, an error 404 is sent to the client.
 *
 * Return:
 *    1: buffer found (stored in *buffer)
 *    0: buffer not found (error 404 sent to the client)
 *   -1: bad request (invalid buffer id or core buffer not found)
 */

int
relay_api_protocol_get_request_buffer (struct t_relay_client *client,
                                       struct t_relay_json *json_body,
                                       struct t_gui_buffer **buffer)
{
    struct t_relay_json *json_buffer_id, *json_buffer_name;
    const char *ptr_buffer_name;
    long long buffer_id;
    char str_id[64];

    if (!buffer)
        return -1;

    *buffer = NULL;

    if (!client || !json_body)
        return -1;

    json_buffer_name = relay_json_object_get (json_body, "buffer_name");
    if (relay_json_is_string (json_buffer_name))
    {
        ptr_buffer_name = relay_json_get_string (json_buffer_name);
        *buffer = weechat_buffer_search ("==", ptr_buffer_name);
        if (!*buffer)
        {
            relay_api_msg_send_error_json (
                client,
                RELAY_HTTP_404_NOT_FOUND, NULL,
                "Buffer \"%s\" not found",
                ptr_buffer_name);
            return 0;
        }
        return 1;
    }

    json_buffer_id = relay_json_object_get (json_body, "buffer_id");
    if (json_buffer_id)
    {
        if (!relay_json_get_number (json_buffer_id, &buffer_id))
            return -1;
        snprintf (str_id, sizeof (str_id), "%lld", buffer_id);
        *buffer = weechat_buffer_search ("==id", str_id);
        if (!*buffer)
        {
            relay_api_msg_send_error_json (
                client,
                RELAY_HTTP_404_NOT_FOUND, NULL,
                "Buffer \"%lld\" not found",
                buffer_id);
            return 0;
        }
        return 1;
    }

    *buffer = weechat_buffer_search_main ();

    return (*buffer) ? 1 : -1;
}

/*
 * Check if the buffer is the relay list buffer or the relay raw buffer, which
 * display the data exchanged with clients and remotes.
 *
 * Only the buffer info of these buffers is sent to clients in events, never
 * their lines: sending data updates these buffers, so sending their lines
 * would send more data to the clients, in an infinite loop.
 *
 * Return:
 *   1: buffer is the relay list or raw buffer
 *   0: buffer is another buffer
 */

int
relay_api_protocol_buffer_is_list_or_raw (struct t_gui_buffer *buffer)
{
    const char *ptr_name;

    if (!relay_buffer_is_relay (buffer))
        return 0;

    ptr_name = weechat_buffer_get_string (buffer, "name");

    return ((weechat_strcmp (ptr_name, RELAY_BUFFER_NAME) == 0)
            || (weechat_strcmp (ptr_name, RELAY_RAW_BUFFER_NAME) == 0)) ?
        1 : 0;
}

/*
 * Check if lines filtered with /filter must be sent to a client in events
 * of a buffer, according to the sync option "filtered_lines".
 *
 * In buffers with free content, filtered lines are always sent because a line
 * can replace a line already received by the client.
 *
 * Return:
 *   1: filtered lines must be sent
 *   0: filtered lines must not be sent
 */

int
relay_api_protocol_sync_filtered_lines (struct t_relay_client *client,
                                        struct t_gui_buffer *buffer)
{
    if (RELAY_API_DATA(client, sync_filtered_lines))
        return 1;

    return (weechat_strcmp (weechat_buffer_get_string (buffer, "type"),
                            "free") == 0) ? 1 : 0;
}

/*
 * Callback for signals "buffer_*".
 */

int
relay_api_protocol_signal_buffer_cb (const void *pointer, void *data,
                                     const char *signal,
                                     const char *type_data,
                                     void *signal_data)
{
    struct t_relay_client *ptr_client;
    struct t_gui_buffer *ptr_buffer;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;
    struct t_relay_json *json;
    long lines, lines_free;
    long long buffer_id, *ptr_buffer_id;
    int nicks, relay_list_or_raw;
    enum t_relay_api_filtered filtered;

    /* Make C compiler happy. */
    (void) data;
    (void) type_data;

    ptr_client = (struct t_relay_client *)pointer;
    if (!ptr_client || !relay_client_valid (ptr_client))
        return WEECHAT_RC_OK;

    if ((strcmp (signal, "buffer_opened") == 0)
        || (strcmp (signal, "buffer_type_changed") == 0)
        || (strcmp (signal, "buffer_moved") == 0)
        || (strcmp (signal, "buffer_merged") == 0)
        || (strcmp (signal, "buffer_unmerged") == 0)
        || (strcmp (signal, "buffer_hidden") == 0)
        || (strcmp (signal, "buffer_unhidden") == 0)
        || (strcmp (signal, "buffer_renamed") == 0)
        || (strcmp (signal, "buffer_title_changed") == 0)
        || (strcmp (signal, "buffer_modes_changed") == 0)
        || (strcmp (signal, "buffer_notify_changed") == 0)
        || (strcmp (signal, "buffer_time_for_each_line_changed") == 0)
        || (strcmp (signal, "buffer_prefix_for_each_line_changed") == 0)
        || (strcmp (signal, "buffer_day_change_changed") == 0)
        || (strncmp (signal, "buffer_localvar_", 16) == 0)
        || (strcmp (signal, "buffer_cleared") == 0)
        || (strcmp (signal, "buffer_lines_filtered") == 0)
        || (strcmp (signal, "buffer_closing") == 0)
        || (strcmp (signal, "buffer_closed") == 0))
    {
        ptr_buffer = (struct t_gui_buffer *)signal_data;
        if (!ptr_buffer)
            return WEECHAT_RC_OK;

        /*
         * Relay buffers are ignored, except the relay list and raw buffers,
         * for which only the buffer info is sent; the event "buffer_cleared"
         * is not sent because the relay list buffer is cleared each time
         * data is exchanged with a client, which would cause an infinite loop.
         */
        relay_list_or_raw = 0;
        if (relay_buffer_is_relay (ptr_buffer))
        {
            if (!relay_api_protocol_buffer_is_list_or_raw (ptr_buffer)
                || (strcmp (signal, "buffer_cleared") == 0))
            {
                return WEECHAT_RC_OK;
            }
            relay_list_or_raw = 1;
        }

        if (strcmp (signal, "buffer_closed") == 0)
        {
            /*
             * When a buffer is closed, we send the buffer id
             * without body (body type and body are null).
             *
             * The buffer is already freed, so we can not check if it is
             * a relay buffer: the event is sent only if the buffer id was
             * saved in event "buffer_closing", which is not the case for
             * ignored relay buffers.
             */
            ptr_buffer_id = weechat_hashtable_get (
                RELAY_API_DATA(ptr_client, buffers_closing),
                ptr_buffer);
            if (!ptr_buffer_id)
                return WEECHAT_RC_OK;
            buffer_id = *ptr_buffer_id;
            weechat_hashtable_remove (
                RELAY_API_DATA(ptr_client, buffers_closing),
                ptr_buffer);
            relay_api_msg_send_event (ptr_client, signal, buffer_id, NULL, NULL);
            return WEECHAT_RC_OK;
        }

        if (strcmp (signal, "buffer_closing") == 0)
        {
            /*
             * When a buffer is closing, we save its id in the hashtable
             * "buffers_closing", it will be used when sending the event
             * "buffer_closed".
             */
            buffer_id = weechat_buffer_get_longlong (ptr_buffer, "id");
            weechat_hashtable_set (RELAY_API_DATA(ptr_client, buffers_closing),
                                   ptr_buffer,
                                   &buffer_id);
        }

        /*
         * We get all lines and nicks when a buffer is opened, otherwise none
         * (and never any line of the relay list and raw buffers).
         */
        if ((strcmp (signal, "buffer_opened") == 0) && !relay_list_or_raw)
        {
            lines = LONG_MAX;
            lines_free = LONG_MAX;
            nicks = 1;
            filtered = (relay_api_protocol_sync_filtered_lines (ptr_client,
                                                                ptr_buffer)) ?
                RELAY_API_FILTERED_INCLUDE : RELAY_API_FILTERED_EXCLUDE;
        }
        else
        {
            lines = 0;
            lines_free = 0;
            nicks = 0;
            filtered = RELAY_API_FILTERED_INCLUDE;
        }

        /* Build body with buffer info. */
        json = relay_api_msg_buffer_to_json (
            ptr_buffer, lines, lines_free, filtered, nicks,
            RELAY_API_DATA(ptr_client, sync_colors),
            RELAY_API_DATA(ptr_client, sync_rgb_colors));

        /* Send to client. */
        if (json)
        {
            relay_api_msg_send_event (
                ptr_client,
                signal,
                weechat_buffer_get_longlong (ptr_buffer, "id"),
                "buffer",
                json);
            relay_json_free (json);
        }
    }
    else if (strcmp (signal, "buffer_line_added") == 0)
    {
        ptr_line = (struct t_gui_line *)signal_data;
        if (!ptr_line)
            return WEECHAT_RC_OK;

        ptr_line_data = weechat_hdata_pointer (relay_hdata_line,
                                               ptr_line, "data");
        if (!ptr_line_data)
            return WEECHAT_RC_OK;

        ptr_buffer = weechat_hdata_pointer (relay_hdata_line_data,
                                            ptr_line_data, "buffer");
        if (!ptr_buffer || relay_buffer_is_relay (ptr_buffer))
            return WEECHAT_RC_OK;

        /*
         * If "notify_only" is set, send only lines with notify level
         * private message (2) or highlight (3).
         */
        if (RELAY_API_DATA(ptr_client, sync_notify_only)
            && (weechat_hdata_char (relay_hdata_line_data, ptr_line_data,
                                    "notify_level") < 2))
        {
            return WEECHAT_RC_OK;
        }

        /* Do not send a filtered line if the client does not want it. */
        if (!relay_api_msg_line_data_is_displayed (ptr_line_data)
            && !relay_api_protocol_sync_filtered_lines (ptr_client, ptr_buffer))
        {
            return WEECHAT_RC_OK;
        }

        json = relay_api_msg_line_data_to_json (
            ptr_line_data, RELAY_API_DATA(ptr_client, sync_colors),
            RELAY_API_DATA(ptr_client, sync_rgb_colors));
        if (json)
        {
            relay_api_msg_send_event (
                ptr_client,
                signal,
                weechat_buffer_get_longlong (ptr_buffer, "id"),
                "line",
                json);
            relay_json_free (json);
        }
    }
    else if ((strcmp (signal, "buffer_line_data_changed") == 0)
             || (strcmp (signal, "buffer_line_removed") == 0))
    {
        ptr_line_data = (struct t_gui_line_data *)signal_data;
        if (!ptr_line_data)
            return WEECHAT_RC_OK;

        ptr_buffer = weechat_hdata_pointer (relay_hdata_line_data,
                                            ptr_line_data, "buffer");
        if (!ptr_buffer)
            return WEECHAT_RC_OK;
        if ((strcmp (signal, "buffer_line_removed") == 0)
            && relay_buffer_line_removed_ignored (ptr_buffer, ptr_line_data))
        {
            return WEECHAT_RC_OK;
        }
        if (relay_buffer_is_relay (ptr_buffer))
            return WEECHAT_RC_OK;

        json = relay_api_msg_line_data_to_json (
            ptr_line_data, RELAY_API_DATA(ptr_client, sync_colors),
            RELAY_API_DATA(ptr_client, sync_rgb_colors));
        if (json)
        {
            relay_api_msg_send_event (
                ptr_client,
                signal,
                weechat_buffer_get_longlong (ptr_buffer, "id"),
                "line",
                json);
            relay_json_free (json);
        }
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for hsignals "nicklist_*".
 */

int
relay_api_protocol_hsignal_nicklist_cb (const void *pointer, void *data,
                                        const char *signal,
                                        struct t_hashtable *hashtable)
{
    struct t_relay_client *ptr_client;
    struct t_gui_buffer *ptr_buffer;
    struct t_gui_nick_group *ptr_parent_group, *ptr_group;
    struct t_gui_nick *ptr_nick;
    struct t_relay_json *json;
    long long buffer_id;

    /* Make C compiler happy. */
    (void) data;

    ptr_client = (struct t_relay_client *)pointer;
    if (!ptr_client || !relay_client_valid (ptr_client))
        return WEECHAT_RC_OK;

    ptr_buffer = weechat_hashtable_get (hashtable, "buffer");
    ptr_parent_group = weechat_hashtable_get (hashtable, "parent_group");
    ptr_group = weechat_hashtable_get (hashtable, "group");
    ptr_nick = weechat_hashtable_get (hashtable, "nick");

    /* If there is no parent group (for example "root" group), ignore the signal. */
    if (!ptr_parent_group)
        return WEECHAT_RC_OK;

    if (!ptr_buffer || relay_buffer_is_relay (ptr_buffer))
        return WEECHAT_RC_OK;

    buffer_id = weechat_buffer_get_longlong (ptr_buffer, "id");

    if ((strcmp (signal, "nicklist_group_added") == 0)
        || (strcmp (signal, "nicklist_group_changed") == 0)
        || (strcmp (signal, "nicklist_group_removing") == 0))
    {
        json = relay_api_msg_nick_group_to_json (
            ptr_group,
            RELAY_API_DATA(ptr_client, sync_colors),
            RELAY_API_DATA(ptr_client, sync_rgb_colors));
        if (json)
        {
            relay_api_msg_send_event (ptr_client, signal, buffer_id,
                                      "nick_group", json);
            relay_json_free (json);
        }
    }
    else if ((strcmp (signal, "nicklist_nick_added") == 0)
        || (strcmp (signal, "nicklist_nick_changed") == 0)
        || (strcmp (signal, "nicklist_nick_removing") == 0))
    {
        json = relay_api_msg_nick_to_json (
            ptr_nick,
            RELAY_API_DATA(ptr_client, sync_colors),
            RELAY_API_DATA(ptr_client, sync_rgb_colors));
        if (json)
        {
            relay_api_msg_send_event (ptr_client, signal, buffer_id,
                                      "nick", json);
            relay_json_free (json);
        }
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "input_text_changed".
 */

int
relay_api_protocol_signal_input_cb (const void *pointer, void *data,
                                    const char *signal,
                                    const char *type_data,
                                    void *signal_data)
{
    struct t_relay_client *ptr_client;
    struct t_gui_buffer *ptr_buffer;
    struct t_relay_json *json;

    /* Make C compiler happy. */
    (void) data;
    (void) type_data;

    ptr_client = (struct t_relay_client *)pointer;
    if (!ptr_client || !relay_client_valid (ptr_client))
        return WEECHAT_RC_OK;

    ptr_buffer = (struct t_gui_buffer *)signal_data;
    if (!ptr_buffer
        || (relay_buffer_is_relay (ptr_buffer)
            && !relay_api_protocol_buffer_is_list_or_raw (ptr_buffer)))
    {
        return WEECHAT_RC_OK;
    }

    json = relay_api_msg_buffer_to_json (
        ptr_buffer, 0, 0, RELAY_API_FILTERED_INCLUDE, 0,
        RELAY_API_DATA(ptr_client, sync_colors),
        RELAY_API_DATA(ptr_client, sync_rgb_colors));

    if (json)
    {
        relay_api_msg_send_event (
            ptr_client,
            signal,
            weechat_buffer_get_longlong (ptr_buffer, "id"),
            "buffer",
            json);
        relay_json_free (json);
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for signals "typing_set_nick" and "typing_reset_buffer": send
 * events "typing_nick_changed" and "typing_buffer_reset" to the client.
 */

int
relay_api_protocol_signal_typing_cb (const void *pointer, void *data,
                                     const char *signal,
                                     const char *type_data,
                                     void *signal_data)
{
    struct t_relay_client *ptr_client;
    struct t_gui_buffer *ptr_buffer;
    struct t_relay_json *json;
    char **items;
    int num_items;
    unsigned long value;
    const char *state;

    /* Make C compiler happy. */
    (void) data;
    (void) type_data;

    ptr_client = (struct t_relay_client *)pointer;
    if (!ptr_client || !relay_client_valid (ptr_client))
        return WEECHAT_RC_OK;

    if (strcmp (signal, "typing_reset_buffer") == 0)
    {
        ptr_buffer = (struct t_gui_buffer *)signal_data;
        if (!ptr_buffer || relay_buffer_is_relay (ptr_buffer))
            return WEECHAT_RC_OK;
        relay_api_msg_send_event (
            ptr_client, "typing_buffer_reset",
            weechat_buffer_get_longlong (ptr_buffer, "id"),
            NULL, NULL);
        return WEECHAT_RC_OK;
    }

    if (!signal_data)
        return WEECHAT_RC_OK;

    items = weechat_string_split ((const char *)signal_data, ";", NULL,
                                  0, 3, &num_items);
    if (!items || (num_items != 3))
        goto end;

    if ((sscanf (items[0], "%lx", &value) != 1)
        || !value)
        goto end;
    ptr_buffer = (struct t_gui_buffer *)value;
    if (!weechat_hdata_check_pointer (
            relay_hdata_buffer,
            weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers"),
            ptr_buffer)
        || relay_buffer_is_relay (ptr_buffer)
        || !items[2][0])
        goto end;

    if (strcmp (items[1], "typing") == 0)
        state = "active";
    else if (strcmp (items[1], "paused") == 0)
        state = "paused";
    else if ((strcmp (items[1], "off") == 0)
             || (strcmp (items[1], "cleared") == 0))
        state = "done";
    else
        goto end;

    json = relay_json_new_object ();
    if (json)
    {
        relay_json_object_add (json, "nick",
                               relay_json_new_string (items[2]));
        relay_json_object_add (json, "state",
                               relay_json_new_string (state));
        relay_api_msg_send_event (
            ptr_client, "typing_nick_changed",
            weechat_buffer_get_longlong (ptr_buffer, "id"),
            "typing", json);
        relay_json_free (json);
    }

end:
    if (items)
        weechat_string_free_split (items);
    return WEECHAT_RC_OK;
}

/*
 * Callback for signals "upgrade*".
 */

int
relay_api_protocol_signal_upgrade_cb (const void *pointer, void *data,
                                      const char *signal,
                                      const char *type_data,
                                      void *signal_data)
{
    struct t_relay_client *ptr_client;

    /* Make C compiler happy. */
    (void) data;
    (void) type_data;
    (void) signal_data;

    ptr_client = (struct t_relay_client *)pointer;
    if (!ptr_client || !relay_client_valid (ptr_client))
        return WEECHAT_RC_OK;

    if ((strcmp (signal, "upgrade") == 0)
        || (strcmp (signal, "upgrade_ended") == 0)
        || (strcmp (signal, "quit") == 0))
    {
        relay_api_msg_send_event (ptr_client, signal, -1, NULL, NULL);
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "day_changed".
 */

int
relay_api_protocol_signal_day_changed_cb (const void *pointer, void *data,
                                          const char *signal,
                                          const char *type_data,
                                          void *signal_data)
{
    struct t_relay_client *ptr_client;

    /* Make C compiler happy. */
    (void) data;
    (void) type_data;
    (void) signal_data;

    ptr_client = (struct t_relay_client *)pointer;
    if (!ptr_client || !relay_client_valid (ptr_client))
        return WEECHAT_RC_OK;

    relay_api_msg_send_event (ptr_client, signal, -1, NULL, NULL);

    return WEECHAT_RC_OK;
}

/*
 * Callback for changes on config options.
 *
 * Event "option_changed" is sent with the option name and value if the option
 * exists (option added or changed), otherwise event "option_removed" is sent
 * with the option name only.
 */

int
relay_api_protocol_config_option_cb (const void *pointer, void *data,
                                     const char *option, const char *value)
{
    struct t_relay_client *ptr_client;
    struct t_config_option *ptr_option;
    struct t_relay_json *json;

    /* Make C compiler happy. */
    (void) data;
    (void) value;

    ptr_client = (struct t_relay_client *)pointer;
    if (!ptr_client || !relay_client_valid (ptr_client) || !option)
        return WEECHAT_RC_OK;

    json = relay_json_new_object ();
    if (!json)
        return WEECHAT_RC_OK;

    relay_json_object_add (json, "name", relay_json_new_string (option));

    ptr_option = weechat_config_get (option);
    if (ptr_option)
    {
        relay_json_object_add (json, "value",
                               relay_api_msg_option_value_to_json (
                                   ptr_option, 0,
                                   RELAY_API_DATA(ptr_client, sync_rgb_colors)));
    }

    relay_api_msg_send_event (ptr_client,
                              (ptr_option) ? "option_changed" : "option_removed",
                              -1,
                              "option",
                              json);

    relay_json_free (json);

    return WEECHAT_RC_OK;
}

/*
 * Callback for the OPTIONS preflight request.
 *
 * Routes:
 *   OPTIONS /api/xxx
 */

RELAY_API_PROTOCOL_CALLBACK(preflight)
{
    relay_api_msg_send_json (
        client,
        RELAY_HTTP_204_NO_CONTENT,
        "Access-Control-Allow-Methods: " RELAY_API_ALLOWED_METHODS "\r\n"
        "Access-Control-Allow-Headers: origin, content-type, accept, authorization, "
        "x-weechat-totp",
        NULL,  /* body_type */
        NULL);  /* json_body */

    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "handshake".
 *
 * Routes:
 *   POST /api/handshake
 */

RELAY_API_PROTOCOL_CALLBACK(handshake)
{
    struct t_relay_json *json_body, *json_algos, *json_algo, *json;
    const char *ptr_algo;
    char *totp_secret;
    int hash_algo_found, index_hash_algo;

    hash_algo_found = -1;

    json_body = relay_json_parse (client->http_req->body);
    if (json_body)
    {
        if (!relay_json_is_object (json_body))
        {
            relay_json_free (json_body);
            return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
        }
        json_algos = relay_json_object_get (json_body, "password_hash_algo");
        if (json_algos)
        {
            if (!relay_json_is_array (json_algos))
                goto invalid_hash_algo;
            RELAY_JSON_FOREACH(json_algo, json_algos)
            {
                ptr_algo = (relay_json_is_string (json_algo)) ?
                    relay_json_get_string (json_algo) : NULL;
                if (ptr_algo)
                {
                    index_hash_algo = relay_auth_password_hash_algo_search (ptr_algo);
                    if (index_hash_algo < 0)
                    {
                        relay_api_msg_send_error_json (
                            client,
                            RELAY_HTTP_400_BAD_REQUEST, NULL,
                            "Hash algorithm \"%s\" not found",
                            ptr_algo);
                        relay_json_free (json_body);
                        return RELAY_API_PROTOCOL_RC_OK;
                    }
                    if (index_hash_algo > hash_algo_found)
                    {
                        if (weechat_string_match_list (
                                relay_auth_password_hash_algo_name[index_hash_algo],
                                (const char **)relay_config_network_password_hash_algo_list,
                                1))
                        {
                            hash_algo_found = index_hash_algo;
                        }
                    }
                }
                else
                    goto invalid_hash_algo;
            }
        }
    }

    json = relay_json_new_object ();
    if (!json)
    {
        if (json_body)
            relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_MEMORY;
    }

    totp_secret = weechat_string_eval_expression (
        weechat_config_string (relay_config_network_totp_secret),
        NULL, NULL, NULL);

    relay_json_object_add (
        json,
        "password_hash_algo",
        (hash_algo_found >= 0) ?
        relay_json_new_string (relay_auth_password_hash_algo_name[hash_algo_found]) :
        relay_json_new_null ());
    relay_json_object_add (
        json,
        "password_hash_iterations",
        relay_json_new_number (
            weechat_config_integer (relay_config_network_password_hash_iterations)));
    relay_json_object_add (json, "totp",
                           relay_json_new_bool ((totp_secret && totp_secret[0]) ? 1 : 0));

    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "handshake", json);

    free (totp_secret);
    relay_json_free (json);
    if (json_body)
        relay_json_free (json_body);

    return RELAY_API_PROTOCOL_RC_OK;

invalid_hash_algo:
    relay_api_msg_send_error_json (
        client,
        RELAY_HTTP_400_BAD_REQUEST, NULL,
        "Invalid hash algorithm");
    relay_json_free (json_body);
    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "version".
 *
 * Routes:
 *   GET /api/version
 */

RELAY_API_PROTOCOL_CALLBACK(version)
{
    struct t_relay_json *json;
    char *version;
    long number;

    json = relay_json_new_object ();
    if (!json)
        return RELAY_API_PROTOCOL_RC_MEMORY;

    version = weechat_info_get ("version", NULL);
    relay_json_object_add (json,
                           "weechat_version", relay_json_new_string (version));
    free (version);

    version = weechat_info_get ("version_git", NULL);
    relay_json_object_add (json, "weechat_version_git",
                           relay_json_new_string (version));
    free (version);

    version = weechat_info_get ("version_number", NULL);
    if (weechat_util_parse_long (version, 10, &number))
    {
        relay_json_object_add (json,
                               "weechat_version_number",
                               relay_json_new_number (number));
    }
    free (version);

    relay_json_object_add (json, "relay_api_version",
                           relay_json_new_string (RELAY_API_VERSION_STR));
    relay_json_object_add (json,
                           "relay_api_version_number",
                           relay_json_new_number (RELAY_API_VERSION_NUMBER));

    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "version", json);

    relay_json_free (json);

    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Return value of info "language": the language of WeeChat translated
 * messages, for example "fr" or "pt_BR" ("en" if messages are not translated).
 *
 * Return NULL if not enough memory.
 */

struct t_relay_json *
relay_api_protocol_info_language (struct t_relay_client *client)
{
    struct t_relay_json *json;
    char *language;

    /* Make C compiler happy. */
    (void) client;

    language = weechat_info_get ("language", NULL);
    if (!language)
        return NULL;

    json = relay_json_new_string (language);
    free (language);

    return json;
}

/*
 * Return value of info "locale": the WeeChat locale used for translated
 * messages (JSON null if unknown).
 *
 * Return NULL if not enough memory.
 */

struct t_relay_json *
relay_api_protocol_info_locale (struct t_relay_client *client)
{
    struct t_relay_json *json;
    char *locale;

    /* Make C compiler happy. */
    (void) client;

    locale = weechat_info_get ("locale", NULL);
    json = (locale) ?
        relay_json_new_string (locale) : relay_json_new_null ();
    free (locale);

    return json;
}

/*
 * Callback for resource "info".
 *
 * Routes:
 *   GET /api/info
 *   GET /api/info/{info_name}
 */

RELAY_API_PROTOCOL_CALLBACK(info)
{
    struct t_relay_json *json, *json_info, *json_value;
    const char *ptr_name;
    int i;

    if (client->http_req->num_path_items < 3)
    {
        /* List of infos (only names and descriptions, no value). */
        json = relay_json_new_array ();
        if (!json)
            return RELAY_API_PROTOCOL_RC_MEMORY;
        for (i = 0; relay_api_protocol_infos[i].name; i++)
        {
            json_info = relay_json_new_object ();
            if (!json_info)
            {
                relay_json_free (json);
                return RELAY_API_PROTOCOL_RC_MEMORY;
            }
            relay_json_object_add (
                json_info, "name",
                relay_json_new_string (relay_api_protocol_infos[i].name));
            relay_json_object_add (
                json_info, "description",
                relay_json_new_string (relay_api_protocol_infos[i].description));
            relay_json_array_add (json, json_info);
        }
        relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "infos",
                                 json);
        relay_json_free (json);
        return RELAY_API_PROTOCOL_RC_OK;
    }

    /* Value of a single info. */
    ptr_name = client->http_req->path_items[2];
    if (!ptr_name)
        return RELAY_API_PROTOCOL_RC_MEMORY;
    for (i = 0; relay_api_protocol_infos[i].name; i++)
    {
        if (strcmp (relay_api_protocol_infos[i].name, ptr_name) == 0)
            break;
    }
    if (!relay_api_protocol_infos[i].name)
    {
        relay_api_msg_send_error_json (client, RELAY_HTTP_404_NOT_FOUND, NULL,
                                       "Info \"%s\" not found", ptr_name);
        return RELAY_API_PROTOCOL_RC_OK;
    }

    json_value = (relay_api_protocol_infos[i].callback) (client);
    if (!json_value)
        return RELAY_API_PROTOCOL_RC_MEMORY;

    json = relay_json_new_object ();
    if (!json)
    {
        relay_json_free (json_value);
        return RELAY_API_PROTOCOL_RC_MEMORY;
    }
    relay_json_object_add (json, "name",
                           relay_json_new_string (relay_api_protocol_infos[i].name));
    if (!relay_json_object_add (json, "value", json_value))
    {
        relay_json_free (json_value);
        relay_json_free (json);
        return RELAY_API_PROTOCOL_RC_MEMORY;
    }

    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "info", json);
    relay_json_free (json);
    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "buffers".
 *
 * Routes:
 *   GET /api/buffers
 *   GET /api/buffers/{buffer_id}
 *   GET /api/buffers/{buffer_id}/lines
 *   GET /api/buffers/{buffer_id}/lines/{line_id}
 *   GET /api/buffers/{buffer_id}/nicks
 *   GET /api/buffers/{buffer_name}
 *   GET /api/buffers/{buffer_name}/lines
 *   GET /api/buffers/{buffer_name}/lines/{line_id}
 *   GET /api/buffers/{buffer_name}/nicks
 */

RELAY_API_PROTOCOL_CALLBACK(buffers)
{
    struct t_relay_json *json;
    struct t_gui_buffer *ptr_buffer;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;
    long lines, lines_free;
    long long line_id;
    int colors, filtered, nicks, rgb_colors;
    const char *ptr_colors, *ptr_filtered;

    json = NULL;

    ptr_buffer = NULL;
    if (client->http_req->num_path_items > 2)
    {
        ptr_buffer = relay_api_protocol_search_buffer_id_name (
            client->http_req->path_items[2]);
        if (!ptr_buffer)
        {
            relay_api_msg_send_error_json (client, RELAY_HTTP_404_NOT_FOUND, NULL,
                                           "Buffer \"%s\" not found",
                                           client->http_req->path_items[2]);
            return RELAY_API_PROTOCOL_RC_OK;
        }
    }

    if (!relay_http_get_param_boolean (client->http_req, "nicks", 0, &nicks))
    {
        relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST, NULL,
                                       "Invalid parameter \"%s\"",
                                       "nicks");
        return RELAY_API_PROTOCOL_RC_OK;
    }
    colors = RELAY_API_COLORS_ANSI;
    ptr_colors = weechat_hashtable_get (client->http_req->params, "colors");
    if (ptr_colors)
    {
        colors = relay_api_search_colors (ptr_colors);
        if (colors < 0)
        {
            relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST, NULL,
                                           "Invalid parameter \"%s\"",
                                           "colors");
            return RELAY_API_PROTOCOL_RC_OK;
        }
    }
    filtered = RELAY_API_FILTERED_INCLUDE;
    ptr_filtered = weechat_hashtable_get (client->http_req->params, "filtered");
    if (ptr_filtered)
    {
        filtered = relay_api_search_filtered (ptr_filtered);
        if (filtered < 0)
        {
            relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST, NULL,
                                           "Invalid parameter \"%s\"",
                                           "filtered");
            return RELAY_API_PROTOCOL_RC_OK;
        }
    }
    if (!relay_http_get_param_boolean (client->http_req, "rgb_colors", 0,
                                       &rgb_colors))
    {
        relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST, NULL,
                                       "Invalid parameter \"%s\"",
                                       "rgb_colors");
        return RELAY_API_PROTOCOL_RC_OK;
    }

    if (client->http_req->num_path_items > 3)
    {
        /* sub-resource of buffers */
        if (strcmp (client->http_req->path_items[3], "lines") == 0)
        {
            if (client->http_req->num_path_items > 4)
            {
                if (weechat_util_parse_longlong (client->http_req->path_items[4], 10, &line_id))
                    ptr_line = weechat_line_search_by_id (ptr_buffer, line_id);
                else
                    ptr_line = NULL;
                ptr_line_data = (ptr_line) ?
                    weechat_hdata_pointer (relay_hdata_line, ptr_line, "data") : NULL;
                if (!ptr_line_data)
                {
                    relay_api_msg_send_error_json (client, RELAY_HTTP_404_NOT_FOUND, NULL,
                                                   "Line \"%s\" not found in buffer \"%s\"",
                                                   client->http_req->path_items[4],
                                                   client->http_req->path_items[2]);
                    return RELAY_API_PROTOCOL_RC_OK;
                }
                json = relay_api_msg_line_data_to_json (ptr_line_data, colors,
                                                        rgb_colors);
                if (json)
                {
                    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL,
                                             "line", json);
                }
            }
            else
            {
                if (!relay_http_get_param_long (client->http_req, "lines", LONG_MAX, &lines))
                {
                    relay_api_msg_send_error_json (
                        client,
                        RELAY_HTTP_400_BAD_REQUEST,
                        NULL,
                        "Invalid query string parameter \"%s\"",
                        "lines");
                    return RELAY_API_PROTOCOL_RC_OK;
                }
                json = relay_api_msg_lines_to_json (ptr_buffer, lines,
                                                    filtered, colors,
                                                    rgb_colors);
                if (json)
                {
                    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL,
                                             "lines", json);
                }
            }
        }
        else if (strcmp (client->http_req->path_items[3], "nicks") == 0)
        {
            json = relay_api_msg_nick_group_to_json (
                weechat_hdata_pointer (relay_hdata_buffer,
                                       ptr_buffer, "nicklist_root"),
                colors, rgb_colors);
            if (json)
            {
                relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL,
                                         "nick_group", json);
            }
        }
        else
        {
            relay_api_msg_send_error_json (
                client, RELAY_HTTP_404_NOT_FOUND, NULL,
                "Sub-resource of buffers not found: \"%s\"",
                client->http_req->path_items[3]);
            return RELAY_API_PROTOCOL_RC_OK;
        }
    }
    else
    {
        if (!relay_http_get_param_long (client->http_req, "lines", 0L, &lines))
        {
            relay_api_msg_send_error_json (
                client,
                RELAY_HTTP_400_BAD_REQUEST,
                NULL,
                "Invalid query string parameter \"%s\"",
                "lines");
            return RELAY_API_PROTOCOL_RC_OK;
        }
        if (!relay_http_get_param_long (client->http_req,
                                        "lines_free",
                                        (lines == 0) ? 0 : LONG_MAX,
                                        &lines_free))
        {
            relay_api_msg_send_error_json (
                client,
                RELAY_HTTP_400_BAD_REQUEST,
                NULL,
                "Invalid query string parameter \"%s\"",
                "lines_free");
            return RELAY_API_PROTOCOL_RC_OK;
        }
        if (ptr_buffer)
        {
            json = relay_api_msg_buffer_to_json (ptr_buffer, lines, lines_free,
                                                 filtered, nicks, colors,
                                                 rgb_colors);
            if (json)
            {
                relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL,
                                         "buffer", json);
            }
        }
        else
        {
            json = relay_json_new_array ();
            if (!json)
                return RELAY_API_PROTOCOL_RC_MEMORY;
            ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer,
                                                 "gui_buffers");
            while (ptr_buffer)
            {
                relay_json_array_add (
                    json,
                    relay_api_msg_buffer_to_json (ptr_buffer, lines, lines_free,
                                                  filtered, nicks, colors,
                                                  rgb_colors));
                ptr_buffer = weechat_hdata_move (relay_hdata_buffer, ptr_buffer, 1);
            }
            if (json)
            {
                relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL,
                                         "buffers", json);
            }
        }
    }

    if (!json)
        return RELAY_API_PROTOCOL_RC_MEMORY;

    relay_json_free (json);

    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "hotlist".
 *
 * Routes:
 *   GET /api/hotlist
 */

RELAY_API_PROTOCOL_CALLBACK(hotlist)
{
    struct t_relay_json *json;
    struct t_gui_hotlist *ptr_hotlist;

    json = relay_json_new_array ();
    if (!json)
        return RELAY_API_PROTOCOL_RC_MEMORY;

    ptr_hotlist = weechat_hdata_get_list (relay_hdata_hotlist, "gui_hotlist");
    while (ptr_hotlist)
    {
        relay_json_array_add (
            json,
            relay_api_msg_hotlist_to_json (ptr_hotlist));
        ptr_hotlist = weechat_hdata_move (relay_hdata_hotlist, ptr_hotlist, 1);
    }

    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "hotlist", json);
    relay_json_free (json);
    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "scripts".
 *
 * Routes:
 *   GET /api/scripts
 */

RELAY_API_PROTOCOL_CALLBACK(scripts)
{
    struct t_relay_json *json;
    char *info_languages, **languages, hdata_name[256], *pos;
    int num_languages, i;
    struct t_hdata *ptr_hdata;
    void *ptr_script;

    json = relay_json_new_array ();
    if (!json)
        return RELAY_API_PROTOCOL_RC_MEMORY;

    info_languages = weechat_info_get ("script_languages", NULL);
    if (info_languages)
    {
        languages = weechat_string_split (info_languages, ",", NULL,
                                          WEECHAT_STRING_SPLIT_STRIP_LEFT
                                          | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                          | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                          0, &num_languages);
        if (languages)
        {
            for (i = 0; i < num_languages; i++)
            {
                pos = strchr (languages[i], ':');
                if (pos)
                {
                    pos[0] = '\0';
                    snprintf (hdata_name, sizeof (hdata_name),
                              "%s_script", languages[i]);
                    ptr_hdata = weechat_hdata_get (hdata_name);
                    ptr_script = weechat_hdata_get_list (ptr_hdata, "scripts");
                    while (ptr_script)
                    {
                        relay_json_array_add (
                            json,
                            relay_api_msg_script_to_json (ptr_hdata, ptr_script, pos + 1));
                        ptr_script = weechat_hdata_move (ptr_hdata, ptr_script, 1);
                    }
                }
            }
            weechat_string_free_split (languages);
        }
        free (info_languages);
    }

    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "scripts", json);
    relay_json_free (json);
    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "options".
 *
 * Routes:
 *   GET /api/options/{option_name}
 */

RELAY_API_PROTOCOL_CALLBACK(options)
{
    struct t_relay_json *json;
    struct t_config_option *ptr_option;
    int rgb_colors;

    if (!relay_http_get_param_boolean (client->http_req, "rgb_colors", 0,
                                       &rgb_colors))
    {
        relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST, NULL,
                                       "Invalid parameter \"%s\"",
                                       "rgb_colors");
        return RELAY_API_PROTOCOL_RC_OK;
    }

    ptr_option = weechat_config_get (client->http_req->path_items[2]);
    if (!ptr_option)
    {
        relay_api_msg_send_error_json (client, RELAY_HTTP_404_NOT_FOUND, NULL,
                                       "Option \"%s\" not found",
                                       client->http_req->path_items[2]);
        return RELAY_API_PROTOCOL_RC_OK;
    }

    json = relay_api_msg_option_to_json (ptr_option, rgb_colors);
    if (!json)
        return RELAY_API_PROTOCOL_RC_MEMORY;

    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "option", json);
    relay_json_free (json);
    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "input".
 *
 * Routes:
 *   POST /api/input
 */

RELAY_API_PROTOCOL_CALLBACK(input)
{
    struct t_relay_json *json_body, *json_command;
    const char *ptr_command, *ptr_commands;
    int rc;
    struct t_gui_buffer *ptr_buffer;
    struct t_hashtable *options;
    char str_delay[32];

    json_body = relay_json_parse (client->http_req->body);
    if (!json_body)
        return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    if (!relay_json_is_object (json_body))
    {
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    }

    /* Get buffer either by name or by id. */
    rc = relay_api_protocol_get_request_buffer (client, json_body, &ptr_buffer);
    if (rc <= 0)
    {
        relay_json_free (json_body);
        return (rc == 0) ?
            RELAY_API_PROTOCOL_RC_OK : RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    }

    json_command = relay_json_object_get (json_body, "command");
    if (!relay_json_is_string (json_command))

    {
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    }

    ptr_command = relay_json_get_string (json_command);
    if (!ptr_command)
    {
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    }

    options = weechat_hashtable_new (8,
                                     WEECHAT_HASHTABLE_STRING,
                                     WEECHAT_HASHTABLE_STRING,
                                     NULL, NULL);
    if (!options)
    {
        relay_api_msg_send_error_json (client,
                                       RELAY_HTTP_503_SERVICE_UNAVAILABLE,
                                       NULL,
                                       RELAY_HTTP_ERROR_OUT_OF_MEMORY);
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_OK;
    }

    ptr_commands = weechat_config_string (relay_config_network_commands);
    if (ptr_commands && ptr_commands[0])
        weechat_hashtable_set (options, "commands", ptr_commands);

    /*
     * Delay the execution of command after we go back in the WeeChat
     * main loop, so that it is not executed while the data received from
     * the client is being processed.
     */
    snprintf (str_delay, sizeof (str_delay),
              "%d", relay_api_protocol_command_delay);
    weechat_hashtable_set (options, "delay", str_delay);

    /* Execute the command, with the delay. */
    weechat_command_options (ptr_buffer, ptr_command, options);

    weechat_hashtable_free (options);
    relay_json_free (json_body);

    relay_api_msg_send_json (client, RELAY_HTTP_204_NO_CONTENT, NULL, NULL, NULL);

    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "typing".
 *
 * Routes:
 *   POST /api/typing
 */

RELAY_API_PROTOCOL_CALLBACK(typing)
{
    struct t_relay_json *json_body, *json_state;
    const char *ptr_state, *signal;
    int rc;
    struct t_gui_buffer *ptr_buffer;

    json_body = relay_json_parse (client->http_req->body);
    if (!json_body || !relay_json_is_object (json_body))
        goto bad_request;

    /* Get buffer either by name or by id. */
    rc = relay_api_protocol_get_request_buffer (client, json_body, &ptr_buffer);
    if (rc == 0)
    {
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_OK;
    }
    if (rc < 0)
        goto bad_request;

    json_state = relay_json_object_get (json_body, "state");
    if (!relay_json_is_string (json_state))
        goto bad_request;
    ptr_state = relay_json_get_string (json_state);
    if (strcmp (ptr_state, "active") == 0)
        signal = "typing_self_typing";
    else if (strcmp (ptr_state, "paused") == 0)
        signal = "typing_self_paused";
    else if (strcmp (ptr_state, "done") == 0)
        signal = "typing_self_cleared";
    else if (strcmp (ptr_state, "sent") == 0)
        signal = "typing_self_sent";
    else
        goto bad_request;

    weechat_hook_signal_send (signal, WEECHAT_HOOK_SIGNAL_POINTER, ptr_buffer);
    relay_json_free (json_body);
    relay_api_msg_send_json (client, RELAY_HTTP_204_NO_CONTENT, NULL, NULL, NULL);
    return RELAY_API_PROTOCOL_RC_OK;

bad_request:
    if (json_body)
        relay_json_free (json_body);
    return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
}

/*
 * Callback for resource "completion".
 *
 * Routes:
 *   POST /api/completion
 */

RELAY_API_PROTOCOL_CALLBACK(completion)
{
    struct t_relay_json *json_response, *json_body;
    struct t_relay_json *json_command, *json_position;
    const char *ptr_command;
    long long number;
    int rc, position;
    struct t_gui_completion *ptr_completion;
    struct t_gui_buffer *ptr_buffer;

    json_body = relay_json_parse (client->http_req->body);
    if (!json_body)
        return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    if (!relay_json_is_object(json_body))
    {
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    }

    /* Get buffer either by name or by id. */
    rc = relay_api_protocol_get_request_buffer (client, json_body, &ptr_buffer);
    if (rc <= 0)
    {
        relay_json_free (json_body);
        return (rc == 0) ?
            RELAY_API_PROTOCOL_RC_OK : RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    }

    /* Get command and position (optional) from input json object. */
    json_command = relay_json_object_get (json_body, "command");
    if (relay_json_is_string (json_command))
    {
        ptr_command = relay_json_get_string (json_command);
    }
    else
    {
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
    }
    json_position = relay_json_object_get (json_body, "position");
    if (json_position)
    {
        if (relay_json_get_number (json_position, &number))
        {
            position = number;
        }
        else
        {
            relay_json_free (json_body);
            return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
        }
    }
    else
    {
        position = strlen (ptr_command);
    }

    /* Perform completion. */
    ptr_completion = weechat_completion_new (ptr_buffer);
    if (!ptr_completion)
    {
        relay_json_free (json_body);
        return RELAY_API_PROTOCOL_RC_MEMORY;
    }

    /*
     * Ignore the return code, as 0 may indicate that completion "null" was used
     * (that means no completion context found).
     */
    (void) weechat_completion_search (ptr_completion, ptr_command, position, 1);

    /* Create response. */
    json_response = relay_api_msg_completion_to_json (ptr_completion);
    relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "completion",
                             json_response);

    relay_json_free (json_response);
    relay_json_free (json_body);
    weechat_completion_free (ptr_completion);

    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "ping".
 *
 * Routes:
 *   POST /api/ping
 */

RELAY_API_PROTOCOL_CALLBACK(ping)
{
    struct t_relay_json *json, *json_body, *json_data;
    const char *ptr_data;

    ptr_data = NULL;
    json_body = relay_json_parse (client->http_req->body);
    if (json_body)
    {
        if (!relay_json_is_object (json_body))
        {
            relay_json_free (json_body);
            return RELAY_API_PROTOCOL_RC_BAD_REQUEST;
        }
        json_data = relay_json_object_get (json_body, "data");
        if (relay_json_is_string (json_data))
            ptr_data = relay_json_get_string (json_data);
    }

    if (ptr_data)
    {
        json = relay_json_new_object ();
        if (!json)
        {
            relay_json_free (json_body);
            return RELAY_API_PROTOCOL_RC_MEMORY;
        }
        relay_json_object_add (
            json, "data", relay_json_new_string ((ptr_data) ? ptr_data : ""));
        relay_api_msg_send_json (client, RELAY_HTTP_200_OK, NULL, "ping", json);
        relay_json_free (json);
    }
    else
    {
        relay_api_msg_send_json (client, RELAY_HTTP_204_NO_CONTENT, NULL, NULL, NULL);
    }

    if (json_body)
        relay_json_free (json_body);

    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Callback for resource "sync".
 *
 * Routes:
 *   POST /api/sync
 */

RELAY_API_PROTOCOL_CALLBACK(sync)
{
    struct t_relay_json *json_body, *json_sync, *json_nicks, *json_input;
    struct t_relay_json *json_typing;
    struct t_relay_json *json_notify_only, *json_filtered_lines, *json_colors;
    struct t_relay_json *json_options, *json_option, *json_rgb_colors;
    int count;

    if (client->websocket != RELAY_CLIENT_WEBSOCKET_READY)
    {
        relay_api_msg_send_error_json (
            client,
            RELAY_HTTP_403_FORBIDDEN,
            NULL,
            "Sync resource is available only with a websocket connection");
        return RELAY_API_PROTOCOL_RC_OK;
    }

    RELAY_API_DATA(client, sync_enabled) = 1;
    RELAY_API_DATA(client, sync_nicks) = 1;
    RELAY_API_DATA(client, sync_input) = 1;
    RELAY_API_DATA(client, sync_typing) = 0;
    RELAY_API_DATA(client, sync_notify_only) = 0;
    RELAY_API_DATA(client, sync_filtered_lines) = 1;
    RELAY_API_DATA(client, sync_colors) = RELAY_API_COLORS_ANSI;
    RELAY_API_DATA(client, sync_rgb_colors) = 0;

    /* Hooks on options must be removed before options are freed. */
    relay_api_unhook_signals (client);
    relay_api_free_sync_options (client);

    json_body = relay_json_parse (client->http_req->body);
    if (json_body)
    {
        json_sync = relay_json_object_get (json_body, "sync");
        if (relay_json_is_bool (json_sync))
            RELAY_API_DATA(client, sync_enabled) = (relay_json_is_true (json_sync)) ? 1 : 0;
        json_nicks = relay_json_object_get (json_body, "nicks");
        if (relay_json_is_bool (json_nicks))
            RELAY_API_DATA(client, sync_nicks) = (relay_json_is_true (json_nicks)) ? 1 : 0;
        json_input = relay_json_object_get (json_body, "input");
        if (relay_json_is_bool (json_input))
            RELAY_API_DATA(client, sync_input) = (relay_json_is_true (json_input)) ? 1 : 0;
        json_typing = relay_json_object_get (json_body, "typing");
        if (relay_json_is_bool (json_typing))
            RELAY_API_DATA(client, sync_typing) = (relay_json_is_true (json_typing)) ? 1 : 0;
        json_notify_only = relay_json_object_get (json_body, "notify_only");
        if (relay_json_is_bool (json_notify_only))
            RELAY_API_DATA(client, sync_notify_only) = (relay_json_is_true (json_notify_only)) ? 1 : 0;
        json_filtered_lines = relay_json_object_get (json_body, "filtered_lines");
        if (relay_json_is_bool (json_filtered_lines))
            RELAY_API_DATA(client, sync_filtered_lines) = (relay_json_is_true (json_filtered_lines)) ? 1 : 0;
        json_colors = relay_json_object_get (json_body, "colors");
        if (relay_json_is_string (json_colors))
        {
            RELAY_API_DATA(client, sync_colors) = relay_api_search_colors (
                relay_json_get_string (json_colors));
            if (RELAY_API_DATA(client, sync_colors) < 0)
                RELAY_API_DATA(client, sync_colors) = RELAY_API_COLORS_ANSI;
        }
        json_options = relay_json_object_get (json_body, "options");
        if (relay_json_is_array (json_options))
        {
            /* Read only the first items, the others are ignored. */
            count = 0;
            RELAY_JSON_FOREACH(json_option, json_options)
            {
                if (count >= RELAY_API_SYNC_MAX_OPTIONS)
                    break;
                relay_api_add_sync_option (
                    client, relay_json_get_string (json_option));
                count++;
            }
        }
        json_rgb_colors = relay_json_object_get (json_body, "rgb_colors");
        if (relay_json_is_bool (json_rgb_colors))
        {
            RELAY_API_DATA(client, sync_rgb_colors) =
                (relay_json_is_true (json_rgb_colors)) ? 1 : 0;
        }
    }

    /*
     * Hooks are created again because they depend on "notify_only"
     * and "options".
     */
    if (RELAY_API_DATA(client, sync_enabled))
        relay_api_hook_signals (client);

    relay_api_msg_send_json (client, RELAY_HTTP_204_NO_CONTENT, NULL, NULL, NULL);

    if (json_body)
        relay_json_free (json_body);

    return RELAY_API_PROTOCOL_RC_OK;
}

/*
 * Read one request from client.
 */

void
relay_api_protocol_recv_json_request (struct t_relay_client *client,
                                      struct t_relay_json *json)
{
    struct t_relay_json *json_request, *json_request_id, *json_body;
    const char *ptr_request_id;
    char *string_body;
    int length;

    relay_http_request_reinit (client->http_req);

    json_request_id = relay_json_object_get (json, "request_id");
    if (json_request_id
        && !relay_json_is_string (json_request_id)
        && !relay_json_is_null (json_request_id))
    {
        goto error;
    }
    ptr_request_id = relay_json_get_string (json_request_id);
    free (client->http_req->id);
    client->http_req->id = NULL;
    client->http_req->id = (ptr_request_id) ? strdup (ptr_request_id) : NULL;

    json_request = relay_json_object_get (json, "request");
    if (!relay_json_is_string (json_request))
        goto error;

    if (!relay_http_parse_method_path (client->http_req,
                                       relay_json_get_string (json_request)))
    {
        goto error;
    }

    json_body = relay_json_object_get (json, "body");
    if (json_body)
    {
        if (!relay_json_is_object (json_body))
            goto error;
        string_body = relay_json_print (json_body);
        if (string_body)
        {
            length = strlen (string_body);
            client->http_req->body = malloc (length + 1);
            if (client->http_req->body)
            {
                memcpy (client->http_req->body, string_body, length + 1);
                client->http_req->content_length = length;
                client->http_req->body_size = length;
            }
            free (string_body);
        }
    }

    relay_api_protocol_recv_http (client);

    return;

error:
    relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST,
                                   NULL, RELAY_HTTP_ERROR_BAD_REQUEST);
}

/*
 * Read JSON string from a client: when connected via websocket (persistent
 * connection), the client is sending JSON data as a request, which is
 * converted to HTTP request by this function, before calling the function
 * relay_api_protocol_recv_http.
 *
 * Example of JSON received:
 *
 * {
 *     "request": "POST /api/input",
 *     "body": {
 *         "buffer_name": "irc.libera.#weechat",
 *         "command": "hello!"
 *     }
 * }
 *
 * It is converted to an HTTP request which could have been:
 *
 * POST /api/input HTTP/1.1
 * Content-Length: 58
 * Content-Type: application/json
 *
 * {"buffer_name": "irc.libera.#weechat","command": "hello!"}
 *
 * The JSON can also be an array of requests, for example to fetch all buffers
 * data and synchronize at same time:
 *
 * [
 *     {
 *         "request": "GET /api/buffers?lines=-1000&nicks=true&colors=weechat",
 *         "request_id": "initial_sync"
 *     },
 *     {
 *         "request": "POST /api/sync",
 *         "body": {
 *             "colors":"weechat"
 *         }
 *     }
 * ]
 */

void
relay_api_protocol_recv_json (struct t_relay_client *client, const char *json)
{
    struct t_relay_json *json_obj, *json_request;

    json_obj = relay_json_parse (json);
    if (!json_obj)
    {
        relay_http_request_reinit (client->http_req);
        relay_api_msg_send_error_json (
            client,
            RELAY_HTTP_400_BAD_REQUEST,
            NULL,
            RELAY_HTTP_ERROR_BAD_REQUEST ": invalid JSON");
        return;
    }

    if (relay_json_is_array (json_obj))
    {
        if (relay_json_array_size (json_obj) > RELAY_API_MAX_REQUESTS)
        {
            relay_http_request_reinit (client->http_req);
            relay_api_msg_send_error_json (
                client,
                RELAY_HTTP_400_BAD_REQUEST,
                NULL,
                RELAY_HTTP_ERROR_BAD_REQUEST ": too many requests "
                "(max: %d)",
                RELAY_API_MAX_REQUESTS);
        }
        else
        {
            RELAY_JSON_FOREACH(json_request, json_obj)
            {
                relay_api_protocol_recv_json_request (client, json_request);
            }
        }
    }
    else
    {
        relay_api_protocol_recv_json_request (client, json_obj);
    }

    relay_json_free (json_obj);
}

/*
 * Read a HTTP request from a client.
 */

void
relay_api_protocol_recv_http (struct t_relay_client *client)
{
    int i, num_args, match_method, match_resource;
    char str_error[1024];
    enum t_relay_api_protocol_rc return_code;
    struct t_relay_api_protocol_cb protocol_cb[] = {
        /* method,   resource,     auth, args,   callback                */
        /*                               min,max                         */
        { "OPTIONS", "*",          0,    0, -1,  RELAY_API_CB(preflight)  },
        { "POST",    "handshake",  0,    0,  0,  RELAY_API_CB(handshake)  },
        { "GET",     "version",    1,    0,  0,  RELAY_API_CB(version)    },
        { "GET",     "info",       1,    0,  1,  RELAY_API_CB(info)       },
        { "GET",     "buffers",    1,    0,  3,  RELAY_API_CB(buffers)    },
        { "GET",     "hotlist",    1,    0,  3,  RELAY_API_CB(hotlist)    },
        { "GET",     "scripts",    1,    0,  0,  RELAY_API_CB(scripts)    },
        { "GET",     "options",    1,    1,  1,  RELAY_API_CB(options)    },
        { "POST",    "input",      1,    0,  0,  RELAY_API_CB(input)      },
        { "POST",    "typing",     1,    0,  0,  RELAY_API_CB(typing)     },
        { "POST",    "completion", 1,    0,  0,  RELAY_API_CB(completion) },
        { "POST",    "ping",       1,    0,  0,  RELAY_API_CB(ping)       },
        { "POST",    "sync",       1,    0,  0,  RELAY_API_CB(sync)       },
        { NULL,      NULL,         0,    0,  0,  NULL                     },
    };

    if (!client->http_req || RELAY_STATUS_HAS_ENDED(client->status))
        return;

    /* Display debug message. */
    if (weechat_relay_plugin->debug >= 2)
    {
        weechat_printf (NULL,
                        "%s: recv from client %s%s%s: \"%s %s\", body: \"%s\"",
                        RELAY_PLUGIN_NAME,
                        RELAY_COLOR_CHAT_CLIENT,
                        client->desc,
                        RELAY_COLOR_CHAT,
                        client->http_req->method,
                        client->http_req->path,
                        client->http_req->body);
    }

    if ((client->http_req->num_path_items < 2)
        || !client->http_req->path_items
        || !client->http_req->path_items[0]
        || !client->http_req->path_items[1]
        || (strcmp (client->http_req->path_items[0], "api") != 0))
    {
        goto resource_not_found;
    }

    num_args = client->http_req->num_path_items - 2;

    for (i = 0; protocol_cb[i].resource; i++)
    {
        match_method = (strcmp (protocol_cb[i].method, client->http_req->method) == 0);

        match_resource = ((strcmp (protocol_cb[i].resource, "*") == 0)
                          || (strcmp (protocol_cb[i].resource, client->http_req->path_items[1]) == 0));

        if (!match_method && (strcmp (protocol_cb[i].resource, "*") != 0) && match_resource)
            goto error_method_not_allowed;

        if (!match_method || !match_resource)
            continue;

        if (protocol_cb[i].auth_required
            && (client->status != RELAY_STATUS_CONNECTED)
            && !relay_http_check_auth (client))
        {
            relay_client_set_status (client, RELAY_STATUS_AUTH_FAILED);
            return;
        }

        if (num_args < protocol_cb[i].min_args)
        {
            if (weechat_relay_plugin->debug >= 1)
            {
                weechat_printf (
                    NULL,
                    _("%s%s: too few arguments received from client "
                      "%s%s%s for resource \"%s\" "
                      "(received: %d, expected: at least %d)"),
                    weechat_prefix ("error"),
                    RELAY_PLUGIN_NAME,
                    RELAY_COLOR_CHAT_CLIENT,
                    client->desc,
                    RELAY_COLOR_CHAT,
                    client->http_req->path_items[1],
                    num_args,
                    protocol_cb[i].min_args);
            }
            snprintf (str_error, sizeof (str_error),
                      "%s: not enough path parameters (min: %d)",
                      RELAY_HTTP_ERROR_BAD_REQUEST,
                      protocol_cb[i].min_args);
            relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST,
                                           NULL, str_error);
            goto error;
        }

        if ((protocol_cb[i].max_args >= 0)
            && (num_args > protocol_cb[i].max_args))
        {
            if (weechat_relay_plugin->debug >= 1)
            {
                weechat_printf (
                    NULL,
                    _("%s%s: too many arguments received from client "
                      "%s%s%s for resource \"%s\" "
                      "(received: %d, expected: at most %d)"),
                    weechat_prefix ("error"),
                    RELAY_PLUGIN_NAME,
                    RELAY_COLOR_CHAT_CLIENT,
                    client->desc,
                    RELAY_COLOR_CHAT,
                    client->http_req->path_items[1],
                    num_args,
                    protocol_cb[i].max_args);
            }
            snprintf (str_error, sizeof (str_error),
                      "%s: too many path parameters (max: %d)",
                      RELAY_HTTP_ERROR_BAD_REQUEST,
                      protocol_cb[i].max_args);
            relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST,
                                           NULL, str_error);
            goto error;
        }

        return_code = (protocol_cb[i].cmd_function) (client);
        switch (return_code)
        {
            case RELAY_API_PROTOCOL_RC_OK:
                return;
            case RELAY_API_PROTOCOL_RC_BAD_REQUEST:
                goto error_bad_request;
                break;
            case RELAY_API_PROTOCOL_RC_MEMORY:
                goto error_memory;
                break;
            case RELAY_NUM_API_PROTOCOL_RC:
                break;
        }
    }

resource_not_found:
    if (!client->http_req->method
        || ((strcmp (client->http_req->method, "GET") != 0)
            && (strcmp (client->http_req->method, "POST") != 0)
            && (strcmp (client->http_req->method, "PUT") != 0)
            && (strcmp (client->http_req->method, "DELETE") != 0)))
    {
        goto error_method_not_allowed;
    }
    else
    {
        goto error_not_found;
    }

error_bad_request:
    relay_api_msg_send_error_json (client, RELAY_HTTP_400_BAD_REQUEST,
                                   NULL, RELAY_HTTP_ERROR_BAD_REQUEST);
    goto error;

error_not_found:
    relay_api_msg_send_error_json (client, RELAY_HTTP_404_NOT_FOUND,
                                   NULL, RELAY_HTTP_ERROR_NOT_FOUND);
    goto error;

error_method_not_allowed:
    relay_api_msg_send_error_json (client, RELAY_HTTP_405_METHOD_NOT_ALLOWED,
                                   "Allow: " RELAY_API_ALLOWED_METHODS,
                                   RELAY_HTTP_ERROR_METHOD_NOT_ALLOWED);
    goto error;

error_memory:
    relay_api_msg_send_error_json (client, RELAY_HTTP_503_SERVICE_UNAVAILABLE,
                                   NULL, RELAY_HTTP_ERROR_OUT_OF_MEMORY);
    goto error;

error:
    if (weechat_relay_plugin->debug >= 1)
    {
        if (client->http_req->method && client->http_req->path)
        {
            weechat_printf (NULL,
                            _("%s%s: failed to execute route \"%s %s\" "
                              "for client %s%s%s"),
                            weechat_prefix ("error"),
                            RELAY_PLUGIN_NAME,
                            client->http_req->method,
                            client->http_req->path,
                            RELAY_COLOR_CHAT_CLIENT,
                            client->desc,
                            RELAY_COLOR_CHAT);
        }
        else
        {
            weechat_printf (NULL,
                            _("%s%s: invalid data received from client %s%s%s"),
                            weechat_prefix ("error"),
                            RELAY_PLUGIN_NAME,
                            RELAY_COLOR_CHAT_CLIENT,
                            client->desc,
                            RELAY_COLOR_CHAT);
        }
    }
}
