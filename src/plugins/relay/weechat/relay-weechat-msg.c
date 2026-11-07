/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Build binary messages for WeeChat protocol */

#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <errno.h>
#include <arpa/inet.h>
#include <zlib.h>
#ifdef HAVE_ZSTD
#include <zstd.h>
#endif

#include "../../weechat-plugin.h"
#include "../relay.h"
#include "relay-weechat.h"
#include "relay-weechat-msg.h"
#include "relay-weechat-nicklist.h"
#include "../relay-buffer.h"
#include "../relay-client.h"
#include "../relay-config.h"
#include "../relay-raw.h"


/*
 * String variables of hdata and infolists, and infos, with a color name or
 * tags of a line, converted for clients that do not support RGB colors
 * (WeeChat color codes are converted in all strings, see function
 * relay_weechat_msg_add_string); the variable name is a mask (see function
 * string_match), "*" for infos.
 * Values of color options in infolist "option" are converted too (see
 * function relay_weechat_msg_add_infolist).
 */

struct t_relay_weechat_msg_color_var relay_weechat_msg_color_vars[] =
{
    { RELAY_WEECHAT_MSG_VAR_HDATA, "nick_group", "color",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_HDATA, "nick", "color",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_HDATA, "nick", "prefix_color",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_HDATA, "line_data", "tags_array",
      RELAY_WEECHAT_MSG_VAR_TAGS },
    { RELAY_WEECHAT_MSG_VAR_INFOLIST, "nicklist", "color",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_INFOLIST, "nicklist", "prefix_color",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_INFOLIST, "hotlist", "color",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_INFOLIST, "bar", "color_*",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_INFOLIST, "buffer_lines", "tags",
      RELAY_WEECHAT_MSG_VAR_TAGS },
    { RELAY_WEECHAT_MSG_VAR_INFOLIST, "buffer_lines", "tag_*",
      RELAY_WEECHAT_MSG_VAR_TAGS },
    { RELAY_WEECHAT_MSG_VAR_INFO, "nick_color_name", "*",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_INFO, "nick_color_name_ignore_case", "*",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { RELAY_WEECHAT_MSG_VAR_INFO, "irc_nick_color_name", "*",
      RELAY_WEECHAT_MSG_VAR_COLOR_NAME },
    { 0, NULL, NULL, 0 },
};

/*
 * Build a new message (for sending to client).
 *
 * If client is NULL or if it did not enable the handshake option
 * "rgb_colors", RGB colors ("#rrggbb") in strings added to the message are
 * replaced by the nearest terminal color.
 *
 * Return pointer to new message, NULL if error.
 */

struct t_relay_weechat_msg *
relay_weechat_msg_new (struct t_relay_client *client, const char *id)
{
    struct t_relay_weechat_msg *new_msg;

    new_msg = malloc (sizeof (*new_msg));
    if (!new_msg)
        return NULL;

    new_msg->id = (id) ? strdup (id) : NULL;
    new_msg->data = malloc (RELAY_WEECHAT_MSG_INITIAL_ALLOC);
    if (!new_msg->data)
    {
        free (new_msg);
        return NULL;
    }
    new_msg->data_alloc = RELAY_WEECHAT_MSG_INITIAL_ALLOC;
    new_msg->data_size = 0;
    new_msg->rgb_colors = (client && client->protocol_data) ?
        RELAY_WEECHAT_DATA(client, rgb_colors) : 0;

    /* Add size and compression flag (they will be set later). */
    relay_weechat_msg_add_int (new_msg, 0);
    relay_weechat_msg_add_char (new_msg, 0);

    /* Add id. */
    relay_weechat_msg_add_string (new_msg, id);

    return new_msg;
}

/*
 * Add some bytes to a message.
 *
 * If the message can not be enlarged (size too big or not enough memory),
 * the message data is freed and set to NULL.
 */

void
relay_weechat_msg_add_bytes (struct t_relay_weechat_msg *msg,
                             const void *buffer, int size)
{
    char *ptr;

    if (!msg || !msg->data || (size <= 0))
        return;

    if (size > INT_MAX - msg->data_size)
        goto error;

    while (msg->data_size + size > msg->data_alloc)
    {
        if (msg->data_alloc > INT_MAX / 2)
            goto error;
        msg->data_alloc *= 2;
        ptr = realloc (msg->data, msg->data_alloc);
        if (!ptr)
            goto error;
        msg->data = ptr;
    }

    memcpy (msg->data + msg->data_size, buffer, size);
    msg->data_size += size;
    return;

error:
    free (msg->data);
    msg->data = NULL;
    msg->data_alloc = 0;
    msg->data_size = 0;
}

/*
 * Set some bytes in a message.
 */

void
relay_weechat_msg_set_bytes (struct t_relay_weechat_msg *msg,
                             int position, const void *buffer, int size)
{
    if (!msg || !msg->data || (position + size) > msg->data_size)
        return;

    memcpy (msg->data + position, buffer, size);
}

/*
 * Add type to a message.
 */

void
relay_weechat_msg_add_type (struct t_relay_weechat_msg *msg, const char *string)
{
    if (string)
        relay_weechat_msg_add_bytes (msg, string, strlen (string));
}

/*
 * Add a char to a message.
 */

void
relay_weechat_msg_add_char (struct t_relay_weechat_msg *msg, char c)
{
    relay_weechat_msg_add_bytes (msg, &c, 1);
}

/*
 * Add an integer to a message.
 */

void
relay_weechat_msg_add_int (struct t_relay_weechat_msg *msg, int value)
{
    uint32_t value32;

    value32 = htonl ((uint32_t)value);
    relay_weechat_msg_add_bytes (msg, &value32, 4);
}

/*
 * Add a long integer to a message.
 */

void
relay_weechat_msg_add_long (struct t_relay_weechat_msg *msg, long value)
{
    char str_long[128];
    unsigned char length;

    snprintf (str_long, sizeof (str_long), "%ld", value);
    length = strlen (str_long);
    relay_weechat_msg_add_bytes (msg, &length, 1);
    relay_weechat_msg_add_bytes (msg, str_long, length);
}

/*
 * Add a long long integer to a message.
 */

void
relay_weechat_msg_add_longlong (struct t_relay_weechat_msg *msg,
                                long long value)
{
    char str_longlong[128];
    unsigned char length;

    snprintf (str_longlong, sizeof (str_longlong), "%lld", value);
    length = strlen (str_longlong);
    relay_weechat_msg_add_bytes (msg, &length, 1);
    relay_weechat_msg_add_bytes (msg, str_longlong, length);
}

/*
 * Add length + string to a message.
 *
 * If the client does not support RGB colors (handshake option "rgb_colors"),
 * RGB colors in WeeChat color codes are replaced by the nearest terminal
 * color.
 */

void
relay_weechat_msg_add_string (struct t_relay_weechat_msg *msg,
                              const char *string)
{
    char *downgraded;
    int length;

    if (string)
    {
        /*
         * If client does not support RGB colors, replace them by the nearest
         * terminal color.
         */
        downgraded = (msg->rgb_colors) ? NULL : relay_downgrade_rgb (string, 0);
        if (downgraded)
            string = downgraded;
        length = strlen (string);
        relay_weechat_msg_add_int (msg, length);
        if (length > 0)
            relay_weechat_msg_add_bytes (msg, string, length);
        free (downgraded);
    }
    else
    {
        relay_weechat_msg_add_int (msg, -1);
    }
}

/*
 * Add a color name (for example "lightred" or "#ff8800") to a message.
 *
 * If the client does not support RGB colors (handshake option "rgb_colors"),
 * RGB colors in the name are replaced by the nearest terminal color.
 */

void
relay_weechat_msg_add_color_name (struct t_relay_weechat_msg *msg,
                                  const char *name)
{
    char *downgraded;

    downgraded = (msg->rgb_colors) ? NULL : relay_downgrade_rgb (name, 1);
    relay_weechat_msg_add_string (msg, (downgraded) ? downgraded : name);
    free (downgraded);
}

/*
 * Add a string variable of a hdata or an infolist, or the result of an info
 * (with variable ""), to a message.
 *
 * If the client does not support RGB colors (handshake option "rgb_colors"),
 * RGB colors in color names and tags of lines (see
 * relay_weechat_msg_color_vars) are replaced by the nearest terminal color.
 */

void
relay_weechat_msg_add_var_string (struct t_relay_weechat_msg *msg,
                                  enum t_relay_weechat_msg_var_source source,
                                  const char *object, const char *var,
                                  const char *value)
{
    char *downgraded;
    int i;

    downgraded = NULL;
    if (!msg->rgb_colors && value && value[0])
    {
        for (i = 0; relay_weechat_msg_color_vars[i].object; i++)
        {
            if ((relay_weechat_msg_color_vars[i].source != source)
                || (strcmp (relay_weechat_msg_color_vars[i].object, object) != 0))
            {
                continue;
            }
            if (weechat_string_match (var, relay_weechat_msg_color_vars[i].var,
                                      1))
            {
                downgraded = (relay_weechat_msg_color_vars[i].type
                              == RELAY_WEECHAT_MSG_VAR_COLOR_NAME) ?
                    relay_downgrade_rgb (value, 1) :
                    relay_downgrade_tags (value);
                break;
            }
        }
    }

    relay_weechat_msg_add_string (msg, (downgraded) ? downgraded : value);
    free (downgraded);
}

/*
 * Add buffer (length + data) to a message.
 */

void
relay_weechat_msg_add_buffer (struct t_relay_weechat_msg *msg,
                              void *buffer, int length)
{
    if (buffer)
    {
        relay_weechat_msg_add_int (msg, length);
        if (length > 0)
            relay_weechat_msg_add_bytes (msg, buffer, length);
    }
    else
    {
        relay_weechat_msg_add_int (msg, -1);
    }
}

/*
 * Add a pointer to a message.
 */

void
relay_weechat_msg_add_pointer (struct t_relay_weechat_msg *msg, void *pointer)
{
    char str_pointer[128];
    unsigned char length;

    snprintf (str_pointer, sizeof (str_pointer),
              "%lx", (unsigned long)pointer);
    length = strlen (str_pointer);
    relay_weechat_msg_add_bytes (msg, &length, 1);
    relay_weechat_msg_add_bytes (msg, str_pointer, length);
}

/*
 * Add a time to a message.
 */

void
relay_weechat_msg_add_time (struct t_relay_weechat_msg *msg, time_t time)
{
    char str_time[128];
    unsigned char length;

    snprintf (str_time, sizeof (str_time), "%lld", (long long)time);
    length = strlen (str_time);
    relay_weechat_msg_add_bytes (msg, &length, 1);
    relay_weechat_msg_add_bytes (msg, str_time, length);
}

/*
 * Add items of hashtable to a message.
 */

void
relay_weechat_msg_hashtable_map_cb (void *data,
                                    struct t_hashtable *hashtable,
                                    const void *key, const void *value)
{
    struct t_relay_weechat_msg *msg;
    char *types[2] = { "type_keys", "type_values" };
    const void *pointers[2];
    const char *type;
    int i;

    msg = (struct t_relay_weechat_msg *)data;
    pointers[0] = key;
    pointers[1] = value;

    for (i = 0; i < 2; i++)
    {
        type = weechat_hashtable_get_string (hashtable, types[i]);
        if (strcmp (type, WEECHAT_HASHTABLE_INTEGER) == 0)
            relay_weechat_msg_add_int (msg, *((int *)pointers[i]));
        else if (strcmp (type, WEECHAT_HASHTABLE_STRING) == 0)
            relay_weechat_msg_add_string (msg, (const char *)pointers[i]);
        else if (strcmp (type, WEECHAT_HASHTABLE_POINTER) == 0)
            relay_weechat_msg_add_pointer (msg, (void *)pointers[i]);
        else if (strcmp (type, WEECHAT_HASHTABLE_BUFFER) == 0)
            relay_weechat_msg_add_pointer (msg, (void *)pointers[i]);
        else if (strcmp (type, WEECHAT_HASHTABLE_TIME) == 0)
            relay_weechat_msg_add_time (msg, *((time_t *)pointers[i]));
        else if (strcmp (type, WEECHAT_HASHTABLE_LONGLONG) == 0)
            relay_weechat_msg_add_longlong (msg, *((long long *)pointers[i]));
    }
}

/*
 * Add a hashtable to a message.
 */

void
relay_weechat_msg_add_hashtable (struct t_relay_weechat_msg *msg,
                                 struct t_hashtable *hashtable)
{
    char *types[2] = { "type_keys", "type_values" };
    const char *type;
    int i, count;

