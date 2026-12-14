/*
 * SPDX-FileCopyrightText: 2026 Nils Görs <weechatter@arcor.de>
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* OTR commands */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../weechat-plugin.h"
#include "otr.h"
#include "otr-buffer.h"
#include "otr-callback.h"
#include "otr-command.h"
#include "otr-config.h"
#include "otr-context.h"
#include "otr-irc.h"
#include "otr-key.h"
#include "otr-log.h"
#include "otr-policy.h"
#include "otr-upgrade.h"
#include "otr-util.h"


/*
 * Split a string into arguments, like a shell (quotes and backslash escapes are
 * supported); at most max_args arguments are stored in args.
 *
 * Return number of arguments, -1 if error (unterminated quote, too many
 * arguments or allocation error).
 *
 * Note: arguments stored in args must be freed after use.
 */

int
otr_command_split_args (const char *string, char **args, int max_args)
{
    const char *ptr_string;
    char *arg, *ptr_arg, quote;
    int num_args, i;

    ptr_string = string;
    num_args = 0;

    while (ptr_string[0])
    {
        while (isspace ((unsigned char)ptr_string[0]))
            ptr_string++;
        if (!ptr_string[0])
            break;
        if (num_args >= max_args)
            goto error;
        arg = malloc (strlen (ptr_string) + 1);
        if (!arg)
            goto error;
        ptr_arg = arg;
        quote = 0;
        while (ptr_string[0]
               && (quote || !isspace ((unsigned char)ptr_string[0])))
        {
            if (quote == '\'')
            {
                if (ptr_string[0] == '\'')
                    quote = 0;
                else
                    *ptr_arg++ = ptr_string[0];
                ptr_string++;
            }
            else if (quote == '"')
            {
                if (ptr_string[0] == '"')
                {
                    quote = 0;
                    ptr_string++;
                }
                else if ((ptr_string[0] == '\\')
                         && ((ptr_string[1] == '"')
                             || (ptr_string[1] == '\\')))
                {
                    *ptr_arg++ = ptr_string[1];
                    ptr_string += 2;
                }
                else
                {
                    *ptr_arg++ = *ptr_string++;
                }
            }
            else if ((ptr_string[0] == '\'') || (ptr_string[0] == '"'))
            {
                quote = ptr_string[0];
                ptr_string++;
            }
            else if ((ptr_string[0] == '\\') && ptr_string[1])
            {
                *ptr_arg++ = ptr_string[1];
                ptr_string += 2;
            }
            else
            {
                *ptr_arg++ = *ptr_string++;
            }
        }
        if (quote)
        {
            otr_util_wipe (arg, ptr_arg - arg);
            free (arg);
            goto error;
        }
        ptr_arg[0] = '\0';
        args[num_args++] = arg;
    }

    return num_args;

error:
    for (i = 0; i < num_args; i++)
    {
        otr_util_free_secret (args[i]);
    }
    return -1;
}

/*
 * Get the peer from command arguments "<nick> <server>" (if num_args is 2) or,
 * without arguments, from the current private buffer.
 *
 * Return 1 if OK, 0 if error (for example the nick given is a channel, or the
 * nick or server is too long).
 */

int
otr_command_peer_args (struct t_gui_buffer *buffer, char **args, int num_args,
                       struct t_otr_peer_ref *peer_ref)
{
    const char *ptr_nick, *ptr_server;

    if (num_args == 2)
    {
        /* Only a nick is allowed (not a channel or a list of targets). */
        if (!otr_irc_is_nick (args[1], args[0]))
            return 0;
        ptr_nick = args[0];
        ptr_server = args[1];
    }
    else if ((num_args == 0) && otr_buffer_is_private (buffer))
    {
        ptr_nick = weechat_buffer_get_string (buffer, "localvar_channel");
        ptr_server = weechat_buffer_get_string (buffer, "localvar_server");
        if (!ptr_nick || !ptr_server)
            return 0;
    }
    else
    {
        return 0;
    }

    /* Refuse a nick or server too long (instead of truncating it). */
    if ((strlen (ptr_nick) >= sizeof (peer_ref->nick))
        || (strlen (ptr_server) >= sizeof (peer_ref->server)))
    {
        return 0;
    }

    snprintf (peer_ref->nick, sizeof (peer_ref->nick), "%s", ptr_nick);
    snprintf (peer_ref->server, sizeof (peer_ref->server), "%s", ptr_server);

    return 1;
}

/*
 * Get the account and the peer nick (in lower case) for a peer; an error is
 * displayed if the nick of the peer or the own nick can not be used with OTR
 * or if not connected to the server.
 *
 * Return 1 if OK (*account and *peer must be freed after use), 0 if error.
 */

int
otr_command_resolve (const struct t_otr_peer_ref *peer_ref, char **account,
                     char **peer)
{
    if (!otr_irc_name_is_valid (peer_ref->nick))
    {
        otr_buffer_error_core (_("OTR can not be used with this nick"));
        *account = NULL;
        *peer = NULL;
        return 0;
    }

    *peer = otr_irc_nick_tolower (peer_ref->server, peer_ref->nick);
    *account = (*peer) ? otr_irc_peer_account (peer_ref->server, *peer) : NULL;
    if (!*account || !*peer)
    {
        if (otr_irc_own_nick_is_invalid (peer_ref->server))
        {
            otr_buffer_error_core (_("OTR can not be used with your nick"));
        }
        else
        {
            otr_buffer_error_core (_("not connected to server \"%s\""),
                                   peer_ref->server);
        }
        free (*account);
        free (*peer);
        *account = NULL;
        *peer = NULL;
        return 0;
    }

    return 1;
}

/*
 * Add a row with 4 columns to a table (for display); the row is not added if
 * there is not enough memory.
 */

