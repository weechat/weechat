/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* IRC channel/user modes management */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../weechat-plugin.h"
#include "irc.h"
#include "irc-color.h"
#include "irc-mode.h"
#include "irc-config.h"
#include "irc-server.h"
#include "irc-channel.h"
#include "irc-nick.h"
#include "irc-modelist.h"


/*
 * Get mode arguments: skip colons before arguments and convert IRC color
 * codes into WeeChat color codes, so that the result can be displayed in a
 * buffer.
 */

char *
irc_mode_get_arguments_colors (const char *arguments)
{
    char **argv, **new_arguments;
    int argc, i;

    if (!arguments || !arguments[0])
        return strdup ("");

    argv = weechat_string_split (arguments, " ", NULL,
                                 WEECHAT_STRING_SPLIT_STRIP_LEFT
                                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                 0, &argc);
    if (!argv)
        return strdup ("");

    new_arguments = weechat_string_dyn_alloc (1024);
    if (!new_arguments)
    {
        weechat_string_free_split (argv);
        return NULL;
    }

    for (i = 0; i < argc; i++)
    {
        if ((*new_arguments)[0])
            weechat_string_dyn_concat (new_arguments, " ", -1);
        weechat_string_dyn_concat (
            new_arguments,
            (argv[i][0] == ':') ? IRC_COLOR_MSG(argv[i] + 1) : IRC_COLOR_MSG(argv[i]),
            -1);
        weechat_string_dyn_concat (new_arguments, IRC_COLOR_RESET, -1);
    }

    weechat_string_free_split (argv);

    return weechat_string_dyn_free (new_arguments, 0);
}

/*
 * Get type of channel mode, which is a letter from 'A' to 'D':
 *   A = Mode that adds or removes a nick or address to a list. Always has a
 *       parameter.
 *   B = Mode that changes a setting and always has a parameter.
 *   C = Mode that changes a setting and only has a parameter when set.
 *   D = Mode that changes a setting and never has a parameter.
 *
 * Example:
 *   CHANMODES=beI,k,l,imnpstaqr  ==>  A = { b, e, I }
 *                                     B = { k }
 *                                     C = { l }
 *                                     D = { i, m, n, p, s, t, a, q, r }
 *
 * Note1: modes of type A return the list when there is no parameter present.
 * Note2: some clients assumes that any mode not listed is of type D.
 * Note3: modes in PREFIX are not listed but could be considered type B.
 *
 * More info: http://www.irc.org/tech_docs/005.html
 */

char
irc_mode_get_chanmode_type (struct t_irc_server *server, char chanmode)
{
    char chanmode_type;
    const char *chanmodes, *ptr_chanmodes, *pos;

    /*
     * Assume it is type 'B' if mode is in prefix
     * (we first check that because some exotic servers like irc.webchat.org
     * include the prefix chars in chanmodes as type 'A', which is wrong).
     */
    if (irc_server_get_prefix_mode_index (server, chanmode) >= 0)
        return 'B';

    chanmodes = irc_server_get_chanmodes (server);
    pos = strchr (chanmodes, chanmode);
    if (pos)
    {
        chanmode_type = 'A';
        for (ptr_chanmodes = chanmodes; ptr_chanmodes < pos; ptr_chanmodes++)
        {
            if (ptr_chanmodes[0] == ',')
            {
                if (chanmode_type == 'D')
                    break;
                chanmode_type++;
            }
        }
        return chanmode_type;
    }

    /* Unknown mode, type 'D' by default */
    return 'D';
}

