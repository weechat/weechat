/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Functions for IRC messages */

#include <stdlib.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "../weechat-plugin.h"
#include "irc.h"
#include "irc-message.h"
#include "irc-batch.h"
#include "irc-channel.h"
#include "irc-color.h"
#include "irc-config.h"
#include "irc-ignore.h"
#include "irc-server.h"
#include "irc-tag.h"


/*
 * Parse command arguments and return:
 *   - params (array of strings)
 *   - num_params (integer)
 *
 * Leading spaces are skipped, trailing spaces are preserved.
 *
 * Trailing parameters (if starting with ":") are returned as a single
 * parameter.
 *
 * Example:
 *
 *   " #channel nick :trailing parameters "
 *
 *   ==> params[0] == "#channel"
 *       params[1] == "nick"
 *       params[2] == "trailing parameters "
 *       params[3] == NULL
 *       num_params = 3
 */

void
irc_message_parse_params (const char *parameters,
                          char ***params, int *num_params)
{
    const char *ptr_params, *pos_end;
    char **new_params;
    int alloc_params, trailing;

    if (!params && !num_params)
        return;

    if (params)
        *params = NULL;
    if (num_params)
        *num_params = 0;

    if (!parameters)
        return;

    alloc_params = 0;
    if (params)
    {
        *params = malloc ((alloc_params + 1) * sizeof ((*params)[0]));
        if (!*params)
            return;
        (*params)[0] = NULL;
    }

    ptr_params = parameters;
    while (ptr_params[0] == ' ')
    {
        ptr_params++;
    }

    trailing = 0;
    while (1)
    {
        pos_end = NULL;
        if (ptr_params[0] == ':')
        {
            ptr_params++;
            trailing = 1;
        }
        else
        {
            pos_end = strchr (ptr_params, ' ');
        }
        if (!pos_end)
            pos_end = ptr_params + strlen (ptr_params);
        if (params)
        {
            alloc_params++;
            new_params = realloc (*params,
                                  (alloc_params + 1) * sizeof ((*params)[0]));
            if (!new_params)
                return;
            *params = new_params;
            (*params)[alloc_params - 1] = weechat_strndup (ptr_params,
                                                           pos_end - ptr_params);
            (*params)[alloc_params] = NULL;
        }
        if (num_params)
            *num_params += 1;
        if (trailing)
            break;
        ptr_params = pos_end;
        while (ptr_params[0] == ' ')
        {
            ptr_params++;
        }
        if (!ptr_params[0])
            break;
    }
}

/*
 * Parse an IRC message and return:
 *   - tags (string)
 *   - message without tags (string)
 *   - nick (string)
 *   - user (string)
 *   - host (string)
 *   - command (string)
 *   - channel (string)
 *   - arguments (string)
 *   - text (string)
 *   - params (array of strings)
 *   - num_params (integer)
 *   - pos_command (integer: command index in message)
 *   - pos_arguments (integer: arguments index in message)
 *   - pos_channel (integer: channel index in message)
 *   - pos_text (integer: text index in message)
 *
 * Example:
 *   @time=2015-06-27T16:40:35.000Z :nick!user@host PRIVMSG #weechat :Hello world!
 *
 * Result:
 *               tags: "time=2015-06-27T16:40:35.000Z"
 *   msg_without_tags: ":nick!user@host PRIVMSG #weechat :Hello world!"
 *               nick: "nick"
 *               user: "user"
 *               host: "nick!user@host"
 *            command: "PRIVMSG"
 *            channel: "#weechat"
 *          arguments: "#weechat :Hello world!"
 *               text: "Hello world!"
 *        pos_command: 47
 *      pos_arguments: 55
 *        pos_channel: 55
 *           pos_text: 65
 */

void
irc_message_parse (struct t_irc_server *server, const char *message,
                   char **tags, char **message_without_tags, char **nick,
                   char **user, char **host, char **command, char **channel,
                   char **arguments, char **text,
                   char ***params, int *num_params,
                   int *pos_command, int *pos_arguments, int *pos_channel,
                   int *pos_text)
{
    const char *ptr_message, *pos, *pos2, *pos3, *pos4;

    if (tags)
        *tags = NULL;
    if (message_without_tags)
        *message_without_tags = NULL;
    if (nick)
        *nick = NULL;
    if (user)
        *user = NULL;
    if (host)
        *host = NULL;
    if (command)
        *command = NULL;
    if (channel)
        *channel = NULL;
    if (arguments)
        *arguments = NULL;
    if (text)
        *text = NULL;
    if (params)
        *params = NULL;
    if (num_params)
        *num_params = 0;
    if (pos_command)
        *pos_command = -1;
    if (pos_arguments)
        *pos_arguments = -1;
    if (pos_channel)
        *pos_channel = -1;
    if (pos_text)
        *pos_text = -1;

    if (!message)
        return;

    ptr_message = message;

    /*
     * We will use this message as example:
     *
     *   @time=2015-06-27T16:40:35.000Z :nick!user@host PRIVMSG #weechat :Hello world!
     */

    if (ptr_message[0] == '@')
    {
        /*
         * Read tags: they are optional and enabled only if client enabled
         * a server capability.
         *
         * See: https://ircv3.net/specs/extensions/message-tags
         */
        pos = strchr (ptr_message, ' ');
        if (pos)
        {
            if (tags)
            {
                *tags = weechat_strndup (ptr_message + 1,
                                         pos - (ptr_message + 1));
            }
            ptr_message = pos + 1;
            while (ptr_message[0] == ' ')
            {
                ptr_message++;
            }
        }
    }

    if (message_without_tags)
        *message_without_tags = strdup (ptr_message);

    /* Now we have: ptr_message --> ":nick!user@host PRIVMSG #weechat :Hello world!". */
    if (ptr_message[0] == ':')
    {
        /* Read host/nick. */
        pos3 = strchr (ptr_message, '@');
        pos2 = strchr (ptr_message, '!');
        pos = strchr (ptr_message, ' ');
        /* If the prefix doesn't contain a '!', split the nick at '@'. */
        if (!pos2 || (pos && pos2 > pos))
            pos2 = pos3;
        if (pos2 && pos3 && (pos3 > pos2))
        {
            if (user)
                *user = weechat_strndup (pos2 + 1, pos3 - pos2 - 1);
        }
        if (pos2 && (!pos || pos > pos2))
        {
            if (nick)
                *nick = weechat_strndup (ptr_message + 1, pos2 - (ptr_message + 1));
        }
        else if (pos)
        {
            if (nick)
                *nick = weechat_strndup (ptr_message + 1, pos - (ptr_message + 1));
        }
        if (pos)
        {
            if (host)
                *host = weechat_strndup (ptr_message + 1, pos - (ptr_message + 1));
            ptr_message = pos + 1;
            while (ptr_message[0] == ' ')
            {
                ptr_message++;
            }
        }
        else
        {
            if (host)
                *host = strdup (ptr_message + 1);
            ptr_message += strlen (ptr_message);
        }
    }

    /* Now we have: ptr_message --> "PRIVMSG #weechat :Hello world!". */
    if (ptr_message[0])
    {
        pos = strchr (ptr_message, ' ');
        if (pos)
        {
            if (command)
                *command = weechat_strndup (ptr_message, pos - ptr_message);
            if (pos_command)
                *pos_command = ptr_message - message;
            pos++;
            while (pos[0] == ' ')
            {
                pos++;
            }
            /* Now we have: pos --> "#weechat :Hello world!". */
            if (arguments)
                *arguments = strdup (pos);
            if (pos_arguments)
                *pos_arguments = pos - message;
            irc_message_parse_params (pos, params, num_params);
            if ((pos[0] == ':')
                && ((strncmp (ptr_message, "JOIN ", 5) == 0)
                    || (strncmp (ptr_message, "PART ", 5) == 0)))
            {
                pos++;
            }
            if (pos[0] == ':')
            {
                if (text)
                    *text = strdup (pos + 1);
                if (pos_text)
                    *pos_text = pos - message + 1;
            }
            else
            {
                if (irc_channel_is_channel (server, pos))
                {
                    pos2 = strchr (pos, ' ');
                    if (channel)
                    {
                        if (pos2)
                            *channel = weechat_strndup (pos, pos2 - pos);
                        else
                            *channel = strdup (pos);
                    }
                    if (pos_channel)
                        *pos_channel = pos - message;
                    if (pos2)
                    {
                        while (pos2[0] == ' ')
                        {
                            pos2++;
                        }
                        if (pos2[0] == ':')
                            pos2++;
                        if (text)
                            *text = strdup (pos2);
                        if (pos_text)
                            *pos_text = pos2 - message;
                    }
                }
                else
                {
                    pos2 = strchr (pos, ' ');
                    if (nick && !*nick)
                    {
                        if (pos2)
                            *nick = weechat_strndup (pos, pos2 - pos);
                        else
                            *nick = strdup (pos);
                    }
                    if (pos2)
                    {
                        pos3 = pos2;
                        pos2++;
                        while (pos2[0] == ' ')
                        {
                            pos2++;
                        }
                        if (irc_channel_is_channel (server, pos2))
                        {
                            pos4 = strchr (pos2, ' ');
                            if (channel)
                            {
                                if (pos4)
                                    *channel = weechat_strndup (pos2, pos4 - pos2);
                                else
                                    *channel = strdup (pos2);
                            }
                            if (pos_channel)
                                *pos_channel = pos2 - message;
                            if (pos4)
                            {
                                while (pos4[0] == ' ')
                                {
                                    pos4++;
                                }
                                if (pos4[0] == ':')
                                    pos4++;
                                if (text)
                                    *text = strdup (pos4);
                                if (pos_text)
                                    *pos_text = pos4 - message;
                            }
                        }
                        else
                        {
                            if (channel)
                                *channel = weechat_strndup (pos, pos3 - pos);
                            if (pos_channel)
                                *pos_channel = pos - message;
                            pos4 = strchr (pos3, ' ');
                            if (pos4)
                            {
                                while (pos4[0] == ' ')
                                {
                                    pos4++;
                                }
                                if (pos4[0] == ':')
                                    pos4++;
                                if (text)
                                    *text = strdup (pos4);
                                if (pos_text)
                                    *pos_text = pos4 - message;
                            }
                        }
                    }
                }
            }
        }
        else
        {
            if (command)
                *command = strdup (ptr_message);
            if (pos_command)
                *pos_command = ptr_message - message;
        }
    }
}

/*
 * Parse an IRC message and return hashtable with keys:
 *   - tags
 *   - tag_xxx (one key per tag, with unescaped value)
 *   - message_without_tags
 *   - nick
 *   - user
 *   - host
 *   - command
 *   - channel
 *   - arguments
 *   - text
 *   - num_params
 *   - param1, param2, ..., paramN
 *   - pos_command
 *   - pos_arguments
 *   - pos_channel
 *   - pos_text
 *
 * Note: hashtable must be freed after use.
 */

