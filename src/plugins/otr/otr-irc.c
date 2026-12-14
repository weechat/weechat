/*
 * SPDX-FileCopyrightText: 2026 Nils Görs <weechatter@arcor.de>
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* IRC functions for OTR plugin */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../weechat-plugin.h"
#include "otr.h"
#include "otr-buffer.h"
#include "otr-context.h"
#include "otr-irc.h"
#include "otr-policy.h"
#include "otr-util.h"


/*
 * Nicks of peers with their real case, for display: the key is
 * "server,nick" (nick in lower case, see function otr_irc_nick_tolower), the
 * value is the nick as received (for example "FlashCode").
 */
struct t_hashtable *otr_irc_nicks = NULL;


/*
 * Search the IRC buffer for a server and a nick.
 *
 * Return pointer to buffer, NULL if not found.
 */

struct t_gui_buffer *
otr_irc_buffer (const char *server, const char *nick)
{
    char *info_args, *info;
    void *ptr_buffer;

    weechat_asprintf (&info_args, "%s,%s", server, nick);
    if (!info_args)
        return NULL;

    info = weechat_info_get ("irc_buffer", info_args);
    free (info_args);

    ptr_buffer = NULL;
    if (info && info[0] && (sscanf (info, "%p", &ptr_buffer) != 1))
        ptr_buffer = NULL;

    free (info);

    return (struct t_gui_buffer *)ptr_buffer;
}

/*
 * Check if a name (nick) can be used in an OTR user or account name: it must
 * not contain a control char (< 0x20), like a tab or a newline (separators in
 * the file with fingerprints written by libotr) and must not be too long
 * (libotr reads each line of this file in a buffer of 1000 bytes).
 *
 * Return 1 if the name is valid, 0 otherwise.
 */

int
otr_irc_name_is_valid (const char *name)
{
    const unsigned char *ptr_char;

    if (!name || !name[0])
        return 0;

    for (ptr_char = (const unsigned char *)name; *ptr_char; ptr_char++)
    {
        if (*ptr_char < 0x20)
            return 0;
    }

    return (strlen (name) <= OTR_IRC_NAME_MAX_LENGTH) ? 1 : 0;
}

/*
 * Check if a string is a valid nick on a server (according to the IRC
 * plugin: a channel or a list of targets like "nick1,nick2" is not a nick).
 *
 * Return 1 if the string is a valid nick, 0 otherwise.
 */

int
otr_irc_is_nick (const char *server, const char *nick)
{
    char *info_args, *info;
    int is_nick;

    if (!nick || !nick[0])
        return 0;

    weechat_asprintf (&info_args, "%s,%s", (server) ? server : "", nick);
    if (!info_args)
        return 0;

    info = weechat_info_get ("irc_is_nick", info_args);
    is_nick = (info && (strcmp (info, "1") == 0)) ? 1 : 0;

    free (info);
    free (info_args);

    return is_nick;
}

/*
 * Check if a message target is an IRC channel, including a channel with a
 * status message prefix (for example "@#channel").
 *
 * Return 1 if the target is a channel, 0 otherwise.
 */

int
otr_irc_target_is_channel (const char *server, const char *target)
{
    char *info_args, *info, *statusmsg;
    int is_channel;

    if (!target || !target[0])
        return 0;

    is_channel = 0;

    weechat_asprintf (&info_args, "%s,%s", server, target);
    if (info_args)
    {
        info = weechat_info_get ("irc_is_channel", info_args);
        is_channel = (info && (strcmp (info, "1") == 0)) ? 1 : 0;
        free (info);
        free (info_args);
    }

    if (!is_channel && target[1])
    {
        /* Status message prefix, for example "@#channel" */
        statusmsg = NULL;
        weechat_asprintf (&info_args, "%s,STATUSMSG", server);
        if (info_args)
        {
            statusmsg = weechat_info_get ("irc_server_isupport_value",
                                          info_args);
            free (info_args);
        }
        if (statusmsg && statusmsg[0] && strchr (statusmsg, target[0]))
        {
            weechat_asprintf (&info_args, "%s,%s", server, target + 1);
            if (info_args)
            {
                info = weechat_info_get ("irc_is_channel", info_args);
                is_channel = (info && (strcmp (info, "1") == 0)) ? 1 : 0;
                free (info);
                free (info_args);
            }
        }
        free (statusmsg);
    }

    return is_channel;
}

/*
 * Convert a nick to lower case, according to the casemapping of the server,
 * like the IRC plugin does to compare nicks (with the default casemapping
 * "rfc1459", chars "[\]^" are also converted to "{|}~").
 *
 * Note: result must be freed after use.
 */

