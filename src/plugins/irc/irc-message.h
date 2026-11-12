/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_PLUGIN_IRC_MESSAGE_H
#define WEECHAT_PLUGIN_IRC_MESSAGE_H

#include <limits.h>

/* max length used when split of messages is disabled */
#define IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED (INT_MAX - 16)

struct t_irc_color_formatting;

/* IRC codes (attributes and colors) in arguments of a message to split */

enum t_irc_message_split_formatting
{
    IRC_MESSAGE_SPLIT_PLAIN = 0,       /* no IRC codes in arguments         */
    IRC_MESSAGE_SPLIT_CODES,           /* text with IRC codes               */
    IRC_MESSAGE_SPLIT_CODES_MULTILINE, /* text with IRC codes, the messages */
                                       /* may be joined by the receivers    */
                                       /* (lines of a multiline batch)      */
};

struct t_irc_message_split_context
{
    struct t_hashtable *hashtable;     /* hashtable with msgs/args/count    */
    int number;                        /* current msg index (starts to 1)   */
    struct t_irc_color_formatting *formatting; /* formatting at beginning   */
                                       /* of text (lines of a multiline     */
                                       /* message), or NULL                 */
};

/* positions found in arguments of a message to split */

struct t_irc_message_split_scan
{
    const char *pos;                   /* first char or IRC code that does  */
                                       /* not fit in max length, or end of  */
                                       /* arguments                         */
    const char *pos_last_delim;        /* last delimiter where arguments    */
                                       /* can be split                      */
    const char *pos_first_text;        /* first char of text                */
    const char *pos_first_word;        /* first char of text which is not a */
                                       /* delimiter                         */
    const char *pos_last_text;         /* last char of text that fits in    */
                                       /* max length                        */
    int last_delim_displayed;          /* 1 if the last delimiter is        */
                                       /* displayed with a formatting       */
};

struct t_irc_server;
struct t_irc_channel;

extern void irc_message_parse_params (const char *parameters,
                                      char ***params, int *num_params);
extern void irc_message_parse (struct t_irc_server *server, const char *message,
                               char **tags, char **message_without_tags,
                               char **nick, char **user, char **host,
                               char **command, char **channel,
                               char **arguments, char **text,
                               char ***params, int *num_params,
                               int *pos_command, int *pos_arguments,
                               int *pos_channel, int *pos_text);
extern struct t_hashtable *irc_message_parse_to_hashtable (struct t_irc_server *server,
                                                           const char *message);
extern struct t_hashtable *irc_message_parse_cap_value (const char *value);
extern void irc_message_parse_cap_multiline_value (struct t_irc_server *server,
                                                   const char *value);
extern int irc_message_is_empty (const char *message);
extern char *irc_message_convert_charset (const char *message,
                                          int pos_start,
                                          const char *modifier,
                                          const char *modifier_data);
extern const char *irc_message_get_nick_from_host (const char *host);
extern const char *irc_message_get_address_from_host (const char *host);
extern int irc_message_ignored (struct t_irc_server *server,
                                const char *message);
extern char *irc_message_replace_vars (struct t_irc_server *server,
                                       const char *channel_name,
                                       const char *string,
                                       int escape_eval);
extern char *irc_message_hide_password (struct t_irc_server *server,
                                        const char *target, const char *text);
extern int irc_message_split_get_privmsg_max_length (struct t_irc_server *server,
                                                     const char *target);
extern struct t_hashtable *irc_message_split (struct t_irc_server *server,
                                              const char *message);

#endif /* WEECHAT_PLUGIN_IRC_MESSAGE_H */