struct t_hashtable *
irc_message_parse_to_hashtable (struct t_irc_server *server,
                                const char *message)
{
    char *tags, *message_without_tags, *nick, *user, *host, *command, *channel;
    char *arguments, *text, **params, str_key[64], str_pos[32];
    char empty_str[1] = { '\0' };
    int i, num_params, pos_command, pos_arguments, pos_channel, pos_text;
    struct t_hashtable *hashtable;

    irc_message_parse (server, message, &tags, &message_without_tags, &nick,
                       &user, &host, &command, &channel, &arguments, &text,
                       &params, &num_params,
                       &pos_command, &pos_arguments, &pos_channel, &pos_text);

    hashtable = weechat_hashtable_new (32,
                                       WEECHAT_HASHTABLE_STRING,
                                       WEECHAT_HASHTABLE_STRING,
                                       NULL, NULL);
    if (!hashtable)
        return NULL;

    weechat_hashtable_set (hashtable, "tags",
                           (tags) ? tags : empty_str);
    irc_tag_parse (tags, hashtable, "tag_");
    weechat_hashtable_set (hashtable, "message_without_tags",
                           (message_without_tags) ? message_without_tags : empty_str);
    weechat_hashtable_set (hashtable, "nick",
                           (nick) ? nick : empty_str);
    weechat_hashtable_set (hashtable, "user",
                           (user) ? user : empty_str);
    weechat_hashtable_set (hashtable, "host",
                           (host) ? host : empty_str);
    weechat_hashtable_set (hashtable, "command",
                           (command) ? command : empty_str);
    weechat_hashtable_set (hashtable, "channel",
                           (channel) ? channel : empty_str);
    weechat_hashtable_set (hashtable, "arguments",
                           (arguments) ? arguments : empty_str);
    weechat_hashtable_set (hashtable, "text",
                           (text) ? text : empty_str);
    snprintf (str_pos, sizeof (str_pos), "%d", num_params);
    weechat_hashtable_set (hashtable, "num_params", str_pos);
    for (i = 0; i < num_params; i++)
    {
        snprintf (str_key, sizeof (str_key), "param%d", i + 1);
        weechat_hashtable_set (hashtable, str_key, params[i]);
    }
    snprintf (str_pos, sizeof (str_pos), "%d", pos_command);
    weechat_hashtable_set (hashtable, "pos_command", str_pos);
    snprintf (str_pos, sizeof (str_pos), "%d", pos_arguments);
    weechat_hashtable_set (hashtable, "pos_arguments", str_pos);
    snprintf (str_pos, sizeof (str_pos), "%d", pos_channel);
    weechat_hashtable_set (hashtable, "pos_channel", str_pos);
    snprintf (str_pos, sizeof (str_pos), "%d", pos_text);
    weechat_hashtable_set (hashtable, "pos_text", str_pos);

    free (tags);
    free (message_without_tags);
    free (nick);
    free (user);
    free (host);
    free (command);
    free (channel);
    free (arguments);
    free (text);
    weechat_string_free_split (params);

    return hashtable;
}

/*
 * Parse capability value.
 *
 * For example for this capability:
 *   draft/multiline=max-bytes=4096,max-lines=24
 *
 * The input value must be: "max-bytes=4096,max-lines=24"
 * The output is a hashtable with following keys/values (as strings):
 *
 *   "max-bytes": "4096"
 *   "max-lines": "24"
 *
 * Note: hashtable must be freed after use.
 */

struct t_hashtable *
irc_message_parse_cap_value (const char *value)
{
    struct t_hashtable *hashtable;
    char **items, *key;
    const char *pos;
    int i, count_items;

    if (!value)
        return NULL;

    hashtable = weechat_hashtable_new (32,
                                       WEECHAT_HASHTABLE_STRING,
                                       WEECHAT_HASHTABLE_STRING,
                                       NULL, NULL);
    if (!hashtable)
        return NULL;

    items = weechat_string_split (value, ",", NULL, 0, 0, &count_items);
    if (items)
    {
        for (i = 0; i < count_items; i++)
        {
            pos = strchr (items[i], '=');
            if (pos)
            {
                key = weechat_strndup (items[i], pos - items[i]);
                if (key)
                {
                    weechat_hashtable_set (hashtable, key, pos + 1);
                    free (key);
                }
            }
            else
            {
                weechat_hashtable_set (hashtable, items[i], NULL);
            }
        }
        weechat_string_free_split (items);
    }

    return hashtable;
}

/*
 * Parse "draft/multiline" cap value and extract:
 *   - max-bytes: maximum allowed total byte length of multiline batched content
 *   - max-lines: maximum allowed number of lines in a multiline batch content
 *
 * A missing or invalid value (not a positive integer) is replaced by the
 * default value.
 *
 * If multiline messages can be sent to the server (see function
 * irc_server_multiline_enabled), the local variables "multiline_max_bytes"
 * and "multiline_max_lines" are updated in channels and private buffers.
 */

void
irc_message_parse_cap_multiline_value (struct t_irc_server *server,
                                       const char *value)
{
    struct t_hashtable *values;
    const char *ptr_value;
    int number;

    if (!server)
        return;

    server->multiline_max_bytes = IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES;
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;

    values = (value) ? irc_message_parse_cap_value (value) : NULL;
    if (!values)
        goto end;

    ptr_value = (const char *)weechat_hashtable_get (values, "max-bytes");
    if (ptr_value)
    {
        if (weechat_util_parse_int (ptr_value, 10, &number) && (number > 0))
            server->multiline_max_bytes = number;
    }

    ptr_value = (const char *)weechat_hashtable_get (values, "max-lines");
    if (ptr_value)
    {
        if (weechat_util_parse_int (ptr_value, 10, &number) && (number > 0))
            server->multiline_max_lines = number;
    }

    weechat_hashtable_free (values);

end:
    if (irc_server_multiline_enabled (server))
        irc_server_set_buffer_input_multiline (server, 1);
}

/*
 * Check if a message is empty: either empty string or contains only newlines.
 *
 * Return:
 *   1: message is empty
 *   0: message is NOT empty
 */

int
irc_message_is_empty (const char *message)
{
    const char *ptr_msg;

    if (!message || !message[0])
        return 1;

    ptr_msg = message;
    while (ptr_msg && ptr_msg[0])
    {
        if (ptr_msg[0] != '\n')
            return 0;
        ptr_msg = weechat_utf8_next_char (ptr_msg);
    }

    /* Only newlines => consider message is empty. */
    return 1;
}

/*
 * Encode/decode an IRC message using a charset.
 *
 * Note: result must be freed after use.
 */

char *
irc_message_convert_charset (const char *message, int pos_start,
                             const char *modifier, const char *modifier_data)
{
    char *text, *msg_result;
    int length;

    text = weechat_hook_modifier_exec (modifier, modifier_data,
                                       message + pos_start);
    if (!text)
        return NULL;

    length = pos_start + strlen (text) + 1;
    msg_result = malloc (length);
    if (msg_result)
    {
        msg_result[0] = '\0';
        if (pos_start > 0)
        {
            memcpy (msg_result, message, pos_start);
            msg_result[pos_start] = '\0';
        }
        strcat (msg_result, text);
    }

    free (text);

    return msg_result;
}

/*
 * Get nick from host in an IRC message.
 */

const char *
irc_message_get_nick_from_host (const char *host)
{
    static char nick[128];
    char host2[128];
    const char *ptr_host, *pos_space, *pos;

    if (!host)
        return NULL;

    nick[0] = '\0';
    if (host)
    {
        ptr_host = host;
        pos_space = strchr (host, ' ');
        if (pos_space)
        {
            if (pos_space - host < (int)sizeof (host2))
            {
                strncpy (host2, host, pos_space - host);
                host2[pos_space - host] = '\0';
            }
            else
                snprintf (host2, sizeof (host2), "%s", host);
            ptr_host = host2;
        }

        if (ptr_host[0] == ':')
            ptr_host++;

        pos = strchr (ptr_host, '!');
        if (pos && (pos - ptr_host < (int)sizeof (nick)))
        {
            strncpy (nick, ptr_host, pos - ptr_host);
            nick[pos - ptr_host] = '\0';
        }
        else
        {
            snprintf (nick, sizeof (nick), "%s", ptr_host);
        }
    }

    return nick;
}

/*
 * Get address from host in an IRC message.
 */

const char *
irc_message_get_address_from_host (const char *host)
{
    static char address[256];
    char host2[256];
    const char *ptr_host, *pos_space, *pos;

    if (!host)
        return NULL;

    address[0] = '\0';

    ptr_host = host;
    pos_space = strchr (host, ' ');
    if (pos_space)
    {
        if (pos_space - host < (int)sizeof (host2))
        {
            strncpy (host2, host, pos_space - host);
            host2[pos_space - host] = '\0';
        }
        else
            snprintf (host2, sizeof (host2), "%s", host);
        ptr_host = host2;
    }

    if (ptr_host[0] == ':')
        ptr_host++;
    pos = strchr (ptr_host, '!');
    if (pos)
        snprintf (address, sizeof (address), "%s", pos + 1);

    return address;
}

/*
 * Check if a raw message is ignored (nick ignored on this server/channel).
 *
 * Return:
 *   0: message not ignored (displayed)
 *   1: message ignored (not displayed)
 */

int
irc_message_ignored (struct t_irc_server *server, const char *message)
{
    char *nick, *host, *host_no_color, *channel;
    struct t_irc_channel *ptr_channel;
    int ignored;

    if (!server || !message)
        return 0;

    /* Parse raw message. */
    irc_message_parse (server,
                       message,
                       NULL,  /* tags */
                       NULL,  /* message_without_tags */
                       &nick,
                       NULL,  /* user */
                       &host,
                       NULL,  /* command */
                       &channel,
                       NULL,  /* arguments */
                       NULL,  /* text */
                       NULL,  /* params */
                       NULL,  /* num_params */
                       NULL,  /* pos_command */
                       NULL,  /* pos_arguments */
                       NULL,  /* pos_channel */
                       NULL);  /* pos_text */

    /* Remove colors from host. */
    host_no_color = (host) ? irc_color_decode (host, 0) : NULL;

    /* Search channel. */
    ptr_channel = (channel) ? irc_channel_search (server, channel) : NULL;

    /* Check if message is ignored or not. */
    ignored = irc_ignore_check (
        server,
        (ptr_channel) ? ptr_channel->name : channel,
        nick,
        host_no_color);

    free (nick);
    free (host);
    free (host_no_color);
    free (channel);

    return ignored;
}

/*
 * Replace special IRC vars ($nick, $channel, $server) in a string.
 *
 * If escape_eval == 1, "${" is escaped as "\${" in values of vars, so that
 * the result can be evaluated without evaluating the content of vars (for
 * example a channel name received from the server).
 *
 * Note: result must be freed after use.
 */