char *
otr_irc_nick_tolower (const char *server, const char *nick)
{
    char *info_args, *result;

    if (!nick)
        return NULL;

    weechat_asprintf (&info_args, "%s,%s", (server) ? server : "", nick);
    if (!info_args)
        return NULL;

    result = weechat_info_get ("irc_nick_tolower", info_args);

    free (info_args);

    return result;
}

/*
 * Build the key of a nick in the hashtable of nicks with their real case:
 * "server,nick" (nick in lower case).
 *
 * Note: result must be freed after use.
 */

char *
otr_irc_nick_key (const char *server, const char *nick)
{
    char *nick_lower, *key;

    nick_lower = otr_irc_nick_tolower (server, nick);
    if (!nick_lower)
        return NULL;

    weechat_asprintf (&key, "%s,%s", server, nick_lower);

    free (nick_lower);

    return key;
}

/*
 * Remember the real case of the nick of a peer (for example "FlashCode"), to
 * display it in OTR messages (instead of the nick in lower case used by OTR).
 *
 * If replace is 0, the nick is remembered only if it is not known yet.
 */

void
otr_irc_nick_remember (const char *server, const char *nick, int replace)
{
    char *key;

    if (!server || !server[0] || !nick || !nick[0])
        return;

    if (!otr_irc_nicks)
    {
        otr_irc_nicks = weechat_hashtable_new (32,
                                               WEECHAT_HASHTABLE_STRING,
                                               WEECHAT_HASHTABLE_STRING,
                                               NULL, NULL);
        if (!otr_irc_nicks)
            return;
    }

    key = otr_irc_nick_key (server, nick);
    if (!key)
        return;

    if (replace || !weechat_hashtable_has_key (otr_irc_nicks, key))
        weechat_hashtable_set (otr_irc_nicks, key, nick);

    free (key);
}

/*
 * Handle the nick change of a peer whose real case is known: the new nick is
 * remembered instead of the old one (nothing is done for other nicks, so that
 * nick changes of all users in channels are not remembered).
 */

void
otr_irc_nick_rename (const char *server, const char *old_nick,
                     const char *new_nick)
{
    char *old_key;

    if (!otr_irc_nicks || !server || !old_nick || !new_nick || !new_nick[0])
        return;

    old_key = otr_irc_nick_key (server, old_nick);
    if (!old_key)
        return;

    if (weechat_hashtable_has_key (otr_irc_nicks, old_key))
    {
        weechat_hashtable_remove (otr_irc_nicks, old_key);
        otr_irc_nick_remember (server, new_nick, 1);
    }

    free (old_key);
}

/*
 * Get the nick of a peer with its real case, for display: the nick as
 * received from the peer, or as displayed in the private buffer with the peer.
 *
 * Return the nick with its real case, or the nick given if it is not known.
 *
 * Note: the result must be used immediately (it can be freed when another
 * nick is remembered or when the private buffer is renamed).
 */

const char *
otr_irc_nick_display (const char *server, const char *nick)
{
    struct t_gui_buffer *ptr_buffer;
    const char *ptr_nick;
    char *key;

    if (!server || !server[0] || !nick || !nick[0])
        return nick;

    if (otr_irc_nicks)
    {
        key = otr_irc_nick_key (server, nick);
        ptr_nick = (key) ? weechat_hashtable_get (otr_irc_nicks, key) : NULL;
        free (key);
        if (ptr_nick)
            return ptr_nick;
    }

    ptr_buffer = otr_irc_buffer (server, nick);
    if (otr_buffer_is_private (ptr_buffer))
    {
        ptr_nick = weechat_buffer_get_string (ptr_buffer, "localvar_channel");
        if (ptr_nick && ptr_nick[0])
            return ptr_nick;
    }

    return nick;
}

/*
 * Free the nicks of peers with their real case.
 */

void
otr_irc_nicks_free (void)
{
    if (otr_irc_nicks)
    {
        weechat_hashtable_free (otr_irc_nicks);
        otr_irc_nicks = NULL;
    }
}

/*
 * Get the max length of text in a message PRIVMSG sent to a nick on a server,
 * so that the IRC plugin does not split the message (an OTR message split in
 * two IRC messages can not be read by the peer).
 *
 * Return the max length, -1 if unknown (split of messages disabled on the
 * server or IRC plugin not loaded).
 */