void
otr_command_table_add (struct t_otr_table *table, const char *column1,
                       const char *column2, const char *column3,
                       const char *column4)
{
    const char *columns[4];
    char *(*new_rows)[4];
    size_t length;
    int i;

    columns[0] = column1;
    columns[1] = column2;
    columns[2] = column3;
    columns[3] = column4;

    if (table->num_rows == table->size_alloc)
    {
        new_rows = realloc (
            table->rows,
            (size_t)((table->size_alloc) ? table->size_alloc * 2 : 8)
            * sizeof (table->rows[0]));
        if (!new_rows)
            return;
        table->rows = new_rows;
        table->size_alloc = (table->size_alloc) ? table->size_alloc * 2 : 8;
    }

    for (i = 0; i < 4; i++)
    {
        table->rows[table->num_rows][i] = otr_util_dupstr (columns[i]);
        if (!table->rows[table->num_rows][i])
        {
            while (--i >= 0)
            {
                free (table->rows[table->num_rows][i]);
            }
            return;
        }
    }
    for (i = 0; i < 4; i++)
    {
        length = strlen (table->rows[table->num_rows][i]);
        if (length > table->column_width[i])
            table->column_width[i] = length;
    }
    table->num_rows++;
}

/*
 * Display the first num_columns columns of a table with aligned columns, then
 * free the table.
 */

void
otr_command_table_print_free (struct t_otr_table *table, int num_columns)
{
    char **line;
    size_t length;
    int row, column;

    for (row = 0; row < table->num_rows; row++)
    {
        line = weechat_string_dyn_alloc (256);
        if (line)
        {
            for (column = 0; column < num_columns; column++)
            {
                if (column > 0)
                    weechat_string_dyn_concat (line, " |", -1);
                weechat_string_dyn_concat (line, table->rows[row][column], -1);
                for (length = strlen (table->rows[row][column]);
                     length < table->column_width[column]; length++)
                {
                    weechat_string_dyn_concat (line, " ", -1);
                }
            }
            otr_buffer_print_str (NULL, OTR_CONFIG_LEVEL_INFO, *line);
            weechat_string_dyn_free (line, 1);
        }
        for (column = 0; column < 4; column++)
        {
            free (table->rows[row][column]);
        }
    }
    free (table->rows);
}

/*
 * Display own fingerprints of all accounts.
 */

void
otr_command_show_account_fingerprints (void)
{
    struct t_otr_table table;
    OtrlPrivKey *ptr_privkey;
    char fingerprint[OTRL_PRIVKEY_FPRINT_HUMAN_LEN];

    memset (&table, 0, sizeof (table));

    for (ptr_privkey = otr_us->privkey_root; ptr_privkey;
         ptr_privkey = ptr_privkey->next)
    {
        if (!otrl_privkey_fingerprint (otr_us, fingerprint,
                                       ptr_privkey->accountname,
                                       ptr_privkey->protocol))
        {
            continue;
        }
        otr_command_table_add (&table, ptr_privkey->accountname, fingerprint,
                               "", "");
    }

    otr_command_table_print_free (&table, 2);
}

/*
 * Display fingerprints of known peers; if search is not NULL, only peers whose
 * nick contains search (case insensitive) are displayed.
 */

void
otr_command_show_peer_fingerprints (const char *search)
{
    struct t_otr_table table;
    ConnContext *ptr_context;
    Fingerprint *ptr_fingerprint;
    char fingerprint[OTRL_PRIVKEY_FPRINT_HUMAN_LEN], peer[256];
    const char *ptr_trust;

    memset (&table, 0, sizeof (table));

    for (ptr_context = otr_us->context_root; ptr_context;
         ptr_context = ptr_context->next)
    {
        if (ptr_context->their_instance != OTRL_INSTAG_MASTER)
            continue;
        snprintf (peer, sizeof (peer), "%s",
                  otr_irc_nick_display (
                      otr_irc_account_server (ptr_context->accountname),
                      ptr_context->username));
        if (search && !weechat_strcasestr (peer, search))
            continue;
        for (ptr_fingerprint = ptr_context->fingerprint_root.next;
             ptr_fingerprint; ptr_fingerprint = ptr_fingerprint->next)
        {
            otrl_privkey_hash_to_human (fingerprint,
                                        ptr_fingerprint->fingerprint);
            if (!ptr_fingerprint->trust || !ptr_fingerprint->trust[0])
                ptr_trust = _("unverified");
            else if (strcmp (ptr_fingerprint->trust, "smp") == 0)
                ptr_trust = _("SMP verified");
            else if (strcmp (ptr_fingerprint->trust, "verified") == 0)
                ptr_trust = _("verified");
            else
                ptr_trust = ptr_fingerprint->trust;
            otr_command_table_add (&table, peer, ptr_context->accountname,
                                   fingerprint, ptr_trust);
        }
    }

    otr_command_table_print_free (&table, 4);
}

/*
 * Start an OTR session with a peer (send an OTR query).
 *
 * If there is no private key for the account, the key is generated in
 * background and the OTR query is sent when the key is generated.
 *
 * Return WEECHAT_RC_OK if OK, OTR_COMMAND_RC_ERROR_DISPLAYED if error (already
 * displayed).
 */