char *
irc_message_replace_vars (struct t_irc_server *server,
                          const char *channel_name, const char *string,
                          int escape_eval)
{
    const char *vars[] = { "$nick", "$channel", "$server", NULL };
    const char *values[3];
    char empty_string[1] = { '\0' };
    char *res, *temp, *value_escaped;
    int i;

    if (!string)
        return NULL;

    values[0] = (server && server->nick) ? server->nick : empty_string;
    values[1] = (channel_name) ? channel_name : empty_string;
    values[2] = (server) ? server->name : empty_string;

    res = strdup (string);
    if (!res)
        return NULL;

    for (i = 0; vars[i]; i++)
    {
        value_escaped = NULL;
        if (escape_eval)
        {
            value_escaped = weechat_string_replace (values[i], "${", "\\${");
            if (!value_escaped)
            {
                free (res);
                return NULL;
            }
        }
        temp = weechat_string_replace (
            res, vars[i], (value_escaped) ? value_escaped : values[i]);
        free (value_escaped);
        free (res);
        if (!temp)
            return NULL;
        res = temp;
    }

    return res;
}

/*
 * Hide password in text, if the target is a nick configured in option
 * irc.look.nicks_hide_password.
 *
 * Note: result must be freed after use.
 */

char *
irc_message_hide_password (struct t_irc_server *server, const char *target,
                           const char *text)
{
    int i, hide_password;

    if (!text)
        return NULL;

    /* Check if the password must be hidden for this nick. */
    hide_password = 0;
    if (irc_config_nicks_hide_password)
    {
        for (i = 0; i < irc_config_num_nicks_hide_password; i++)
        {
            if (weechat_strcasecmp (irc_config_nicks_hide_password[i],
                                    target) == 0)
            {
                hide_password = 1;
                break;
            }
        }
    }

    /* Hide password in message displayed using modifier. */
    if (hide_password)
    {
        return weechat_hook_modifier_exec ("irc_message_auth", server->name,
                                           text);
    }

    return strdup (text);
}

/*
 * Add a message + arguments in hashtable.
 */

void
irc_message_split_add (struct t_irc_message_split_context *context,
                       const char *tags, const char *message,
                       const char *arguments)
{
    char key[32], value[32], *buf;
    int length;

    if (!context)
        return;

    if (message)
    {
        snprintf (key, sizeof (key), "msg%d", context->number);
        if (weechat_asprintf (&buf,
                              "%s%s",
                              (tags) ? tags : "",
                              message) >= 0)
        {
            length = strlen (buf);
            weechat_hashtable_set (context->hashtable, key, buf);
            if (weechat_irc_plugin->debug >= 2)
            {
                weechat_printf (NULL,
                                "irc_message_split_add >> %s='%s' (%d bytes)",
                                key, buf, length);
            }
            free (buf);
        }
    }
    if (arguments)
    {
        snprintf (key, sizeof (key), "args%d", context->number);
        weechat_hashtable_set (context->hashtable, key, arguments);
        if (weechat_irc_plugin->debug >= 2)
        {
            weechat_printf (NULL,
                            "irc_message_split_add >> %s='%s'",
                            key, arguments);
        }
    }
    snprintf (value, sizeof (value), "%d", context->number);
    weechat_hashtable_set (context->hashtable, "count", value);
}

/*
 * Get the max length of arguments in a message split by function
 * irc_message_split_string: "max_length" (max length of a message) minus the
 * length of other parts of message (host, command, target, prefix, suffix)
 * and the final "\r\n".
 */

int
irc_message_split_get_max_length_args (const char *host,
                                       const char *command,
                                       const char *target,
                                       const char *prefix,
                                       const char *suffix,
                                       int max_length_nick_user_host,
                                       int max_length)
{
    max_length -= 2;  /* By default: 512 - 2 = 510 bytes */
    if (max_length_nick_user_host >= 0)
        max_length -= max_length_nick_user_host;
    else
        max_length -= (host) ? strlen (host) + 1 : 0;
    max_length -= (command) ? strlen (command) + 1 : 0;
    if (target && target[0])
        max_length -= strlen (target) + 1;  /* Target + " " */
    if (prefix)
        max_length -= strlen (prefix);
    if (suffix)
        max_length -= strlen (suffix);

    return max_length;
}

/*
 * Get the next unit of a string to split (the position after it): without
 * formatting, a UTF-8 char; otherwise an IRC code with its colors or a
 * char (a byte which does not start a valid UTF-8 char is a unit of one byte,
 * so that it can not include the beginning of an IRC code after it).
 */

const char *
irc_message_split_next_unit (const char *string,
                             enum t_irc_message_split_formatting formatting)
{
    int code_size;

    if (!formatting)
        return weechat_utf8_next_char (string);

    code_size = irc_color_code_size (string);
    if (code_size > 0)
        return string + code_size;

    return string + irc_color_char_size (string);
}

/*
 * Check if a unit of a message to split (see function
 * irc_message_split_next_unit) is a char of text, not an IRC code (always a
 * char without formatting).
 *
 * Return:
 *   1: unit is a char of text
 *   0: unit is an IRC code
 */

int
irc_message_split_unit_is_text (const char *string,
                                enum t_irc_message_split_formatting formatting)
{
    if (!formatting)
        return 1;

    switch (string[0])
    {
        case IRC_COLOR_BOLD_CHAR:
        case IRC_COLOR_COLOR_CHAR:
        case IRC_COLOR_HEX_COLOR_CHAR:
        case IRC_COLOR_RESET_CHAR:
        case IRC_COLOR_REVERSE_CHAR:
        case IRC_COLOR_ITALIC_CHAR:
        case IRC_COLOR_STRIKETHROUGH_CHAR:
        case IRC_COLOR_UNDERLINE_CHAR:
        case IRC_COLOR_MONOSPACE_CHAR:
            return 0;
    }

    return 1;
}

/*
 * Check if a string contains only IRC codes (see function
 * irc_message_split_unit_is_text).
 *
 * Return:
 *   1: string is not empty and contains only IRC codes
 *   0: string is empty or contains a char of text
 */

int
irc_message_split_only_codes (const char *string,
                              enum t_irc_message_split_formatting formatting)
{
    if (!formatting || !string || !string[0])
        return 0;

    while (string[0])
    {
        if (irc_message_split_unit_is_text (string, formatting))
            return 0;
        string = irc_message_split_next_unit (string, formatting);
    }

    return 1;
}

/*
 * Check if the first "length" bytes of a string contain an IRC code (see
 * function irc_message_split_unit_is_text).
 *
 * Return:
 *   1: an IRC code is found
 *   0: no IRC code
 */

int
irc_message_split_has_code (const char *string, int length,
                            enum t_irc_message_split_formatting formatting)
{
    const char *ptr_end;

    if (!formatting || !string)
        return 0;

    ptr_end = string + length;
    while (string && (string < ptr_end) && string[0])
    {
        if (!irc_message_split_unit_is_text (string, formatting))
            return 1;
        string = irc_message_split_next_unit (string, formatting);
    }

    return 0;
}

/*
 * Check if a delimiter (space) is displayed with a formatting: with a
 * background color, reverse video, underline or strikethrough (such a
 * delimiter is text: it can not be removed from a message).
 *
 * Return:
 *   1: delimiter is displayed
 *   0: delimiter is not displayed
 */

int
irc_message_split_delimiter_displayed (
    struct t_irc_color_formatting *formatting)
{
    if (!formatting)
        return 0;

    return (formatting->reverse
            || formatting->underline
            || formatting->strikethrough
            || ((formatting->bg >= 0)
                && (formatting->bg != IRC_COLOR_DEFAULT))) ? 1 : 0;
}

/*
 * Check if a string has IRC codes and nothing displayed: only codes and
 * delimiters which are not displayed with a formatting (see function
 * irc_message_split_delimiter_displayed), starting with the formatting
 * "text_formatting".
 *
 * Return:
 *   1: string has at least one code and nothing displayed
 *   0: string has no codes or something is displayed
 */

int
irc_message_split_codes_not_displayed (
    const char *string, const char delimiter,
    enum t_irc_message_split_formatting formatting,
    struct t_irc_color_formatting *text_formatting)
{
    struct t_irc_color_formatting string_formatting;
    const char *pos_next;
    int has_code;

    if (!formatting || !string)
        return 0;

    string_formatting = *text_formatting;
    has_code = 0;
    while (string && string[0])
    {
        pos_next = irc_message_split_next_unit (string, formatting);
        if (!irc_message_split_unit_is_text (string, formatting))
        {
            has_code = 1;
            irc_color_formatting_update (
                &string_formatting, string,
                (pos_next) ? pos_next - string : (int)strlen (string));
        }
        else if ((string[0] != delimiter)
                 || irc_message_split_delimiter_displayed (&string_formatting))
        {
            return 0;
        }
        string = pos_next;
    }

    return has_code;
}

/*
 * Get the IRC codes that set a formatting at the beginning of a message of a
 * split text (see function irc_color_formatting_codes), so that the text
 * keeps the attributes and colors it has at the end of the previous message.
 *
 * If the codes are longer than "max_length", only the attributes are set
 * (they are toggled by the next codes, so they must be kept), and there are
 * no codes if the attributes alone are longer.
 *
 * If "reset" is 1 and there are codes, they start with "^O" (reset); if
 * "reset" is 2, "^O" is returned even if there are no other codes or if they
 * are too long.
 *
 * Note: result must be freed after use.
 */

char *
irc_message_split_codes (struct t_irc_color_formatting *text_formatting,
                         const char *next_text, int reset, int max_length)
{
    char *codes, *codes_reset;
    int attributes_only;

    for (attributes_only = 0; attributes_only <= 1; attributes_only++)
    {
        codes = irc_color_formatting_codes (text_formatting, next_text,
                                            attributes_only);
        if (reset && ((reset == 2) || (codes && codes[0])))
        {
            codes_reset = NULL;
            if (weechat_asprintf (&codes_reset, "%s%s",
                                  IRC_COLOR_RESET_STR,
                                  (codes) ? codes : "") < 0)
            {
                codes_reset = NULL;
            }
            free (codes);
            codes = codes_reset;
        }
        if (!codes || !codes[0])
        {
            free (codes);
            return NULL;
        }
        if ((int)strlen (codes) <= max_length)
            return codes;
        free (codes);
    }

    return (reset == 2) ? strdup (IRC_COLOR_RESET_STR) : NULL;
}

/*
 * Get the first char of text in a string to split: skip the IRC codes at the
 * beginning of the string (see function irc_message_split_unit_is_text).
 *
 * Return pointer to the first char of text (end of string if there are only
 * IRC codes).
 */

const char *
irc_message_split_skip_codes (const char *string,
                              enum t_irc_message_split_formatting formatting)
{
    while (string[0] && !irc_message_split_unit_is_text (string, formatting))
    {
        string = irc_message_split_next_unit (string, formatting);
    }

    return string;
}

/*
 * Update the formatting of a text to split with the beginning of arguments,
 * until "next_arguments" (arguments sent in a message or skipped); nothing is
 * done if arguments have no formatting.
 */