    for (i = 0; i < 2; i++)
    {
        type = weechat_hashtable_get_string (hashtable, types[i]);
        if (strcmp (type, WEECHAT_HASHTABLE_INTEGER) == 0)
            relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_INT);
        else if (strcmp (type, WEECHAT_HASHTABLE_STRING) == 0)
            relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_STRING);
        else if (strcmp (type, WEECHAT_HASHTABLE_POINTER) == 0)
            relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_POINTER);
        else if (strcmp (type, WEECHAT_HASHTABLE_BUFFER) == 0)
            relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_POINTER);
        else if (strcmp (type, WEECHAT_HASHTABLE_TIME) == 0)
            relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_TIME);
        else if (strcmp (type, WEECHAT_HASHTABLE_LONGLONG) == 0)
            relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_LONG);
    }

    /* Number of items */
    count = weechat_hashtable_get_integer (hashtable, "items_count");
    relay_weechat_msg_add_int (msg, count);

    /* Add all items. */
    weechat_hashtable_map (hashtable,
                           &relay_weechat_msg_hashtable_map_cb, msg);
}

/*
 * Add recursively hdata for a path to a message.
 *
 * Return the number of hdata objects added to message.
 */

int
relay_weechat_msg_add_hdata_path (struct t_relay_weechat_msg *msg,
                                  char **list_path,
                                  int index_path,
                                  void **path_pointers,
                                  struct t_hdata *hdata,
                                  void *pointer,
                                  const char *hdata_name,
                                  char **list_keys)
{
    int num_added, i, j, count, count_all, var_type, array_size, max_array_size;
    int length;
    char *pos, *pos2, *str_count, *name;
    void *sub_pointer;
    struct t_hdata *sub_hdata;
    const char *sub_hdata_name, *ptr_string;

    num_added = 0;

    count_all = 0;
    count = 0;
    pos = strchr (list_path[index_path], '(');
    if (pos)
    {
        pos2 = strchr (pos + 1, ')');
        if (pos2 && (pos2 > pos + 1))
        {
            str_count = weechat_strndup (pos + 1, pos2 - (pos + 1));
            if (str_count)
            {
                if (strcmp (str_count, "*") == 0)
                    count_all = 1;
                else
                {
                    if (weechat_util_parse_int (str_count, 10, &count))
                    {
                        if (count > 0)
                            count--;
                        else if (count < 0)
                            count++;
                    }
                    else
                        count = 0;
                }
                free (str_count);
            }
        }
    }

    while (pointer)
    {
        /* Stop if message data has been freed (message too big). */
        if (!msg->data)
            break;

        path_pointers[index_path] = pointer;

        if (list_path[index_path + 1])
        {
            /* Recursive call with next path */
            pos = strchr (list_path[index_path + 1], '(');
            if (pos)
                pos[0] = '\0';
            sub_pointer = weechat_hdata_pointer (hdata, pointer, list_path[index_path + 1]);
            sub_hdata_name = weechat_hdata_get_var_hdata (hdata, list_path[index_path + 1]);
            if (pos)
                pos[0] = '(';
            if (sub_pointer && sub_hdata_name)
            {
                sub_hdata = weechat_hdata_get (sub_hdata_name);
                if (sub_hdata)
                {
                    num_added += relay_weechat_msg_add_hdata_path (msg,
                                                                   list_path,
                                                                   index_path + 1,
                                                                   path_pointers,
                                                                   sub_hdata,
                                                                   sub_pointer,
                                                                   hdata_name,
                                                                   list_keys);
                }
            }
        }
        else
        {
            /* Last path? Then get pointer + values and fill message with them. */
            for (i = 0; list_path[i]; i++)
            {
                relay_weechat_msg_add_pointer (msg, path_pointers[i]);
            }
            for (i = 0; list_keys[i]; i++)
            {
                var_type = weechat_hdata_get_var_type (hdata, list_keys[i]);
                if ((var_type >= 0) && (var_type != WEECHAT_HDATA_OTHER))
                {
                    max_array_size = 1;
                    array_size = weechat_hdata_get_var_array_size (hdata,
                                                                   pointer,
                                                                   list_keys[i]);
                    if (array_size >= 0)
                    {
                        switch (var_type)
                        {
                            case WEECHAT_HDATA_CHAR:
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_CHAR);
                                break;
                            case WEECHAT_HDATA_INTEGER:
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_INT);
                                break;
                            case WEECHAT_HDATA_LONG:
                            case WEECHAT_HDATA_LONGLONG:
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_LONG);
                                break;
                            case WEECHAT_HDATA_STRING:
                            case WEECHAT_HDATA_SHARED_STRING:
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_STRING);
                                break;
                            case WEECHAT_HDATA_POINTER:
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_POINTER);
                                break;
                            case WEECHAT_HDATA_TIME:
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_TIME);
                                break;
                            case WEECHAT_HDATA_HASHTABLE:
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_HASHTABLE);
                                break;
                        }
                        relay_weechat_msg_add_int (msg, array_size);
                        max_array_size = array_size;
                    }
                    length = 16 + strlen (list_keys[i]) + 1;
                    name = malloc (length);
                    if (name)
                    {
                        for (j = 0; j < max_array_size; j++)
                        {
                            snprintf (name, length, "%d|%s", j, list_keys[i]);
                            switch (var_type)
                            {
                                case WEECHAT_HDATA_CHAR:
                                    relay_weechat_msg_add_char (msg,
                                                                weechat_hdata_char (hdata,
                                                                                    pointer,
                                                                                    name));
                                    break;
                                case WEECHAT_HDATA_INTEGER:
                                    relay_weechat_msg_add_int (msg,
                                                               weechat_hdata_integer (hdata,
                                                                                      pointer,
                                                                                      name));
                                    break;
                                case WEECHAT_HDATA_LONG:
                                    relay_weechat_msg_add_long (msg,
                                                                weechat_hdata_long (hdata,
                                                                                    pointer,
                                                                                    name));
                                    break;
                                case WEECHAT_HDATA_LONGLONG:
                                    relay_weechat_msg_add_longlong (msg,
                                                                    weechat_hdata_longlong (hdata,
                                                                                            pointer,
                                                                                            name));
                                    break;
                                case WEECHAT_HDATA_STRING:
                                case WEECHAT_HDATA_SHARED_STRING:
                                    ptr_string = weechat_hdata_string (hdata,
                                                                       pointer,
                                                                       name);
                                    relay_weechat_msg_add_var_string (
                                        msg, RELAY_WEECHAT_MSG_VAR_HDATA,
                                        hdata_name, list_keys[i],
                                        ptr_string);
                                    break;
                                case WEECHAT_HDATA_POINTER:
                                    relay_weechat_msg_add_pointer (msg,
                                                                   weechat_hdata_pointer (hdata,
                                                                                          pointer,
                                                                                          name));
                                    break;
                                case WEECHAT_HDATA_TIME:
                                    relay_weechat_msg_add_time (msg,
                                                                weechat_hdata_time (hdata,
                                                                                    pointer,
                                                                                    name));
                                    break;
                                case WEECHAT_HDATA_HASHTABLE:
                                    relay_weechat_msg_add_hashtable (msg,
                                                                     weechat_hdata_hashtable (hdata,
                                                                                              pointer,
                                                                                              name));
                                    break;
                            }
                        }
                        free (name);
                    }
                }
            }
            num_added++;
        }
        if (count_all)
        {
            pointer = weechat_hdata_move (hdata, pointer, 1);
        }
        else if (count == 0)
            pointer = NULL;
        else if (count > 0)
        {
            pointer = weechat_hdata_move (hdata, pointer, 1);
            count--;
        }
        else
        {
            pointer = weechat_hdata_move (hdata, pointer, -1);
            count++;
        }
        if (!pointer)
            break;
    }

    return num_added;
}