/*
 * Add a message with modes and arguments in the array of messages.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
irc_mode_split_add_message (char ***messages, int *num_messages,
                            const char *modes, const char *arguments)
{
    char **new_messages;

    new_messages = realloc (*messages,
                            (*num_messages + 2) * sizeof ((*messages)[0]));
    if (!new_messages)
        return 0;
    *messages = new_messages;

    if (arguments && arguments[0])
    {
        if (weechat_asprintf (&((*messages)[*num_messages]),
                              "%s %s", modes, arguments) < 0)
        {
            (*messages)[*num_messages] = NULL;
            return 0;
        }
    }
    else
    {
        (*messages)[*num_messages] = strdup (modes);
        if (!(*messages)[*num_messages])
            return 0;
    }

    (*num_messages)++;
    (*messages)[*num_messages] = NULL;

    return 1;
}

/*
 * Split channel modes with their arguments into multiple messages, so that
 * each message has at most "max_modes" modes with an argument (limit "MODES"
 * sent by the server in message 005).
 *
 * Modes without argument (type D, type C when unset, type A without argument)
 * are not counted in the limit.
 *
 * The modes are returned unchanged in a single message if no split is needed
 * or if an argument starts with a colon (trailing parameter).
 *
 * Example with max_modes == 4:
 *   "+ooooo-v n1 n2 n3 n4 n5 n6"  ==>  [ "+oooo n1 n2 n3 n4",
 *                                        "+o-v n5 n6" ]
 *
 * Note: result must be freed after use with function
 * weechat_string_free_split.
 */

char **
irc_mode_split_channel_modes (struct t_irc_server *server,
                              const char *modes, int max_modes)
{
    char **argv, **messages, **str_modes, **str_args, set_flag, msg_flag;
    char chanmode_type;
    const char *pos;
    int argc, i, current_arg, num_messages, modes_added, has_arg, error;

    if (!server || !modes)
        return NULL;

    if (max_modes < 1)
        max_modes = 1;

    argv = NULL;
    messages = NULL;
    str_modes = NULL;
    str_args = NULL;
    num_messages = 0;
    error = 0;

    argv = weechat_string_split (modes, " ", NULL,
                                 WEECHAT_STRING_SPLIT_STRIP_LEFT
                                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                 0, &argc);
    if (!argv || (argc < 2))
        goto unchanged;
    for (i = 0; i < argc; i++)
    {
        if (argv[i][0] == ':')
            goto unchanged;
    }

    str_modes = weechat_string_dyn_alloc (64);
    str_args = weechat_string_dyn_alloc (256);
    if (!str_modes || !str_args)
        goto error;

    current_arg = 1;
    modes_added = 0;
    set_flag = '+';
    msg_flag = '\0';
    for (pos = argv[0]; pos[0]; pos++)
    {
        if ((pos[0] == '+') || (pos[0] == '-'))
        {
            set_flag = pos[0];
            continue;
        }
        chanmode_type = irc_mode_get_chanmode_type (server, pos[0]);
        has_arg = (current_arg < argc)
            && ((chanmode_type == 'A')
                || (chanmode_type == 'B')
                || ((chanmode_type == 'C') && (set_flag == '+')));
        if (has_arg && (modes_added >= max_modes))
        {
            if (!irc_mode_split_add_message (&messages, &num_messages,
                                             *str_modes, *str_args))
            {
                goto error;
            }
            weechat_string_dyn_copy (str_modes, NULL);
            weechat_string_dyn_copy (str_args, NULL);
            modes_added = 0;
            msg_flag = '\0';
        }
        if (msg_flag != set_flag)
        {
            weechat_string_dyn_concat (str_modes, &set_flag, 1);
            msg_flag = set_flag;
        }
        weechat_string_dyn_concat (str_modes, pos, 1);
        if (has_arg)
        {
            if ((*str_args)[0])
                weechat_string_dyn_concat (str_args, " ", -1);
            weechat_string_dyn_concat (str_args, argv[current_arg], -1);
            current_arg++;
            modes_added++;
        }
    }

    /* No split needed: return modes unchanged. */
    if (num_messages == 0)
        goto unchanged;

    /* Extra arguments (not used by any mode) are kept in the last message. */
    for (; current_arg < argc; current_arg++)
    {
        if ((*str_args)[0])
            weechat_string_dyn_concat (str_args, " ", -1);
        weechat_string_dyn_concat (str_args, argv[current_arg], -1);
    }

    if ((*str_modes)[0] || (*str_args)[0])
    {
        if (!irc_mode_split_add_message (&messages, &num_messages,
                                         *str_modes, *str_args))
        {
            goto error;
        }
    }
    goto end;

unchanged:
    weechat_string_free_split (messages);
    messages = NULL;
    num_messages = 0;
    if (!irc_mode_split_add_message (&messages, &num_messages, modes, NULL))
        error = 1;
    goto end;

error:
    error = 1;

end:
    if (error)
    {
        weechat_string_free_split (messages);
        messages = NULL;
    }
    weechat_string_free_split (argv);
    weechat_string_dyn_free (str_modes, 1);
    weechat_string_dyn_free (str_args, 1);
    return messages;
}

