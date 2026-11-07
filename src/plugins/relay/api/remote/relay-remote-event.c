/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Process events received from relay remote */

#include <stdlib.h>
#include <limits.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <gcrypt.h>
#include <gnutls/gnutls.h>

#include "../../../weechat-plugin.h"
#include "../../relay.h"
#include "../../relay-auth.h"
#include "../../relay-buffer.h"
#include "../../relay-config.h"
#include "../../relay-http.h"
#include "../../relay-json.h"
#include "../../relay-raw.h"
#include "../../relay-remote.h"
#include "../../relay-websocket.h"
#include "../relay-api.h"
#include "relay-remote-event.h"
#include "relay-remote-network.h"

#define JSON_GET_NUM(__json, __var, __default)                     \
    json_obj = relay_json_object_get (__json, #__var);             \
    if (relay_json_get_number (json_obj, &json_number))            \
        __var = json_number;                                       \
    else                                                           \
        __var = __default;

#define JSON_GET_STR(__json, __var)                                \
    json_obj = relay_json_object_get (__json, #__var);             \
    __var = relay_json_get_string (json_obj);

#define JSON_GET_BOOL(__json, __var, __default)                    \
    json_obj = relay_json_object_get (__json, #__var);             \
    if (relay_json_is_bool (json_obj))                             \
        __var = relay_json_is_true (json_obj) ? 1 : 0;             \
    else                                                           \
        __var = __default;


/*
 * Check if a line in a buffer has been marked read on the remote.
 *
 * The read status is given by two local variables set with the buffer received
 * from the remote:
 *   - "relay_remote_last_read_line_id": identifier of the last line read, or -1
 *     if there is no read marker in the buffer
 *   - "relay_remote_first_line_not_read": "1" if the read marker is before the
 *     first line
 *
 * So when there is no read marker, all the lines received have been read on the
 * remote, unless the marker is before the first line (nothing read).
 *
 * This is never the case on buffers with free content, where the identifier of
 * a line is its number ("y") and not the date of print: it can not be compared
 * with the identifier of the last read line.
 *
 * Return:
 *   1: line has been read on the remote
 *   0: line has not been read on the remote
 */

int
relay_remote_event_line_is_already_read (struct t_gui_buffer *buffer,
                                         long long line_id)
{
    const char *ptr_last_read_line_id, *ptr_first_line_not_read;
    long long last_read_line_id;

    if (!buffer || (line_id < 0))
        return 0;

    if (weechat_strcmp (weechat_buffer_get_string (buffer, "type"),
                        "free") == 0)
    {
        return 0;
    }

    ptr_last_read_line_id = weechat_buffer_get_string (
        buffer, "localvar_relay_remote_last_read_line_id");
    ptr_first_line_not_read = weechat_buffer_get_string (
        buffer, "localvar_relay_remote_first_line_not_read");
    if (!ptr_last_read_line_id
        || !ptr_first_line_not_read
        || !weechat_util_parse_longlong (ptr_last_read_line_id, 10,
                                         &last_read_line_id))
    {
        return 0;
    }

    /* The read marker is before the first line: nothing has been read. */
    if (strcmp (ptr_first_line_not_read, "1") == 0)
        return 0;

    /* No read marker: all the lines received have been read. */
    if (last_read_line_id < 0)
        return 1;

    return (line_id <= last_read_line_id) ? 1 : 0;
}

/*
 * Search a buffer used for a remote.
 *
 * Return pointer to buffer, NULL if not found.
 */

struct t_gui_buffer *
relay_remote_event_search_buffer (struct t_relay_remote *remote, long long id)
{
    struct t_gui_buffer *ptr_buffer, *ptr_buffer_found;
    const char *ptr_name, *ptr_id;
    char str_id[64];

    if (!remote || (id < 0))
        return NULL;

    ptr_buffer_found = NULL;

    snprintf (str_id, sizeof (str_id), "%lld", id);

    ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers");
    while (ptr_buffer)
    {
        ptr_name = weechat_buffer_get_string (ptr_buffer, "localvar_relay_remote");
        ptr_id = weechat_buffer_get_string (ptr_buffer, "localvar_relay_remote_id");
        if (ptr_name
            && ptr_id
            && (weechat_strcmp (ptr_name, remote->name) == 0)
            && (weechat_strcmp (ptr_id, str_id) == 0))
        {
            ptr_buffer_found = ptr_buffer;
            break;
        }
        ptr_buffer = weechat_hdata_move (relay_hdata_buffer, ptr_buffer, 1);
    }

    return ptr_buffer_found;
}

/*
 * Get the remote buffer id.
 *
 * Return id found, -1 if error.
 */

long long
relay_remote_event_get_buffer_id (struct t_gui_buffer *buffer)
{
    const char *ptr_id;
    long long buffer_id;

    if (!buffer)
        return -1;

    ptr_id = weechat_buffer_get_string (buffer, "localvar_relay_remote_id");
    if (!ptr_id)
        return -1;

    if (!weechat_util_parse_longlong (ptr_id, 10, &buffer_id))
        return -1;

    return buffer_id;
}

/*
 * Build a string with tags of a received line.
 *
 * Return dynamically string built, NULL if error.
 */

char **
relay_remote_build_string_tags (struct t_relay_json *json_tags,
                                struct t_gui_buffer *buffer,
                                long long line_id, int highlight)
{
    struct t_relay_json *json_tag;
    const char *ptr_tag;
    char **tags, str_tag_id[512];
    int tag_notify_highlight, line_already_read;

    tags = weechat_string_dyn_alloc (256);
    if (!tags)
        return NULL;

    line_already_read = relay_remote_event_line_is_already_read (buffer, line_id);

    tag_notify_highlight = 0;

    if (relay_json_is_array (json_tags))
    {
        RELAY_JSON_FOREACH(json_tag, json_tags)
        {
            ptr_tag = relay_json_get_string (json_tag);
            if (ptr_tag)
            {
                /*
                 * Skip any "notify_xxx" tag if the line has already been read
                 * on the remote, the tag "notify_none" is added below.
                 */
                if (line_already_read
                    && (strncmp (ptr_tag, "notify_", 7) == 0))
                {
                    continue;
                }
                if ((*tags)[0])
                    weechat_string_dyn_concat (tags, ",", -1);
                if (highlight && (strncmp (ptr_tag, "notify_", 7) == 0))
                {
                    weechat_string_dyn_concat (tags, "notify_highlight", -1);
                    tag_notify_highlight = 1;
                }
                else
                {
                    weechat_string_dyn_concat (tags, ptr_tag, -1);
                }
            }
        }
    }

    /*
     * Add "notify_highlight" if line has highlight but no highlight tag
     * was present, unless already read.
     */
    if (highlight && !tag_notify_highlight && !line_already_read)
    {
        if ((*tags)[0])
            weechat_string_dyn_concat (tags, ",", -1);
        weechat_string_dyn_concat (tags, "notify_highlight", -1);
    }

    /* Add "notify_none" if the line has been marked read remotely. */
    if (line_already_read)
    {
        if ((*tags)[0])
            weechat_string_dyn_concat (tags, ",", -1);
        weechat_string_dyn_concat (tags, "notify_none", -1);
    }

    /* Add tag with remote line id. */
    snprintf (str_tag_id, sizeof (str_tag_id), "relay_remote_line_id_%lld", line_id);
    if ((*tags)[0])
        weechat_string_dyn_concat (tags, ",", -1);
    weechat_string_dyn_concat (tags, str_tag_id, -1);

    return tags;
}

/*
 * Get "y" of the last line in a buffer with free content.
 *
 * Return -1 if the buffer has no lines or does not exist.
 */

int
relay_remote_event_get_last_y (struct t_gui_buffer *buffer)
{
    struct t_gui_lines *ptr_lines;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;

    /* Check that the buffer exists (it may have been closed by a callback). */
    if (!buffer || !weechat_buffer_get_string (buffer, "name"))
        return -1;

    ptr_lines = weechat_hdata_pointer (relay_hdata_buffer, buffer, "own_lines");
    if (!ptr_lines)
        return -1;

    ptr_line = weechat_hdata_pointer (relay_hdata_lines, ptr_lines, "last_line");
    if (!ptr_line)
        return -1;

    ptr_line_data = weechat_hdata_pointer (relay_hdata_line, ptr_line, "data");
    if (!ptr_line_data)
        return -1;

    return weechat_hdata_integer (relay_hdata_line_data, ptr_line_data, "y");
}

/*
 * Get the number of empty lines received after the last line in a buffer
 * with free content.
 *
 * These lines are not added in the buffer (an empty message deletes a line),
 * they are created when the next line is received.
 */

int
relay_remote_event_get_empty_lines (struct t_relay_remote *remote,
                                    long long buffer_id)
{
    int *ptr_empty_lines;

    if (!remote || !remote->buffers_empty_lines)
        return 0;

    ptr_empty_lines = weechat_hashtable_get (remote->buffers_empty_lines,
                                             &buffer_id);

    return (ptr_empty_lines && (*ptr_empty_lines > 0)) ? *ptr_empty_lines : 0;
}

/*
 * Set the number of empty lines received after the last line in a buffer
 * with free content (0 removes the buffer from the hashtable).
 */

void
relay_remote_event_set_empty_lines (struct t_relay_remote *remote,
                                    long long buffer_id,
                                    int empty_lines)
{
    if (!remote || !remote->buffers_empty_lines)
        return;

    if (empty_lines > 0)
    {
        weechat_hashtable_set (remote->buffers_empty_lines,
                               &buffer_id, &empty_lines);
    }
    else
    {
        weechat_hashtable_remove (remote->buffers_empty_lines, &buffer_id);
    }
}

/*
 * Add a new line in a buffer.
 *
 * In a buffer with free content, the remote sends all lines in order,
 * including the empty ones: an empty line received is not added (an empty
 * message deletes a line), the empty lines before a line are created locally.
 * The number of empty lines received after the last line is kept in the
 * remote, and a line received after a gap (lines not received) is ignored:
 * the lines created locally to fill a gap are only the ones received.
 */

void
relay_remote_event_line_add (struct t_relay_remote_event *event)
{
    struct t_relay_json *json_obj;
    long long json_number;
    const char *date, *prefix, *message, *ptr_type;
    char **tags;
    long long id, y, buffer_id, max_y;
    int highlight, last_y;
    struct timeval tv_date;

    if (!event || !event->buffer)
        return;

    /* Check that the buffer exists (it may have been closed by a callback). */
    ptr_type = weechat_buffer_get_string (event->buffer, "type");
    if (!ptr_type)
        return;

    JSON_GET_NUM(event->json, id, -1);
    JSON_GET_NUM(event->json, y, -1);
    if (y > INT_MAX)
        return;

    buffer_id = -1;
    max_y = -1;
    if (y >= 0)
    {
        /* A line with "y" can be added only in a buffer with free content. */
        if (strcmp (ptr_type, "free") != 0)
            return;
        /*
         * "max_y" is the greatest "y" received: last line or empty line
         * received after it.
         */
        buffer_id = relay_remote_event_get_buffer_id (event->buffer);
        last_y = relay_remote_event_get_last_y (event->buffer);
        max_y = (long long)last_y
            + relay_remote_event_get_empty_lines (event->remote, buffer_id);
        if (y > max_y + 1)
            return;
        if (y > max_y)
            max_y = y;
    }

    JSON_GET_STR(event->json, date);
    JSON_GET_BOOL(event->json, highlight, 0);
    JSON_GET_STR(event->json, prefix);
    JSON_GET_STR(event->json, message);

    if (!weechat_util_parse_time (date, &tv_date))
    {
        tv_date.tv_sec = 0;
        tv_date.tv_usec = 0;
    }

    tags = relay_remote_build_string_tags (
        relay_json_object_get (event->json, "tags"),
        event->buffer, id, highlight);

    if (y >= 0)
    {
        /* Buffer with free content */
        weechat_printf_y_datetime_tags (
            event->buffer,
            (int)y,
            tv_date.tv_sec,
            tv_date.tv_usec,
            (tags) ? *tags : NULL,
            "%s%s%s",
            (prefix && prefix[0]) ? prefix : "",
            (prefix && prefix[0]) ? "\t" : "",
            message);
        /*
         * Keep the number of empty lines received after the last line
         * (none if the buffer has been closed by a callback).
         */
        if (weechat_buffer_get_string (event->buffer, "name"))
        {
            last_y = relay_remote_event_get_last_y (event->buffer);
            max_y -= last_y;
            if (max_y > INT_MAX)
                max_y = INT_MAX;
        }
        else
        {
            max_y = 0;
        }
        relay_remote_event_set_empty_lines (
            event->remote, buffer_id, (max_y > 0) ? (int)max_y : 0);
    }
    else
    {
        /* Buffer with formatted content */
        weechat_printf_datetime_tags (
            event->buffer,
            tv_date.tv_sec,
            tv_date.tv_usec,
            (tags) ? *tags : NULL,
            "%s%s%s",
            (prefix && prefix[0]) ? prefix : "",
            (prefix && prefix[0]) ? "\t" : "",
            message);
    }

    weechat_string_dyn_free (tags, 1);
}

/*
 * Search a line by its id in relay remote buffer (by searching tag
 * "relay_remote_id_123456", where 123456 is the line id).
 *
 * Return pointer to line found, NULL if not found.
 */

struct t_gui_line *
relay_remote_event_search_line_by_id (struct t_gui_buffer *buffer, long long id)
{
    struct t_gui_lines *ptr_lines;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;
    const char **tags, **ptr_tag;
    char str_tag_id[512];

    if (!buffer)
        return NULL;

    ptr_lines = weechat_hdata_pointer (relay_hdata_buffer, buffer, "own_lines");
    if (!ptr_lines)
        return NULL;

    ptr_line = weechat_hdata_pointer (relay_hdata_lines, ptr_lines, "last_line");
    if (!ptr_line)
        return NULL;

    snprintf (str_tag_id, sizeof (str_tag_id), "relay_remote_line_id_%lld", id);

    for (; ptr_line;
         ptr_line = weechat_hdata_move (relay_hdata_line, ptr_line, -1))
    {
        ptr_line_data = weechat_hdata_pointer (relay_hdata_line, ptr_line, "data");
        if (!ptr_line_data)
            continue;
        tags = weechat_hdata_pointer (relay_hdata_line_data, ptr_line_data, "tags_array");
        if (tags)
        {
            for (ptr_tag = tags; *ptr_tag; ptr_tag++)
            {
                if (weechat_strcmp (*ptr_tag, str_tag_id) == 0)
                    return ptr_line;
            }
        }
    }

    /* Line not found */
    return NULL;
}

/*
 * Update a line in a buffer.
 */

void
relay_remote_event_line_update (struct t_relay_remote_event *event)
{
    struct t_relay_json *json_obj;
    long long json_number;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;
    const char *date, *prefix, *message;
    char **tags, str_value[1024];
    long long id;
    int highlight;
    struct timeval tv_date;
    struct t_hashtable *hashtable;

    if (!event || !event->buffer)
        return;

    JSON_GET_NUM(event->json, id, -1);

    ptr_line = relay_remote_event_search_line_by_id (event->buffer, id);
    if (!ptr_line)
        return;

    ptr_line_data = weechat_hdata_pointer (relay_hdata_line, ptr_line, "data");
    if (!ptr_line_data)
        return;

    JSON_GET_STR(event->json, date);
    JSON_GET_BOOL(event->json, highlight, 0);
    JSON_GET_STR(event->json, prefix);
    JSON_GET_STR(event->json, message);

    if (!weechat_util_parse_time (date, &tv_date))
    {
        tv_date.tv_sec = 0;
        tv_date.tv_usec = 0;
    }

    hashtable = weechat_hashtable_new (32,
                                       WEECHAT_HASHTABLE_STRING,
                                       WEECHAT_HASHTABLE_STRING,
                                       NULL,
                                       NULL);
    if (!hashtable)
        return;

    snprintf (str_value, sizeof (str_value), "%lld", (long long)tv_date.tv_sec);
    weechat_hashtable_set (hashtable, "date", str_value);
    snprintf (str_value, sizeof (str_value), "%ld", (long)tv_date.tv_usec);
    weechat_hashtable_set (hashtable, "date_usec", str_value);

    tags = relay_remote_build_string_tags (
        relay_json_object_get (event->json, "tags"), event->buffer, id, highlight);
    if (tags)
    {
        weechat_hashtable_set (hashtable, "tags_array", *tags);
        weechat_string_dyn_free (tags, 1);
    }

    weechat_hashtable_set (hashtable, "prefix", prefix);
    weechat_hashtable_set (hashtable, "message", message);

    weechat_hdata_update (relay_hdata_line_data, ptr_line_data, hashtable);

    weechat_hashtable_free (hashtable);
}

/*
 * Search the last line of a buffer with free content if it is an empty line
 * at position "y" without tags: it is a line added to fill a gap, which has no
 * id on the remote (an empty line received is never added, the empty lines
 * before a line are created locally).
 *
 * Return pointer to line found, NULL if not found.
 */

struct t_gui_line *
relay_remote_event_search_empty_last_line (struct t_gui_buffer *buffer, int y)
{
    struct t_gui_lines *ptr_lines;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;
    const char *ptr_message;

    if (!buffer || (y < 0))
        return NULL;

    ptr_lines = weechat_hdata_pointer (relay_hdata_buffer, buffer, "own_lines");
    if (!ptr_lines)
        return NULL;

    ptr_line = weechat_hdata_pointer (relay_hdata_lines, ptr_lines, "last_line");
    if (!ptr_line)
        return NULL;

    ptr_line_data = weechat_hdata_pointer (relay_hdata_line, ptr_line, "data");
    if (!ptr_line_data)
        return NULL;

    if (weechat_hdata_integer (relay_hdata_line_data, ptr_line_data, "y") != y)
        return NULL;
    if (weechat_hdata_integer (relay_hdata_line_data, ptr_line_data,
                               "tags_count") > 0)
        return NULL;
    ptr_message = weechat_hdata_string (relay_hdata_line_data, ptr_line_data,
                                        "message");
    if (ptr_message && ptr_message[0])
        return NULL;

    return ptr_line;
}

/*
 * Remove a line in a buffer with free content.
 *
 * The line is searched by its id, and the "y" of the line found is used
 * (the field "y" received is ignored); if the id is not found, the "y"
 * received is used only if the last line is an empty line without tags at
 * this position (empty line created locally to fill a gap).
 */

void
relay_remote_event_line_remove (struct t_relay_remote_event *event)
{
    struct t_relay_json *json_obj;
    long long json_number;
    struct t_gui_line *ptr_line;
    struct t_gui_line_data *ptr_line_data;
    long long id;
    int y;

    if (!event || !event->buffer)
        return;

    JSON_GET_NUM(event->json, id, -1);

    ptr_line = relay_remote_event_search_line_by_id (event->buffer, id);
    if (!ptr_line)
    {
        JSON_GET_NUM(event->json, y, -1);
        ptr_line = relay_remote_event_search_empty_last_line (event->buffer, y);
        if (!ptr_line)
            return;
    }

    ptr_line_data = weechat_hdata_pointer (relay_hdata_line, ptr_line, "data");
    if (!ptr_line_data)
        return;

    y = weechat_hdata_integer (relay_hdata_line_data, ptr_line_data, "y");
    if (y < 0)
        return;

    /* An empty message deletes the line. */
    weechat_printf_y (event->buffer, y, "%s", "");
}

/*
 * Callback for a line event.
 */

RELAY_REMOTE_EVENT_CALLBACK(line)
{
    if (!event || !event->buffer || !event->json)
        return WEECHAT_RC_OK;

    if (weechat_strcmp (event->name, "buffer_line_data_changed") == 0)
        relay_remote_event_line_update (event);
    else if (weechat_strcmp (event->name, "buffer_line_removed") == 0)
        relay_remote_event_line_remove (event);
    else
        relay_remote_event_line_add (event);

    return WEECHAT_RC_OK;
}

/*
 * Add or update a nick on a buffer using JSON object.
 */

void
relay_remote_event_handle_nick (struct t_gui_buffer *buffer,
                                struct t_relay_json *json)
{
    struct t_relay_json *json_obj;
    long long json_number;
    struct t_gui_nick *ptr_nick;
    struct t_gui_nick_group *ptr_parent_group;
    const char *name, *color_name, *prefix, *prefix_color_name;
    char str_id[128];
    long long id, parent_group_id;
    int visible;

    if (!buffer || !json)
        return;

    JSON_GET_NUM(json, id, -1);
    JSON_GET_NUM(json, parent_group_id, -1);
    JSON_GET_STR(json, name);
    JSON_GET_STR(json, color_name);
    JSON_GET_STR(json, prefix);
    JSON_GET_STR(json, prefix_color_name);
    JSON_GET_BOOL(json, visible, 0);

    snprintf (str_id, sizeof (str_id), "==id:%lld", id);
    ptr_nick = weechat_nicklist_search_nick (buffer, NULL, str_id);
    if (ptr_nick)
    {
        /* Update existing nick. */
        snprintf (str_id, sizeof (str_id), "%lld", id);
        weechat_nicklist_nick_set (buffer, ptr_nick, "id", str_id);
        weechat_nicklist_nick_set (buffer, ptr_nick, "color", color_name);
        weechat_nicklist_nick_set (buffer, ptr_nick, "prefix", prefix);
        weechat_nicklist_nick_set (buffer, ptr_nick, "prefix_color", prefix_color_name);
        weechat_nicklist_nick_set (buffer, ptr_nick,
                                   "visible", (visible) ? "1" : "0");
    }
    else
    {
        /* Create a new nick. */
        if (parent_group_id < 0)
            return;
        snprintf (str_id, sizeof (str_id), "==id:%lld", parent_group_id);
        ptr_parent_group = weechat_nicklist_search_group (buffer, NULL, str_id);
        if (!ptr_parent_group)
            return;
        ptr_nick = weechat_nicklist_add_nick (buffer, ptr_parent_group,
                                              name, color_name,
                                              prefix, prefix_color_name,
                                              visible);
        if (ptr_nick)
        {
            snprintf (str_id, sizeof (str_id), "%lld", id);
            weechat_nicklist_nick_set (buffer, ptr_nick, "id", str_id);
        }
    }
}

/*
 * Add or update a nick group on a buffer using JSON object.
 */

void
relay_remote_event_handle_nick_group (struct t_gui_buffer *buffer,
                                      struct t_relay_json *json)
{
    struct t_relay_json *json_obj, *json_groups, *json_group, *json_nicks;
    struct t_relay_json *json_nick;
    long long json_number;
    struct t_gui_nick_group *ptr_group, *ptr_parent_group;
    const char *name, *color_name;
    char str_id[128];
    long long id, parent_group_id;
    int visible;

    if (!buffer || !json)
        return;

    JSON_GET_NUM(json, id, -1);
    JSON_GET_NUM(json, parent_group_id, -1);
    JSON_GET_STR(json, name);
    JSON_GET_STR(json, color_name);
    JSON_GET_BOOL(json, visible, 0);

    snprintf (str_id, sizeof (str_id), "==id:%lld", id);
    ptr_group = weechat_nicklist_search_group (buffer, NULL, str_id);
    if (ptr_group)
    {
        /* Update existing group. */
        snprintf (str_id, sizeof (str_id), "%lld", id);
        weechat_nicklist_group_set (buffer, ptr_group, "id", str_id);
        weechat_nicklist_group_set (buffer, ptr_group, "color", color_name);
        weechat_nicklist_group_set (buffer, ptr_group,
                                    "visible", (visible) ? "1" : "0");
    }
    else
    {
        /* Create a new group. */
        if (parent_group_id < 0)
            return;
        snprintf (str_id, sizeof (str_id), "==id:%lld", parent_group_id);
        ptr_parent_group = weechat_nicklist_search_group (buffer, NULL, str_id);
        if (!ptr_parent_group)
            return;
        ptr_group = weechat_nicklist_add_group (buffer, ptr_parent_group,
                                                name, color_name, visible);
        if (ptr_group)
        {
            snprintf (str_id, sizeof (str_id), "%lld", id);
            weechat_nicklist_group_set (buffer, ptr_group, "id", str_id);
        }
    }

    /* Add subgroups. */
    json_groups = relay_json_object_get (json, "groups");
    if (relay_json_is_array (json_groups))
    {
        RELAY_JSON_FOREACH(json_group, json_groups)
        {
            relay_remote_event_handle_nick_group (buffer, json_group);
        }
    }

    /* Add nicks. */
    json_nicks = relay_json_object_get (json, "nicks");
    if (relay_json_is_array (json_nicks))
    {
        RELAY_JSON_FOREACH(json_nick, json_nicks)
        {
            relay_remote_event_handle_nick (buffer, json_nick);
        }
    }
}

/*
 * Callback for a nick group event.
 */

RELAY_REMOTE_EVENT_CALLBACK(nick_group)
{
    struct t_gui_nick_group *ptr_group;
    char str_id[128];
    struct t_relay_json *json_obj;
    long long json_number;
    long long id;

    if (!event || !event->buffer || !event->json)
        return WEECHAT_RC_OK;

    if (weechat_strcmp (event->name, "nicklist_group_removing") == 0)
    {
        JSON_GET_NUM(event->json, id, -1);
        snprintf (str_id, sizeof (str_id), "==id:%lld", id);
        ptr_group = weechat_nicklist_search_group (event->buffer, NULL, str_id);
        if (ptr_group)
            weechat_nicklist_remove_group (event->buffer, ptr_group);
    }
    else
    {
        relay_remote_event_handle_nick_group (event->buffer, event->json);
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for a nick event.
 */

RELAY_REMOTE_EVENT_CALLBACK(nick)
{
    struct t_gui_nick *ptr_nick;
    char str_id[128];
    struct t_relay_json *json_obj;
    long long json_number;
    long long id;

    if (!event || !event->buffer || !event->json)
        return WEECHAT_RC_OK;

    if (weechat_strcmp (event->name, "nicklist_nick_removing") == 0)
    {
        JSON_GET_NUM(event->json, id, -1);
        snprintf (str_id, sizeof (str_id), "==id:%lld", id);
        ptr_nick = weechat_nicklist_search_nick (event->buffer, NULL, str_id);
        if (ptr_nick)
            weechat_nicklist_remove_nick (event->buffer, ptr_nick);
    }
    else
    {
        relay_remote_event_handle_nick (event->buffer, event->json);
    }

    return WEECHAT_RC_OK;
}

/*
 * Apply properties to a buffer.
 */

void
relay_remote_event_apply_props (void *data,
                                struct t_hashtable *hashtable,
                                const void *key,
                                const void *value)
{
    /* Make C compiler happy. */
    (void) hashtable;

    weechat_buffer_set ((struct t_gui_buffer *)data,
                        (const char *)key,
                        (const char *)value);
}

/*
 * Callback for remote buffer input.
 */

void
relay_remote_event_buffer_input (struct t_gui_buffer *buffer,
                                 const char *input_data)
{
    struct t_relay_remote *ptr_remote;
    struct t_relay_json *json, *json_body;
    long long buffer_id;

    if (!buffer)
        return;

    ptr_remote = relay_remote_search (
        weechat_buffer_get_string (buffer, "localvar_relay_remote"));
    if (!ptr_remote)
        return;

    json = NULL;

    buffer_id = relay_remote_event_get_buffer_id (buffer);
    if (buffer_id < 0)
        goto error;

    json = relay_json_new_object ();
    if (!json)
        goto error;

    relay_json_object_add (json, "request",
                           relay_json_new_string ("POST /api/input"));
    json_body = relay_json_new_object ();
    if (!json_body)
        goto error;

    relay_json_object_add (json_body, "buffer_id",
                           relay_json_new_number (buffer_id));
    relay_json_object_add (json_body, "command",
                           relay_json_new_string (input_data));
    relay_json_object_add (json, "body", json_body);

    if (relay_remote_network_send_json (ptr_remote, json) <= 0)
    {
        weechat_printf (
            NULL,
            _("%sremote[%s]: unable to send data, disconnecting"),
            weechat_prefix ("error"),
            ptr_remote->name);
        relay_remote_network_disconnect (ptr_remote);
    }

    relay_json_free (json);

    return;

error:
    if (json)
        relay_json_free (json);
    return;
}

/*
 * Send a typing notification for a remote buffer.
 *
 * Nothing is sent if the remote is not connected or not yet synchronized:
 * typing notifications are sent automatically (while the user is typing),
 * they must not be mixed with the websocket handshake.
 */

void
relay_remote_event_buffer_typing (struct t_gui_buffer *buffer,
                                  const char *state)
{
    struct t_relay_remote *ptr_remote;
    struct t_relay_json *json, *json_body;
    long long buffer_id;

    if (!buffer || !state)
        return;

    ptr_remote = relay_remote_search (
        weechat_buffer_get_string (buffer, "localvar_relay_remote"));
    if (!ptr_remote
        || (ptr_remote->status != RELAY_STATUS_CONNECTED)
        || !ptr_remote->synced)
    {
        return;
    }

    buffer_id = relay_remote_event_get_buffer_id (buffer);
    if (buffer_id < 0)
        return;

    json = relay_json_new_object ();
    if (!json)
        return;
    json_body = relay_json_new_object ();
    if (!json_body)
    {
        relay_json_free (json);
        return;
    }

    relay_json_object_add (json, "request",
                           relay_json_new_string ("POST /api/typing"));
    relay_json_object_add (json_body, "buffer_id",
                           relay_json_new_number (buffer_id));
    relay_json_object_add (json_body, "state",
                           relay_json_new_string (state));
    relay_json_object_add (json, "body", json_body);

    if (relay_remote_network_send_json (ptr_remote, json) <= 0)
    {
        weechat_printf (
            NULL,
            _("%sremote[%s]: unable to send data, disconnecting"),
            weechat_prefix ("error"),
            ptr_remote->name);
        relay_remote_network_disconnect (ptr_remote);
    }

    relay_json_free (json);
}

/*
 * Check if a local variable received in JSON object "local_variables" can
 * be used.
 *
 * The following variables are ignored and must NOT be used:
 *   - "plugin": contains the plugin name
 *   - "name": contains the buffer name
 *   - "relay_remote*": variables reserved for relay remote (in case of nested
 *     remotes, the variables are not propagated)
 *   - "completion_default_template": evaluated by core when a completion is
 *     made, so the remote could execute code locally
 *
 * Return:
 *   1: variable can be used
 *   0: variable must NOT be used (reserved)
 */

int
relay_remote_event_check_local_var (const char *name)
{
    if (!name)
        return 0;

    return ((strcmp (name, "plugin") != 0)
            && (strcmp (name, "name") != 0)
            && (strncmp (name, "relay_remote", 12) != 0)
            && (strcmp (name, "completion_default_template") != 0)) ?
        1 : 0;
}

/*
 * Remove local variables in buffer that are not in the JSON object
 * "local_variables".
 */

void
relay_remote_event_remove_localvar_cb (void *data,
                                       struct t_hashtable *hashtable,
                                       const void *key,
                                       const void *value)
{
    void **pointers;
    struct t_gui_buffer *buffer;
    struct t_relay_json *json;
    char str_local_var[1024];

    /* Make C compiler happy. */
    (void) hashtable;
    (void) value;

    pointers = (void **)data;
    buffer = pointers[0];
    json = pointers[1];

    if (!relay_remote_event_check_local_var (key))
        return;

    if (!relay_json_object_get (json, key))
    {
        /* Local variable removed on remote? => remove it locally. */
        snprintf (str_local_var, sizeof (str_local_var),
                  "localvar_del_%s", (const char *)key);
        weechat_buffer_set (buffer, str_local_var, "");
    }
}

/*
 * Initial sync of buffers: remove any remote buffer that is not received
 * from the remote (case of buffers still present after a previous connection
 * to the remove).
 */

void
relay_remote_event_initial_sync_buffers (struct t_relay_remote_event *event)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_arraylist *remote_buffers;
    struct t_hashtable *buffers_id;
    const char *ptr_name, *ptr_id;
    char str_id[64];
    struct t_relay_json *json_buffer, *json_obj;
    long long json_number;
    long long id;
    int i, list_size;

    if (!event || !event->remote)
        return;

    /* Build a list of existing buffers for the remote. */
    remote_buffers = weechat_arraylist_new (32, 0, 0,
                                            NULL, NULL, NULL, NULL);
    if (!remote_buffers)
    {
        relay_remote_network_disconnect (event->remote);
        return;
    }
    ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers");
    while (ptr_buffer)
    {
        ptr_name = weechat_buffer_get_string (ptr_buffer, "localvar_relay_remote");
        if (ptr_name && (weechat_strcmp (ptr_name, event->remote->name) == 0))
        {
            weechat_arraylist_add (remote_buffers, ptr_buffer);
        }
        ptr_buffer = weechat_hdata_move (relay_hdata_buffer, ptr_buffer, 1);
    }

    /* Build a list of remote buffers ids received in JSON. */
    buffers_id = weechat_hashtable_new (32,
                                        WEECHAT_HASHTABLE_STRING,
                                        WEECHAT_HASHTABLE_POINTER,
                                        NULL,
                                        NULL);
    if (!buffers_id)
    {
        weechat_arraylist_free (remote_buffers);
        relay_remote_network_disconnect (event->remote);
        return;
    }
    if (event->json && relay_json_is_array (event->json))
    {
        RELAY_JSON_FOREACH(json_buffer, event->json)
        {
            JSON_GET_NUM(json_buffer, id, -1);
            snprintf (str_id, sizeof (str_id), "%lld", id);
            weechat_hashtable_set (buffers_id, str_id, NULL);
        }
    }

    /* Close any remote buffer that was not received in JSON. */
    list_size = weechat_arraylist_size (remote_buffers);
    for (i = 0; i < list_size; i++)
    {
        ptr_buffer = (struct t_gui_buffer *)weechat_arraylist_get (remote_buffers, i);
        if (!weechat_hdata_check_pointer (
                relay_hdata_buffer,
                weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers"),
                ptr_buffer))
        {
            continue;
        }
        ptr_id = weechat_buffer_get_string (ptr_buffer, "localvar_relay_remote_id");
        if (ptr_id && !weechat_hashtable_has_key (buffers_id, ptr_id))
        {
            weechat_buffer_close (ptr_buffer);
        }
    }

    weechat_arraylist_free (remote_buffers);
    weechat_hashtable_free (buffers_id);
}

/*
 * Check if a buffer is a buffer of the remote.
 *
 * Return:
 *   1: buffer is a buffer of the remote
 *   0: buffer is not a buffer of the remote
 */

int
relay_remote_event_buffer_is_remote (struct t_gui_buffer *buffer,
                                     struct t_relay_remote *remote)
{
    if (!buffer || !remote)
        return 0;

    return (weechat_strcmp (
                weechat_buffer_get_string (buffer, "localvar_relay_remote"),
                remote->name) == 0) ? 1 : 0;
}

/*
 * Get the number of a buffer on the remote, saved in the local variable
 * "relay_remote_number" of the buffer.
 *
 * Return the number (≥ 1), -1 if not found or invalid.
 */

int
relay_remote_event_get_remote_number (struct t_gui_buffer *buffer)
{
    const char *ptr_number;
    int number;

    if (!buffer)
        return -1;

    ptr_number = weechat_buffer_get_string (buffer,
                                            "localvar_relay_remote_number");
    if (!ptr_number || !weechat_util_parse_int (ptr_number, 10, &number))
        return -1;

    return (number >= 1) ? number : -1;
}

/*
 * Callback for signal "buffer_closing", hooked while buffers of a remote are
 * merged and unmerged: set the integer pointed by "pointer" to 1 (a callback
 * of a signal sent by a merge or unmerge can close buffers, so the pointers
 * to buffers saved before can not be used any more).
 */

int
relay_remote_event_buffer_closing_cb (const void *pointer, void *data,
                                      const char *signal,
                                      const char *type_data,
                                      void *signal_data)
{
    /* Make C compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    if (pointer)
        *((int *)pointer) = 1;

    return WEECHAT_RC_OK;
}

/*
 * Unmerge buffers of a remote in a group of merged buffers (list of buffers
 * of the remote in the group): the number on the remote shared by most
 * buffers is kept, and any other buffer of the remote (including buffers with
 * an unknown number on the remote) is unmerged and moved after the group,
 * keeping the order of buffers.
 *
 * Nothing is done if no buffer has a known number on the remote.
 *
 * If buffers_closed is not NULL, it is set to 1 by a signal callback when a
 * buffer is closed: then the unmerge stops immediately.
 */

void
relay_remote_event_unmerge_group (struct t_arraylist *group_buffers,
                                  int *buffers_closed)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_hashtable *counts;
    int i, list_size, remote_number, best_number, best_count, count, *ptr_count;

    list_size = weechat_arraylist_size (group_buffers);
    if (list_size < 2)
        return;

    counts = weechat_hashtable_new (32,
                                    WEECHAT_HASHTABLE_INTEGER,
                                    WEECHAT_HASHTABLE_INTEGER,
                                    NULL,
                                    NULL);
    if (!counts)
        return;

    /* Count buffers for each number on the remote. */
    for (i = 0; i < list_size; i++)
    {
        ptr_buffer = (struct t_gui_buffer *)weechat_arraylist_get (
            group_buffers, i);
        remote_number = relay_remote_event_get_remote_number (ptr_buffer);
        if (remote_number < 1)
            continue;
        ptr_count = weechat_hashtable_get (counts, &remote_number);
        count = (ptr_count) ? *ptr_count + 1 : 1;
        weechat_hashtable_set (counts, &remote_number, &count);
    }

    /*
     * Search the number shared by most buffers (if several numbers have the
     * same count, the number of the first buffer in the group is kept).
     */
    best_number = -1;
    best_count = 0;
    for (i = 0; i < list_size; i++)
    {
        ptr_buffer = (struct t_gui_buffer *)weechat_arraylist_get (
            group_buffers, i);
        remote_number = relay_remote_event_get_remote_number (ptr_buffer);
        if (remote_number < 1)
            continue;
        ptr_count = weechat_hashtable_get (counts, &remote_number);
        if (ptr_count && (*ptr_count > best_count))
        {
            best_number = remote_number;
            best_count = *ptr_count;
        }
    }
    weechat_hashtable_free (counts);

    if (best_number < 1)
        return;

    /*
     * Buffers are unmerged from the last one: each one is moved just after
     * the group, before the buffers already unmerged.
     */
    for (i = list_size - 1; i >= 0; i--)
    {
        if (buffers_closed && *buffers_closed)
            return;
        ptr_buffer = (struct t_gui_buffer *)weechat_arraylist_get (
            group_buffers, i);
        if (relay_remote_event_get_remote_number (ptr_buffer) != best_number)
            weechat_buffer_unmerge (ptr_buffer, -1);
    }
}

/*
 * Merge and unmerge buffers of a remote, according to their numbers on the
 * remote: buffers with the same number on the remote are merged together,
 * and buffers with different numbers on the remote are unmerged.
 *
 * Only buffers of the remote are unmerged: a local buffer or a buffer of
 * another remote merged with a buffer of the remote is kept merged.
 *
 * If a buffer is closed by a callback of a signal sent by a merge or unmerge,
 * the function stops immediately: the caller must then request another
 * refresh of buffers.
 *
 * Return:
 *   1: merge stopped because a buffer was closed (another refresh is needed)
 *   0: merge done (or error)
 */

int
relay_remote_event_merge_buffers (struct t_relay_remote *remote)
{
    struct t_gui_buffer *ptr_buffer, *ptr_next_buffer, *ptr_target;
    struct t_hashtable *first_buffers;
    struct t_arraylist *group_buffers, *buffers_to_merge;
    struct t_hook *hook_closing;
    int number, remote_number, i, list_size, buffers_closed;

    if (!remote)
        return 0;

    buffers_closed = 0;
    first_buffers = weechat_hashtable_new (32,
                                           WEECHAT_HASHTABLE_INTEGER,
                                           WEECHAT_HASHTABLE_POINTER,
                                           NULL,
                                           NULL);
    group_buffers = weechat_arraylist_new (32, 0, 1,
                                           NULL, NULL, NULL, NULL);
    buffers_to_merge = weechat_arraylist_new (32, 0, 1,
                                              NULL, NULL, NULL, NULL);
    hook_closing = weechat_hook_signal ("buffer_closing",
                                        &relay_remote_event_buffer_closing_cb,
                                        &buffers_closed, NULL);
    if (!first_buffers || !group_buffers || !buffers_to_merge
        || !hook_closing)
    {
        goto end;
    }

    /*
     * Unmerge buffers of the remote in each group of merged buffers, so that
     * all buffers of the remote in a group have the same number on the
     * remote.
     */
    ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers");
    while (ptr_buffer)
    {
        /* Build the list of buffers of the remote in the group. */
        weechat_arraylist_clear (group_buffers);
        number = weechat_buffer_get_integer (ptr_buffer, "number");
        ptr_next_buffer = ptr_buffer;
        while (ptr_next_buffer
               && (weechat_buffer_get_integer (ptr_next_buffer, "number")
                   == number))
        {
            if (relay_remote_event_buffer_is_remote (ptr_next_buffer, remote))
                weechat_arraylist_add (group_buffers, ptr_next_buffer);
            ptr_next_buffer = weechat_hdata_move (relay_hdata_buffer,
                                                  ptr_next_buffer, 1);
        }
        /* The unmerged buffers are moved before the next group. */
        relay_remote_event_unmerge_group (group_buffers, &buffers_closed);
        if (buffers_closed)
            goto end;
        ptr_buffer = ptr_next_buffer;
    }

    /*
     * Merge each buffer of the remote into the first buffer of the remote
     * with the same number on the remote: the targets and the buffers to merge
     * are searched in a single scan of the list, then buffers are merged
     * (only buffers with formatted content can be merged).
     */
    ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers");
    while (ptr_buffer)
    {
        remote_number = (relay_remote_event_buffer_is_remote (ptr_buffer, remote)
                         && (weechat_strcmp (
                                 weechat_buffer_get_string (ptr_buffer, "type"),
                                 "formatted") == 0)) ?
            relay_remote_event_get_remote_number (ptr_buffer) : -1;
        if (remote_number >= 1)
        {
            ptr_target = weechat_hashtable_get (first_buffers, &remote_number);
            if (!ptr_target)
            {
                weechat_hashtable_set (first_buffers, &remote_number, ptr_buffer);
            }
            else if (weechat_buffer_get_integer (ptr_buffer, "number")
                     != weechat_buffer_get_integer (ptr_target, "number"))
            {
                weechat_arraylist_add (buffers_to_merge, ptr_buffer);
            }
        }
        ptr_buffer = weechat_hdata_move (relay_hdata_buffer, ptr_buffer, 1);
    }
    list_size = weechat_arraylist_size (buffers_to_merge);
    for (i = 0; i < list_size; i++)
    {
        if (buffers_closed)
            goto end;
        ptr_buffer = (struct t_gui_buffer *)weechat_arraylist_get (
            buffers_to_merge, i);
        remote_number = relay_remote_event_get_remote_number (ptr_buffer);
        ptr_target = weechat_hashtable_get (first_buffers, &remote_number);
        /*
         * The buffer may be already merged with the target: when a buffer
         * is merged, all buffers merged with it are moved too; the type is
         * checked again because a callback of a signal sent by a merge can
         * change it.
         */
        if (ptr_target
            && (weechat_buffer_get_integer (ptr_buffer, "number")
                != weechat_buffer_get_integer (ptr_target, "number"))
            && (weechat_strcmp (
                    weechat_buffer_get_string (ptr_buffer, "type"),
                    "formatted") == 0)
            && (weechat_strcmp (
                    weechat_buffer_get_string (ptr_target, "type"),
                    "formatted") == 0))
        {
            weechat_buffer_merge (ptr_buffer, ptr_target);
        }
    }

end:
    weechat_unhook (hook_closing);
    weechat_arraylist_free (buffers_to_merge);
    weechat_arraylist_free (group_buffers);
    weechat_hashtable_free (first_buffers);

    return buffers_closed;
}

/*
 * Request the list of buffers to the remote, to refresh the numbers of buffers
 * on the remote, then merge and unmerge buffers.
 *
 * Events received from the remote are not enough to know the numbers of all
 * buffers: for example the buffers are renumbered without any event when a
 * buffer is closed, and the events sent for a buffer merged or moved are
 * received one by one, with intermediate states that must not be used to
 * merge buffers.
 *
 * If a request is already pending, another one is sent when its response is
 * received, because buffers may have changed on the remote after the remote
 * handled the pending request.
 */

void
relay_remote_event_request_buffers_refresh (struct t_relay_remote *remote)
{
    struct t_relay_json *json;

    if (!remote || !remote->synced)
        return;

    if (remote->buffers_refresh > 0)
    {
        remote->buffers_refresh = 2;
        return;
    }

    json = relay_json_new_object ();
    if (!json)
        return;

    relay_json_object_add (json, "request",
                           relay_json_new_string ("GET /api/buffers?colors=strip"));
    relay_json_object_add (
        json,
        "request_id",
        relay_json_new_string (RELAY_REMOTE_EVENT_ID_BUFFERS_REFRESH));
    if (relay_remote_network_send_json (remote, json) > 0)
        remote->buffers_refresh = 1;

    relay_json_free (json);
}

/*
 * Refresh the numbers of buffers on the remote with the response to the
 * request sent by function relay_remote_event_request_buffers_refresh
 * (event->json is the array of buffers, NULL if the request failed),
 * then merge and unmerge buffers.
 */

void
relay_remote_event_buffers_refresh (struct t_relay_remote_event *event)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_hashtable *numbers;
    struct t_relay_json *json_buffer, *json_obj;
    struct t_arraylist *remote_buffers;
    struct t_hook *hook_closing;
    long long json_number, id, number;
    const char *ptr_id, *ptr_number;
    char str_id[64], str_number[64];
    int refresh_again, buffers_closed, i, list_size;

    if (!event || !event->remote)
        return;

    refresh_again = (event->remote->buffers_refresh == 2) ? 1 : 0;
    event->remote->buffers_refresh = 0;

    if (relay_json_is_array (event->json))
    {
        numbers = weechat_hashtable_new (32,
                                         WEECHAT_HASHTABLE_STRING,
                                         WEECHAT_HASHTABLE_STRING,
                                         NULL,
                                         NULL);
        if (numbers)
        {
            /* Build a hashtable with buffer id => number on the remote. */
            RELAY_JSON_FOREACH(json_buffer, event->json)
            {
                JSON_GET_NUM(json_buffer, id, -1);
                JSON_GET_NUM(json_buffer, number, -1);
                if ((id >= 0) && (number >= 1) && (number <= INT_MAX))
                {
                    snprintf (str_id, sizeof (str_id), "%lld", id);
                    snprintf (str_number, sizeof (str_number), "%lld", number);
                    weechat_hashtable_set (numbers, str_id, str_number);
                }
            }
            /*
             * Update the number on the remote in buffers of the remote;
             * a buffer not received has an unknown number (-1), so that it
             * is not merged with another buffer.
             *
             * The buffers of the remote are first saved in a list, because
             * a callback of signal "buffer_localvar_changed" can move
             * buffers; it can also close buffers: in this case the update
             * stops immediately (the buffer pointers can not be used any
             * more), buffers are not merged (some numbers are not updated)
             * and another refresh is requested.
             */
            buffers_closed = 0;
            remote_buffers = weechat_arraylist_new (32, 0, 1,
                                                    NULL, NULL, NULL, NULL);
            hook_closing = weechat_hook_signal (
                "buffer_closing",
                &relay_remote_event_buffer_closing_cb,
                &buffers_closed, NULL);
            if (remote_buffers && hook_closing)
            {
                ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer,
                                                     "gui_buffers");
                while (ptr_buffer)
                {
                    if (relay_remote_event_buffer_is_remote (ptr_buffer,
                                                             event->remote))
                    {
                        weechat_arraylist_add (remote_buffers, ptr_buffer);
                    }
                    ptr_buffer = weechat_hdata_move (relay_hdata_buffer,
                                                     ptr_buffer, 1);
                }
                list_size = weechat_arraylist_size (remote_buffers);
                for (i = 0; i < list_size; i++)
                {
                    ptr_buffer = (struct t_gui_buffer *)weechat_arraylist_get (
                        remote_buffers, i);
                    ptr_id = weechat_buffer_get_string (
                        ptr_buffer, "localvar_relay_remote_id");
                    ptr_number = (ptr_id) ?
                        weechat_hashtable_get (numbers, ptr_id) : NULL;
                    weechat_buffer_set (ptr_buffer,
                                        "localvar_set_relay_remote_number",
                                        (ptr_number) ? ptr_number : "-1");
                    if (buffers_closed)
                        break;
                }
                if (buffers_closed
                    || relay_remote_event_merge_buffers (event->remote))
                {
                    refresh_again = 1;
                }
            }
            weechat_unhook (hook_closing);
            weechat_arraylist_free (remote_buffers);
            weechat_hashtable_free (numbers);
        }
    }

    if (refresh_again)
        relay_remote_event_request_buffers_refresh (event->remote);
}

/*
 * Callback for a buffer event or response to GET /api/buffers.
 */

RELAY_REMOTE_EVENT_CALLBACK(buffer)
{
    struct t_gui_buffer *ptr_buffer;
    struct t_hashtable *buffer_props;
    struct t_relay_remote_event event_line;
    struct t_hashtable *local_variables;
    struct t_relay_json *json_obj, *json_keys, *json_key, *json_key_name;
    struct t_relay_json *json_key_command, *json_vars, *json_var, *json_lines;
    struct t_relay_json *json_line, *json_nicklist_root;
    long long json_number;
    void *pointers[2];
    const char *name, *short_name, *type, *title, *modes, *input_prompt, *input;
    const char *ptr_key, *ptr_command;
    char *full_name, str_number[64], str_local_var[1024], *property;
    long long id, last_read_line_id;
    long long number;
    int hidden, nicklist, nicklist_case_sensitive;
    int nicklist_display_groups, time_displayed, first_line_not_read;
    int prefix_displayed, apply_props, input_position, input_multiline;
    int day_change, free_content;

    if (!event || !event->json)
        return WEECHAT_RC_OK;

    JSON_GET_NUM(event->json, id, -1);
    JSON_GET_STR(event->json, name);
    JSON_GET_STR(event->json, short_name);
    JSON_GET_NUM(event->json, number, -1);
    if ((number < 1) || (number > INT_MAX))
        number = -1;
    JSON_GET_STR(event->json, type);
    free_content = (weechat_strcmp (type, "free") == 0) ? 1 : 0;
    JSON_GET_BOOL(event->json, hidden, 0);
    JSON_GET_STR(event->json, title);
    JSON_GET_STR(event->json, modes);
    JSON_GET_STR(event->json, input_prompt);
    JSON_GET_STR(event->json, input);
    JSON_GET_NUM(event->json, input_position, 0);
    JSON_GET_BOOL(event->json, input_multiline, 0);
    JSON_GET_BOOL(event->json, nicklist, 0);
    JSON_GET_BOOL(event->json, nicklist_case_sensitive, 0);
    JSON_GET_BOOL(event->json, nicklist_display_groups, 0);
    /*
     * If the fields are not received from the remote, the time and the prefix
     * are displayed, except in buffers with free content.
     */
    JSON_GET_BOOL(event->json, time_displayed, (free_content) ? 0 : 1);
    JSON_GET_BOOL(event->json, prefix_displayed, (free_content) ? 0 : 1);
    JSON_GET_BOOL(event->json, day_change, 1);
    JSON_GET_NUM(event->json, last_read_line_id, -1);
    JSON_GET_BOOL(event->json, first_line_not_read, 0);

    buffer_props = weechat_hashtable_new (32,
                                          WEECHAT_HASHTABLE_STRING,
                                          WEECHAT_HASHTABLE_STRING,
                                          NULL,
                                          NULL);
    if (!buffer_props)
        return WEECHAT_RC_ERROR;

    /* Buffer base properties */
    weechat_hashtable_set (buffer_props, "type", type);
    weechat_hashtable_set (buffer_props, "hidden", (hidden) ? "1" : "0");
    weechat_hashtable_set (buffer_props, "short_name", short_name);
    weechat_hashtable_set (buffer_props, "title", title);
    weechat_hashtable_set (buffer_props, "modes", modes);
    weechat_hashtable_set (buffer_props, "input_prompt", input_prompt);
    weechat_hashtable_set (buffer_props, "input_multiline",
                           (input_multiline) ? "1" : "0");
    weechat_hashtable_set (buffer_props, "nicklist", (nicklist) ? "1" : "0");
    weechat_hashtable_set (buffer_props, "nicklist_case_sensitive",
                           (nicklist_case_sensitive) ? "1" : "0");
    weechat_hashtable_set (buffer_props, "nicklist_display_groups",
                           (nicklist_display_groups) ? "1" : "0");
    weechat_hashtable_set (buffer_props, "time_for_each_line",
                           (time_displayed) ? "1" : "0");
    weechat_hashtable_set (buffer_props, "prefix_for_each_line",
                           (prefix_displayed) ? "1" : "0");
    weechat_hashtable_set (buffer_props, "day_change",
                           (day_change) ? "1" : "0");

    /* Extra properties for relay */
    weechat_hashtable_set (buffer_props,
                           "localvar_set_relay_remote", event->remote->name);
    snprintf (str_number, sizeof (str_number), "%lld", id);
    weechat_hashtable_set (buffer_props,
                           "localvar_set_relay_remote_id", str_number);
    snprintf (str_number, sizeof (str_number), "%lld", number);
    weechat_hashtable_set (buffer_props,
                           "localvar_set_relay_remote_number", str_number);
    weechat_hashtable_set (buffer_props, "input_get_any_user_data", "1");
    snprintf (str_number, sizeof (str_number), "%lld", last_read_line_id);
    weechat_hashtable_set (buffer_props,
                           "localvar_set_relay_remote_last_read_line_id",
                           str_number);
    weechat_hashtable_set (buffer_props,
                           "localvar_set_relay_remote_first_line_not_read",
                           (first_line_not_read) ? "1" : "0");

    /* If buffer exists, set properties, otherwise create buffer. */
    apply_props = 1;
    ptr_buffer = event->buffer;
    if (!ptr_buffer)
        ptr_buffer = relay_remote_event_search_buffer (event->remote, id);
    if (!ptr_buffer)
    {
        if (weechat_asprintf (&full_name, "remote.%s.%s", event->remote->name, name) >= 0)
        {
            ptr_buffer = weechat_buffer_search ("relay", full_name);
            if (!ptr_buffer)
            {
                /*
                 * Set input content and position only when the buffer is created;
                 * subsequent updates will be handled via the "input" callback.
                 */
                weechat_hashtable_set (buffer_props, "input", input);
                snprintf (str_number, sizeof (str_number), "%d", input_position);
                weechat_hashtable_set (buffer_props, "input_pos", str_number);
                ptr_buffer = weechat_buffer_new_props (
                    full_name, buffer_props,
                    &relay_buffer_input_cb, NULL, NULL,
                    NULL, NULL, NULL);
                apply_props = 0;
            }
            free (full_name);
        }
    }

    if (!ptr_buffer)
        goto end;

    /*
     * New buffer or type changed (lines are removed): reset the number of
     * empty lines received.
     */
    if (!apply_props
        || (weechat_strcmp (weechat_buffer_get_string (ptr_buffer, "type"),
                            type) != 0))
    {
        relay_remote_event_set_empty_lines (event->remote, id, 0);
    }

    if (apply_props)
    {
        weechat_hashtable_map (buffer_props,
                               &relay_remote_event_apply_props, ptr_buffer);
    }

    json_vars = relay_json_object_get (event->json, "local_variables");
    if (relay_json_is_object (json_vars))
    {
        if (weechat_strcmp (event->name, "buffer_localvar_removed") == 0)
        {
            /*
             * We don't know which variables have been removed, so we remove any
             * local variable in the buffer that is not defined in the JSON
             * object "local_variables" received.
             */
            pointers[0] = ptr_buffer;
            pointers[1] = json_vars;
            local_variables = weechat_hdata_pointer (relay_hdata_buffer,
                                                     ptr_buffer,
                                                     "local_variables");
            if (local_variables)
            {
                weechat_hashtable_map (local_variables,
                                       &relay_remote_event_remove_localvar_cb,
                                       pointers);
            }
        }
        else
        {
            /* Add/update local variables. */
            RELAY_JSON_FOREACH(json_var, json_vars)
            {
                if (json_var->key
                    && relay_json_is_string (json_var)
                    && relay_remote_event_check_local_var (json_var->key))
                {
                    snprintf (str_local_var, sizeof (str_local_var),
                              "localvar_set_%s",
                              json_var->key);
                    weechat_buffer_set (ptr_buffer,
                                        str_local_var,
                                        relay_json_get_string (json_var));
                }
            }
        }
    }

    /* Add keys. */
    json_keys = relay_json_object_get (event->json, "keys");
    if (relay_json_is_array (json_keys))
    {
        RELAY_JSON_FOREACH(json_key, json_keys)
        {
            json_key_name = relay_json_object_get (json_key, "key");
            json_key_command = relay_json_object_get (json_key, "command");
            if (relay_json_is_string (json_key_name)
                && relay_json_is_string (json_key_command))
            {
                ptr_key = relay_json_get_string (json_key_name);
                ptr_command = relay_json_get_string (json_key_command);
                if (ptr_key && ptr_command)
                {
                    if (weechat_asprintf (&property, "key_bind_%s", ptr_key) >= 0)
                    {
                        weechat_buffer_set (ptr_buffer, property, ptr_command);
                        free (property);
                    }
                }
            }
        }
    }

    /* Add lines. */
    json_lines = relay_json_object_get (event->json, "lines");
    if (relay_json_is_array (json_lines))
    {
        event_line.name = "buffer_line_added";
        event_line.remote = event->remote;
        event_line.buffer = ptr_buffer;
        RELAY_JSON_FOREACH(json_line, json_lines)
        {
            event_line.json = json_line;
            relay_remote_event_cb_line (&event_line);
            /* Stop if the buffer has been closed by a callback. */
            if (!weechat_buffer_get_string (ptr_buffer, "name"))
                goto end;
        }
    }

    /* Add nicklist groups and nicks. */
    json_nicklist_root = relay_json_object_get (event->json, "nicklist_root");
    if (relay_json_is_object (json_nicklist_root))
        relay_remote_event_handle_nick_group (ptr_buffer, json_nicklist_root);

end:
    weechat_hashtable_free (buffer_props);

    return WEECHAT_RC_OK;
}

/*
 * Callback for event "buffer_cleared".
 */

RELAY_REMOTE_EVENT_CALLBACK(buffer_cleared)
{
    relay_remote_event_set_empty_lines (
        event->remote, relay_remote_event_get_buffer_id (event->buffer), 0);
    weechat_buffer_clear (event->buffer);
    return WEECHAT_RC_OK;
}

/*
 * Callback for event "buffer_closed".
 */

RELAY_REMOTE_EVENT_CALLBACK(buffer_closed)
{
    relay_remote_event_set_empty_lines (
        event->remote, relay_remote_event_get_buffer_id (event->buffer), 0);
    weechat_buffer_close (event->buffer);
    return WEECHAT_RC_OK;
}

/*
 * Callback for an input event.
 */

RELAY_REMOTE_EVENT_CALLBACK(input)
{
    struct t_relay_json *json_obj;
    long long json_number;
    const char *input_prompt, *input;
    char str_pos[64];
    int input_position;

    if (!event || !event->buffer || !event->json)
        return WEECHAT_RC_OK;

    JSON_GET_STR(event->json, input_prompt);
    JSON_GET_STR(event->json, input);
    JSON_GET_NUM(event->json, input_position, 0);

    weechat_buffer_set (event->buffer, "input_prompt", input_prompt);
    weechat_buffer_set (event->buffer, "input", input);
    snprintf (str_pos, sizeof (str_pos), "%d", input_position);
    weechat_buffer_set (event->buffer, "input_pos", str_pos);

    return WEECHAT_RC_OK;
}

/*
 * Callback for event "typing_nick_changed".
 */

RELAY_REMOTE_EVENT_CALLBACK(typing)
{
    struct t_relay_json *json_obj;
    const char *nick, *state;
    char signal_data[1024];

    if (!event || !event->buffer || !event->json)
        return WEECHAT_RC_OK;

    JSON_GET_STR(event->json, nick);
    JSON_GET_STR(event->json, state);
    if (!nick || !nick[0] || !state)
        return WEECHAT_RC_OK;

    if ((strcmp (state, "active") != 0)
        && (strcmp (state, "paused") != 0)
        && (strcmp (state, "done") != 0))
        return WEECHAT_RC_OK;

    snprintf (signal_data, sizeof (signal_data),
              "0x%lx;%s;%s",
              (unsigned long)event->buffer,
              (strcmp (state, "active") == 0) ? "typing" :
              ((strcmp (state, "paused") == 0) ? "paused" : "off"),
              nick);
    weechat_hook_signal_send ("typing_set_nick",
                              WEECHAT_HOOK_SIGNAL_STRING,
                              signal_data);

    return WEECHAT_RC_OK;
}

/*
 * Callback for event "typing_buffer_reset".
 */

RELAY_REMOTE_EVENT_CALLBACK(typing_reset)
{
    if (!event || !event->buffer)
        return WEECHAT_RC_OK;

    weechat_hook_signal_send ("typing_reset_buffer",
                              WEECHAT_HOOK_SIGNAL_POINTER,
                              event->buffer);
    return WEECHAT_RC_OK;
}

/*
 * Clear buffers lines/nicklist for a remote.
 */

void
relay_remote_event_clear_buffers (struct t_relay_remote *remote)
{
    struct t_gui_buffer *ptr_buffer;
    const char *ptr_name;

    if (!remote)
        return;

    weechat_hashtable_remove_all (remote->buffers_empty_lines);

    ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers");
    while (ptr_buffer)
    {
        ptr_name = weechat_buffer_get_string (ptr_buffer, "localvar_relay_remote");
        if (ptr_name && (weechat_strcmp (ptr_name, remote->name) == 0))
        {
            weechat_buffer_clear (ptr_buffer);
            weechat_nicklist_remove_all (ptr_buffer);
        }
        ptr_buffer = weechat_hdata_move (relay_hdata_buffer, ptr_buffer, 1);
    }
}

/*
 * Synchronize with remote by sending two requests:
 *   - "GET /api/buffers": fetch buffers data
 *   - "POST /api/sync": synchronize with remote to receive events
 *
 * All lines of buffers with free content are requested, because a line of
 * these buffers is displayed only if all lines before it were received.
 *
 * Typing notifications of nicks are requested only if the option
 * typing.look.enabled_nicks is enabled (otherwise they are not displayed).
 */

void
relay_remote_event_sync_with_remote (struct t_relay_remote *remote)
{
    struct t_relay_json *json, *json_req1, *json_req2, *json_body;
    struct t_config_option *ptr_option;
    char url[1024];

    if (!remote)
        return;

    json = relay_json_new_array ();
    if (!json)
        goto end;

    /* First request: GET /api/buffers. */
    json_req1 = relay_json_new_object ();
    if (json_req1)
    {
        snprintf (url, sizeof (url),
                  "GET /api/buffers?lines=-%d&lines_free=%d&nicks=true"
                  "&colors=weechat&rgb_colors=true",
                  weechat_config_integer (relay_config_api_remote_get_lines),
                  INT_MAX);
        relay_json_object_add (json_req1, "request",
                               relay_json_new_string (url));
        relay_json_object_add (
            json_req1,
            "request_id",
            relay_json_new_string (RELAY_REMOTE_EVENT_ID_INITIAL_SYNC));
        relay_json_array_add (json, json_req1);
    }

    /* Second request: POST /api/sync. */
    json_req2 = relay_json_new_object ();
    if (json_req2)
    {
        relay_json_object_add (json_req2, "request",
                               relay_json_new_string ("POST /api/sync"));
        json_body = relay_json_new_object ();
        if (!json_body)
        {
            relay_json_free (json_req2);
            goto end;
        }
        relay_json_object_add (json_body, "colors",
                               relay_json_new_string ("weechat"));
        relay_json_object_add (json_body, "rgb_colors",
                               relay_json_new_bool (1));
        ptr_option = weechat_config_get ("typing.look.enabled_nicks");
        if (ptr_option && weechat_config_boolean (ptr_option))
        {
            relay_json_object_add (json_body, "typing",
                                   relay_json_new_bool (1));
        }
        relay_json_object_add (json_req2, "body", json_body);
        relay_json_array_add (json, json_req2);
    }

    relay_remote_network_send_json (remote, json);

end:
    relay_json_free (json);
}

/*
 * Callback for response to GET /api/version.
 */

RELAY_REMOTE_EVENT_CALLBACK(version)
{
    struct t_relay_json *json_obj;
    const char *weechat_version, *weechat_version_git, *relay_api_version;
    char *weechat_version_local;

    if (!event || !event->json)
        return WEECHAT_RC_OK;

    JSON_GET_STR(event->json, weechat_version);
    JSON_GET_STR(event->json, weechat_version_git);
    JSON_GET_STR(event->json, relay_api_version);

    weechat_printf (NULL,
                    _("remote[%s]: WeeChat: %s (%s), API: %s"),
                    event->remote->name,
                    weechat_version,
                    weechat_version_git,
                    relay_api_version);

    if (!event->remote->version_ok)
    {
        /* Check version: the remote API must be exactly the same as local API. */
        if (weechat_strcmp (relay_api_version, RELAY_API_VERSION_STR) != 0)
        {
                weechat_version_local = weechat_info_get ("version", NULL);
                weechat_printf (
                    NULL,
                    _("%sremote[%s]: API version mismatch: "
                      "remote API is %s (WeeChat %s), "
                      "local API %s (WeeChat %s)"),
                    weechat_prefix ("error"),
                    event->remote->name,
                    relay_api_version,
                    weechat_version,
                    RELAY_API_VERSION_STR,
                    weechat_version_local);
                free (weechat_version_local);
                relay_remote_network_disconnect (event->remote);
                return WEECHAT_RC_OK;
        }
        event->remote->version_ok = 1;
        relay_remote_event_clear_buffers (event->remote);
        relay_remote_event_sync_with_remote (event->remote);
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for events "upgrade" and "upgrade_ended".
 */

RELAY_REMOTE_EVENT_CALLBACK(upgrade)
{
    if (!event || !event->remote)
        return WEECHAT_RC_OK;

    relay_remote_network_disconnect (event->remote);
    return WEECHAT_RC_OK;
}

/*
 * Callback for event "quit".
 */

RELAY_REMOTE_EVENT_CALLBACK(quit)
{
    if (!event || !event->remote)
        return WEECHAT_RC_OK;

    relay_remote_network_disconnect (event->remote);
    return WEECHAT_RC_OK;
}

/*
 * Read an event from a remote.
 */

void
relay_remote_event_recv (struct t_relay_remote *remote, const char *data)
{
    struct t_relay_json *json, *json_body, *json_obj;
    long long json_number;
    const char *body_type, *event_name, *request_id;
    long long buffer_id;
    int i, rc, code, initial_sync, merge_stopped;
    struct t_relay_remote_event_cb event_cb[] = {
        /* event (mask), callback (NULL = event ignored) */
        /* note: order is important */
        { "buffer_line_*", &relay_remote_event_cb_line },
        { "buffer_lines_filtered", NULL },
        { "buffer_closing", NULL },
        { "buffer_cleared", &relay_remote_event_cb_buffer_cleared },
        { "buffer_closed", &relay_remote_event_cb_buffer_closed },
        { "buffer_*", &relay_remote_event_cb_buffer },
        { "input_*", &relay_remote_event_cb_input },
        { "typing_nick_changed", &relay_remote_event_cb_typing },
        { "typing_buffer_reset", &relay_remote_event_cb_typing_reset },
        { "nicklist_group_*", &relay_remote_event_cb_nick_group },
        { "nicklist_nick_*", &relay_remote_event_cb_nick },
        { "upgrade*", &relay_remote_event_cb_upgrade },
        { "quit", &relay_remote_event_cb_quit },
        { NULL, NULL },
    };
    t_relay_remote_event_func *callback;
    struct t_relay_remote_event event;

    if (!remote || !data)
        return;

    /* Display debug message. */
    if (weechat_relay_plugin->debug >= 2)
    {
        weechat_printf (NULL,
                        "%s: recv from remote %s: \"%s\"",
                        RELAY_PLUGIN_NAME, remote->name, data);
    }

    json = relay_json_parse (data);
    if (!json)
    {
        weechat_printf (
            NULL,
            _("%sremote[%s]: invalid data received from remote relay: \"%s\""),
            weechat_prefix ("error"),
            remote->name,
            data);
        return;
    }

    merge_stopped = 0;

    event.remote = remote;
    event.name = NULL;
    event.buffer = NULL;
    event.json = NULL;

    JSON_GET_NUM(json, code, -1);
    JSON_GET_STR(json, body_type);
    JSON_GET_STR(json, request_id);
    json_body = relay_json_object_get (json, "body");

    /* Response to the request sent to refresh buffers. */
    if (weechat_strcmp (request_id, RELAY_REMOTE_EVENT_ID_BUFFERS_REFRESH) == 0)
    {
        event.json = ((code == 200)
                      && (weechat_strcmp (body_type, "buffers") == 0)) ?
            json_body : NULL;
        relay_remote_event_buffers_refresh (&event);
        goto end;
    }

    if (!body_type && ((code == 200) || (code == 204)))
        goto end;

    JSON_GET_STR(json, event_name);
    event.name = event_name;
    JSON_GET_NUM(json, buffer_id, -1);

    callback = NULL;

    if (code == 200)
    {
        if ((weechat_strcmp (body_type, "buffers") == 0)
            || (weechat_strcmp (body_type, "buffer") == 0))
        {
            callback = &relay_remote_event_cb_buffer;
        }
        else if (weechat_strcmp (body_type, "version") == 0)
        {
            callback = &relay_remote_event_cb_version;
        }
    }
    else if (event.name)
    {
        for (i = 0; event_cb[i].event_mask; i++)
        {
            if (weechat_string_match (event.name, event_cb[i].event_mask, 1))
            {
                callback = event_cb[i].func;
                break;
            }
        }
    }

    initial_sync = (weechat_strcmp (request_id,
                                    RELAY_REMOTE_EVENT_ID_INITIAL_SYNC) == 0) ?
        1 : 0;

    if (callback)
    {
        event.json = json_body;
        if ((weechat_strcmp (body_type, "buffers") == 0) && initial_sync)
            relay_remote_event_initial_sync_buffers (&event);
        rc = WEECHAT_RC_OK;
        /*
         * The buffer is searched again before each call to the callback:
         * the initial sync and the callback for event "buffer_closed" close
         * buffers, so a pointer searched once and reused for the next calls
         * could point to a freed buffer.
         */
        if (relay_json_is_array (json_body))
        {
            RELAY_JSON_FOREACH(json_obj, json_body)
            {
                event.json = json_obj;
                event.buffer = relay_remote_event_search_buffer (remote,
                                                                 buffer_id);
                rc = (callback) (&event);
            }
        }
        else
        {
            event.buffer = relay_remote_event_search_buffer (remote, buffer_id);
            rc = (callback) (&event);
        }
        if ((weechat_strcmp (body_type, "buffers") == 0) && initial_sync)
            merge_stopped = relay_remote_event_merge_buffers (remote);
        if ((weechat_strcmp (event.name, "buffer_opened") == 0)
            || (weechat_strcmp (event.name, "buffer_type_changed") == 0)
            || (weechat_strcmp (event.name, "buffer_moved") == 0)
            || (weechat_strcmp (event.name, "buffer_merged") == 0)
            || (weechat_strcmp (event.name, "buffer_unmerged") == 0)
            || (weechat_strcmp (event.name, "buffer_closed") == 0))
        {
            relay_remote_event_request_buffers_refresh (remote);
        }
        if (rc == WEECHAT_RC_ERROR)
        {
            weechat_printf (
                NULL,
                _("%sremote[%s]: callback failed for body type \"%s\""),
                weechat_prefix ("error"),
                remote->name,
                body_type);
            goto end;
        }
    }

    if (!remote->synced && initial_sync)
    {
        remote->synced = 1;
        weechat_bar_item_update ("input_prompt");
    }

    /* Merge of buffers stopped on initial sync: refresh buffers. */
    if (merge_stopped)
        relay_remote_event_request_buffers_refresh (remote);

end:
    relay_json_free (json);
}