/*
 * Check if a pointer received from a client is in one of the lists of hdata.
 *
 * The pointer is searched in all lists of hdata (with or without flag
 * "check_pointers"); if the hdata has no list, the pointer is considered
 * invalid, because it can not be checked.
 *
 * Return:
 *   1: pointer found in a list of hdata
 *   0: pointer not found (or hdata without list)
 */

int
relay_weechat_msg_hdata_check_pointer (struct t_hdata *hdata, void *pointer)
{
    char **lists;
    void *ptr_list;
    int i, num_lists, found;

    if (!hdata || !pointer)
        return 0;

    lists = weechat_string_split (weechat_hdata_get_string (hdata, "list_keys"),
                                  ",", NULL,
                                  WEECHAT_STRING_SPLIT_STRIP_LEFT
                                  | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                  | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                  0, &num_lists);
    if (!lists)
        return 0;

    found = 0;
    for (i = 0; i < num_lists; i++)
    {
        ptr_list = weechat_hdata_get_list (hdata, lists[i]);
        if (ptr_list && weechat_hdata_check_pointer (hdata, ptr_list, pointer))
        {
            found = 1;
            break;
        }
    }

    weechat_string_free_split (lists);

    return found;
}

/*
 * Add a hdata to a message.
 *
 * Argument path has format:
 *   hdata_head:ptr->var->var->...->var
 * where ptr can be a list name or a pointer (0x12345)
 *
 * Argument keys is optional: if not NULL, comma-separated list of keys to
 * return for hdata.
 *
 * The path can have at most RELAY_WEECHAT_MSG_HDATA_MAX_PATH elements.
 *
 * If check_pointer == 1 (pointer received from a client), the pointer must be
 * found in a list of hdata_head.
 *
 * Return:
 *   1: hdata added to message
 *   0: error (hdata NOT added to message)
 */