int
otr_command_start (const struct t_otr_peer_ref *peer_ref)
{
    char *account, *peer, *message;
    const char *ptr_query;
    int rc;

    if (!otr_command_resolve (peer_ref, &account, &peer))
        return OTR_COMMAND_RC_ERROR_DISPLAYED;

    rc = OTR_COMMAND_RC_ERROR_DISPLAYED;

    ptr_query = otr_policy_query (account, peer);
    if (!ptr_query)
    {
        otr_buffer_peer_print (peer_ref->server, peer, OTR_CONFIG_LEVEL_ERROR,
                               _("OTR is disabled by policy (allow_v2 and "
                                 "allow_v3 are both off)."));
        goto end;
    }

    /*
     * No private key: generate it in background, the OTR query is sent when
     * the key is generated (the peer can not start the session without our
     * key).
     */
    if (otrl_privkey_find (otr_us, account, OTR_PROTOCOL))
    {
        otr_buffer_peer_hint (
            peer_ref->server, peer,
            _("Sending OTR query... Please wait for the OTR session to start "
              "before sending a message."));
        otr_irc_send_raw (peer_ref->server, peer, ptr_query);
    }
    else if (otr_key_generate (account, OTR_PROTOCOL, peer))
    {
        otr_buffer_peer_hint (
            peer_ref->server, peer,
            _("The OTR query will be sent when the OTR key is generated."));
    }
    else
    {
        otr_buffer_peer_print (peer_ref->server, peer, OTR_CONFIG_LEVEL_ERROR,
                               _("OTR query not sent: unable to generate the "
                                 "OTR key."));
        goto end;
    }

    rc = WEECHAT_RC_OK;

    if (!otr_policy_for (account, peer, "send_tag"))
    {
        weechat_asprintf (
            &message,
            _("To try OTR on all conversations with %s@%s: /otr policy "
              "send_tag on"),
            otr_irc_nick_display (peer_ref->server, peer), peer_ref->server);
        if (message)
        {
            otr_buffer_peer_hint (peer_ref->server, peer, message);
            free (message);
        }
    }

end:
    free (account);
    free (peer);
    return rc;
}

/*
 * End the OTR session with a peer.
 *
 * Return WEECHAT_RC_OK if OK, OTR_COMMAND_RC_ERROR_DISPLAYED if error (already
 * displayed).
 */

int
otr_command_finish (const struct t_otr_peer_ref *peer_ref)
{
    char *account, *peer;

    /* OTR query pending after upgrade (server not connected yet). */
    peer = otr_irc_nick_tolower (peer_ref->server, peer_ref->nick);
    if (peer && otr_upgrade_cancel_query (peer_ref->server, peer, 0))
    {
        otr_buffer_peer_print (
            peer_ref->server, peer, OTR_CONFIG_LEVEL_INFO,
            _("The OTR query will not be sent after /upgrade."));
        free (peer);
        return WEECHAT_RC_OK;
    }
    free (peer);

    if (!otr_command_resolve (peer_ref, &account, &peer))
        return OTR_COMMAND_RC_ERROR_DISPLAYED;

    /* OTR key being generated: the OTR query will not be sent. */
    if (otr_key_generation_remove_peer (
            otr_key_generation_search (account, OTR_PROTOCOL), peer))
    {
        otr_buffer_peer_print (
            peer_ref->server, peer, OTR_CONFIG_LEVEL_INFO,
            _("The OTR query will not be sent when the OTR key is "
              "generated."));
    }
    else if (!otr_context_end_session (account, peer, 1, 0))
    {
        otr_buffer_peer_print (
            peer_ref->server, peer, OTR_CONFIG_LEVEL_INFO,
            _("There is no OTR session to finish."));
    }

    free (account);
    free (peer);
    return WEECHAT_RC_OK;
}

/*
 * Display the status of the OTR session with a peer (encryption, fingerprints,
 * authentication).
 *
 * Return WEECHAT_RC_OK if OK, OTR_COMMAND_RC_ERROR_DISPLAYED if error (already
 * displayed).
 */

int
otr_command_status (const struct t_otr_peer_ref *peer_ref)
{
    char *account, *peer, *message;
    char own_fingerprint[OTRL_PRIVKEY_FPRINT_HUMAN_LEN];
    char peer_fingerprint[OTRL_PRIVKEY_FPRINT_HUMAN_LEN];
    ConnContext *ptr_context;

    if (!otr_command_resolve (peer_ref, &account, &peer))
        return OTR_COMMAND_RC_ERROR_DISPLAYED;

    ptr_context = otr_context_find (account, peer);
    if (!otr_context_encrypted (ptr_context))
    {
        otr_buffer_peer_print (
            peer_ref->server, peer, OTR_CONFIG_LEVEL_WARNING,
            _("This conversation is not encrypted."));
        goto end;
    }

    otr_buffer_peer_print (peer_ref->server, peer, OTR_CONFIG_LEVEL_SUCCESS,
                           _("This conversation is encrypted."));
    snprintf (own_fingerprint, sizeof (own_fingerprint), "?");
    snprintf (peer_fingerprint, sizeof (peer_fingerprint), "?");
    otrl_privkey_fingerprint (otr_us, own_fingerprint, account, OTR_PROTOCOL);
    if (ptr_context->active_fingerprint)
    {
        otrl_privkey_hash_to_human (
            peer_fingerprint, ptr_context->active_fingerprint->fingerprint);
    }
    weechat_asprintf (&message, _("Your fingerprint: %s"), own_fingerprint);
    if (message)
    {
        otr_buffer_peer_print (peer_ref->server, peer, OTR_CONFIG_LEVEL_INFO,
                               message);
        free (message);
    }
    weechat_asprintf (&message, _("Your peer's fingerprint: %s"),
                      peer_fingerprint);
    if (message)
    {
        otr_buffer_peer_print (peer_ref->server, peer, OTR_CONFIG_LEVEL_INFO,
                               message);
        free (message);
    }
    if (otr_context_verified (ptr_context))
    {
        otr_buffer_peer_print (peer_ref->server, peer, OTR_CONFIG_LEVEL_SUCCESS,
                               _("The peer's identity has been verified."));
    }
    else
    {
        otr_buffer_peer_print (
            peer_ref->server, peer, OTR_CONFIG_LEVEL_WARNING,
            _("You have not verified the peer's identity yet."));
    }

end:
    free (account);
    free (peer);
    return WEECHAT_RC_OK;
}