void
irc_message_split_update_formatting (
    struct t_irc_color_formatting *text_formatting,
    const char *arguments, const char *next_arguments,
    enum t_irc_message_split_formatting formatting)
{
    if (!formatting)
        return;

    irc_color_formatting_update (text_formatting, arguments,
                                 next_arguments - arguments);
}

/*
 * Get the IRC codes added at the beginning of a message of a split text: the
 * codes of the formatting at the end of the previous message (see function
 * irc_message_split_codes).
 *
 * They are not added if they take more than 1/4 of the max length (1/2 if the
 * messages may be joined: the reset sent before the attributes alone would
 * remove the colors of the joined text), except after skipped codes
 * ("codes_skipped" is 1): the codes replacing them only have to fit with a
 * char of arguments (and the delimiter added before them, if "add_delimiter"
 * is 1).
 *
 * Note: result must be freed after use.
 */

char *
irc_message_split_start_codes (
    struct t_irc_color_formatting *text_formatting,
    const char *arguments,
    enum t_irc_message_split_formatting formatting,
    int codes_skipped, int add_delimiter, int max_length)
{
    const char *pos_next;
    int length, max_length_codes;

    max_length_codes = (formatting == IRC_MESSAGE_SPLIT_CODES_MULTILINE) ?
        max_length / 2 : max_length / 4;
    if (codes_skipped)
    {
        pos_next = irc_message_split_next_unit (arguments, formatting);
        length = max_length - add_delimiter
            - ((pos_next) ? (int)(pos_next - arguments) : 1);
        if (length > max_length_codes)
            max_length_codes = length;
    }

    return irc_message_split_codes (
        text_formatting, arguments,
        (formatting == IRC_MESSAGE_SPLIT_CODES_MULTILINE) ?
        1 + codes_skipped : 0,
        max_length_codes);
}

/*
 * Scan the arguments that fit in the max length, to find where they can be
 * split.
 *
 * A delimiter which is displayed with a formatting (see function
 * irc_message_split_delimiter_displayed) is text; a split is allowed on a
 * delimiter that fits in the max length, or on the first delimiter that does
 * not fit if it is not sent (not displayed and "keep_delimiter" is 0).
 */

void
irc_message_split_scan (struct t_irc_message_split_scan *scan,
                        const char *arguments,
                        const char delimiter, int keep_delimiter,
                        int max_length,
                        enum t_irc_message_split_formatting formatting,
                        struct t_irc_color_formatting *text_formatting)
{
    struct t_irc_color_formatting scan_formatting;
    const char *pos, *pos_next;
    int fits, displayed;

    pos = arguments;
    scan->pos_last_delim = NULL;
    scan->pos_first_text = NULL;
    scan->pos_first_word = NULL;
    scan->pos_last_text = NULL;
    scan->last_delim_displayed = 0;
    scan_formatting = *text_formatting;
    while (pos && pos[0])
    {
        pos_next = irc_message_split_next_unit (pos, formatting);
        fits = (pos_next && (pos_next - arguments <= max_length));
        if (!irc_message_split_unit_is_text (pos, formatting))
        {
            irc_color_formatting_update (
                &scan_formatting, pos,
                (pos_next) ? pos_next - pos : (int)strlen (pos));
        }
        else if (pos[0] == delimiter)
        {
            displayed = (formatting
                         && irc_message_split_delimiter_displayed (
                             &scan_formatting));
            /* a kept delimiter must fit in the max length */
            if ((!keep_delimiter && !displayed) || fits)
            {
                scan->pos_last_delim = pos;
                scan->last_delim_displayed = displayed;
            }
            if (displayed && !scan->pos_first_text)
                scan->pos_first_text = pos;
            if (fits)
                scan->pos_last_text = pos;
        }
        else
        {
            if (!scan->pos_first_text)
                scan->pos_first_text = pos;
            if (!scan->pos_first_word)
                scan->pos_first_word = pos;
            if (fits)
                scan->pos_last_text = pos;
        }
        if (!fits)
            break;
        pos = pos_next;
    }
    scan->pos = pos;
}

/*
 * Check if arguments must be split at the end of the text that fits in the max
 * length ("pos" in the result of function irc_message_split_scan), instead of
 * on the last delimiter:
 *   - only codes (and delimiters which are not displayed) remain, they are not
 *     sent (IRC_MESSAGE_SPLIT_CODES only)
 *   - there are only delimiters displayed with a formatting before the last
 *     delimiter, and the word after it is longer than the max length: it is
 *     split anyway, and a message with only delimiters is not sent.
 *
 * Return:
 *   1: split at the end of the text that fits
 *   0: split on the last delimiter (if any)
 */

int
irc_message_split_at_end (struct t_irc_message_split_scan *scan,
                          const char *arguments, const char delimiter,
                          int max_length,
                          enum t_irc_message_split_formatting formatting,
                          struct t_irc_color_formatting *text_formatting)
{
    struct t_irc_color_formatting end_formatting;
    const char *pos;

    if (!formatting || !scan->pos[0]
        || !scan->pos_first_text || (scan->pos_first_text >= scan->pos))
    {
        return 0;
    }

    if (formatting == IRC_MESSAGE_SPLIT_CODES)
    {
        end_formatting = *text_formatting;
        irc_color_formatting_update (&end_formatting, arguments,
                                     scan->pos - arguments);
        if (irc_message_split_codes_not_displayed (
                scan->pos, delimiter, formatting, &end_formatting))
        {
            return 1;
        }
    }

    if (!scan->pos_last_delim
        || (scan->pos_first_text > scan->pos_last_delim)
        || !scan->pos_first_word
        || (scan->pos_first_word < scan->pos_last_delim)
        || (scan->pos_first_word >= scan->pos))
    {
        return 0;
    }

    pos = scan->pos_first_word;
    while (pos && pos[0] && (pos[0] != delimiter)
           && (pos - scan->pos_first_word <= max_length))
    {
        pos = irc_message_split_next_unit (pos, formatting);
    }

    return (pos && (pos - scan->pos_first_word > max_length)) ? 1 : 0;
}