int
relay_weechat_msg_add_hdata (struct t_relay_weechat_msg *msg,
                             const char *path, const char *keys,
                             int check_pointer)
{
    struct t_hdata *ptr_hdata_head, *ptr_hdata;
    char *hdata_head, **list_keys, *keys_types, **list_path;
    char **path_returned, *pos_paren;
    const char *hdata_name, *last_hdata_name, *array_size, *pos;
    void *pointer, **path_pointers;
    unsigned long value;
    int rc, num_keys, num_path, i, type, pos_count, count, rc_sscanf;
    int valid_pointer;
    uint32_t count32;

    rc = 0;

    hdata_head = NULL;
    list_keys = NULL;
    num_keys = 0;
    keys_types = NULL;
    list_path = NULL;
    num_path = 0;
    path_returned = NULL;

    /* Extract hdata name (head) from path. */
    pos = strchr (path, ':');
    if (!pos)
        goto end;
    hdata_head = weechat_strndup (path, pos - path);
    if (!hdata_head)
        goto end;
    ptr_hdata_head = weechat_hdata_get (hdata_head);
    if (!ptr_hdata_head)
        goto end;

    /* Split path. */
    list_path = weechat_string_split (pos + 1, "/", NULL,
                                      WEECHAT_STRING_SPLIT_STRIP_LEFT
                                      | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                      | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                      RELAY_WEECHAT_MSG_HDATA_MAX_PATH + 1,
                                      &num_path);
    if (!list_path || (num_path > RELAY_WEECHAT_MSG_HDATA_MAX_PATH))
        goto end;

    /* Extract pointer from first path (direct pointer or list name). */
    pointer = NULL;
    pos_paren = strchr (list_path[0], '(');
    if (pos_paren)
        pos_paren[0] = '\0';
    if (strncmp (list_path[0], "0x", 2) == 0)
    {
        rc_sscanf = sscanf (list_path[0], "%lx", &value);
        if ((rc_sscanf != EOF) && (rc_sscanf != 0))
        {
            pointer = (void *)value;
            if (check_pointer)
            {
                valid_pointer = relay_weechat_msg_hdata_check_pointer (
                    ptr_hdata_head, pointer);
            }
            else
            {
                valid_pointer = weechat_hdata_check_pointer (ptr_hdata_head,
                                                             NULL, pointer);
            }
            if (!valid_pointer)
            {
                if (weechat_relay_plugin->debug >= 1)
                {
                    weechat_printf (NULL,
                                    _("%s: invalid pointer in hdata path: "
                                      "\"%s\""),
                                    RELAY_PLUGIN_NAME,
                                    path);
                }
                goto end;
            }
        }
    }
    else
        pointer = weechat_hdata_get_list (ptr_hdata_head, list_path[0]);
    if (pos_paren)
        pos_paren[0] = '(';
    if (!pointer)
        goto end;

    /*
     * Build string with path where:
     * - counters are removed
     * - variable names are replaced by hdata name.
     */
    path_returned = weechat_string_dyn_alloc (256);
    if (!path_returned)
        goto end;
    ptr_hdata = ptr_hdata_head;
    last_hdata_name = hdata_head;
    weechat_string_dyn_concat (path_returned, hdata_head, -1);
    for (i = 1; i < num_path; i++)
    {
        pos_paren = strchr (list_path[i], '(');
        if (pos_paren)
            pos_paren[0] = '\0';
        hdata_name = weechat_hdata_get_var_hdata (ptr_hdata, list_path[i]);
        if (!hdata_name)
            goto end;
        ptr_hdata = weechat_hdata_get (hdata_name);
        if (!ptr_hdata)
            goto end;
        last_hdata_name = hdata_name;
        weechat_string_dyn_concat (path_returned, "/", -1);
        weechat_string_dyn_concat (path_returned, hdata_name, -1);
        if (pos_paren)
            pos_paren[0] = '(';
    }

    /* Split keys. */
    if (!keys)
        keys = weechat_hdata_get_string (ptr_hdata, "var_keys");
    list_keys = weechat_string_split (keys, ",", NULL,
                                      WEECHAT_STRING_SPLIT_STRIP_LEFT
                                      | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                      | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                      0, &num_keys);
    if (!list_keys)
        goto end;

    /* Build string with list of keys with types: "key1:type1,key2:type2,...". */
    keys_types = malloc (strlen (keys) + (num_keys * 8) + 1);
    if (!keys_types)
        goto end;
    keys_types[0] = '\0';
    for (i = 0; i < num_keys; i++)
    {
        type = weechat_hdata_get_var_type (ptr_hdata, list_keys[i]);
        if ((type >= 0) && (type != WEECHAT_HDATA_OTHER))
        {
            if (keys_types[0])
                strcat (keys_types, ",");
            strcat (keys_types, list_keys[i]);
            strcat (keys_types, ":");
            array_size = weechat_hdata_get_var_array_size_string (ptr_hdata,
                                                                  NULL,
                                                                  list_keys[i]);
            if (array_size)
                strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_ARRAY);
            else
            {
                switch (type)
                {
                    case WEECHAT_HDATA_CHAR:
                        strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_CHAR);
                        break;
                    case WEECHAT_HDATA_INTEGER:
                        strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_INT);
                        break;
                    case WEECHAT_HDATA_LONG:
                    case WEECHAT_HDATA_LONGLONG:
                        strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_LONG);
                        break;
                    case WEECHAT_HDATA_STRING:
                    case WEECHAT_HDATA_SHARED_STRING:
                        strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_STRING);
                        break;
                    case WEECHAT_HDATA_POINTER:
                        strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_POINTER);
                        break;
                    case WEECHAT_HDATA_TIME:
                        strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_TIME);
                        break;
                    case WEECHAT_HDATA_HASHTABLE:
                        strcat (keys_types, RELAY_WEECHAT_MSG_OBJ_HASHTABLE);
                        break;
                }
            }
        }
    }
    if (!keys_types[0])
        goto end;

    /* Start hdata in message. */
    relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_HDATA);
    relay_weechat_msg_add_string (msg, *path_returned);
    relay_weechat_msg_add_string (msg, keys_types);

    /* "count" will be set later, with number of objects in hdata. */
    pos_count = msg->data_size;
    count = 0;
    relay_weechat_msg_add_int (msg, 0);
    path_pointers = malloc (sizeof (*path_pointers) * num_path);
    if (path_pointers)
    {
        count = relay_weechat_msg_add_hdata_path (msg,
                                                  list_path,
                                                  0,
                                                  path_pointers,
                                                  ptr_hdata_head,
                                                  pointer,
                                                  last_hdata_name,
                                                  list_keys);
        free (path_pointers);
    }
    count32 = htonl ((uint32_t)count);
    relay_weechat_msg_set_bytes (msg, pos_count, &count32, 4);

    rc = 1;