/*
 * Mark the active fingerprint of a peer as verified (if trust is 1) or not
 * verified (if trust is 0).
 *
 * Return WEECHAT_RC_OK if OK, OTR_COMMAND_RC_ERROR_DISPLAYED if error (already
 * displayed).
 */

int
otr_command_trust (const struct t_otr_peer_ref *peer_ref, int trust)
{
    char *account, *peer, *message;
    ConnContext *ptr_context;

    if (!otr_command_resolve (peer_ref, &account, &peer))
        return OTR_COMMAND_RC_ERROR_DISPLAYED;

    ptr_context = otr_context_find (account, peer);
    if (otr_context_encrypted (ptr_context) && ptr_context->active_fingerprint)
    {
        otrl_context_set_trust (ptr_context->active_fingerprint,
                                (trust) ? "verified" : "");
        otr_key_write_fingerprints ();
        weechat_asprintf (&message,
                          (trust) ?
                          _("%s@%s is now authenticated.") :
                          _("%s@%s is no longer authenticated."),
                          otr_irc_nick_display (peer_ref->server, peer),
                          peer_ref->server);
        if (message)
        {
            otr_buffer_peer_print (peer_ref->server, peer,
                                   OTR_CONFIG_LEVEL_INFO, message);
            free (message);
        }
        weechat_bar_item_update (OTR_BAR_ITEM);
    }
    else
    {
        otr_buffer_peer_print (peer_ref->server, peer, OTR_CONFIG_LEVEL_ERROR,
                               _("No active fingerprint. Start an OTR "
                                 "session first: /otr start"));
    }

    free (account);
    free (peer);
    return WEECHAT_RC_OK;
}

/*
 * Duplicate a string without the quotes around it if the whole string is
 * quoted with double or single quotes (for example "the secret" or
 * 'the secret').
 *
 * Note: result must be freed after use.
 */

char *
otr_command_unquote (const char *string)
{
    size_t length;

    length = strlen (string);
    if ((length >= 2)
        && ((string[0] == '"') || (string[0] == '\''))
        && (strchr (string + 1, string[0]) == string + length - 1))
    {
        return weechat_strndup (string + 1, length - 2);
    }

    return strdup (string);
}

/*
 * Build the arguments of subcommand "smp respond" from the command line
 * (argv[1] is "smp" and argv[2] is "respond"): "smp", "respond", optional nick
 * and server (if the first two words after "respond" are a valid nick and the
 * name of an IRC server, followed by a secret) and the secret.
 *
 * The secret is the rest of the command line, as typed (it can contain spaces,
 * quotes and backslashes), without the quotes around it if the whole secret is
 * quoted.
 *
 * Return number of arguments stored in args (3 or 5), -1 if error (no secret
 * or not enough memory).
 *
 * Note: arguments stored in args must be freed after use.
 */

int
otr_command_smp_respond_args (int argc, char **argv, char **argv_eol,
                              char **args)
{
    int num_args, index_secret, i;

    if (argc < 4)
        return -1;

    num_args = 0;
    index_secret = 3;

    args[num_args++] = strdup ("smp");
    args[num_args++] = strdup ("respond");
    if ((argc >= 6)
        && otr_irc_server_search (argv[4])
        && otr_irc_is_nick (argv[4], argv[3]))
    {
        args[num_args++] = strdup (argv[3]);
        args[num_args++] = strdup (argv[4]);
        index_secret = 5;
    }
    args[num_args++] = otr_command_unquote (argv_eol[index_secret]);

    for (i = 0; i < num_args; i++)
    {
        if (!args[i])
        {
            for (i = 0; i < num_args; i++)
            {
                otr_util_free_secret (args[i]);
            }
            return -1;
        }
    }

    return num_args;
}

/*
 * Run subcommand "smp": ask, respond or abort the authentication of a peer with
 * SMP (Socialist Millionaire Protocol).
 *
 * Return:
 *   WEECHAT_RC_OK: OK
 *   WEECHAT_RC_ERROR: invalid arguments (error not displayed)
 *   OTR_COMMAND_RC_ERROR_DISPLAYED: error (already displayed)
 */