int
otr_irc_privmsg_max_length (const char *server, const char *nick)
{
    char *info_args, *info, *error;
    long max_length;

    if (!nick)
        return -1;

    weechat_asprintf (&info_args, "%s,%s", (server) ? server : "", nick);
    if (!info_args)
        return -1;

    info = weechat_info_get ("irc_privmsg_max_length", info_args);

    max_length = -1;
    if (info && info[0])
    {
        error = NULL;
        max_length = strtol (info, &error, 10);
        if (!error || error[0] || (max_length < 0) || (max_length > INT_MAX))
            max_length = -1;
    }

    free (info_args);
    free (info);

    return (int)max_length;
}

/*
 * Check if two nicks are equal on a server, according to the casemapping of
 * the server (see function otr_irc_nick_tolower).
 *
 * Return 1 if the nicks are equal, 0 otherwise.
 */

int
otr_irc_nick_equal (const char *server, const char *nick1, const char *nick2)
{
    char *nick1_lower, *nick2_lower;
    int equal;

    if (!nick1 || !nick2)
        return 0;

    nick1_lower = otr_irc_nick_tolower (server, nick1);
    nick2_lower = otr_irc_nick_tolower (server, nick2);

    equal = (nick1_lower && nick2_lower
             && (strcmp (nick1_lower, nick2_lower) == 0)) ? 1 : 0;

    free (nick1_lower);
    free (nick2_lower);

    return equal;
}

/*
 * Search an IRC server by its internal name.
 *
 * Return pointer to the server (hdata "irc_server"), NULL if not found.
 */

void *
otr_irc_server_search (const char *server)
{
    struct t_hdata *ptr_hdata;
    void *ptr_server;
    const char *ptr_name;

    if (!server || !server[0])
        return NULL;

    ptr_hdata = weechat_hdata_get ("irc_server");
    if (!ptr_hdata)
        return NULL;

    for (ptr_server = weechat_hdata_get_list (ptr_hdata, "irc_servers");
         ptr_server;
         ptr_server = weechat_hdata_move (ptr_hdata, ptr_server, 1))
    {
        ptr_name = weechat_hdata_string (ptr_hdata, ptr_server, "name");
        if (ptr_name && (strcmp (ptr_name, server) == 0))
            return ptr_server;
    }

    return NULL;
}

/*
 * Check if an IRC server is connected (and registered: message 001 received).
 *
 * Return 1 if the server is connected, 0 otherwise.
 */

int
otr_irc_server_connected (const char *server)
{
    void *ptr_server;

    ptr_server = otr_irc_server_search (server);
    if (!ptr_server)
        return 0;

    return weechat_hdata_integer (weechat_hdata_get ("irc_server"), ptr_server,
                                  "is_connected");
}

/*
 * Check if the own nick on a server is set but can not be used with OTR (see
 * function otr_irc_name_is_valid).
 *
 * Return 1 if the own nick is set and invalid, 0 otherwise.
 */

int
otr_irc_own_nick_is_invalid (const char *server)
{
    char *info_nick;
    int invalid;

    info_nick = weechat_info_get ("irc_nick", server);
    invalid = (info_nick && info_nick[0]
               && !otr_irc_name_is_valid (info_nick)) ? 1 : 0;

    free (info_nick);

    return invalid;
}

/*
 * Build the OTR account name for a server: "ownnick@server" (nick in lower
 * case, see function otr_irc_nick_tolower).
 *
 * Return NULL if not connected to the server or if the own nick can not be
 * used with OTR (see function otr_irc_name_is_valid).
 *
 * Note: result must be freed after use.
 */

char *
otr_irc_make_account (const char *server)
{
    char *info_nick, *nick, *account;

    account = NULL;

    info_nick = weechat_info_get ("irc_nick", server);
    if (!otr_irc_name_is_valid (info_nick))
        goto end;

    nick = otr_irc_nick_tolower (server, info_nick);
    if (!nick)
        goto end;

    weechat_asprintf (&account, "%s@%s", nick, server);

    free (nick);

end:
    free (info_nick);
    return account;
}

/*
 * Get the OTR account name to use with a peer (nick in lower case) on a
 * server: if an OTR session is active with this peer, the account of this
 * session is returned (so that the session continues after a change of our
 * own nick), otherwise the account built with the current nick
 * ("ownnick@server").
 *
 * Return NULL if the peer can not be used with OTR (see function
 * otr_irc_name_is_valid) or if there is no active session and if not
 * connected to the server.
 *
 * Note: result must be freed after use.
 */