/*
 * Split "arguments" using delimiter and max length.
 *
 * Examples of arguments for this function:
 *
 *   message..: :nick!user@host.com PRIVMSG #channel :Hello world!
 *   arguments:
 *     host     : ":nick!user@host.com"
 *     command  : "PRIVMSG"
 *     target   : "#channel"
 *     prefix   : ":"
 *     arguments: "Hello world!"
 *     suffix   : ""
 *
 *   message..: :nick!user@host.com PRIVMSG #channel :\001ACTION is eating\001
 *   arguments:
 *     host     : ":nick!user@host.com"
 *     command  : "PRIVMSG"
 *     target   : "#channel"
 *     prefix   : ":\001ACTION "
 *     arguments: "is eating"
 *     suffix   : "\001"
 *
 * Messages added to hashtable are:
 *   host + command + target + prefix + XXX + suffix
 * (where XXX is part of "arguments")
 *
 * If a char of arguments does not fit in the max length, it is added anyway
 * in a message, so that the split always advances (the message is then longer
 * than the max length).
 *
 * If keep_delimiter == 0, arguments are split on the last delimiter that fits
 * in the max length, and this delimiter is not sent; delimiters at the
 * beginning of the remaining arguments are skipped if the text after them
 * does not fit in the max length, so that a message is not sent with only
 * these delimiters or empty arguments (trailing delimiters that fit in the
 * max length are still sent as-is).
 *
 * If keep_delimiter == 1, arguments are split after the last delimiter that
 * fits in the max length (the delimiter is kept at the end of the message),
 * or at the max length if there's no such delimiter after some text; a
 * message never has only delimiters, except if arguments has only
 * delimiters: if only delimiters fit in the max length and some text
 * follows, these delimiters are skipped except the last one (kept to
 * separate the text before and after), and trailing delimiters after the
 * first message are dropped; except in these cases, no char is lost, so
 * without formatting the concatenation of the messages is exactly the
 * arguments (used for multiline batches, with tag "draft/multiline-concat").
 *
 * With a formatting (IRC_MESSAGE_SPLIT_CODES or
 * IRC_MESSAGE_SPLIT_CODES_MULTILINE), arguments is a text that can
 * contain IRC codes (attributes and colors):
 *   - a code with its colors is never cut and is not text
 *   - a delimiter displayed with a formatting (background color, reverse
 *     video, underline or strikethrough) is text: it is never skipped or
 *     dropped, and a split on it is made after it (not if there are only
 *     delimiters before a word longer than the max length: see function
 *     irc_message_split_at_end)
 *   - each message after the first one starts with the codes of the
 *     formatting at the end of the previous one (see function
 *     irc_message_split_codes), so that the text keeps its attributes and
 *     colors; these codes are counted in the max length, and they are not
 *     added if they take more than 1/4 of it, or 1/2 with
 *     IRC_MESSAGE_SPLIT_CODES_MULTILINE (then only the attributes, if
 *     they fit)
 *   - when no text fits in the max length after the codes at the beginning of
 *     a message, they are replaced by the codes of the formatting at their
 *     end (for example only the last color of several colors), if they fit
 *     with a char
 *   - with IRC_MESSAGE_SPLIT_CODES, codes at the end of arguments (and
 *     delimiters with them, if they are not displayed), after the last
 *     message with text, are not sent (alone in a message, they have no
 *     effect).
 *
 * With IRC_MESSAGE_SPLIT_CODES_MULTILINE, the messages may be joined by
 * the receivers (lines of a multiline batch):
 *   - the formatting at the beginning of arguments is read in the context
 *     (formatting at the end of the previous lines, if not NULL) and the
 *     formatting at the end of arguments is stored there; if it is not the
 *     default formatting, the first message starts with its codes too: the
 *     lines may be received in another batch or as separate messages
 *   - the codes added at the beginning of messages start with "^O" (reset),
 *     so that the formatting is the same if the messages are joined (codes
 *     toggle attributes) or displayed as separate messages; "^O" is added
 *     alone if codes were skipped and there is no formatting; so the
 *     concatenation of the messages is the arguments with these codes added
 *   - codes at the end of arguments are always sent (they change the
 *     formatting of the next lines), with the last char if they don't fit
 *     in its message.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
irc_message_split_string (struct t_irc_message_split_context *context,
                          const char *tags,
                          const char *host,
                          const char *command,
                          const char *target,
                          const char *prefix,
                          const char *arguments,
                          const char *suffix,
                          const char delimiter,
                          int keep_delimiter,
                          int max_length_nick_user_host,
                          int max_length,
                          enum t_irc_message_split_formatting formatting)
{
    const char *pos, *pos_next, *next_arguments;
    char *message, *dup_arguments, *codes, str_delimiter[2];
    struct t_irc_color_formatting text_formatting;
    struct t_irc_message_split_scan scan;
    int number_start, length_codes;
    int without_codes, codes_skipped, add_delimiter, check_end;

    if (!context)
        return 0;

    max_length = irc_message_split_get_max_length_args (
        host, command, target, prefix, suffix, max_length_nick_user_host,
        max_length);

    /* Debug message */
    if (weechat_irc_plugin->debug >= 2)
    {
        weechat_printf (NULL,
                        "irc_message_split_string: tags='%s', host='%s', "
                        "command='%s', target='%s', prefix='%s', "
                        "arguments='%s', suffix='%s', max_length=%d",
                        tags, host, command, target, prefix, arguments, suffix,
                        max_length);
    }

    if ((max_length < 2) || !arguments || !arguments[0])
    {
        /*
         * Max length is not known (server probably sent values that are not
         * consistent), or no arguments => in this case, we just return message
         * as-is (no split).
         */
        if (weechat_asprintf (&message,
                              "%s%s%s %s%s%s%s%s",
                              (host) ? host : "",
                              (host) ? " " : "",
                              command,
                              (target) ? target : "",
                              (target && target[0]) ? " " : "",
                              (prefix) ? prefix : "",
                              (arguments) ? arguments : "",
                              (suffix) ? suffix : "") >= 0)
        {
            irc_message_split_add (context, tags, message,
                                   (arguments) ? arguments : "");
            (context->number)++;
            free (message);
        }
        if ((formatting == IRC_MESSAGE_SPLIT_CODES_MULTILINE)
            && context->formatting && arguments)
        {
            irc_color_formatting_update (context->formatting, arguments,
                                         strlen (arguments));
        }
        return 1;
    }

    number_start = context->number;
    irc_color_formatting_init (&text_formatting);
    if ((formatting == IRC_MESSAGE_SPLIT_CODES_MULTILINE)
        && context->formatting)
    {
        /* Formatting at the end of the previous lines of the message. */
        text_formatting = *(context->formatting);
        irc_color_formatting_update (context->formatting, arguments,
                                     strlen (arguments));
    }
    str_delimiter[0] = delimiter;
    str_delimiter[1] = '\0';
    without_codes = 0;
    codes_skipped = 0;
    add_delimiter = 0;
    check_end = 0;

    while (arguments && arguments[0])
    {
        /*
         * Codes at the end of the text, without text displayed after them:
         * not sent (alone in a message, they have no effect), unless the
         * messages may be joined: they change the formatting of the next lines.
         * This is checked only once after each message (all the arguments may
         * be read, for example a long run of spaces).
         */
        if (check_end && (formatting == IRC_MESSAGE_SPLIT_CODES)
            && irc_message_split_codes_not_displayed (
                arguments, delimiter, formatting, &text_formatting))
        {
            break;
        }
        check_end = 0;

        /*
         * Codes of the formatting at the end of the previous message (none
         * in the first message, unless codes were skipped) or at the end of
         * the previous lines.
         */
        codes = NULL;
        if (formatting && !without_codes
            && ((context->number > number_start) || codes_skipped
                || (formatting == IRC_MESSAGE_SPLIT_CODES_MULTILINE)))
        {
            codes = irc_message_split_start_codes (
                &text_formatting, arguments, formatting, codes_skipped,
                add_delimiter, max_length);
        }
        length_codes = (codes) ? strlen (codes) : 0;
        without_codes = 0;

        irc_message_split_scan (&scan, arguments, delimiter, keep_delimiter,
                                max_length - length_codes - add_delimiter,
                                formatting, &text_formatting);
        pos = scan.pos;
        if (pos[0]
            && (!scan.pos_first_text || (scan.pos_first_text >= pos))
            && !irc_message_split_unit_is_text (arguments, formatting))
        {
            /*
             * No text fits after the codes at the beginning of the message:
             * skip them (the codes of the formatting at their end are added
             * at the beginning of the message), unless there are only codes
             * in arguments.
             */
            next_arguments = irc_message_split_skip_codes (arguments,
                                                           formatting);
            if (next_arguments[0])
            {
                irc_message_split_update_formatting (
                    &text_formatting, arguments, next_arguments, formatting);
                arguments = next_arguments;
                codes_skipped = 1;
                free (codes);
                continue;
            }
        }
        if (irc_message_split_at_end (&scan, arguments, delimiter, max_length,
                                      formatting, &text_formatting))
        {
            /* split at the end of the text that fits: "pos" is not changed */
        }
        else if (keep_delimiter || scan.last_delim_displayed)
        {
            if ((pos > arguments)
                && (!scan.pos_first_text || (scan.pos_first_text >= pos)))
            {
                /* only delimiters fit in max length */
                if (!pos[0])
                {
                    /*
                     * Trailing delimiters: drop them if a message was
                     * already added (they are sent as-is if there are only
                     * delimiters in arguments, or with codes, also skipped
                     * before, which change the formatting of the next lines)
                     */
                    if ((context->number > number_start)
                        && !((formatting
                              == IRC_MESSAGE_SPLIT_CODES_MULTILINE)
                             && (codes_skipped
                                 || irc_message_split_has_code (
                                     arguments, pos - arguments, formatting))))
                    {
                        free (codes);
                        break;
                    }
                }
                else if (scan.pos_last_delim
                         && (scan.pos_last_delim > arguments))
                {
                    /*
                     * Skip delimiters, except the last one, which is
                     * kept to separate the text before and after
                     */
                    irc_message_split_update_formatting (
                        &text_formatting, arguments, scan.pos_last_delim,
                        formatting);
                    if (irc_message_split_has_code (
                            arguments, scan.pos_last_delim - arguments,
                            formatting))
                    {
                        codes_skipped = 1;
                    }
                    arguments = scan.pos_last_delim;
                    add_delimiter = 0;
                    free (codes);
                    continue;
                }
                else if ((pos - arguments == 1)
                         && irc_message_split_unit_is_text (pos, formatting))
                {
                    /*
                     * A single delimiter: take it with the next char
                     * (the message is longer than max length), without
                     * the codes added
                     */
                    if (codes)
                    {
                        free (codes);
                        without_codes = 1;
                        continue;
                    }
                    pos_next = irc_message_split_next_unit (pos, formatting);
                    pos = (pos_next) ? pos_next : pos + 1;
                }
                else if (formatting && (scan.pos_last_delim == arguments))
                {
                    /*
                     * A single delimiter and codes: skip the codes, the
                     * delimiter is added before the codes of the formatting
                     * at their end, unless nothing follows them
                     */
                    next_arguments = irc_message_split_skip_codes (
                        arguments + 1, formatting);
                    if (next_arguments[0])
                    {
                        irc_message_split_update_formatting (
                            &text_formatting, arguments, next_arguments,
                            formatting);
                        arguments = next_arguments;
                        codes_skipped = 1;
                        add_delimiter = 1;
                        free (codes);
                        continue;
                    }
                }
            }
            else if (pos[0] && scan.pos_last_delim && scan.pos_first_text
                     && (scan.pos_first_text <= scan.pos_last_delim))
            {
                /* split after the delimiter, only if there's text before */
                pos = scan.pos_last_delim + 1;
            }
        }
        else if (pos[0] && scan.pos_last_delim)
        {
            if ((!scan.pos_first_text
                 || (scan.pos_first_text > scan.pos_last_delim))
                && scan.pos_last_delim[1])
            {
                /*
                 * Only delimiters before the text that does not fit: skip
                 * them, to not send a message without text (if nothing
                 * follows them, they are sent as-is)
                 */
                irc_message_split_update_formatting (
                    &text_formatting, arguments, scan.pos_last_delim + 1,
                    formatting);
                if (irc_message_split_has_code (
                        arguments, scan.pos_last_delim + 1 - arguments,
                        formatting))
                {
                    codes_skipped = 1;
                }
                arguments = scan.pos_last_delim + 1;
                free (codes);
                continue;
            }
            pos = scan.pos_last_delim;
        }
        if ((formatting == IRC_MESSAGE_SPLIT_CODES_MULTILINE) && pos[0]
            && scan.pos_last_text && (scan.pos_last_text > arguments)
            && (scan.pos_last_text < pos)
            && irc_message_split_only_codes (pos, formatting))
        {
            /*
             * Only codes remain and they do not fit: split before the last
             * char, so that they are sent with it in the next message.
             */
            pos = scan.pos_last_text;
        }
        if (pos == arguments)
        {
            if (codes)
            {
                /* Nothing fits after the codes: they are not added. */
                free (codes);
                without_codes = 1;
                continue;
            }
            /*
             * The next char does not fit in max length: take it anyway
             * (the message is longer than max length), to always advance
             */
            pos_next = irc_message_split_next_unit (pos, formatting);
            pos = (pos_next) ? pos_next : pos + 1;
        }
        dup_arguments = NULL;
        if (weechat_asprintf (&dup_arguments, "%s%s%.*s",
                              (add_delimiter) ? str_delimiter : "",
                              (codes) ? codes : "",
                              (int)(pos - arguments), arguments) < 0)
        {
            dup_arguments = NULL;
        }
        free (codes);
        if (dup_arguments)
        {
            if (weechat_asprintf (&message,
                                  "%s%s%s %s%s%s%s%s",
                                  (host) ? host : "",
                                  (host) ? " " : "",
                                  command,
                                  (target) ? target : "",
                                  (target && target[0]) ? " " : "",
                                  (prefix) ? prefix : "",
                                  dup_arguments,
                                  (suffix) ? suffix : "") >= 0)
            {
                irc_message_split_add (context, tags, message, dup_arguments);
                (context->number)++;
                free (message);
            }
            free (dup_arguments);
        }
        next_arguments = (!keep_delimiter && !scan.last_delim_displayed
                          && (pos == scan.pos_last_delim)) ?
            pos + 1 : pos;
        irc_message_split_update_formatting (&text_formatting, arguments,
                                             next_arguments, formatting);
        arguments = next_arguments;
        codes_skipped = 0;
        add_delimiter = 0;
        check_end = 1;
    }

    return 1;
}