int
otr_command_smp (struct t_gui_buffer *buffer, char **args, int num_args)
{
    struct t_otr_peer_ref peer_ref;
    struct t_otr_peer_data *ptr_peer_data;
    char *account, *peer, *message;
    const char *ptr_secret, *ptr_question, *ptr_action;
    ConnContext *ptr_context;
    int peer_ok;

    ptr_action = args[1];
    ptr_secret = NULL;
    ptr_question = NULL;
    peer_ok = 0;

    if (strcmp (ptr_action, "respond") == 0)
    {
        if ((num_args == 3)
            && otr_command_peer_args (buffer, args + 2, 0, &peer_ref))
        {
            ptr_secret = args[2];
            peer_ok = 1;
        }
        else if ((num_args == 5)
                 && otr_command_peer_args (buffer, args + 2, 2, &peer_ref))
        {
            ptr_secret = args[4];
            peer_ok = 1;
        }
    }
    else if (strcmp (ptr_action, "ask") == 0)
    {
        if ((num_args == 3)
            && otr_command_peer_args (buffer, args + 2, 0, &peer_ref))
        {
            ptr_secret = args[2];
            peer_ok = 1;
        }
        else if ((num_args == 4)
                 && otr_command_peer_args (buffer, args + 2, 0, &peer_ref))
        {
            ptr_question = args[2];
            ptr_secret = args[3];
            peer_ok = 1;
        }
        else if ((num_args == 5)
                 && otr_command_peer_args (buffer, args + 2, 2, &peer_ref))
        {
            ptr_secret = args[4];
            peer_ok = 1;
        }
        else if ((num_args == 6)
                 && otr_command_peer_args (buffer, args + 2, 2, &peer_ref))
        {
            ptr_question = args[4];
            ptr_secret = args[5];
            peer_ok = 1;
        }
    }
    else if (strcmp (ptr_action, "abort") == 0)
    {
        if ((num_args == 2)
            && otr_command_peer_args (buffer, args + 2, 0, &peer_ref))
        {
            peer_ok = 1;
        }
        else if ((num_args == 4)
                 && otr_command_peer_args (buffer, args + 2, 2, &peer_ref))
        {
            peer_ok = 1;
        }
    }

    if (!peer_ok)
        return WEECHAT_RC_ERROR;

    if (!otr_command_resolve (&peer_ref, &account, &peer))
        return OTR_COMMAND_RC_ERROR_DISPLAYED;

    ptr_context = otr_context_find (account, peer);
    if (!otr_context_encrypted (ptr_context))
    {
        weechat_asprintf (
            &message,
            _("There is currently no OTR session with %s@%s."),
            otr_irc_nick_display (peer_ref.server, peer), peer_ref.server);
        if (message)
        {
            otr_buffer_peer_print (peer_ref.server, peer,
                                   OTR_CONFIG_LEVEL_ERROR, message);
            free (message);
        }
        goto end;
    }

    ptr_peer_data = otr_context_peer_data_for (account, peer);

    if (strcmp (ptr_action, "respond") == 0)
    {
        /*
         * Respond only to a request of the peer, still pending in libotr for
         * the context used: libotr does not check its SMP state and crashes
         * if the peer did not start SMP (or if the session has ended since
         * the request).
         */
        if (!ptr_peer_data || !ptr_peer_data->smp_asked
            || !otr_context_smp_asked (ptr_context))
        {
            weechat_asprintf (
                &message,
                _("There is no SMP request from %s@%s to respond to."),
                otr_irc_nick_display (peer_ref.server, peer), peer_ref.server);
            if (message)
            {
                otr_buffer_peer_print (peer_ref.server, peer,
                                       OTR_CONFIG_LEVEL_ERROR, message);
                free (message);
            }
            goto end;
        }
        ptr_peer_data->smp_asked = 0;
        otrl_message_respond_smp (otr_us, &otr_callback_ops, NULL, ptr_context,
                                  (const unsigned char *)ptr_secret,
                                  strlen (ptr_secret));
    }
    else if (strcmp (ptr_action, "ask") == 0)
    {
        if (ptr_question)
        {
            otrl_message_initiate_smp_q (otr_us, &otr_callback_ops, NULL,
                                         ptr_context, ptr_question,
                                         (const unsigned char *)ptr_secret,
                                         strlen (ptr_secret));
            otr_buffer_peer_print (peer_ref.server, peer, OTR_CONFIG_LEVEL_INFO,
                                   _("SMP question sent."));
        }
        else
        {
            otrl_message_initiate_smp (otr_us, &otr_callback_ops, NULL,
                                       ptr_context,
                                       (const unsigned char *)ptr_secret,
                                       strlen (ptr_secret));
            otr_buffer_peer_print (peer_ref.server, peer, OTR_CONFIG_LEVEL_INFO,
                                   _("SMP secret sent."));
        }
        if (ptr_peer_data)
        {
            ptr_peer_data->in_smp = 1;
            ptr_peer_data->smp_asked = 0;
        }
    }
    else
    {
        otrl_message_abort_smp (otr_us, &otr_callback_ops, NULL, ptr_context);
        if (ptr_peer_data)
        {
            ptr_peer_data->in_smp = 0;
            ptr_peer_data->smp_question = 0;
            ptr_peer_data->smp_asked = 0;
        }
        otr_buffer_peer_print (peer_ref.server, peer, OTR_CONFIG_LEVEL_INFO,
                               _("SMP aborted."));
    }

end:
    free (account);
    free (peer);
    return WEECHAT_RC_OK;
}

/*
 * Run subcommand "log": display or change logging of the current OTR session
 * (the logging state is displayed if there is nothing to change).
 *
 * Return:
 *   WEECHAT_RC_OK: OK
 *   WEECHAT_RC_ERROR: invalid arguments (error not displayed)
 *   OTR_COMMAND_RC_ERROR_DISPLAYED: error (already displayed)
 */