/*
 * Update channel modes using the mode and argument.
 *
 * Example:
 *   if channel modes are "+tn" and that we have:
 *     - set_flag      = '+'
 *     - chanmode      = 'k'
 *     - chanmode_type = 'B'
 *     - argument      = 'password'
 *   then channel modes become:
 *     "+tnk password"
 */

void
irc_mode_channel_update (struct t_irc_server *server,
                         struct t_irc_channel *channel,
                         char set_flag,
                         char chanmode,
                         const char *argument)
{
    char *pos_args, *str_modes, **argv, *pos, *ptr_arg;
    char *new_modes, *new_args, str_mode[2], *str_temp;
    int argc, current_arg, chanmode_found;

    if (!channel->modes)
        channel->modes = strdup ("+");
    if (!channel->modes)
        return;

    new_modes = NULL;
    new_args = NULL;
    str_modes = NULL;
    argc = 0;
    argv = NULL;

    pos_args = strchr (channel->modes, ' ');
    if (pos_args)
    {
        str_modes = weechat_strndup (channel->modes, pos_args - channel->modes);
        if (!str_modes)
            goto end;
        pos_args++;
        while (pos_args[0] == ' ')
        {
            pos_args++;
        }
        argv = weechat_string_split (pos_args, " ", NULL,
                                     WEECHAT_STRING_SPLIT_STRIP_LEFT
                                     | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                     | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                     0, &argc);
    }
    else
    {
        str_modes = strdup (channel->modes);
        if (!str_modes)
            goto end;
    }

    new_modes = malloc (strlen (channel->modes) + 1 + 1);
    new_args = malloc (((pos_args) ? strlen (pos_args) : 0)
                       + ((argument) ? 1 + strlen (argument) : 0) + 1);
    if (new_modes && new_args)
    {
        new_modes[0] = '\0';
        new_args[0] = '\0';

        /* Loop on current modes and build "new_modes" + "new_args". */
        current_arg = 0;
        chanmode_found = 0;
        pos = str_modes;
        while (pos && pos[0])
        {
            if ((pos[0] == '+') || (pos[0] == '-'))
            {
                str_mode[0] = pos[0];
                str_mode[1] = '\0';
                strcat (new_modes, str_mode);
            }
            else
            {
                ptr_arg = NULL;
                switch (irc_mode_get_chanmode_type (server, pos[0]))
                {
                    case 'A': /* Always argument */
                    case 'B': /* Always argument */
                    case 'C': /* Argument if set */
                        ptr_arg = (current_arg < argc) ?
                            argv[current_arg] : NULL;
                        break;
                    case 'D': /* No argument */
                        break;
                }
                if (ptr_arg)
                    current_arg++;
                if (pos[0] == chanmode)
                {
                    if (!chanmode_found)
                    {
                        chanmode_found = 1;
                        if (set_flag == '+')
                        {
                            str_mode[0] = pos[0];
                            str_mode[1] = '\0';
                            strcat (new_modes, str_mode);
                            if (argument)
                            {
                                if (new_args[0])
                                    strcat (new_args, " ");
                                strcat (new_args, argument);
                            }
                        }
                    }
                }
                else
                {
                    str_mode[0] = pos[0];
                    str_mode[1] = '\0';
                    strcat (new_modes, str_mode);
                    if (ptr_arg)
                    {
                        if (new_args[0])
                            strcat (new_args, " ");
                        strcat (new_args, ptr_arg);
                    }
                }
            }
            pos++;
        }
        if (!chanmode_found)
        {
            /*
             * Chanmode was not in channel modes: if set_flag is '+', add
             * it to channel modes.
             */
            if (set_flag == '+')
            {
                if (argument)
                {
                    /* Add mode with argument at the end of modes. */
                    str_mode[0] = chanmode;
                    str_mode[1] = '\0';
                    strcat (new_modes, str_mode);
                    if (new_args[0])
                        strcat (new_args, " ");
                    strcat (new_args, argument);
                }
                else
                {
                    /* Add mode without argument at the beginning of modes. */
                    pos = new_modes;
                    while (pos[0] == '+')
                    {
                        pos++;
                    }
                    memmove (pos + 1, pos, strlen (pos) + 1);
                    pos[0] = chanmode;
                }
            }
        }
        if (new_args[0])
        {
            if (weechat_asprintf (&str_temp, "%s %s", new_modes, new_args) >= 0)
            {
                free (channel->modes);
                channel->modes = str_temp;
            }
        }
        else
        {
            free (channel->modes);
            channel->modes = strdup (new_modes);
        }
    }

end:
    free (new_modes);
    free (new_args);
    free (str_modes);
    weechat_string_free_split (argv);
    if (channel->modes && (strcmp (channel->modes, "+") == 0))
    {
        free (channel->modes);
        channel->modes = NULL;
    }
}

