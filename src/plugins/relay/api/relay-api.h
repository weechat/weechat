/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_PLUGIN_RELAY_API_H
#define WEECHAT_PLUGIN_RELAY_API_H

struct t_relay_client;
enum t_relay_status;

#define RELAY_API_VERSION_MAJOR 0
#define RELAY_API_VERSION_MINOR 7
#define RELAY_API_VERSION_PATCH 0
#define RELAY_API_VERSION_NUMBER                                        \
    ((RELAY_API_VERSION_MAJOR << 16)                                    \
     + (RELAY_API_VERSION_MINOR << 8)                                   \
     + RELAY_API_VERSION_PATCH)
#define RELAY_API_VERSION_STR                                           \
    (TO_STR(RELAY_API_VERSION_MAJOR)                                    \
     "."                                                                \
     TO_STR(RELAY_API_VERSION_MINOR)                                    \
     "."                                                                \
     TO_STR(RELAY_API_VERSION_PATCH))

#define RELAY_API_DATA(client, var)                                     \
    (((struct t_relay_api_data *)client->protocol_data)->var)

#define RELAY_API_HTTP_0_EVENT 0, "Event"

/* max number of requests in a JSON array (websocket) */
#define RELAY_API_MAX_REQUESTS 100

/* max number of items read in "options" of resource "sync" */
#define RELAY_API_SYNC_MAX_OPTIONS 256

enum t_relay_api_colors
{
    RELAY_API_COLORS_ANSI = 0,         /* convert colors to ANSI colors     */
    RELAY_API_COLORS_WEECHAT,          /* keep WeeChat internal color codes */
    RELAY_API_COLORS_STRIP,            /* strip colors                      */
    /* number of data types */
    RELAY_API_NUM_COLORS,
};

enum t_relay_api_filtered
{
    RELAY_API_FILTERED_INCLUDE = 0,    /* count and return filtered lines   */
    RELAY_API_FILTERED_BETWEEN,        /* count lines not filtered, return  */
                                       /* filtered lines between them       */
    RELAY_API_FILTERED_EXCLUDE,        /* count and return only lines not   */
                                       /* filtered                          */
    /* number of values */
    RELAY_API_NUM_FILTERED,
};

struct t_relay_api_data
{
    struct t_hook *hook_signal_buffer;    /* hook for signals "buffer_*"    */
    struct t_hook *hook_hsignal_nicklist; /* hook for hsignals "nicklist_*" */
    struct t_hook *hook_signal_input;     /* hook for signal                */
                                          /* "input_text_changed"           */
    struct t_hook *hook_signal_typing;    /* hook for signals "typing_*"    */
    struct t_hook *hook_signal_upgrade;   /* hook for signals "upgrade*"    */
                                          /* and "quit"                     */
    struct t_hook *hook_signal_day_changed; /* hook for signal              */
                                          /* "day_changed"                  */
    struct t_hook **hook_config_options;  /* hooks for config options       */
                                          /* (one per item in sync_options) */
    struct t_hashtable *buffers_closing;  /* ptr -> "id" of buffers closing */
    int sync_enabled;                     /* 1 if sync is enabled           */
    int sync_nicks;                       /* 1 if nicks are synchronized    */
    int sync_input;                       /* 1 if input is synchronized     */
                                          /* (WeeChat -> client)            */
    int sync_typing;                      /* 1 if typing is synchronized    */
    int sync_notify_only;                 /* 1 to sync only highlights and  */
                                          /* private messages               */
    int sync_filtered_lines;              /* 1 to sync lines filtered with  */
                                          /* /filter, 0 to skip them        */
    enum t_relay_api_colors sync_colors;  /* colors to send with sync       */
    int sync_rgb_colors;                  /* 1 to keep RGB colors with sync */
    char **sync_options;                  /* options to sync (masks with    */
                                          /* "*"), NULL-terminated array    */
    int num_sync_options;                 /* number of options to sync      */
};

extern int relay_api_search_colors (const char *colors);
extern int relay_api_search_filtered (const char *filtered);
extern void relay_api_add_sync_option (struct t_relay_client *client,
                                       const char *option);
extern void relay_api_free_sync_options (struct t_relay_client *client);
extern void relay_api_unhook_config_options (struct t_relay_client *client);
extern void relay_api_hook_signals (struct t_relay_client *client);
extern void relay_api_unhook_signals (struct t_relay_client *client);
extern void relay_api_recv_http (struct t_relay_client *client);
extern void relay_api_recv_json (struct t_relay_client *client,
                                 const char *json);
extern void relay_api_close_connection (struct t_relay_client *client);
extern void relay_api_alloc (struct t_relay_client *client);
extern void relay_api_alloc_with_infolist (struct t_relay_client *client,
                                           struct t_infolist *infolist);
extern enum t_relay_status relay_api_get_initial_status (struct t_relay_client *client);
extern void relay_api_free (struct t_relay_client *client);
extern int relay_api_add_to_infolist (struct t_infolist_item *item,
                                      struct t_relay_client *client,
                                      int force_disconnected_state);
extern void relay_api_print_log (struct t_relay_client *client);

#endif /* WEECHAT_PLUGIN_RELAY_API_H */