int
otr_command_log (struct t_gui_buffer *buffer, char **args, int num_args)
{
    struct t_otr_peer_ref peer_ref;
    struct t_otr_peer_data *ptr_peer_data;
    char *account, *peer;
    ConnContext *ptr_context;
    int logged;

    if ((num_args == 2)
        && (strcmp (args[1], "start") != 0)
        && (strcmp (args[1], "stop") != 0))
    {
        return WEECHAT_RC_ERROR;
    }

    if (!otr_command_peer_args (buffer, args + 1, 0, &peer_ref))
        return WEECHAT_RC_ERROR;

    if (!otr_command_resolve (&peer_ref, &account, &peer))
        return OTR_COMMAND_RC_ERROR_DISPLAYED;

    ptr_context = otr_context_find (account, peer);
    ptr_peer_data = otr_context_peer_data_for (account, peer);
    logged = otr_log_buffer_is_logged (buffer);

    if (!otr_context_encrypted (ptr_context))
    {
        otr_buffer_peer_print (
            peer_ref.server, peer, OTR_CONFIG_LEVEL_ERROR,
            _("This conversation is not encrypted."));
    }
    else if ((num_args == 2) && (strcmp (args[1], "start") == 0) && !logged)
    {
        otr_log_save_level (ptr_peer_data, buffer);
        otr_buffer_peer_print (peer_ref.server, peer, OTR_CONFIG_LEVEL_WARNING,
                               _("From this point on, this conversation will "
                                 "be logged. Please keep in mind that by doing "
                                 "so you are potentially putting yourself and "
                                 "your peer at risk. You can disable "
                                 "this with \"/otr log stop\"."));
        weechat_command (buffer, "/mute logger set 9");
    }
    else if ((num_args == 2) && (strcmp (args[1], "stop") == 0) && logged)
    {
        otr_log_save_level (ptr_peer_data, buffer);
        weechat_command (buffer, "/mute logger set 0");
        otr_buffer_peer_print (peer_ref.server, peer, OTR_CONFIG_LEVEL_INFO,
                               _("From this point on, this conversation will "
                                 "NOT be logged anymore."));
    }
    else if (logged)
    {
        /* Without argument, or nothing to change: display the state. */
        otr_buffer_peer_print (
            peer_ref.server, peer, OTR_CONFIG_LEVEL_WARNING,
            _("This conversation is currently being logged."));
    }
    else
    {
        otr_buffer_peer_print (
            peer_ref.server, peer, OTR_CONFIG_LEVEL_INFO,
            _("This conversation is currently NOT being logged."));
    }
    weechat_bar_item_update (OTR_BAR_ITEM);

    free (account);
    free (peer);
    return WEECHAT_RC_OK;
}

/*
 * Search an OTR policy by name (case insensitive).
 *
 * Return the name of the policy as used in options (lower case), NULL if the
 * policy is unknown.
 */

const char *
otr_command_get_policy_name (const char *name)
{
    int i;

    for (i = 0; i < OTR_CONFIG_NUM_POLICIES; i++)
    {
        if (weechat_strcasecmp (otr_config_policies[i].name, name) == 0)
            return otr_config_policies[i].name;
    }

    return NULL;
}

/*
 * Search a value for a policy: "on", "off" or "toggle" (case insensitive).
 *
 * Return the value as used in command /set (lower case), NULL if the value is
 * invalid.
 */

const char *
otr_command_get_policy_value (const char *value)
{
    const char *values[] = { "on", "off", "toggle", NULL };
    int i;

    for (i = 0; values[i]; i++)
    {
        if (weechat_strcasecmp (values[i], value) == 0)
            return values[i];
    }

    return NULL;
}

/*
 * Display a text in the private buffer with the current peer, or in core buffer
 * if the current buffer is not a private buffer.
 */

void
otr_command_print_policies_here (struct t_gui_buffer *buffer, const char *text)
{
    struct t_otr_peer_ref peer_ref;
    char *account, *peer;

    if (otr_command_peer_args (buffer, NULL, 0, &peer_ref)
        && otr_command_resolve (&peer_ref, &account, &peer))
    {
        otr_buffer_peer_print (peer_ref.server, peer, OTR_CONFIG_LEVEL_INFO,
                               text);
        free (account);
        free (peer);
    }
    else
    {
        otr_buffer_print_str (NULL, OTR_CONFIG_LEVEL_INFO, text);
    }
}

/*
 * Run subcommand "policy": display or change OTR policies of the current peer
 * or default OTR policies.
 *
 * Return:
 *   WEECHAT_RC_OK: OK
 *   WEECHAT_RC_ERROR: invalid arguments (error not displayed)
 *   OTR_COMMAND_RC_ERROR_DISPLAYED: error (already displayed)
 */

int
otr_command_policy (struct t_gui_buffer *buffer, char **args, int num_args)
{
    struct t_otr_peer_ref peer_ref;
    char *account, *peer, *text, *command, nick[128], option_name[640];
    const char *ptr_policy, *ptr_value;

    if ((num_args == 1)
        || ((num_args == 2) && (weechat_strcasecmp (args[1], "default") == 0)))
    {
        if ((num_args == 1)
            && otr_command_peer_args (buffer, NULL, 0, &peer_ref)
            && otr_command_resolve (&peer_ref, &account, &peer))
        {
            text = otr_policy_format_peer (account, peer);
            if (text)
            {
                otr_buffer_peer_print (peer_ref.server, peer,
                                       OTR_CONFIG_LEVEL_INFO, text);
                free (text);
            }
            free (account);
            free (peer);
        }
        else
        {
            text = otr_policy_format_default ();
            if (text)
            {
                otr_command_print_policies_here (buffer, text);
                free (text);
            }
        }
        return WEECHAT_RC_OK;
    }

    if ((num_args == 3) && otr_command_get_policy_name (args[1])
        && otr_command_get_policy_value (args[2]))
    {
        if (!otr_command_peer_args (buffer, NULL, 0, &peer_ref))
            return WEECHAT_RC_ERROR;
        if (!otr_command_resolve (&peer_ref, &account, &peer))
            return OTR_COMMAND_RC_ERROR_DISPLAYED;
        ptr_policy = otr_command_get_policy_name (args[1]);
        otr_irc_account_nick (account, nick, sizeof (nick));
        snprintf (option_name, sizeof (option_name), "%s.%s.%s.%s",
                  otr_irc_account_server (account), nick, peer, ptr_policy);
        /*
         * With "toggle", the option of the peer is created if needed with
         * the opposite of the value inherited from upper levels (see
         * function otr_config_policy_create_option_cb).
         */
        ptr_value = otr_command_get_policy_value (args[2]);
        weechat_asprintf (&command, "/set otr.policy.%s %s",
                          option_name, ptr_value);
        if (command)
        {
            weechat_command (NULL, command);
            free (command);
        }
        text = otr_policy_format_peer (account, peer);
        if (text)
        {
            otr_buffer_peer_print (peer_ref.server, peer,
                                   OTR_CONFIG_LEVEL_INFO, text);
            free (text);
        }
        free (account);
        free (peer);
        return WEECHAT_RC_OK;
    }

    if ((num_args == 4) && (weechat_strcasecmp (args[1], "default") == 0)
        && otr_command_get_policy_name (args[2])
        && otr_command_get_policy_value (args[3]))
    {
        weechat_asprintf (&command, "/set otr.policy_default.%s %s",
                          otr_command_get_policy_name (args[2]),
                          otr_command_get_policy_value (args[3]));
        if (command)
        {
            weechat_command (NULL, command);
            free (command);
        }
        text = otr_policy_format_default ();
        if (text)
        {
            otr_command_print_policies_here (buffer, text);
            free (text);
        }
        return WEECHAT_RC_OK;
    }

    return WEECHAT_RC_ERROR;
}