end:
    weechat_string_free_split (list_keys);
    free (keys_types);
    weechat_string_free_split (list_path);
    weechat_string_dyn_free (path_returned, 1);
    free (hdata_head);

    return rc;
}

/*
 * Add an infolist to a message.
 */

void
relay_weechat_msg_add_infolist (struct t_relay_weechat_msg *msg,
                                const char *name,
                                void *pointer,
                                const char *arguments)
{
    struct t_infolist *ptr_infolist;
    const char *fields;
    char **list_fields;
    void *buf_ptr;
    int num_fields, i, buf_size, color_option;
    int pos_count_items, count_items, pos_count_vars, count_vars;
    uint32_t count32;

    ptr_infolist = weechat_infolist_get (name, pointer, arguments);
    if (!ptr_infolist)
        return;

    /* Start infolist in message. */
    relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_INFOLIST);
    relay_weechat_msg_add_string (msg, name);

    /* Count of items will be set later, with number of items in infolist. */
    pos_count_items = msg->data_size;
    count_items = 0;
    relay_weechat_msg_add_int (msg, 0);

    while (weechat_infolist_next (ptr_infolist))
    {
        /* Option of type color: its values are color names. */
        color_option = (strcmp (name, "option") == 0)
            && (weechat_strcmp (weechat_infolist_string (ptr_infolist, "type"),
                                "color") == 0);
        fields = weechat_infolist_fields (ptr_infolist);
        if (fields)
        {
            list_fields = weechat_string_split (
                fields,
                ",",
                NULL,
                WEECHAT_STRING_SPLIT_STRIP_LEFT
                | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                0,
                &num_fields);
            if (list_fields)
            {
                count_items++;
                pos_count_vars = msg->data_size;
                count_vars = 0;
                relay_weechat_msg_add_int (msg, 0);
                for (i = 0; i < num_fields; i++)
                {
                    if (strlen (list_fields[i]) > 2)
                    {
                        count_vars++;
                        relay_weechat_msg_add_string (msg, list_fields[i] + 2);
                        switch (list_fields[i][0])
                        {
                            case 'i':
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_INT);
                                relay_weechat_msg_add_int (msg,
                                                           weechat_infolist_integer (ptr_infolist,
                                                                                     list_fields[i] + 2));
                                break;
                            case 's':
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_STRING);
                                if (color_option
                                    && ((strcmp (list_fields[i] + 2, "value") == 0)
                                        || (strcmp (list_fields[i] + 2, "default_value") == 0)
                                        || (strcmp (list_fields[i] + 2, "parent_value") == 0)))
                                {
                                    relay_weechat_msg_add_color_name (
                                        msg,
                                        weechat_infolist_string (ptr_infolist,
                                                                 list_fields[i] + 2));
                                }
                                else
                                {
                                    relay_weechat_msg_add_var_string (
                                        msg, RELAY_WEECHAT_MSG_VAR_INFOLIST, name,
                                        list_fields[i] + 2,
                                        weechat_infolist_string (ptr_infolist,
                                                                 list_fields[i] + 2));
                                }
                                break;
                            case 'p':
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_POINTER);
                                relay_weechat_msg_add_pointer (msg,
                                                               weechat_infolist_pointer (ptr_infolist,
                                                                                         list_fields[i] + 2));
                                break;
                            case 'b':
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_BUFFER);
                                buf_ptr = weechat_infolist_buffer (ptr_infolist,
                                                                   list_fields[i] + 2,
                                                                   &buf_size);
                                relay_weechat_msg_add_buffer (msg, buf_ptr, buf_size);
                                break;
                            case 't':
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_TIME);
                                relay_weechat_msg_add_time (msg,
                                                            weechat_infolist_time (ptr_infolist,
                                                                                   list_fields[i] + 2));
                                break;
                            case 'l':
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_LONG);
                                relay_weechat_msg_add_long (msg,
                                                            weechat_infolist_long (ptr_infolist,
                                                                                   list_fields[i] + 2));
                                break;
                            case 'L':
                                relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_LONG);
                                relay_weechat_msg_add_longlong (msg,
                                                                weechat_infolist_longlong (ptr_infolist,
                                                                                           list_fields[i] + 2));
                                break;
                        }
                    }
                }

                /* Set count of variables in item. */
                count32 = htonl ((uint32_t)count_vars);
                relay_weechat_msg_set_bytes (msg, pos_count_vars, &count32, 4);

                weechat_string_free_split (list_fields);
            }
        }
    }

    /* Set count of items. */
    count32 = htonl ((uint32_t)count_items);
    relay_weechat_msg_set_bytes (msg, pos_count_items, &count32, 4);

    weechat_infolist_free (ptr_infolist);
}