char *
otr_irc_peer_account (const char *server, const char *peer)
{
    ConnContext *ptr_context;

    if (!otr_irc_name_is_valid (peer))
        return NULL;

    if (otr_us)
    {
        for (ptr_context = otr_us->context_root; ptr_context;
             ptr_context = ptr_context->next)
        {
            if ((ptr_context->msgstate != OTRL_MSGSTATE_PLAINTEXT)
                && ptr_context->username && ptr_context->accountname
                && ptr_context->protocol
                && (strcmp (ptr_context->protocol, OTR_PROTOCOL) == 0)
                && (strcmp (ptr_context->username, peer) == 0)
                && (strcmp (otr_irc_account_server (ptr_context->accountname),
                            server) == 0))
            {
                return strdup (ptr_context->accountname);
            }
        }
    }

    return otr_irc_make_account (server);
}

/*
 * Get the server part of an OTR account name ("nick@server").
 *
 * Return pointer to the server in the account name, an empty string if there is
 * no server.
 */

const char *
otr_irc_account_server (const char *account)
{
    const char *ptr_at;

    ptr_at = strrchr (account, '@');

    return (ptr_at) ? ptr_at + 1 : "";
}

/*
 * Copy own nick part of an OTR account name ("nick@server") into nick, a buffer
 * of size bytes (the nick is truncated if needed).
 */

void
otr_irc_account_nick (const char *account, char *nick, size_t size)
{
    const char *ptr_at;
    size_t length;

    ptr_at = strrchr (account, '@');
    length = (ptr_at) ? (size_t)(ptr_at - account) : strlen (account);
    if (length >= size)
        length = size - 1;

    memcpy (nick, account, length);
    nick[length] = '\0';
}

/*
 * Send a PRIVMSG to a nick on a server with command /quote; the outgoing
 * modifier lets it through untouched.
 */

void
otr_irc_send_raw (const char *server, const char *nick, const char *text)
{
    char *server2, *nick2, *text2, *command;

    command = NULL;

    server2 = otr_util_irc_sanitize (server);
    nick2 = otr_util_irc_sanitize (nick);
    text2 = otr_util_irc_sanitize (text);
    if (!server2 || !nick2 || !text2)
        goto end;

    weechat_asprintf (&command, "/quote -server %s PRIVMSG %s :%s",
                      server2, nick2, text2);
    if (!command)
        goto end;

    otr_buffer_debug ("inject to %s on %s (len %d)",
                      nick, server, (int)strlen (text));
    otr_injecting++;
    weechat_command (NULL, command);
    otr_injecting--;

end:
    free (command);
    free (server2);
    free (nick2);
    free (text2);
}

/*
 * Callback for signal "xxx,irc_in2_nick": when our own nick changes, send an
 * OTR query to each peer with an encrypted OTR session on this server, so that
 * the peer restarts the session with our new nick (our side of the session is
 * kept, see function otr_irc_peer_account).
 *
 * The account of the session is the one of our nick when the session started,
 * which can be different from our previous nick (if our nick changed several
 * times during the session).
 *
 * Messages held until the OTR session is encrypted (session not started yet)
 * are moved to the account of our new nick, and an OTR query is sent with our
 * new nick.
 */