/*
 * Split a AUTHENTICATE message: in 400-byte chunks, and add an extra
 * message "AUTHENTICATE +" if the last message has exactly 400 bytes.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
irc_message_split_authenticate (struct t_irc_message_split_context *context,
                                const char *tags, const char *host,
                                const char *command, const char *arguments)
{
    int length;
    char *message, *args;
    const char *ptr_args;

    length = 0;
    ptr_args = arguments;
    while (ptr_args && ptr_args[0])
    {
        length = strlen (ptr_args);
        if (length == 0)
            break;
        if (length > 400)
            length = 400;
        args = weechat_strndup (ptr_args, length);
        if (!args)
            return 0;
        if (weechat_asprintf (&message, "%s%s%s %s",
                              (host) ? host : "",
                              (host) ? " " : "",
                              command,
                              args) >= 0)
        {
            irc_message_split_add (context, tags, message, args);
            (context->number)++;
            free (message);
        }
        free (args);
        ptr_args += length;
    }

    if ((length == 0) || (length == 400))
    {
        if (weechat_asprintf (&message, "%s%s%s +",
                              (host) ? host : "",
                              (host) ? " " : "",
                              command) >= 0)
        {
            irc_message_split_add (context, tags, message, "+");
            (context->number)++;
            free (message);
        }
    }

    return 1;
}

/*
 * Split a JOIN message, taking care of keeping channel keys with channel names.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
irc_message_split_join (struct t_irc_message_split_context *context,
                        const char *tags, const char *host,
                        const char *arguments,
                        int max_length)
{
    int channels_count, keys_count, length, length_no_channel;
    int length_to_add, index_channel, rc;
    char **channels, **keys, *str, *str_prefix, **msg_to_send, **keys_to_add;
    const char *pos;

    rc = 0;

    max_length -= 2;  /* By default: 512 - 2 = 510 bytes */

    channels = NULL;
    channels_count = 0;
    keys = NULL;
    keys_count = 0;
    str_prefix = NULL;
    msg_to_send = NULL;
    keys_to_add = NULL;

    pos = strchr (arguments, ' ');
    if (pos)
    {
        str = weechat_strndup (arguments, pos - arguments);
        if (!str)
            goto end;
        channels = weechat_string_split (str, ",", NULL,
                                         WEECHAT_STRING_SPLIT_STRIP_LEFT
                                         | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                         | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                         0, &channels_count);
        free (str);
        while (pos[0] == ' ')
        {
            pos++;
        }
        if (pos[0])
            keys = weechat_string_split (pos, ",", NULL,
                                         WEECHAT_STRING_SPLIT_STRIP_LEFT
                                         | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                         | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                         0, &keys_count);
    }
    else
    {
        channels = weechat_string_split (arguments, ",", NULL,
                                         WEECHAT_STRING_SPLIT_STRIP_LEFT
                                         | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                         | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                         0, &channels_count);
    }

    msg_to_send = weechat_string_dyn_alloc (1024);
    keys_to_add = weechat_string_dyn_alloc (1024);
    if (!msg_to_send || !keys_to_add)
        goto end;

    if (weechat_asprintf (&str_prefix, "%s%sJOIN",
                          (host) ? host : "",
                          (host) ? " " : "") < 0)
    {
        goto end;
    }

    if (!weechat_string_dyn_copy (msg_to_send, str_prefix))
        goto end;
    length = strlen (str_prefix);
    length_no_channel = length;
    index_channel = 0;
    while (index_channel < channels_count)
    {
        length_to_add = 1 + strlen (channels[index_channel]);
        if (index_channel < keys_count)
            length_to_add += 1 + strlen (keys[index_channel]);
        if ((length + length_to_add < max_length)
            || (length == length_no_channel))
        {
            if (!weechat_string_dyn_concat (msg_to_send,
                                            (length == length_no_channel) ? " " : ",",
                                            -1)
                || !weechat_string_dyn_concat (msg_to_send,
                                               channels[index_channel], -1))
            {
                goto end;
            }
            if (index_channel < keys_count)
            {
                if (!weechat_string_dyn_concat (keys_to_add,
                                                ((*keys_to_add)[0]) ? "," : " ",
                                                -1)
                    || !weechat_string_dyn_concat (keys_to_add,
                                                   keys[index_channel], -1))
                {
                    goto end;
                }
            }
            length += length_to_add;
            index_channel++;
        }
        else
        {
            if (!weechat_string_dyn_concat (msg_to_send, *keys_to_add, -1))
                goto end;
            irc_message_split_add (context,
                                   tags,
                                   *msg_to_send,
                                   *msg_to_send + length_no_channel + 1);
            (context->number)++;
            if (!weechat_string_dyn_copy (msg_to_send, str_prefix)
                || !weechat_string_dyn_copy (keys_to_add, NULL))
            {
                goto end;
            }
            length = length_no_channel;
        }
    }

    if (length > length_no_channel)
    {
        if (!weechat_string_dyn_concat (msg_to_send, *keys_to_add, -1))
            goto end;
        irc_message_split_add (context,
                               tags,
                               *msg_to_send,
                               *msg_to_send + length_no_channel + 1);
    }

    rc = 1;

end:
    free (str_prefix);
    if (msg_to_send)
        weechat_string_dyn_free (msg_to_send, 1);
    if (keys_to_add)
        weechat_string_dyn_free (keys_to_add, 1);
    weechat_string_free_split (channels);
    weechat_string_free_split (keys);

    return rc;
}

/*
 * Start batch for multiline message.
 */

void
irc_message_start_batch (struct t_irc_message_split_context *context,
                         const char *target, const char *batch_ref)
{
    char msg_batch[4096], args_batch[4096];

    snprintf (msg_batch, sizeof (msg_batch),
              "BATCH +%s draft/multiline %s",
              batch_ref,
              target);
    snprintf (args_batch, sizeof (args_batch),
              "+%s draft/multiline %s",
              batch_ref,
              target);
    irc_message_split_add (context, NULL, msg_batch, args_batch);
    (context->number)++;
}

/*
 * End batch for multiline message.
 */

void
irc_message_end_batch (struct t_irc_message_split_context *context,
                       const char *batch_ref)
{
    char msg_batch[4096], args_batch[4096];

    snprintf (msg_batch, sizeof (msg_batch),
              "BATCH -%s",
              batch_ref);
    snprintf (args_batch, sizeof (args_batch),
              "-%s",
              batch_ref);
    irc_message_split_add (context, NULL, msg_batch, args_batch);
    (context->number)++;
}

/*
 * Build tags for a message in a multiline batch: "@batch=<ref>", followed by
 * tag "draft/multiline-concat" if concat == 1 (message concatenated to the
 * previous one, without newline), then the tags of the message (if any), and
 * a final space.
 *
 * Note: result must be freed after use.
 */

char *
irc_message_build_batch_tags (const char *batch_ref, const char *tags,
                              int concat)
{
    char *result;

    if (!batch_ref)
        return NULL;

    result = NULL;
    weechat_asprintf (&result,
                      "@batch=%s%s%s%s",
                      batch_ref,
                      (concat) ? ";draft/multiline-concat" : "",
                      (tags && tags[0]) ? ";" : " ",
                      (tags && tags[0]) ? tags + 1 : "");

    return result;
}

/*
 * Get the number of bytes of a message in a multiline batch, counted for the
 * limit "max-bytes" of capability "draft/multiline": length of the message
 * body, + 1 for the newline between lines if concat == 0 (a message with tag
 * "draft/multiline-concat" is joined to the previous one without newline).
 *
 * Note: the newline is counted for the first line of a batch too, so the
 * total of a batch is 1 byte more than the server counts (safety margin).
 */

long
irc_message_batch_bytes (const char *body, int concat)
{
    return ((body) ? (long)strlen (body) : 0) + ((concat) ? 0 : 1);
}

/*
 * End current batch and start a new one for multiline message: the
 * arguments of the batch ended are saved in hashtable (key
 * "multiline_argsN"), then reset, and a new batch reference is generated.
 */

void
irc_message_new_batch (struct t_irc_message_split_context *context,
                       const char *target, char *batch_ref,
                       int batch_ref_size, char **multiline_args,
                       int *index_multiline_args)
{
    char name[256];

    if (!context || !batch_ref || !multiline_args || !index_multiline_args)
        return;

    irc_message_end_batch (context, batch_ref);
    snprintf (name, sizeof (name), "multiline_args%d", *index_multiline_args);
    weechat_hashtable_set (context->hashtable, name, *multiline_args);
    weechat_string_dyn_copy (multiline_args, NULL);
    (*index_multiline_args)++;
    irc_batch_generate_random_ref (batch_ref, batch_ref_size - 1);
    irc_message_start_batch (context, target, batch_ref);
}

/*
 * Split a line of a multiline message, to know how many messages are needed
 * to send it in a batch (a line longer than the max length of an IRC message
 * is sent in multiple messages, each one is a line in the batch); the
 * delimiter (space) is kept at the end of each message, so that the
 * concatenation of the messages is the line, with IRC codes added at the
 * beginning of each message where the attributes and colors of the text are not
 * the default ones, including the first message if they are set by the previous
 * lines (see function irc_message_split_string).
 *
 * If "formatting" is not NULL, it is the formatting at the beginning of the
 * line (at the end of the previous lines of the message), and it is updated
 * with the formatting at the end of the line.
 *
 * The max length is reduced so that each message is not bigger than
 * "max_bytes" (limit of bytes in a batch, see function
 * irc_message_batch_bytes), unless split is disabled
 * (max_length == IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED) or max_bytes is too
 * small (< 5: arguments must have room for any UTF-8 char, up to 4 bytes).
 *
 * Messages are stored in the returned hashtable with keys "msgN" and "argsN"
 * (N starts at 1), and "messages" is set with the number of messages.
 *
 * Return NULL in case of error.
 *
 * Note: result must be freed after use.
 */

struct t_hashtable *
irc_message_split_batch_line (const char *host, const char *command,
                              const char *target, const char *line,
                              int max_length_nick_user_host, int max_length,
                              int max_bytes,
                              struct t_irc_color_formatting *formatting,
                              int *messages)
{
    struct t_irc_message_split_context line_context;
    int max_length_args;

    if (!messages)
        return NULL;

    *messages = 0;

    /*
     * Reduce max length so that arguments of each message fit in a batch
     * (arguments + 1 byte <= max_bytes), unless split is disabled or the
     * max bytes is too small to split the line.
     */
    if (max_length != IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED)
    {
        max_length_args = irc_message_split_get_max_length_args (
            host, command, target, ":", "", max_length_nick_user_host,
            max_length);
        if ((max_bytes - 1 >= 4) && (max_length_args > max_bytes - 1))
            max_length -= max_length_args - (max_bytes - 1);
    }

    line_context.hashtable = weechat_hashtable_new (32,
                                                    WEECHAT_HASHTABLE_STRING,
                                                    WEECHAT_HASHTABLE_STRING,
                                                    NULL, NULL);
    if (!line_context.hashtable)
        return NULL;
    line_context.number = 1;
    line_context.formatting = formatting;

    if (!irc_message_split_string (&line_context, NULL, host, command,
                                   target, ":", line, "", ' ', 1,
                                   max_length_nick_user_host, max_length,
                                   IRC_MESSAGE_SPLIT_CODES_MULTILINE))
    {
        weechat_hashtable_free (line_context.hashtable);
        return NULL;
    }

    *messages = line_context.number - 1;

    return line_context.hashtable;
}