/*
 * Check if a mode is smart filtered (according to option
 * irc.look.smart_filter_mode and server prefix modes).
 *
 * Return:
 *   1: the mode is smart filtered
 *   0: the mode is NOT smart filtered
 */

int
irc_mode_smart_filtered (struct t_irc_server *server, char mode)
{
    const char *ptr_modes;

    ptr_modes = weechat_config_string (irc_config_look_smart_filter_mode);

    /* If empty value, there's no smart filtering on mode messages. */
    if (!ptr_modes || !ptr_modes[0])
        return 0;

    /* If var is "*", ALL modes are smart filtered. */
    if (strcmp (ptr_modes, "*") == 0)
        return 1;

    /* If var is "+", modes from server prefixes are filtered. */
    if (strcmp (ptr_modes, "+") == 0)
        return strchr (irc_server_get_prefix_modes (server), mode) ? 1 : 0;

    /*
     * If var starts with "-", smart filter all modes except following modes
     * example: "-kl": smart filter all modes but not k/l.
     */
    if (ptr_modes[0] == '-')
        return (strchr (ptr_modes + 1, mode)) ? 0 : 1;

    /*
     * Explicit list of modes to smart filter
     * example: "ovh": smart filter modes o/v/h.
     */
    return (strchr (ptr_modes, mode)) ? 1 : 0;
}

/*
 * Set channel modes using CHANMODES (from message 005) and update channel
 * modes if needed.
 *
 * Return:
 *   1: the mode message can be "smart filtered"
 *   0: the mode message must NOT be "smart filtered"
 */