/*
 * Callback for command "/otr": manage OTR sessions.
 */

int
otr_command_otr (const void *pointer, void *data, struct t_gui_buffer *buffer,
                 int argc, char **argv, char **argv_eol)
{
    struct t_otr_peer_ref peer_ref;
    char *args[16];
    const char *ptr_command;
    int num_args, rc, i;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    num_args = 0;
    rc = WEECHAT_RC_ERROR;

    /*
     * The secret of "smp respond" is the rest of the line, as typed: it is
     * not split like other arguments (so that it can contain spaces or
     * quotes, for example: it's Berlin).
     */
    if ((argc >= 3) && (strcmp (argv[1], "smp") == 0)
        && (strcmp (argv[2], "respond") == 0))
    {
        num_args = otr_command_smp_respond_args (argc, argv, argv_eol, args);
    }
    else if (argc > 1)
    {
        num_args = otr_command_split_args (argv_eol[1], args, 16);
    }
    if (num_args <= 0)
    {
        otr_buffer_error_core (_("invalid arguments, see /help otr"));
        return WEECHAT_RC_ERROR;
    }

    ptr_command = args[0];

    if (((num_args == 1) || (num_args == 3))
        && ((strcmp (ptr_command, "start") == 0)
            || (strcmp (ptr_command, "refresh") == 0)))
    {
        if (otr_command_peer_args (buffer, args + 1, num_args - 1, &peer_ref))
            rc = otr_command_start (&peer_ref);
    }
    else if (((num_args == 1) || (num_args == 3))
             && ((strcmp (ptr_command, "finish") == 0)
                 || (strcmp (ptr_command, "end") == 0)))
    {
        if (otr_command_peer_args (buffer, args + 1, num_args - 1, &peer_ref))
            rc = otr_command_finish (&peer_ref);
    }
    else if (((num_args == 1) || (num_args == 3))
             && (strcmp (ptr_command, "status") == 0))
    {
        if (otr_command_peer_args (buffer, args + 1, num_args - 1, &peer_ref))
            rc = otr_command_status (&peer_ref);
    }
    else if ((num_args >= 2) && (num_args <= 6)
             && (strcmp (ptr_command, "smp") == 0))
    {
        rc = otr_command_smp (buffer, args, num_args);
    }
    else if (((num_args == 1) || (num_args == 3))
             && ((strcmp (ptr_command, "trust") == 0)
                 || (strcmp (ptr_command, "distrust") == 0)))
    {
        if (otr_command_peer_args (buffer, args + 1, num_args - 1, &peer_ref))
        {
            rc = otr_command_trust (
                &peer_ref, (strcmp (ptr_command, "trust") == 0) ? 1 : 0);
        }
    }
    else if (((num_args == 1) || (num_args == 2))
             && (strcmp (ptr_command, "log") == 0))
    {
        rc = otr_command_log (buffer, args, num_args);
    }
    else if ((num_args >= 1) && (num_args <= 4)
             && (strcmp (ptr_command, "policy") == 0))
    {
        rc = otr_command_policy (buffer, args, num_args);
    }
    else if (((num_args == 1) || (num_args == 2))
             && (strcmp (ptr_command, "fingerprint") == 0))
    {
        if (num_args == 1)
            otr_command_show_account_fingerprints ();
        else if (strcmp (args[1], "all") == 0)
            otr_command_show_peer_fingerprints (NULL);
        else
            otr_command_show_peer_fingerprints (args[1]);
        rc = WEECHAT_RC_OK;
    }

    if (rc == OTR_COMMAND_RC_ERROR_DISPLAYED)
    {
        rc = WEECHAT_RC_ERROR;
    }
    else if (rc == WEECHAT_RC_ERROR)
    {
        otr_buffer_error_core (_("invalid arguments or not in a private "
                                 "buffer, see /help otr"));
    }

    for (i = 0; i < num_args; i++)
    {
        otr_util_free_secret (args[i]);
    }

    return rc;
}

/*
 * Check if a text entered by the user is the command "/otr smp ask" or
 * "/otr smp respond", which contains the SMP secret (or the command /otr
 * with invalid arguments, which may also contain a secret).
 *
 * Return:
 *   1: text is a command /otr with a SMP secret
 *   0: text is not a command /otr with a SMP secret
 */

int
otr_command_has_smp_secret (const char *string)
{
    const char *ptr_string;
    char *args[16];
    int num_args, rc, i;

    if (!string || weechat_string_input_for_buffer (string))
        return 0;

    /* Skip the command char. */
    ptr_string = weechat_utf8_next_char (string);
    if (!ptr_string || (strncmp (ptr_string, "otr", 3) != 0)
        || (ptr_string[3] && !isspace ((unsigned char)ptr_string[3])))
    {
        return 0;
    }

    num_args = otr_command_split_args (ptr_string + 3, args, 16);
    if (num_args < 0)
        return 1;

    rc = ((num_args >= 2)
          && (strcmp (args[0], "smp") == 0)
          && ((strcmp (args[1], "ask") == 0)
              || (strcmp (args[1], "respond") == 0))) ? 1 : 0;

    for (i = 0; i < num_args; i++)
    {
        otr_util_free_secret (args[i]);
    }

    return rc;
}