/*
 * Add nicklist for a buffer, as hdata object.
 *
 * Argument "nicklist" contains nicklist diffs. If it is NULL or don't have
 * items inside, full nicklist is sent.
 *
 * Return the number of nicks+groups added to message.
 */

int
relay_weechat_msg_add_nicklist_buffer (struct t_relay_weechat_msg *msg,
                                       struct t_gui_buffer *buffer,
                                       struct t_relay_weechat_nicklist *nicklist)
{
    int count, i;
    struct t_gui_nick_group *ptr_group;
    struct t_gui_nick *ptr_nick;

    count = 0;

    if (nicklist)
    {
        /* Send nicklist diffs. */
        for (i = 0; i < nicklist->items_count; i++)
        {
            relay_weechat_msg_add_pointer (msg, buffer);
            relay_weechat_msg_add_pointer (msg, nicklist->items[i].pointer);
            relay_weechat_msg_add_char (msg, nicklist->items[i].diff);
            relay_weechat_msg_add_char (msg, nicklist->items[i].group);
            relay_weechat_msg_add_char (msg, nicklist->items[i].visible);
            relay_weechat_msg_add_int (msg, nicklist->items[i].level);
            relay_weechat_msg_add_string (msg, nicklist->items[i].name);
            relay_weechat_msg_add_color_name (msg, nicklist->items[i].color);
            relay_weechat_msg_add_string (msg, nicklist->items[i].prefix);
            relay_weechat_msg_add_color_name (msg,
                                              nicklist->items[i].prefix_color);
            count++;
        }
    }
    else
    {
        /* Send full nicklist. */
        ptr_group = NULL;
        ptr_nick = NULL;
        weechat_nicklist_get_next_item (buffer, &ptr_group, &ptr_nick);
        while (ptr_group || ptr_nick)
        {
            if (ptr_nick)
            {
                relay_weechat_msg_add_pointer (msg, buffer);
                relay_weechat_msg_add_pointer (msg, ptr_nick);
                relay_weechat_msg_add_char (msg, 0); /* group */
                relay_weechat_msg_add_char (
                    msg,
                    (char)weechat_hdata_integer (relay_hdata_nick,
                                                 ptr_nick,
                                                 "visible"));
                relay_weechat_msg_add_int (msg, 0); /* level */
                relay_weechat_msg_add_string (
                    msg,
                    weechat_hdata_string (relay_hdata_nick,
                                          ptr_nick,
                                          "name"));
                relay_weechat_msg_add_color_name (
                    msg,
                    weechat_hdata_string (relay_hdata_nick,
                                          ptr_nick,
                                          "color"));
                relay_weechat_msg_add_string (
                    msg,
                    weechat_hdata_string (relay_hdata_nick,
                                          ptr_nick,
                                          "prefix"));
                relay_weechat_msg_add_color_name (
                    msg,
                    weechat_hdata_string (relay_hdata_nick,
                                          ptr_nick,
                                          "prefix_color"));
                count++;
            }
            else
            {
                relay_weechat_msg_add_pointer (msg, buffer);
                relay_weechat_msg_add_pointer (msg, ptr_group);
                relay_weechat_msg_add_char (msg, 1); /* group */
                relay_weechat_msg_add_char (
                    msg,
                    (char)weechat_hdata_integer (relay_hdata_nick_group,
                                                 ptr_group,
                                                 "visible"));
                relay_weechat_msg_add_int (
                    msg,
                    weechat_hdata_integer (relay_hdata_nick_group,
                                           ptr_group,
                                           "level"));
                relay_weechat_msg_add_string (
                    msg,
                    weechat_hdata_string (relay_hdata_nick_group,
                                          ptr_group,
                                          "name"));
                relay_weechat_msg_add_color_name (
                    msg,
                    weechat_hdata_string (relay_hdata_nick_group,
                                          ptr_group,
                                          "color"));
                relay_weechat_msg_add_string (msg, NULL); /* prefix */
                relay_weechat_msg_add_string (msg, NULL); /* prefix_color */
                count++;
            }
            weechat_nicklist_get_next_item (buffer, &ptr_group, &ptr_nick);
        }
    }