int
otr_irc_nick_cb (const void *pointer, void *data, const char *signal,
                 const char *type_data, void *signal_data)
{
    struct t_hashtable *hashtable_in, *hashtable_out;
    struct t_otr_peer_data *ptr_peer_data, *ptr_new_peer_data;
    ConnContext *ptr_context, *ptr_best_context;
    const char *ptr_old_nick, *ptr_new_nick, *ptr_query, *ptr_peer;
    char *server, *info_nick, *account, *new_account, **held_peers;
    char **peers, *pos_space;
    const char *ptr_comma;
    int i, num_peers;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) type_data;

    if (!otr_us || !signal_data)
        return WEECHAT_RC_OK;

    ptr_comma = strchr (signal, ',');
    if (!ptr_comma)
        return WEECHAT_RC_OK;
    server = weechat_strndup (signal, ptr_comma - signal);
    if (!server)
        return WEECHAT_RC_OK;

    hashtable_out = NULL;
    info_nick = NULL;
    new_account = NULL;
    held_peers = NULL;
    peers = NULL;

    hashtable_in = weechat_hashtable_new (8,
                                          WEECHAT_HASHTABLE_STRING,
                                          WEECHAT_HASHTABLE_STRING,
                                          NULL, NULL);
    if (!hashtable_in)
        goto end;
    weechat_hashtable_set (hashtable_in, "server", server);
    weechat_hashtable_set (hashtable_in, "message", (const char *)signal_data);
    hashtable_out = weechat_info_get_hashtable ("irc_message_parse",
                                                hashtable_in);
    weechat_hashtable_free (hashtable_in);
    if (!hashtable_out)
        goto end;

    ptr_old_nick = weechat_hashtable_get (hashtable_out, "nick");
    ptr_new_nick = weechat_hashtable_get (hashtable_out, "param1");
    if (!ptr_old_nick || !ptr_old_nick[0] || !ptr_new_nick || !ptr_new_nick[0])
        goto end;

    /* Nick change of another user: only the real case of nick is updated. */
    info_nick = weechat_info_get ("irc_nick", server);
    if (!otr_irc_nick_equal (server, info_nick, ptr_new_nick))
    {
        otr_irc_nick_rename (server, ptr_old_nick, ptr_new_nick);
        goto end;
    }

    new_account = otr_irc_make_account (server);
    held_peers = weechat_string_dyn_alloc (64);
    if (!new_account || !held_peers)
        goto end;

    for (ptr_context = otr_us->context_root; ptr_context;
         ptr_context = ptr_context->next)
    {
        if ((ptr_context->their_instance != OTRL_INSTAG_MASTER)
            || !ptr_context->accountname || !ptr_context->username
            || (strcmp (otr_irc_account_server (ptr_context->accountname),
                        server) != 0))
        {
            continue;
        }
        /*
         * Messages held with our previous nick, OTR session not started:
         * they are moved to the new account after the loop (the list of
         * contexts must not change during the loop).
         */
        ptr_peer_data = (struct t_otr_peer_data *)ptr_context->app_data;
        if (ptr_peer_data && ptr_peer_data->held_messages
            && (strcmp (ptr_context->accountname, new_account) != 0))
        {
            ptr_best_context = otr_context_find (ptr_context->accountname,
                                                 ptr_context->username);
            if (!ptr_best_context
                || (ptr_best_context->msgstate == OTRL_MSGSTATE_PLAINTEXT))
            {
                if ((*held_peers)[0])
                    weechat_string_dyn_concat (held_peers, "\n", -1);
                weechat_string_dyn_concat (held_peers,
                                           ptr_context->accountname, -1);
                weechat_string_dyn_concat (held_peers, " ", -1);
                weechat_string_dyn_concat (held_peers,
                                           ptr_context->username, -1);
                continue;
            }
        }
        /* Only the account used with the peer (one query per peer). */
        account = otr_irc_peer_account (server, ptr_context->username);
        if (!account || (strcmp (account, ptr_context->accountname) != 0)
            || !otr_context_encrypted (
                otr_context_find (account, ptr_context->username)))
        {
            free (account);
            continue;
        }
        ptr_query = otr_policy_query (account, ptr_context->username);
        free (account);
        if (!ptr_query)
            continue;
        otr_buffer_peer_hint (
            server, ptr_context->username,
            _("Sending OTR query... Please wait for the OTR session to start "
              "before sending a message."));
        otr_irc_send_raw (server, ptr_context->username, ptr_query);
    }

    /*
     * Move messages held with our previous nick to the new account, and start
     * the OTR session with our new nick (the previous one can not receive the
     * answer of the peer anymore).
     */
    peers = weechat_string_split (*held_peers, "\n", NULL, 0, 0, &num_peers);
    for (i = 0; peers && (i < num_peers); i++)
    {
        pos_space = strchr (peers[i], ' ');
        if (!pos_space)
            continue;
        pos_space[0] = '\0';
        ptr_peer = pos_space + 1;
        ptr_context = otrl_context_find (otr_us, ptr_peer, peers[i],
                                         OTR_PROTOCOL, OTRL_INSTAG_MASTER, 0,
                                         NULL, NULL, NULL);
        ptr_peer_data = (ptr_context) ?
            (struct t_otr_peer_data *)ptr_context->app_data : NULL;
        ptr_new_peer_data = otr_context_peer_data_for (new_account, ptr_peer);
        if (!ptr_peer_data || !ptr_new_peer_data)
            continue;
        otr_context_move_held_messages (ptr_peer_data, ptr_new_peer_data);
        ptr_best_context = otr_context_find (new_account, ptr_peer);
        if (otr_context_encrypted (ptr_best_context))
        {
            otr_context_send_held_messages (ptr_best_context);
            continue;
        }
        ptr_query = otr_policy_query (new_account, ptr_peer);
        if (!ptr_query)
            continue;
        otr_buffer_peer_hint (
            server, ptr_peer,
            _("Sending OTR query... Please wait for the OTR session to start "
              "before sending a message."));
        otr_irc_send_raw (server, ptr_peer, ptr_query);
    }

    /* The bar item depends on our nick (private key of the account). */
    weechat_bar_item_update (OTR_BAR_ITEM);

end:
    free (server);
    free (info_nick);
    free (new_account);
    weechat_string_dyn_free (held_peers, 1);
    weechat_string_free_split (peers);
    weechat_hashtable_free (hashtable_out);
    return WEECHAT_RC_OK;
}