int
irc_mode_channel_set (struct t_irc_server *server,
                      struct t_irc_channel *channel,
                      const char *host,
                      const char *modes,
                      const char *modes_arguments)
{
    const char *pos, *ptr_arg;
    char set_flag, **argv, chanmode_type;
    int argc, current_arg, update_channel_modes, channel_modes_updated;
    int smart_filter, end_modes;
    struct t_irc_nick *ptr_nick;
    struct t_irc_modelist *ptr_modelist;
    struct t_irc_modelist_item *ptr_item;

    if (!server || !channel || !modes)
        return 0;

    channel_modes_updated = 0;
    argc = 0;
    argv = NULL;
    if (modes_arguments)
    {
        argv = weechat_string_split (modes_arguments, " ", NULL,
                                     WEECHAT_STRING_SPLIT_STRIP_LEFT
                                     | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                     | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                     0, &argc);
    }

    current_arg = 0;

    smart_filter = (weechat_config_boolean (irc_config_look_smart_filter)
                    && weechat_config_string (irc_config_look_smart_filter_mode)
                    && weechat_config_string (irc_config_look_smart_filter_mode)[0]) ? 1 : 0;

    end_modes = 0;
    set_flag = '+';
    pos = modes;
    while (pos[0])
    {
        switch (pos[0])
        {
            case ':':
                break;
            case ' ':
                end_modes = 1;
                break;
            case '+':
                set_flag = '+';
                break;
            case '-':
                set_flag = '-';
                break;
            default:
                update_channel_modes = 1;
                chanmode_type = irc_mode_get_chanmode_type (server, pos[0]);
                ptr_arg = NULL;
                switch (chanmode_type)
                {
                    case 'A': /* Always argument */
                        update_channel_modes = 0;
                        ptr_arg = (current_arg < argc) ?
                            argv[current_arg] : NULL;
                        break;
                    case 'B': /* Always argument */
                        ptr_arg = (current_arg < argc) ?
                            argv[current_arg] : NULL;
                        break;
                    case 'C': /* Argument if set */
                        ptr_arg = ((set_flag == '+') && (current_arg < argc)) ?
                            argv[current_arg] : NULL;
                        break;
                    case 'D': /* No argument */
                        break;
                }
                if (ptr_arg)
                {
                    if (ptr_arg[0] == ':')
                        ptr_arg++;
                    current_arg++;
                }

                if (smart_filter
                    && !irc_mode_smart_filtered (server, pos[0]))
                {
                    smart_filter = 0;
                }

                if (pos[0] == 'k')
                {
                    /* Channel key */
                    if (set_flag == '-')
                    {
                        if (channel->key)
                        {
                            free (channel->key);
                            channel->key = NULL;
                        }
                    }
                    else if ((set_flag == '+')
                             && ptr_arg && (strcmp (ptr_arg, "*") != 0))
                    {
                        /* Replace key for +k, but ignore "*" as new key. */
                        free (channel->key);
                        channel->key = strdup (ptr_arg);
                    }
                }
                else if (pos[0] == 'l')
                {
                    /* Channel limit */
                    if (set_flag == '-')
                        channel->limit = 0;
                    if ((set_flag == '+') && ptr_arg)
                    {
                        channel->limit = atoi (ptr_arg);
                    }
                }
                else if ((chanmode_type != 'A')
                         && (irc_server_get_prefix_mode_index (server,
                                                               pos[0]) >= 0))
                {
                    /* Mode for nick */
                    update_channel_modes = 0;
                    if (ptr_arg)
                    {
                        ptr_nick = irc_nick_search (server, channel,
                                                    ptr_arg);
                        if (ptr_nick)
                        {
                            if (!irc_nick_set_mode (server, channel, ptr_nick,
                                                    (set_flag == '+'), pos[0]))
                            {
                                /*
                                 * My nick or the channel has been removed by
                                 * a callback.
                                 */
                                smart_filter = 0;
                                if (irc_channel_valid (server, channel))
                                    break;
                                weechat_string_free_split (argv);
                                return smart_filter;
                            }
                            /*
                             * Disable smart filtering if mode is sent
                             * to me, or based on the nick speaking time.
                             */
                            if (smart_filter
                                && ((irc_server_strcasecmp (server,
                                                            ptr_nick->name,
                                                            server->nick) == 0)
                                    || irc_channel_nick_speaking_time_search (server,
                                                                              channel,
                                                                              ptr_nick->name,
                                                                              1)))
                            {
                                smart_filter = 0;
                            }
                        }
                    }
                }
                else if (chanmode_type == 'A')
                {
                    /* Modelist modes */
                    if (ptr_arg)
                    {
                        ptr_modelist = irc_modelist_search (channel, pos[0]);
                        if (ptr_modelist)
                        {
                            if (set_flag == '+')
                            {
                                irc_modelist_item_new (ptr_modelist, ptr_arg,
                                                       host, time (NULL));
                            }
                            else if (set_flag == '-')
                            {
                                ptr_item = irc_modelist_item_search_mask (
                                    ptr_modelist, ptr_arg);
                                if (ptr_item)
                                    irc_modelist_item_free (ptr_modelist, ptr_item);
                            }
                        }
                    }
                }

                if (update_channel_modes)
                {
                    irc_mode_channel_update (server, channel, set_flag,
                                             pos[0], ptr_arg);
                    channel_modes_updated = 1;
                }
                break;
        }
        if (end_modes)
            break;
        pos++;
    }

    weechat_string_free_split (argv);

    if (channel_modes_updated)
        irc_channel_set_buffer_modes (server, channel);

    return smart_filter;
}

/*
 * Add a user mode.
 */