    return count;
}

/*
 * Add nicklist for one or all buffers, as hdata object.
 *
 * Argument "nicklist" contains nicklist diffs. If it is NULL or don't have
 * items inside, full nicklist is sent.
 */

void
relay_weechat_msg_add_nicklist (struct t_relay_weechat_msg *msg,
                                struct t_gui_buffer *buffer,
                                struct t_relay_weechat_nicklist *nicklist)
{
    char str_vars[512];
    struct t_gui_buffer *ptr_buffer;
    int pos_count, count;
    uint32_t count32;

    snprintf (str_vars, sizeof (str_vars),
              "%sgroup:chr,visible:chr,level:int,"
              "name:str,color:str,"
              "prefix:str,prefix_color:str",
              (nicklist) ? "_diff:chr," : "");

    relay_weechat_msg_add_type (msg, RELAY_WEECHAT_MSG_OBJ_HDATA);
    relay_weechat_msg_add_string (msg, "buffer/nicklist_item");
    relay_weechat_msg_add_string (msg, str_vars);

    /* "count" will be set later, with number of objects in hdata. */
    pos_count = msg->data_size;
    count = 0;
    relay_weechat_msg_add_int (msg, 0);

    if (buffer)
    {
        count += relay_weechat_msg_add_nicklist_buffer (msg, buffer, nicklist);
    }
    else
    {
        ptr_buffer = weechat_hdata_get_list (relay_hdata_buffer, "gui_buffers");
        while (ptr_buffer)
        {
            count += relay_weechat_msg_add_nicklist_buffer (msg, ptr_buffer, NULL);
            ptr_buffer = weechat_hdata_move (relay_hdata_buffer, ptr_buffer, 1);
        }
    }

    count32 = htonl ((uint32_t)count);
    relay_weechat_msg_set_bytes (msg, pos_count, &count32, 4);
}

/*
 * Compress the message with zlib.
 *
 * Return:
 *   1: OK, message compressed and sent
 *   0: error, no message sent
 */

int
relay_weechat_msg_compress_zlib (struct t_relay_client *client,
                                 struct t_relay_weechat_msg *msg)
{
    char raw_message[1024];
    uint32_t size32;
    Bytef *dest;
    uLongf dest_size;
    struct timeval tv1, tv2;
    long long time_diff;
    int rc, rc_compress, compression, compression_level;