/*
 * Callback for modifier "history_add": do not add to history the commands
 * /otr with a SMP secret.
 */

char *
otr_command_history_add_cb (const void *pointer, void *data,
                            const char *modifier, const char *modifier_data,
                            const char *string)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) modifier;
    (void) modifier_data;

    return (otr_command_has_smp_secret (string)) ? strdup ("") : NULL;
}

/*
 * Hook OTR command.
 */

void
otr_command_init (void)
{
    weechat_hook_modifier ("history_add", &otr_command_history_add_cb,
                           NULL, NULL);

    weechat_hook_command (
        "otr",
        N_("Off-the-Record (OTR) encryption for private IRC conversations"),
        /* TRANSLATORS: only text between angle brackets (eg: "<name>") may be translated. */
        N_("start|refresh [<nick> <server>]"
           " || finish|end [<nick> <server>]"
           " || status [<nick> <server>]"
           " || trust|distrust [<nick> <server>]"
           " || smp ask [<nick> <server>] [<question>] <secret>"
           " || smp respond [<nick> <server>] <secret>"
           " || smp abort [<nick> <server>]"
           " || log [start|stop]"
           " || policy [default] [<name> on|off|toggle]"
           " || fingerprint [<search>|all]"),
        WEECHAT_CMD_ARGS_DESC(
            N_("raw[start]: start an OTR session with a peer (sends an OTR "
               "query)"),
            N_("raw[refresh]: refresh the OTR session (same as \"start\")"),
            N_("raw[finish]: end the OTR session"),
            N_("raw[end]: same as \"finish\""),
            N_("raw[status]: show whether the conversation is encrypted and "
               "authenticated, with both fingerprints"),
            N_("raw[trust]: mark the current fingerprint of the peer as "
               "verified"),
            N_("raw[distrust]: remove the verified mark from the current "
               "fingerprint of the peer"),
            N_("raw[smp]: authenticate the peer with the Socialist Millionaire "
               "Protocol (SMP):"),
            N_("> raw[ask]: send a shared secret, optionally with a question"),
            N_("> raw[respond]: answer the request of the peer (the secret is "
               "the rest of the line, quotes are optional)"),
            N_("> raw[abort]: abort the running verification"),
            N_("raw[log]: show or change logging of the current OTR session; "
               "the previous setting is restored when the session ends"),
            N_("raw[policy]: show or change OTR policies, for the peer of the "
               "current private buffer or, with \"default\", for all peers"),
            N_("raw[fingerprint]: show your own fingerprints (without "
               "argument), those of all known peers (\"all\") or of the peers "
               "matching <search>"),
            N_("nick: nick of the peer (default: peer of the current private "
               "buffer)"),
            N_("server: internal name of the IRC server (default: server of "
               "the current private buffer)"),
            N_("question: question that the peer has to answer"),
            N_("secret: secret that both you and the peer know"),
            N_("name: name of the policy:"),
            N_("> raw[allow_v2]: allow version 2 of the OTR protocol"),
            N_("> raw[allow_v3]: allow version 3 of the OTR protocol"),
            N_("> raw[require_encryption]: refuse to send unencrypted messages "
               "(held until the OTR session is encrypted)"),
            N_("> raw[log]: keep logging enabled during OTR sessions"),
            N_("> raw[send_tag]: advertise your OTR support with a whitespace "
               "tag added to your messages"),
            N_("> raw[html_escape]: escape HTML special chars in encrypted "
               "messages sent"),
            N_("> raw[html_filter]: remove HTML in decrypted messages "
               "received"),
            N_("search: only show peers whose nick contains this text"),
            "",
            N_("Note: OTR works for private conversations only, not for "
               "channels."),
            N_("Note: the OTR state is displayed in the status bar by the bar "
               "item \"otr\" (in the default value of option "
               "weechat.bar.status.items); use /set otr.* to customize the "
               "item and the colors."),
            N_("Note: default policies are stored in the options "
               "otr.policy_default.* and custom policies in the options "
               "otr.policy.*; a more specific option (peer) overrides a more "
               "general one (nick, server, default)."),
            "",
            N_("Examples:"),
            N_("  start an OTR session in the current private buffer:"),
            AI("    /otr start"),
            N_("  verify the peer with a shared secret:"),
            AI("    /otr smp ask \"swordfish\""),
            N_("  verify the peer with a question and a shared secret:"),
            AI("    /otr smp ask \"Where did we meet?\" \"Berlin\""),
            N_("  answer an SMP request of the peer:"),
            AI("    /otr smp respond Berlin"),
            N_("  mark the fingerprint as verified after comparing it over a "
               "secure channel:"),
            AI("    /otr trust"),
            N_("  show the policies of the current peer and enable the "
               "whitespace tag for it:"),
            AI("    /otr policy"),
            AI("    /otr policy send_tag on"),
            N_("  enable the whitespace tag for all peers:"),
            AI("    /otr policy default send_tag on"),
            N_("  show the fingerprints of all known peers:"),
            AI("    /otr fingerprint all"),
            N_("  end the OTR session:"),
            AI("    /otr finish")),
        "start|refresh|finish|end|status|trust|distrust %(nick) %(irc_servers) %-"
        " || smp ask|respond|abort %(nick) %(irc_servers) %-"
        " || log start|stop %-"
        " || policy default %(otr_policy) on|off|toggle %-"
        " || policy %(otr_policy) on|off|toggle %-"
        " || fingerprint all %-",
        &otr_command_otr, NULL, NULL);
}