void
irc_mode_user_add (struct t_irc_server *server, char mode)
{
    char str_mode[2], *nick_modes2;
    const char *registered_mode;

    str_mode[0] = mode;
    str_mode[1] = '\0';

    if (server->nick_modes)
    {
        if (!strchr (server->nick_modes, mode))
        {
            nick_modes2 = realloc (server->nick_modes,
                                   strlen (server->nick_modes) + 1 + 1);
            if (!nick_modes2)
            {
                if (server->nick_modes)
                {
                    free (server->nick_modes);
                    server->nick_modes = NULL;
                }
                return;
            }
            server->nick_modes = nick_modes2;
            strcat (server->nick_modes, str_mode);
            irc_server_set_buffer_input_prompt (server);
            weechat_bar_item_update ("irc_nick_modes");
        }
    }
    else
    {
        server->nick_modes = malloc (2);
        strcpy (server->nick_modes, str_mode);
        irc_server_set_buffer_input_prompt (server);
        weechat_bar_item_update ("irc_nick_modes");
    }

    registered_mode = IRC_SERVER_OPTION_STRING(
        server, IRC_SERVER_OPTION_REGISTERED_MODE);
    if (registered_mode
        && (registered_mode[0] == mode)
        && (server->authentication_method == IRC_SERVER_AUTH_METHOD_NONE))
    {
        server->authentication_method = IRC_SERVER_AUTH_METHOD_OTHER;
    }
}

/*
 * Remove a user mode.
 */

void
irc_mode_user_remove (struct t_irc_server *server, char mode)
{
    char *pos, *nick_modes2;
    const char *registered_mode;
    int new_size;

    if (server->nick_modes)
    {
        pos = strchr (server->nick_modes, mode);
        if (pos)
        {
            new_size = strlen (server->nick_modes);
            memmove (pos, pos + 1, strlen (pos + 1) + 1);
            nick_modes2 = realloc (server->nick_modes, new_size);
            if (nick_modes2)
                server->nick_modes = nick_modes2;
            irc_server_set_buffer_input_prompt (server);
            weechat_bar_item_update ("irc_nick_modes");
        }
    }

    registered_mode = IRC_SERVER_OPTION_STRING(
        server, IRC_SERVER_OPTION_REGISTERED_MODE);
    if (registered_mode && (registered_mode[0] == mode))
        server->authentication_method = IRC_SERVER_AUTH_METHOD_NONE;
}

/*
 * Set user modes.
 */

void
irc_mode_user_set (struct t_irc_server *server, const char *modes,
                   int reset_modes)
{
    char set_flag;
    int end;

    if (reset_modes)
    {
        if (server->nick_modes)
        {
            free (server->nick_modes);
            server->nick_modes = NULL;
        }
    }
    while (modes && (modes[0] == ' '))
    {
        modes++;
    }
    set_flag = '+';
    end = 0;
    while (modes && modes[0])
    {
        switch (modes[0])
        {
            case ' ':
                end = 1;
                break;
            case ':':
                break;
            case '+':
                set_flag = '+';
                break;
            case '-':
                set_flag = '-';
                break;
            default:
                if (set_flag == '+')
                    irc_mode_user_add (server, modes[0]);
                else
                    irc_mode_user_remove (server, modes[0]);
                break;
        }
        if (end)
            break;
        modes++;
    }
    irc_server_set_buffer_input_prompt (server);
    weechat_bar_item_update ("irc_nick_modes");
}

/*
 * Update authentication_method when IRC_SERVER_OPTION_REGISTERED_MODE changes.
 */

void
irc_mode_registered_mode_change (struct t_irc_server *server)
{
    const char *ptr_mode, *registered_mode;

    registered_mode = IRC_SERVER_OPTION_STRING(
        server, IRC_SERVER_OPTION_REGISTERED_MODE);

    ptr_mode = (server->nick_modes && registered_mode[0]) ?
        strchr (server->nick_modes, registered_mode[0]) : NULL;

    if (ptr_mode)
    {
        if (server->authentication_method == IRC_SERVER_AUTH_METHOD_NONE)
            server->authentication_method = IRC_SERVER_AUTH_METHOD_OTHER;
    }
    else
    {
        if (server->authentication_method == IRC_SERVER_AUTH_METHOD_OTHER)
            server->authentication_method = IRC_SERVER_AUTH_METHOD_NONE;
    }
}