/*
 * Split a PRIVMSG or NOTICE message, taking care of keeping the '\001' char
 * used in CTCP messages.
 *
 * If multiline == 1, the message is split on newline chars ('\n') and is sent
 * using BATCH command (to group messages together); a line longer than the
 * max length of an IRC message is sent in multiple messages (the delimiter is
 * kept at the end of each message), and each message after the first one has
 * tag "draft/multiline-concat", so that it is joined to the previous one
 * without newline by the receivers; each message counts as a line in the
 * batch: a new batch is started when the limits of the server (max
 * lines/bytes) would be exceeded; bytes are counted with the message bodies
 * (see function irc_message_batch_bytes); the first message of a batch never
 * has tag "draft/multiline-concat", so a line longer than a batch is received
 * as multiple lines (one per batch).
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
irc_message_split_privmsg_notice (struct t_irc_message_split_context *context,
                                  const char *tags,
                                  const char *host,
                                  const char *command,
                                  const char *target,
                                  const char *arguments,
                                  int max_length_nick_user_host,
                                  int max_length,
                                  int multiline,
                                  int multiline_max_bytes,
                                  int multiline_max_lines)
{
    struct t_hashtable *line_msgs;
    char prefix[4096], suffix[2], *pos, saved_char, name[256];
    char *tags_multiline, *tags_concat, **list_lines, batch_ref[16 + 1];
    char  **multiline_args;
    const char *ptr_args, *ptr_msg, *ptr_msg_args;
    int i, j, length, rc, count_lines, batch_lines;
    int index_multiline_args, line_messages, count_messages, concat;
    long batch_bytes, line_bytes, msg_bytes, first_msg_bytes;
    struct t_irc_color_formatting line_formatting;

    /*
     * Message sent looks like:
     *   PRIVMSG #channel :hello world!
     *
     * When IRC server sends message to other people, message looks like:
     *   :nick!user@host.com PRIVMSG #channel :hello world!
     */

    rc = 1;

    /* Privmsg/notice with empty message: not allowed */
    if (irc_message_is_empty (arguments))
        return 1;

    if (multiline)
    {
        index_multiline_args = 1;
        multiline_args = weechat_string_dyn_alloc (256);
        if (!multiline_args)
            return 0;

        irc_batch_generate_random_ref (batch_ref, sizeof (batch_ref) - 1);

        /* Start batch. */
        irc_message_start_batch (context, target, batch_ref);
        batch_lines = 0;
        batch_bytes = 0;
        tags_multiline = irc_message_build_batch_tags (batch_ref, tags, 0);
        tags_concat = irc_message_build_batch_tags (batch_ref, tags, 1);

        /* Add messages. */
        irc_color_formatting_init (&line_formatting);
        context->formatting = &line_formatting;
        list_lines = weechat_string_split (arguments, "\n", NULL, 0, 0,
                                           &count_lines);
        if (list_lines)
        {
            for (i = 0; i < count_lines; i++)
            {
                line_messages = 0;
                line_msgs = irc_message_split_batch_line (
                    host, command, target, list_lines[i],
                    max_length_nick_user_host, max_length,
                    multiline_max_bytes, &line_formatting, &line_messages);
                if (!line_msgs)
                {
                    /*
                     * Error: add the line in current batch, without checking
                     * the limits.
                     */
                    count_messages = context->number;
                    rc &= irc_message_split_string (
                        context, tags_multiline, host, command, target, ":",
                        list_lines[i], "", ' ', 0, max_length_nick_user_host,
                        max_length,
                        IRC_MESSAGE_SPLIT_CODES_MULTILINE);
                    if (batch_lines > 0)
                        weechat_string_dyn_concat (multiline_args, "\n", -1);
                    weechat_string_dyn_concat (multiline_args,
                                               list_lines[i], -1);
                    batch_lines += context->number - count_messages;
                    batch_bytes += irc_message_batch_bytes (list_lines[i], 0);
                    continue;
                }
                line_bytes = 0;
                first_msg_bytes = 0;
                for (j = 1; j <= line_messages; j++)
                {
                    snprintf (name, sizeof (name), "args%d", j);
                    line_bytes += irc_message_batch_bytes (
                        weechat_hashtable_get (line_msgs, name), (j > 1));
                    if (j == 1)
                        first_msg_bytes = line_bytes;
                }

                /*
                 * Start new batch if the line does not fit in the current
                 * batch but fits in an empty batch (max lines/bytes);
                 * a line bigger than a batch fills the current batch (if at
                 * least its first message fits in it), then other batches.
                 */
                if ((batch_lines > 0)
                    && ((batch_lines + 1 > multiline_max_lines)
                        || (batch_bytes + first_msg_bytes > multiline_max_bytes)
                        || ((line_messages <= multiline_max_lines)
                            && (line_bytes <= multiline_max_bytes)
                            && ((batch_lines + line_messages > multiline_max_lines)
                                || (batch_bytes + line_bytes > multiline_max_bytes)))))
                {
                    irc_message_new_batch (context, target, batch_ref,
                                           sizeof (batch_ref), multiline_args,
                                           &index_multiline_args);
                    batch_lines = 0;
                    batch_bytes = 0;
                    free (tags_multiline);
                    free (tags_concat);
                    tags_multiline = irc_message_build_batch_tags (batch_ref,
                                                                   tags, 0);
                    tags_concat = irc_message_build_batch_tags (batch_ref,
                                                                tags, 1);
                }

                for (j = 1; j <= line_messages; j++)
                {
                    snprintf (name, sizeof (name), "msg%d", j);
                    ptr_msg = weechat_hashtable_get (line_msgs, name);
                    snprintf (name, sizeof (name), "args%d", j);
                    ptr_msg_args = weechat_hashtable_get (line_msgs, name);
                    if (!ptr_msg)
                        continue;
                    if (!ptr_msg_args)
                        ptr_msg_args = "";
                    /*
                     * Messages after the first one of a line are joined to
                     * the previous one (tag "draft/multiline-concat"),
                     * except the first message of a batch.
                     */
                    concat = (j > 1);
                    msg_bytes = irc_message_batch_bytes (ptr_msg_args, concat);
                    /*
                     * Line too long for a single batch: start a new batch
                     * when this message does not fit.
                     */
                    if ((batch_lines > 0)
                        && ((batch_lines + 1 > multiline_max_lines)
                            || (batch_bytes + msg_bytes > multiline_max_bytes)))
                    {
                        irc_message_new_batch (context, target, batch_ref,
                                               sizeof (batch_ref),
                                               multiline_args,
                                               &index_multiline_args);
                        batch_lines = 0;
                        batch_bytes = 0;
                        free (tags_multiline);
                        free (tags_concat);
                        tags_multiline = irc_message_build_batch_tags (
                            batch_ref, tags, 0);
                        tags_concat = irc_message_build_batch_tags (
                            batch_ref, tags, 1);
                    }
                    if (batch_lines == 0)
                    {
                        concat = 0;
                        msg_bytes = irc_message_batch_bytes (ptr_msg_args, 0);
                    }
                    /*
                     * Arguments displayed locally: same as what is received
                     * by other clients (concatenated messages are joined
                     * without newline)
                     */
                    if ((batch_lines > 0) && !concat)
                        weechat_string_dyn_concat (multiline_args, "\n", -1);
                    weechat_string_dyn_concat (multiline_args, ptr_msg_args,
                                               -1);
                    irc_message_split_add (
                        context,
                        (concat) ? tags_concat : tags_multiline,
                        ptr_msg, ptr_msg_args);
                    (context->number)++;
                    batch_lines++;
                    batch_bytes += msg_bytes;
                }

                weechat_hashtable_free (line_msgs);
            }
            weechat_string_free_split (list_lines);
        }
        context->formatting = NULL;
        free (tags_multiline);
        free (tags_concat);

        /* End batch. */
        irc_message_end_batch (context, batch_ref);

        snprintf (name, sizeof (name),
                  "multiline_args%d", index_multiline_args);
        weechat_hashtable_set (context->hashtable, name, *multiline_args);
        weechat_string_dyn_free (multiline_args, 1);
    }
    else
    {
        list_lines = weechat_string_split (arguments, "\n", NULL, 0, 0,
                                           &count_lines);
        if (list_lines)
        {
            for (i = 0; i < count_lines; i++)
            {
                /* For CTCP, prefix is ":\001xxxx " and suffix "\001". */
                prefix[0] = '\0';
                suffix[0] = '\0';
                ptr_args = list_lines[i];
                length = strlen (list_lines[i]);
                if ((list_lines[i][0] == '\001')
                    && (list_lines[i][length - 1] == '\001'))
                {
                    pos = strchr (list_lines[i], ' ');
                    if (pos)
                    {
                        pos++;
                        saved_char = pos[0];
                        pos[0] = '\0';
                        snprintf (prefix, sizeof (prefix), ":%s", list_lines[i]);
                        pos[0] = saved_char;
                        list_lines[i][length - 1] = '\0';
                        ptr_args = pos;
                    }
                    else
                    {
                        list_lines[i][length - 1] = '\0';
                        snprintf (prefix, sizeof (prefix), ":%s", list_lines[i]);
                        ptr_args = "";
                    }
                    suffix[0] = '\001';
                    suffix[1] = '\0';
                }
                if (!prefix[0])
                    strcpy (prefix, ":");
                rc = irc_message_split_string (context, tags, host, command, target,
                                               prefix, ptr_args, suffix,
                                               ' ', 0, max_length_nick_user_host,
                                               max_length,
                                               IRC_MESSAGE_SPLIT_CODES);
            }
            weechat_string_free_split (list_lines);
        }
    }

    return rc;
}

/*
 * Split a 005 message (isupport).
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
irc_message_split_005 (struct t_irc_message_split_context *context,
                       const char *tags, const char *host, const char *command,
                       const char *target, char *arguments,
                       int max_length)
{
    char *pos, suffix[4096];

    /*
     * 005 message looks like:
     *   :server 005 mynick MODES=4 CHANLIMIT=#:20 NICKLEN=16 USERLEN=10
     *     HOSTLEN=63 TOPICLEN=450 KICKLEN=450 CHANNELLEN=30 KEYLEN=23
     *     CHANTYPES=# PREFIX=(ov)@+ CASEMAPPING=ascii CAPAB IRCD=dancer
     *     :are available on this server
     */

    /* Search suffix. */
    suffix[0] = '\0';
    pos = strstr (arguments, " :");
    if (pos)
    {
        snprintf (suffix, sizeof (suffix), "%s", pos);
        pos[0] = '\0';
    }

    return irc_message_split_string (context, tags, host, command, target,
                                     NULL, arguments, suffix, ' ', 0, -1,
                                     max_length,
                                     IRC_MESSAGE_SPLIT_PLAIN);
}

/*
 * Get the max length of an IRC message sent to the server (including the
 * final "\r\n"): it is the value of "LINELEN" in message 005 (isupport) if
 * received, otherwise the server option "split_msg_max_length" (512 if server
 * is NULL).
 *
 * Return IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED if split of messages is
 * disabled on the server.
 */

int
irc_message_split_get_msg_max_length (struct t_irc_server *server)
{
    int max_length;

    if (!server)
        return 512;

    max_length = (server->msg_max_length > 0) ?
        server->msg_max_length :
        IRC_SERVER_OPTION_INTEGER(server,
                                  IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH);

    /* If split disabled, use a high max_length to prevent any split. */
    return (max_length == 0) ?
        IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED : max_length;
}