    rc = 0;
    dest = NULL;

    dest_size = compressBound (msg->data_size - 5);
    dest = malloc (dest_size + 5);
    if (!dest)
        goto error;

    /* Convert % to zlib compression level (1-9). */
    compression = weechat_config_integer (relay_config_network_compression);
    compression_level = (((compression - 1) * 9) / 100) + 1;

    gettimeofday (&tv1, NULL);
    rc_compress = compress2 (
        dest + 5,
        &dest_size,
        (Bytef *)(msg->data + 5),
        msg->data_size - 5,
        compression_level);
    gettimeofday (&tv2, NULL);
    time_diff = weechat_util_timeval_diff (&tv1, &tv2);
    if ((rc_compress != Z_OK) || ((int)dest_size + 5 >= msg->data_size))
        goto error;

    /* Set size and compression flag. */
    size32 = htonl ((uint32_t)(dest_size + 5));
    memcpy (dest, &size32, 4);
    dest[4] = RELAY_WEECHAT_COMPRESSION_ZLIB;

    /* Display message in raw buffer. */
    snprintf (raw_message, sizeof (raw_message),
              "obj: %d/%d bytes (zlib: %d%%, %.2fms), id: %s",
              (int)dest_size + 5,
              msg->data_size,
              100 - ((((int)dest_size + 5) * 100) / msg->data_size),
              ((float)time_diff) / 1000,
              msg->id);

    /* Send compressed data. */
    relay_client_send (client, RELAY_MSG_STANDARD,
                       (const char *)dest, dest_size + 5,
                       raw_message);

    rc = 1;

error:
    free (dest);

    return rc;
}

/*
 * Compress the message with zstd.
 *
 * Return:
 *   1: OK, message compressed and sent
 *   0: error, no message sent
 */

int
relay_weechat_msg_compress_zstd (struct t_relay_client *client,
                                 struct t_relay_weechat_msg *msg)
{
#ifdef HAVE_ZSTD
    char raw_message[1024];
    uint32_t size32;
    Bytef *dest;
    size_t dest_size, comp_size;
    struct timeval tv1, tv2;
    long long time_diff;
    int rc, compression, compression_level;

    rc = 0;
    dest = NULL;

    dest_size = ZSTD_compressBound (msg->data_size - 5);
    dest = malloc (dest_size + 5);
    if (!dest)
        goto error;

    /* Convert % to zstd compression level (1-19). */
    compression = weechat_config_integer (relay_config_network_compression);
    compression_level = (((compression - 1) * 19) / 100) + 1;

    gettimeofday (&tv1, NULL);
    comp_size = ZSTD_compress (
        dest + 5,
        dest_size,
        (void *)(msg->data + 5),
        msg->data_size - 5,
        compression_level);
    gettimeofday (&tv2, NULL);
    time_diff = weechat_util_timeval_diff (&tv1, &tv2);
    if ((comp_size == 0) || ((int)comp_size + 5 >= msg->data_size))
        goto error;

    /* Set size and compression flag. */
    size32 = htonl ((uint32_t)(comp_size + 5));
    memcpy (dest, &size32, 4);
    dest[4] = RELAY_WEECHAT_COMPRESSION_ZSTD;

    /* Display message in raw buffer. */
    snprintf (raw_message, sizeof (raw_message),
              "obj: %d/%d bytes (zstd: %d%%, %.2fms), id: %s",
              (int)comp_size + 5,
              msg->data_size,
              100 - ((((int)comp_size + 5) * 100) / msg->data_size),
              ((float)time_diff) / 1000,
              msg->id);

    /* Send compressed data. */
    relay_client_send (client, RELAY_MSG_STANDARD,
                       (const char *)dest, comp_size + 5,
                       raw_message);

    rc = 1;

error:
    free (dest);

    return rc;
#else
    /* Make C compiler happy. */
    (void) client;
    (void) msg;

    return 0;
#endif /* HAVE_ZSTD */
}

/*
 * Send a message.
 */

void
relay_weechat_msg_send (struct t_relay_client *client,
                        struct t_relay_weechat_msg *msg)
{
    char compression, raw_message[1024];
    uint32_t size32;

    /* Message data is NULL if it could not be built (too big or no memory). */
    if (!msg->data)
        return;

    if (weechat_config_integer (relay_config_network_compression) > 0)
    {
        switch (RELAY_WEECHAT_DATA(client, compression))
        {
            case RELAY_WEECHAT_COMPRESSION_ZLIB:
                if (relay_weechat_msg_compress_zlib (client, msg))
                    return;
                break;
#ifdef HAVE_ZSTD
            case RELAY_WEECHAT_COMPRESSION_ZSTD:
                if (relay_weechat_msg_compress_zstd (client, msg))
                    return;
                break;
#endif
            default:
                break;
        }
    }

    /* Compression failed (or not asked), send uncompressed message. */

    /* Set size and compression flag. */
    size32 = htonl ((uint32_t)msg->data_size);
    relay_weechat_msg_set_bytes (msg, 0, &size32, 4);
    compression = RELAY_WEECHAT_COMPRESSION_OFF;
    relay_weechat_msg_set_bytes (msg, 4, &compression, 1);

    /* Send uncompressed data. */
    snprintf (raw_message, sizeof (raw_message),
              "obj: %d bytes, id: %s", msg->data_size, msg->id);
    relay_client_send (client, RELAY_MSG_STANDARD,
                       msg->data, msg->data_size, raw_message);
}

/*
 * Free a message.
 */

void
relay_weechat_msg_free (struct t_relay_weechat_msg *msg)
{
    if (!msg)
        return;

    free (msg->id);
    free (msg->data);

    free (msg);
}
