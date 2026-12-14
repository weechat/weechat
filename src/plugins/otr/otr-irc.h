/*
 * SPDX-FileCopyrightText: 2026 Nils Görs <weechatter@arcor.de>
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_PLUGIN_OTR_IRC_H
#define WEECHAT_PLUGIN_OTR_IRC_H

#define OTR_IRC_NAME_MAX_LENGTH 127

extern struct t_hashtable *otr_irc_nicks;

extern struct t_gui_buffer *otr_irc_buffer (const char *server,
                                            const char *nick);
extern int otr_irc_name_is_valid (const char *name);
extern int otr_irc_is_nick (const char *server, const char *nick);
extern int otr_irc_target_is_channel (const char *server, const char *target);
extern char *otr_irc_nick_tolower (const char *server, const char *nick);
extern void otr_irc_nick_remember (const char *server, const char *nick,
                                   int replace);
extern const char *otr_irc_nick_display (const char *server, const char *nick);
extern void otr_irc_nicks_free (void);
extern int otr_irc_privmsg_max_length (const char *server, const char *nick);
extern int otr_irc_nick_equal (const char *server, const char *nick1,
                               const char *nick2);
extern void *otr_irc_server_search (const char *server);
extern int otr_irc_server_connected (const char *server);
extern int otr_irc_own_nick_is_invalid (const char *server);
extern char *otr_irc_make_account (const char *server);
extern char *otr_irc_peer_account (const char *server, const char *peer);
extern const char *otr_irc_account_server (const char *account);
extern void otr_irc_account_nick (const char *account, char *nick,
                                  size_t size);
extern void otr_irc_send_raw (const char *server, const char *nick,
                              const char *text);
extern int otr_irc_nick_cb (const void *pointer, void *data,
                            const char *signal, const char *type_data,
                            void *signal_data);

#endif /* WEECHAT_PLUGIN_OTR_IRC_H */