/*
 * Get the max length of ":nick!user@host " added by the server when it sends
 * a message from us to other people (the values "NICKLEN", "USERLEN" and
 * "HOSTLEN" of message 005 are used if received, otherwise default values:
 * 16, 10 and 63).
 */

int
irc_message_split_get_max_length_nick_user_host (struct t_irc_server *server)
{
    int max_length_nick, max_length_user, max_length_host;

    max_length_nick = (server && (server->nick_max_length > 0)) ?
        server->nick_max_length : 16;
    max_length_user = (server && (server->user_max_length > 0)) ?
        server->user_max_length : 10;
    max_length_host = (server && (server->host_max_length > 0)) ?
        server->host_max_length : 63;

    return 1 +                    /* ":"  */
        max_length_nick +         /* nick */
        1 +                       /* "!"  */
        max_length_user +         /* user */
        1 +                       /* @    */
        max_length_host +         /* host */
        1;                        /* " "  */
}

/*
 * Get the max length of text in a message PRIVMSG sent to a target, so that
 * the message is not split (in one line, without multiline).
 *
 * Return -1 if split of messages is disabled on the server.
 */

int
irc_message_split_get_privmsg_max_length (struct t_irc_server *server,
                                          const char *target)
{
    int max_length;

    max_length = irc_message_split_get_msg_max_length (server);
    if (max_length == IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED)
        return -1;

    max_length = irc_message_split_get_max_length_args (
        NULL, "PRIVMSG", (target) ? target : "", ":", "",
        irc_message_split_get_max_length_nick_user_host (server),
        max_length);

    return (max_length < 0) ? 0 : max_length;
}

/*
 * Split an IRC message about to be sent to IRC server.
 *
 * The maximum length of an IRC message is 510 bytes for user data + final
 * "\r\n", so full size is 512 bytes (the user data does not include the
 * optional tags before the host).
 *
 * The 512 max length is the default (recommended) and can be changed with the
 * server option called "split_msg_max_length" (0 to disable completely the
 * split).
 *
 * The split takes care about type of message to do a split at best place in
 * message.
 *
 * The hashtable returned contains keys "msg1", "msg2", ..., "msgN" with split
 * of message (these messages do not include the final "\r\n").
 *
 * Hashtable contains "args1", "args2", ..., "argsN" with split of arguments
 * only (no host/command here).
 *
 * Each message ("msgN") in hashtable has command and arguments, and then is
 * ready to be sent to IRC server.
 *
 * Return hashtable with split message.
 *
 * Note: result must be freed after use.
 */

struct t_hashtable *
irc_message_split (struct t_irc_server *server, const char *message)
{
    struct t_irc_message_split_context split_context;
    char **argv, **argv_eol, *tags, *host, *command, *arguments, target[4096];
    char monitor_action[3];
    const char *pos;
    int split_ok, split_privmsg, argc, index_args, max_length_nick_user_host;
    int split_msg_max_length, multiline, multiline_max_bytes;
    int multiline_max_lines;

    split_context.hashtable = NULL;
    split_context.number = 1;
    split_context.formatting = NULL;

    split_ok = 0;
    split_privmsg = 0;
    tags = NULL;
    host = NULL;
    command = NULL;
    arguments = NULL;
    argv = NULL;
    argv_eol = NULL;
    multiline = 0;

    split_msg_max_length = irc_message_split_get_msg_max_length (server);
    if (server)
    {
        multiline_max_bytes = server->multiline_max_bytes;
        multiline_max_lines = server->multiline_max_lines;
    }
    else
    {
        multiline_max_bytes = 0;
        multiline_max_lines = 0;
    }

    /* Debug message */
    if (weechat_irc_plugin->debug >= 2)
    {
        weechat_printf (NULL, "irc_message_split: message='%s', max length=%d",
                        message, split_msg_max_length);
    }

    split_context.hashtable = weechat_hashtable_new (32,
                                                     WEECHAT_HASHTABLE_STRING,
                                                     WEECHAT_HASHTABLE_STRING,
                                                     NULL, NULL);
    if (!split_context.hashtable)
        return NULL;

    if (!message || !message[0])
        goto end;

    if (message[0] == '@')
    {
        pos = strchr (message, ' ');
        if (pos)
        {
            tags = weechat_strndup (message, pos - message + 1);
            message = pos + 1;
        }
    }

    argv = weechat_string_split (message, " ", NULL,
                                 WEECHAT_STRING_SPLIT_STRIP_LEFT
                                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                 0, &argc);
    argv_eol = weechat_string_split (message, " ", NULL,
                                     WEECHAT_STRING_SPLIT_STRIP_LEFT
                                     | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS
                                     | WEECHAT_STRING_SPLIT_KEEP_EOL,
                                     0, NULL);

    if (argc < 2)
        goto end;

    if (argv[0][0] == ':')
    {
        if (argc < 3)
            goto end;
        host = argv[0];
        command = argv[1];
        arguments = argv_eol[2];
        index_args = 2;
    }
    else
    {
        command = argv[0];
        arguments = argv_eol[1];
        index_args = 1;
    }

    multiline = (
        server
        && ((weechat_strcasecmp (command, "privmsg") == 0)
            || (weechat_strcasecmp (command, "notice") == 0))
        && message
        && strchr (message, '\n')
        && (index_args + 1 <= argc - 1)
        && (weechat_strncmp (argv[index_args + 1], "\001", 1) != 0)
        && (weechat_strncmp (argv[index_args + 1], ":\001", 2) != 0)
        && irc_server_multiline_enabled (server));

    max_length_nick_user_host =
        irc_message_split_get_max_length_nick_user_host (server);

    if (weechat_strcasecmp (command, "authenticate") == 0)
    {
        /* AUTHENTICATE UzXAmVffxuzFy77XWBGwABBQAgdinelBrKZaR3wE7nsIETuTVY= */
        split_ok = irc_message_split_authenticate (
            &split_context, tags, host, command, arguments);
    }
    else if ((weechat_strcasecmp (command, "ison") == 0)
        || (weechat_strcasecmp (command, "wallops") == 0))
    {
        /*
         * ISON :nick1 nick2 nick3
         * WALLOPS :some text here
         */
        split_ok = irc_message_split_string (
            &split_context, tags, host, command, NULL, ":",
            (argv_eol[index_args][0] == ':') ?
            argv_eol[index_args] + 1 : argv_eol[index_args],
            NULL, ' ', 0, max_length_nick_user_host, split_msg_max_length,
            IRC_MESSAGE_SPLIT_PLAIN);
    }
    else if (weechat_strcasecmp (command, "monitor") == 0)
    {
        /*
         * MONITOR + nick1,nick2,nick3
         * MONITOR - nick1,nick2,nick3
         */
        if (((argv_eol[index_args][0] == '+') || (argv_eol[index_args][0] == '-'))
            && (argv_eol[index_args][1] == ' '))
        {
            snprintf (monitor_action, sizeof (monitor_action),
                      "%c ", argv_eol[index_args][0]);
            split_ok = irc_message_split_string (
                &split_context, tags, host, command, NULL, monitor_action,
                argv_eol[index_args] + 2, NULL, ',', 0, max_length_nick_user_host,
                split_msg_max_length, IRC_MESSAGE_SPLIT_PLAIN);
        }
        else
        {
            split_ok = irc_message_split_string (
                &split_context, tags, host, command, NULL, ":",
                (argv_eol[index_args][0] == ':') ?
                argv_eol[index_args] + 1 : argv_eol[index_args],
                NULL, ',', 0, max_length_nick_user_host, split_msg_max_length,
                IRC_MESSAGE_SPLIT_PLAIN);
        }
    }
    else if (weechat_strcasecmp (command, "join") == 0)
    {
        /* JOIN #channel1,#channel2,#channel3 key1,key2 */
        if ((int)strlen (message) > split_msg_max_length - 2)
        {
            /* Split join if it's too long. */
            split_ok = irc_message_split_join (&split_context, tags, host,
                                               arguments, split_msg_max_length);
        }
    }
    else if ((weechat_strcasecmp (command, "privmsg") == 0)
             || (weechat_strcasecmp (command, "notice") == 0))
    {
        /*
         * PRIVMSG target :some text here
         * NOTICE target :some text here
         */
        split_privmsg = 1;
        if (index_args + 1 <= argc - 1)
        {
            split_ok = irc_message_split_privmsg_notice (
                &split_context, tags, host, command, argv[index_args],
                (argv_eol[index_args + 1][0] == ':') ?
                argv_eol[index_args + 1] + 1 : argv_eol[index_args + 1],
                max_length_nick_user_host, split_msg_max_length,
                multiline, multiline_max_bytes, multiline_max_lines);
        }
    }
    else if (weechat_strcasecmp (command, "005") == 0)
    {
        /* :server 005 nick MODES=4 CHANLIMIT=#:20 NICKLEN=16 USERLEN=10 ... */
        if (index_args + 1 <= argc - 1)
        {
            split_ok = irc_message_split_005 (
                &split_context, tags, host, command, argv[index_args],
                (argv_eol[index_args + 1][0] == ':') ?
                argv_eol[index_args + 1] + 1 : argv_eol[index_args + 1],
                split_msg_max_length);
        }
    }
    else if (weechat_strcasecmp (command, "353") == 0)
    {
        /*
         * List of users on channel:
         *   :server 353 mynick = #channel :mynick nick1 @nick2 +nick3
         */
        if (index_args + 2 <= argc - 1)
        {
            if (irc_channel_is_channel (server, argv[index_args + 1]))
            {
                snprintf (target, sizeof (target), "%s %s",
                          argv[index_args], argv[index_args + 1]);
                split_ok = irc_message_split_string (
                    &split_context, tags, host, command, target, ":",
                    (argv_eol[index_args + 2][0] == ':') ?
                    argv_eol[index_args + 2] + 1 : argv_eol[index_args + 2],
                    NULL, ' ', 0, -1, split_msg_max_length,
                    IRC_MESSAGE_SPLIT_PLAIN);
            }
            else
            {
                if (index_args + 3 <= argc - 1)
                {
                    snprintf (target, sizeof (target), "%s %s %s",
                              argv[index_args], argv[index_args + 1],
                              argv[index_args + 2]);
                    split_ok = irc_message_split_string (
                        &split_context, tags, host, command, target, ":",
                        (argv_eol[index_args + 3][0] == ':') ?
                        argv_eol[index_args + 3] + 1 : argv_eol[index_args + 3],
                        NULL, ' ', 0, -1, split_msg_max_length,
                        IRC_MESSAGE_SPLIT_PLAIN);
                }
            }
        }
    }

end:
    if (!split_ok
        || (!split_privmsg
            && (weechat_hashtable_get_integer (split_context.hashtable,
                                               "items_count") == 0)))
    {
        split_context.number = (message) ? 1 : 0;
        irc_message_split_add (&split_context,
                               tags,
                               message,
                               arguments);
    }

    free (tags);
    weechat_string_free_split (argv);
    weechat_string_free_split (argv_eol);

    return split_context.hashtable;
}
