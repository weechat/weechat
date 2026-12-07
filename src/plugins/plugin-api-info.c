/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Extra info functions for plugin API */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <limits.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <time.h>

#include "../core/weechat.h"
#include "../core/core-config.h"
#include "../core/core-crypto.h"
#include "../core/core-hashtable.h"
#include "../core/core-hook.h"
#include "../core/core-infolist.h"
#include "../core/core-proxy.h"
#include "../core/core-secure.h"
#include "../core/core-string.h"
#include "../core/core-url.h"
#include "../core/core-util.h"
#include "../core/core-version.h"
#include "../gui/gui-bar.h"
#include "../gui/gui-bar-item.h"
#include "../gui/gui-bar-window.h"
#include "../gui/gui-buffer.h"
#include "../gui/gui-color.h"
#include "../gui/gui-color-ansi.h"
#include "../gui/gui-cursor.h"
#include "../gui/gui-filter.h"
#include "../gui/gui-focus.h"
#include "../gui/gui-history.h"
#include "../gui/gui-hotlist.h"
#include "../gui/gui-key.h"
#include "../gui/gui-layout.h"
#include "../gui/gui-line.h"
#include "../gui/gui-mouse.h"
#include "../gui/gui-nick.h"
#include "../gui/gui-nicklist.h"
#include "../gui/gui-window.h"
#include "plugin.h"


/*
 * Return WeeChat info "version".
 */

char *
plugin_api_info_version_cb (const void *pointer, void *data,
                            const char *info_name,
                            const char *arguments)
{
    const char *version;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    version = version_get_version ();
    return (version) ? strdup (version) : NULL;
}

/*
 * Return WeeChat info "version_number".
 */

char *
plugin_api_info_version_number_cb (const void *pointer, void *data,
                                   const char *info_name,
                                   const char *arguments)
{
    char version_number[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (
        version_number, sizeof (version_number), "%lu",
        util_version_number (
            (arguments && arguments[0]) ? arguments : version_get_version ()));
    return strdup (version_number);
}

/*
 * Return WeeChat info "version_git".
 */

char *
plugin_api_info_version_git_cb (const void *pointer, void *data,
                                const char *info_name,
                                const char *arguments)
{
    const char *version;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    version = version_get_git ();
    return (version) ? strdup (version) : NULL;
}

/*
 * Return WeeChat info "date".
 */

char *
plugin_api_info_date_cb (const void *pointer, void *data,
                         const char *info_name,
                         const char *arguments)
{
    const char *compilation_date;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    compilation_date = version_get_compilation_date_time ();
    return (compilation_date) ? strdup (compilation_date) : NULL;
}

/*
 * Return WeeChat info "pid".
 */

char *
plugin_api_info_pid_cb (const void *pointer, void *data,
                        const char *info_name,
                        const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", (int)getpid ());
    return strdup (value);
}

/*
 * Return WeeChat info "dir_separator".
 */

char *
plugin_api_info_dir_separator_cb (const void *pointer, void *data,
                                  const char *info_name,
                                  const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (DIR_SEPARATOR);
}

/*
 * Return an absolute path to directory.
 *
 * Note: result must be freed after use.
 */

char *
plugin_api_info_absolute_path (const char *directory)
{
    char absolute_path[PATH_MAX];

    if (!directory || !realpath (directory, absolute_path))
        return NULL;
    return strdup ((absolute_path[0]) ? absolute_path : directory);
}

/*
 * Return WeeChat info "weechat_config_dir".
 */

char *
plugin_api_info_weechat_config_dir_cb (const void *pointer, void *data,
                                       const char *info_name,
                                       const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return plugin_api_info_absolute_path (weechat_config_dir);
}

/*
 * Return WeeChat info "weechat_data_dir".
 */

char *
plugin_api_info_weechat_data_dir_cb (const void *pointer, void *data,
                                     const char *info_name,
                                     const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return plugin_api_info_absolute_path (weechat_data_dir);
}

/*
 * Return WeeChat info "weechat_state_dir".
 */

char *
plugin_api_info_weechat_state_dir_cb (const void *pointer, void *data,
                                      const char *info_name,
                                      const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return plugin_api_info_absolute_path (weechat_state_dir);
}

/*
 * Return WeeChat info "weechat_cache_dir".
 */

char *
plugin_api_info_weechat_cache_dir_cb (const void *pointer, void *data,
                                      const char *info_name,
                                      const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return plugin_api_info_absolute_path (weechat_cache_dir);
}

/*
 * Return WeeChat info "weechat_runtime_dir".
 */

char *
plugin_api_info_weechat_runtime_dir_cb (const void *pointer, void *data,
                                        const char *info_name,
                                        const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return plugin_api_info_absolute_path (weechat_runtime_dir);
}

/*
 * Return WeeChat info "weechat_libdir".
 */

char *
plugin_api_info_weechat_libdir_cb (const void *pointer, void *data,
                                   const char *info_name,
                                   const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (WEECHAT_LIBDIR);
}

/*
 * Return WeeChat info "weechat_sharedir".
 */

char *
plugin_api_info_weechat_sharedir_cb (const void *pointer, void *data,
                                     const char *info_name,
                                     const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (WEECHAT_SHAREDIR);
}

/*
 * Return WeeChat info "weechat_localedir".
 */

char *
plugin_api_info_weechat_localedir_cb (const void *pointer, void *data,
                                      const char *info_name,
                                      const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (LOCALEDIR);
}

/*
 * Return WeeChat info "weechat_site".
 */

char *
plugin_api_info_weechat_site_cb (const void *pointer, void *data,
                                 const char *info_name,
                                 const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (WEECHAT_WEBSITE);
}

/*
 * Return WeeChat info "weechat_site_download".
 */

char *
plugin_api_info_weechat_site_download_cb (const void *pointer, void *data,
                                          const char *info_name,
                                          const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (WEECHAT_WEBSITE_DOWNLOAD);
}

/*
 * Return WeeChat info "weechat_upgrading".
 */

char *
plugin_api_info_weechat_upgrading_cb (const void *pointer, void *data,
                                      const char *info_name,
                                      const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", weechat_upgrading);
    return strdup (value);
}

/*
 * Return WeeChat info "weechat_headless".
 */

char *
plugin_api_info_weechat_headless_cb (const void *pointer, void *data,
                                     const char *info_name,
                                     const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", weechat_headless);
    return strdup (value);
}

/*
 * Return WeeChat info "weechat_daemon".
 */

char *
plugin_api_info_weechat_daemon_cb (const void *pointer, void *data,
                                   const char *info_name,
                                   const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", weechat_daemon);
    return strdup (value);
}

/*
 * Return WeeChat info "auto_connect".
 */

char *
plugin_api_info_auto_connect_cb (const void *pointer, void *data,
                                 const char *info_name,
                                 const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", weechat_auto_connect);
    return strdup (value);
}

/*
 * Return WeeChat info "auto_load_scripts".
 */

char *
plugin_api_info_auto_load_scripts_cb (const void *pointer, void *data,
                                      const char *info_name,
                                      const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", weechat_auto_load_scripts);
    return strdup (value);
}

/*
 * Return WeeChat info "buffer".
 */

char *
plugin_api_info_buffer_cb (const void *pointer, void *data,
                           const char *info_name,
                           const char *arguments)
{
    struct t_gui_buffer *ptr_buffer;
    char value[64];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    if (!arguments || !arguments[0])
        return NULL;

    ptr_buffer = gui_buffer_search_by_full_name (arguments);
    if (!ptr_buffer)
        return NULL;

    snprintf (value, sizeof (value), "0x%lx", (unsigned long)ptr_buffer);
    return strdup (value);
}

/*
 * Return WeeChat info "charset_terminal".
 */

char *
plugin_api_info_charset_terminal_cb (const void *pointer, void *data,
                                     const char *info_name,
                                     const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return (weechat_local_charset) ? strdup (weechat_local_charset) : NULL;
}

/*
 * Return WeeChat info "charset_internal".
 */

char *
plugin_api_info_charset_internal_cb (const void *pointer, void *data,
                                     const char *info_name,
                                     const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (WEECHAT_INTERNAL_CHARSET);
}

/*
 * Return WeeChat info "locale".
 */

char *
plugin_api_info_locale_cb (const void *pointer, void *data,
                           const char *info_name,
                           const char *arguments)
{
    char *locale;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    locale = setlocale (LC_MESSAGES, NULL);
    return (locale) ? strdup (locale) : NULL;
}

/*
 * Return WeeChat info "language".
 */

char *
plugin_api_info_language_cb (const void *pointer, void *data,
                             const char *info_name,
                             const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return util_get_language ();
}

/*
 * Return WeeChat info "inactivity".
 */

char *
plugin_api_info_inactivity_cb (const void *pointer, void *data,
                               const char *info_name,
                               const char *arguments)
{
    time_t inactivity;
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    if (gui_key_last_activity_time == 0)
        inactivity = 0;
    else
        inactivity = time (NULL) - gui_key_last_activity_time;

    snprintf (value, sizeof (value), "%lld", (long long)inactivity);

    return strdup (value);
}

/*
 * Return WeeChat info "filters_enabled".
 */

char *
plugin_api_info_filters_enabled_cb (const void *pointer, void *data,
                                    const char *info_name,
                                    const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", gui_filters_enabled);
    return strdup (value);
}

/*
 * Return WeeChat info "cursor_mode".
 */

char *
plugin_api_info_cursor_mode_cb (const void *pointer, void *data,
                                const char *info_name,
                                const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", gui_cursor_mode);
    return strdup (value);
}

/*
 * Return WeeChat info "mouse".
 */

char *
plugin_api_info_mouse_cb (const void *pointer, void *data,
                          const char *info_name,
                          const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", gui_mouse_enabled);
    return strdup (value);
}

/*
 * Return WeeChat info "term_width".
 */

char *
plugin_api_info_term_width_cb (const void *pointer, void *data,
                               const char *info_name,
                               const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", gui_window_get_width ());
    return strdup (value);
}

/*
 * Return WeeChat info "term_height".
 */

char *
plugin_api_info_term_height_cb (const void *pointer, void *data,
                                const char *info_name,
                                const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", gui_window_get_height ());
    return strdup (value);
}

/*
 * Return WeeChat info "term_colors".
 */

char *
plugin_api_info_term_colors_cb (const void *pointer, void *data,
                                const char *info_name,
                                const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", gui_color_get_term_colors ());
    return strdup (value);
}

/*
 * Return WeeChat info "term_color_pairs".
 */

char *
plugin_api_info_term_color_pairs_cb (const void *pointer, void *data,
                                     const char *info_name,
                                     const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    snprintf (value, sizeof (value), "%d", gui_color_get_term_color_pairs ());
    return strdup (value);
}

/*
 * Return WeeChat info "color_ansi_regex".
 */

char *
plugin_api_info_color_ansi_regex_cb (const void *pointer, void *data,
                                     const char *info_name,
                                     const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) arguments;

    return strdup (GUI_COLOR_REGEX_ANSI_DECODE);
}

/*
 * Return WeeChat info "color_term2rgb".
 */

char *
plugin_api_info_color_term2rgb_cb (const void *pointer, void *data,
                                   const char *info_name,
                                   const char *arguments)
{
    char value[32];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    if (!arguments || !arguments[0])
        return NULL;

    snprintf (value, sizeof (value),
              "%d",
              gui_color_convert_term_to_rgb (atoi (arguments)));
    return strdup (value);
}

/*
 * Return WeeChat info "color_rgb2term".
 */

char *
plugin_api_info_color_rgb2term_cb (const void *pointer, void *data,
                                   const char *info_name,
                                   const char *arguments)
{
    const char *pos;
    char value[32], *color;
    int rgb, limit;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    if (!arguments || !arguments[0])
        return NULL;

    limit = 256;
    pos = strchr (arguments, ',');
    if (pos)
    {
        color = string_strndup (arguments, pos - arguments);
        if (!color)
            return NULL;
        rgb = atoi (color);
        limit = atoi (pos + 1);
        free (color);
    }
    else
    {
        rgb = atoi (arguments);
    }

    snprintf (value, sizeof (value),
              "%d",
              gui_color_convert_rgb_to_term (rgb, limit));

    return strdup (value);
}

/*
 * Return nick color code for a nickname.
 */

char *
plugin_api_info_nick_color_cb (const void *pointer, void *data,
                               const char *info_name,
                               const char *arguments)
{
    char **items, *result;
    int num_items;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    items = string_split (arguments, ";", NULL, 0, 2, &num_items);

    result = gui_nick_find_color (
        (num_items >= 1) ? items[0] : NULL,
        -1,
        (num_items >= 2) ? items[1] : NULL);

    string_free_split (items);

    return result;
}

/*
 * Return nick color name for a nickname.
 */

char *
plugin_api_info_nick_color_name_cb (const void *pointer, void *data,
                                    const char *info_name,
                                    const char *arguments)
{
    char **items, *result;
    int num_items;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    items = string_split (arguments, ";", NULL, 0, 2, &num_items);

    result = gui_nick_find_color_name (
        (num_items >= 1) ? items[0] : NULL,
        -1,
        (num_items >= 2) ? items[1] : NULL);

    string_free_split (items);

    return result;
}

/*
 * Return nick color code for a nickname (case ignored using a range of chars).
 */

char *
plugin_api_info_nick_color_ignore_case_cb (const void *pointer, void *data,
                                           const char *info_name,
                                           const char *arguments)
{
    char **items, *result;
    int num_items, case_range, number;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    items = string_split (arguments, ";", NULL, 0, 3, &num_items);

    case_range = -1;
    if (num_items >= 2)
    {
        if (util_parse_int (items[1], 10, &number))
            case_range = number;
    }

    result = gui_nick_find_color (
        (num_items >= 1) ? items[0] : NULL,
        case_range,
        (num_items >= 3) ? items[2] : NULL);

    string_free_split (items);

    return result;
}

/*
 * Return nick color name for a nickname (case ignored using a range of chars).
 */

char *
plugin_api_info_nick_color_name_ignore_case_cb (const void *pointer, void *data,
                                                const char *info_name,
                                                const char *arguments)
{
    char **items, *result;
    int num_items, case_range, number;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    items = string_split (arguments, ";", NULL, 0, 3, &num_items);

    case_range = -1;
    if (num_items >= 2)
    {
        if (util_parse_int (items[1], 10, &number))
            case_range = number;
    }

    result = gui_nick_find_color_name (
        (num_items >= 1) ? items[0] : NULL,
        case_range,
        (num_items >= 3) ? items[2] : NULL);

    string_free_split (items);

    return result;
}

/*
 * Return uptime according to the start date and arguments.
 */

char *
plugin_api_info_build_uptime (time_t start_time, const char *arguments)
{
    char value[128];
    time_t total_seconds;
    int days, hours, minutes, seconds;

    if (!arguments || !arguments[0])
    {
        /* Return uptime with format: "days:hh:mm:ss". */
        util_get_time_diff (start_time, time (NULL),
                            NULL, &days, &hours, &minutes, &seconds);
        snprintf (value, sizeof (value), "%d:%02d:%02d:%02d",
                  days, hours, minutes, seconds);
        return strdup (value);
    }

    if (strcmp (arguments, "days") == 0)
    {
        /* Return the number of days. */
        util_get_time_diff (start_time, time (NULL),
                            NULL, &days, NULL, NULL, NULL);
        snprintf (value, sizeof (value), "%d", days);
        return strdup (value);
    }

    if (strcmp (arguments, "seconds") == 0)
    {
        /* Return the number of seconds. */
        util_get_time_diff (start_time, time (NULL),
                            &total_seconds, NULL, NULL, NULL, NULL);
        snprintf (value, sizeof (value), "%lld", (long long)total_seconds);
        return strdup (value);
    }

    return NULL;
}

/*
 * Return WeeChat info "uptime".
 */

char *
plugin_api_info_uptime_cb (const void *pointer, void *data,
                           const char *info_name,
                           const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    return plugin_api_info_build_uptime (weechat_first_start_time, arguments);
}

/*
 * Return WeeChat info "uptime_current" (current run: from last start,
 * upgrades are ignored).
 */

char *
plugin_api_info_uptime_current_cb (const void *pointer, void *data,
                                   const char *info_name,
                                   const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    return plugin_api_info_build_uptime (
        weechat_current_start_timeval.tv_sec,
        arguments);
}

/*
 * Return WeeChat info "totp_generate": generates a Time-based One-Time
 * Password (TOTP).
 *
 * Arguments: "secret,timestamp,digits" (timestamp and digits are optional).
 */

char *
plugin_api_info_totp_generate_cb (const void *pointer, void *data,
                                  const char *info_name,
                                  const char *arguments)
{
    char **argv, *ptr_secret, *totp;
    int argc, digits, number_int;
    long long number_longlong;
    time_t totp_time;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    argv = NULL;
    totp = NULL;

    if (!arguments || !arguments[0])
        goto error;

    argv = string_split (arguments, ",", NULL,
                         WEECHAT_STRING_SPLIT_STRIP_LEFT
                         | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                         | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                         0, &argc);
    if (!argv || (argc < 1))
        goto error;

    ptr_secret = argv[0];
    totp_time = 0;
    digits = 6;

    if (argc > 1)
    {
        if (!util_parse_longlong (argv[1], 10, &number_longlong) || (number_longlong < 0))
            goto error;
        totp_time = (time_t)number_longlong;
    }
    if (argc > 2)
    {
        if (!util_parse_int (argv[2], 10, &number_int) || (number_int < 0))
            goto error;
        digits = number_int;
    }

    totp = weecrypto_totp_generate (ptr_secret, totp_time, digits);
    if (!totp)
        goto error;

    string_free_split (argv);

    return totp;

error:
    string_free_split (argv);
    free (totp);
    return NULL;
}

/*
 * Return WeeChat info "totp_validate": validates a Time-based One-Time
 * Password (TOTP).
 *
 * Arguments: "secret,otp,timestamp,window,digits" (timestamp, window and
 * digits are optional).
 */

char *
plugin_api_info_totp_validate_cb (const void *pointer, void *data,
                                  const char *info_name,
                                  const char *arguments)
{
    char value[16], **argv, *ptr_secret, *ptr_otp;
    int argc, window, digits, rc, number_int;
    long long number_longlong;
    time_t totp_time;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    argv = NULL;

    if (!arguments || !arguments[0])
        goto error;

    argv = string_split (arguments, ",", NULL,
                         WEECHAT_STRING_SPLIT_STRIP_LEFT
                         | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                         | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                         0, &argc);
    if (!argv || (argc < 2))
        goto error;

    ptr_secret = argv[0];
    ptr_otp = argv[1];
    totp_time = 0;
    window = 0;
    digits = 6;

    if (argc > 2)
    {
        if (!util_parse_longlong (argv[2], 10, &number_longlong) || (number_longlong < 0))
            goto error;
        totp_time = (time_t)number_longlong;
    }
    if (argc > 3)
    {
        if (!util_parse_int (argv[3], 10, &number_int) || (number_int < 0))
            goto error;
        window = number_int;
    }
    if (argc > 4)
    {
        if (!util_parse_int (argv[4], 10, &number_int) || (number_int < 0))
            goto error;
        digits = number_int;
    }

    rc = weecrypto_totp_validate (ptr_secret, totp_time, window, digits,
                                  ptr_otp);

    snprintf (value, sizeof (value), "%d", rc);

    string_free_split (argv);

    return strdup (value);

error:
    string_free_split (argv);
    return NULL;
}

/*
 * Return WeeChat info "plugin_loaded".
 */

char *
plugin_api_info_plugin_loaded_cb (const void *pointer, void *data,
                                  const char *info_name,
                                  const char *arguments)
{
    struct t_weechat_plugin *ptr_plugin;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    if (!arguments || !arguments[0])
        return NULL;

    for (ptr_plugin = weechat_plugins; ptr_plugin;
         ptr_plugin = ptr_plugin->next_plugin)
    {
        if (strcmp (ptr_plugin->name, arguments) == 0)
        {
            /* Plugin is loaded. */
            return strdup ("1");
        }
    }

    /* Plugin is not loaded. */
    return NULL;
}

/*
 * Return WeeChat info "window".
 */

char *
plugin_api_info_window_cb (const void *pointer, void *data,
                           const char *info_name,
                           const char *arguments)
{
    struct t_gui_window *ptr_window;
    int number;
    char value[64];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    if (!arguments || !arguments[0])
        return NULL;

    if (!util_parse_int (arguments, 10, &number))
        return NULL;

    ptr_window = gui_window_search_by_number (number);
    if (!ptr_window)
        return NULL;

    snprintf (value, sizeof (value), "0x%lx", (unsigned long)ptr_window);
    return strdup (value);
}

/*
 * Return WeeChat info "command_format_help".
 */

char *
plugin_api_info_command_format_help_cb (const void *pointer, void *data,
                                        const char *info_name,
                                        const char *arguments)
{
    struct t_weechat_plugin *ptr_plugin;
    struct t_hook *ptr_hook;
    const char *pos;
    char *plugin_name;
    int is_core;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    if (!arguments || !arguments[0])
        return NULL;

    pos = strchr (arguments, ',');
    if (!pos)
        return NULL;

    plugin_name = string_strndup (arguments, pos - arguments);
    if (!plugin_name)
        return NULL;
    is_core = (strcmp (plugin_name, PLUGIN_CORE) == 0);
    ptr_plugin = (is_core) ? NULL : plugin_search (plugin_name);
    free (plugin_name);
    if (!is_core && !ptr_plugin)
        return NULL;

    ptr_hook = hook_command_search (ptr_plugin, pos + 1);
    if (!ptr_hook)
        return NULL;

    return hook_command_format_help (ptr_hook);
}

/*
 * Return secured data hashtable.
 */

struct t_hashtable *
plugin_api_info_hashtable_secured_data_cb (const void *pointer, void *data,
                                           const char *info_name,
                                           struct t_hashtable *hashtable)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) hashtable;

    return hashtable_dup (secure_hashtable_data);
}

/*
 * Return WeeChat infolist "bar".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_bar_cb (const void *pointer, void *data,
                            const char *infolist_name,
                            void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_bar *ptr_bar;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid bar pointer ? */
    if (obj_pointer && (!gui_bar_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (obj_pointer)
    {
        /* Build list with only one bar. */
        if (!gui_bar_add_to_infolist (ptr_infolist, obj_pointer))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
        return ptr_infolist;
    }
    else
    {
        /* Build list with all bars matching arguments. */
        for (ptr_bar = gui_bars; ptr_bar; ptr_bar = ptr_bar->next_bar)
        {
            if (!arguments || !arguments[0]
                || string_match (ptr_bar->name, arguments, 1))
            {
                if (!gui_bar_add_to_infolist (ptr_infolist, ptr_bar))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
        }
        return ptr_infolist;
    }

    return NULL;
}

/*
 * Return WeeChat infolist "bar_item".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_bar_item_cb (const void *pointer, void *data,
                                 const char *infolist_name,
                                 void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_bar_item *ptr_bar_item;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid bar item pointer ? */
    if (obj_pointer && (!gui_bar_item_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (obj_pointer)
    {
        /* Build list with only one bar item. */
        if (!gui_bar_item_add_to_infolist (ptr_infolist, obj_pointer))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
        return ptr_infolist;
    }
    else
    {
        /* Build list with all bar items matching arguments. */
        for (ptr_bar_item = gui_bar_items; ptr_bar_item;
             ptr_bar_item = ptr_bar_item->next_item)
        {
            if (!arguments || !arguments[0]
                || string_match (ptr_bar_item->name, arguments, 1))
            {
                if (!gui_bar_item_add_to_infolist (ptr_infolist, ptr_bar_item))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
        }
        return ptr_infolist;
    }

    return NULL;
}

/*
 * Return WeeChat infolist "bar_window".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_bar_window_cb (const void *pointer, void *data,
                                   const char *infolist_name,
                                   void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_bar *ptr_bar;
    struct t_gui_bar_window *ptr_bar_window;
    struct t_gui_window *ptr_window;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) arguments;

    /* Invalid bar window pointer ? */
    if (obj_pointer && (!gui_bar_window_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (obj_pointer)
    {
        /* Build list with only one bar window. */
        if (!gui_bar_window_add_to_infolist (ptr_infolist, obj_pointer))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
        return ptr_infolist;
    }
    else
    {
        /* Build list with all bar windows (from root and window bars). */
        for (ptr_bar = gui_bars; ptr_bar; ptr_bar = ptr_bar->next_bar)
        {
            if (ptr_bar->bar_window)
            {
                if (!gui_bar_window_add_to_infolist (ptr_infolist, ptr_bar->bar_window))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
        }
        for (ptr_window = gui_windows; ptr_window;
             ptr_window = ptr_window->next_window)
        {
            for (ptr_bar_window = ptr_window->bar_windows;
                 ptr_bar_window;
                 ptr_bar_window = ptr_bar_window->next_bar_window)
            {
                if (!gui_bar_window_add_to_infolist (ptr_infolist, ptr_bar_window))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
        }
        return ptr_infolist;
    }

    return NULL;
}

/*
 * Return WeeChat infolist "buffer".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_buffer_cb (const void *pointer, void *data,
                               const char *infolist_name,
                               void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_buffer *ptr_buffer;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid buffer pointer ? */
    if (obj_pointer && (!gui_buffer_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (obj_pointer)
    {
        /* Build list with only one buffer. */
        if (!gui_buffer_add_to_infolist (ptr_infolist, obj_pointer))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
        return ptr_infolist;
    }
    else
    {
        /* Build list with all buffers matching arguments. */
        for (ptr_buffer = gui_buffers; ptr_buffer;
             ptr_buffer = ptr_buffer->next_buffer)
        {
            if (!arguments || !arguments[0]
                || string_match (ptr_buffer->full_name, arguments, 1))
            {
                if (!gui_buffer_add_to_infolist (ptr_infolist, ptr_buffer))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
        }
        return ptr_infolist;
    }

    return NULL;
}

/*
 * Return WeeChat infolist "buffer_lines".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_buffer_lines_cb (const void *pointer, void *data,
                                     const char *infolist_name,
                                     void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_line *ptr_line;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) arguments;

    if (!obj_pointer)
        obj_pointer = gui_buffers;
    else
    {
        /* Invalid buffer pointer ? */
        if (!gui_buffer_valid (obj_pointer))
            return NULL;
    }

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    for (ptr_line = ((struct t_gui_buffer *)obj_pointer)->own_lines->first_line;
         ptr_line; ptr_line = ptr_line->next_line)
    {
        if (!gui_line_add_to_infolist (ptr_infolist,
                                       ((struct t_gui_buffer *)obj_pointer)->own_lines,
                                       ptr_line))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "filter".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_filter_cb (const void *pointer, void *data,
                               const char *infolist_name,
                               void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_filter *ptr_filter;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) obj_pointer;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    for (ptr_filter = gui_filters; ptr_filter;
         ptr_filter = ptr_filter->next_filter)
    {
        if (!arguments || !arguments[0]
            || string_match (ptr_filter->name, arguments, 1))
        {
            if (!gui_filter_add_to_infolist (ptr_infolist, ptr_filter))
            {
                infolist_free (ptr_infolist);
                return NULL;
            }
        }
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "history".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_history_cb (const void *pointer, void *data,
                                const char *infolist_name,
                                void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_history *ptr_history;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) arguments;

    /* Invalid buffer pointer ? */
    if (obj_pointer && (!gui_buffer_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    for (ptr_history = (obj_pointer) ?
             ((struct t_gui_buffer *)obj_pointer)->history : gui_history;
         ptr_history; ptr_history = ptr_history->next_history)
    {
        if (!gui_history_add_to_infolist (ptr_infolist, ptr_history))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "hook".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_hook_cb (const void *pointer, void *data,
                             const char *infolist_name,
                             void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid hook pointer ? */
    if (obj_pointer && !hook_valid (obj_pointer))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (!hook_add_to_infolist (ptr_infolist, obj_pointer, arguments))
    {
        infolist_free (ptr_infolist);
        return NULL;
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "hotlist".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_hotlist_cb (const void *pointer, void *data,
                                const char *infolist_name,
                                void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_hotlist *ptr_hotlist;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) obj_pointer;
    (void) arguments;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    for (ptr_hotlist = gui_hotlist; ptr_hotlist;
         ptr_hotlist = ptr_hotlist->next_hotlist)
    {
        if (!gui_hotlist_add_to_infolist (ptr_infolist, ptr_hotlist))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "key".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_key_cb (const void *pointer, void *data,
                            const char *infolist_name,
                            void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_key *ptr_key;
    int context;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) obj_pointer;

    if (arguments && arguments[0])
        context = gui_key_search_context (arguments);
    else
        context = GUI_KEY_CONTEXT_DEFAULT;
    if (context < 0)
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    for (ptr_key = gui_keys[context]; ptr_key;
         ptr_key = ptr_key->next_key)
    {
        if (!gui_key_add_to_infolist (ptr_infolist, ptr_key))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "layout".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_layout_cb (const void *pointer, void *data,
                               const char *infolist_name,
                               void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_layout *ptr_layout;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) obj_pointer;
    (void) arguments;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    for (ptr_layout = gui_layouts; ptr_layout;
         ptr_layout = ptr_layout->next_layout)
    {
        if (!gui_layout_add_to_infolist (ptr_infolist,ptr_layout))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "nicklist".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_nicklist_cb (const void *pointer, void *data,
                                 const char *infolist_name,
                                 void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid buffer pointer ? */
    if (!obj_pointer || (!gui_buffer_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (!gui_nicklist_add_to_infolist (ptr_infolist, obj_pointer, arguments))
    {
        infolist_free (ptr_infolist);
        return NULL;
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "option".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_option_cb (const void *pointer, void *data,
                               const char *infolist_name,
                               void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) obj_pointer;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (!config_file_add_to_infolist (ptr_infolist, arguments))
    {
        infolist_free (ptr_infolist);
        return NULL;
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "plugin".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_plugin_cb (const void *pointer, void *data,
                               const char *infolist_name,
                               void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_weechat_plugin *ptr_plugin;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid plugin pointer ? */
    if (obj_pointer && (!plugin_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (obj_pointer)
    {
        /* Build list with only one plugin. */
        if (!plugin_add_to_infolist (ptr_infolist, obj_pointer))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
        return ptr_infolist;
    }
    else
    {
        /* Build list with all plugins matching arguments. */
        for (ptr_plugin = weechat_plugins; ptr_plugin;
             ptr_plugin = ptr_plugin->next_plugin)
        {
            if (!arguments || !arguments[0]
                || string_match (ptr_plugin->name, arguments, 1))
            {
                if (!plugin_add_to_infolist (ptr_infolist, ptr_plugin))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
        }
        return ptr_infolist;
    }

    return NULL;
}

/*
 * Return WeeChat infolist "proxy".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_proxy_cb (const void *pointer, void *data,
                              const char *infolist_name,
                              void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_proxy *ptr_proxy;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid proxy pointer ? */
    if (obj_pointer && (!proxy_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (obj_pointer)
    {
        /* Build list with only one proxy. */
        if (!proxy_add_to_infolist (ptr_infolist, obj_pointer))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
        return ptr_infolist;
    }
    else
    {
        /* Build list with all proxies matching arguments. */
        for (ptr_proxy = weechat_proxies; ptr_proxy;
             ptr_proxy = ptr_proxy->next_proxy)
        {
            if (!arguments || !arguments[0]
                || string_match (ptr_proxy->name, arguments, 1))
            {
                if (!proxy_add_to_infolist (ptr_infolist, ptr_proxy))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
        }
        return ptr_infolist;
    }

    return NULL;
}

/*
 * Return WeeChat infolist "url_options".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_url_options_cb (const void *pointer, void *data,
                                    const char *infolist_name,
                                    void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    int i;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;
    (void) obj_pointer;
    (void) arguments;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    for (i = 0; url_options[i].name; i++)
    {
        if (!weeurl_option_add_to_infolist (ptr_infolist, &url_options[i]))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
    }
    return ptr_infolist;
}

/*
 * Return WeeChat infolist "window".
 *
 * Note: result must be freed after use with function weechat_infolist_free().
 */

struct t_infolist *
plugin_api_infolist_window_cb (const void *pointer, void *data,
                               const char *infolist_name,
                               void *obj_pointer, const char *arguments)
{
    struct t_infolist *ptr_infolist;
    struct t_gui_window *ptr_window;
    int number;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) infolist_name;

    /* Invalid window pointer ? */
    if (obj_pointer && (!gui_window_valid (obj_pointer)))
        return NULL;

    ptr_infolist = infolist_new (NULL);
    if (!ptr_infolist)
        return NULL;

    if (obj_pointer)
    {
        /* Build list with only one window. */
        if (!gui_window_add_to_infolist (ptr_infolist, obj_pointer))
        {
            infolist_free (ptr_infolist);
            return NULL;
        }
        return ptr_infolist;
    }
    else
    {
        if (arguments && arguments[0])
        {
            if ((string_strcasecmp (arguments, "current") == 0))
            {
                if (gui_current_window)
                {
                    if (!gui_window_add_to_infolist (ptr_infolist,
                                                     gui_current_window))
                    {
                        infolist_free (ptr_infolist);
                        return NULL;
                    }
                    return ptr_infolist;
                }
                return NULL;
            }
            /* Check if argument is a window number. */
            if (util_parse_int (arguments, 10, &number))
            {
                ptr_window = gui_window_search_by_number (number);
                if (ptr_window)
                {
                    if (!gui_window_add_to_infolist (ptr_infolist,
                                                     ptr_window))
                    {
                        infolist_free (ptr_infolist);
                        return NULL;
                    }
                    return ptr_infolist;
                }
            }
            return NULL;
        }
        else
        {
            /* Build list with all windows. */
            for (ptr_window = gui_windows; ptr_window;
                 ptr_window = ptr_window->next_window)
            {
                if (!gui_window_add_to_infolist (ptr_infolist,
                                                 ptr_window))
                {
                    infolist_free (ptr_infolist);
                    return NULL;
                }
            }
            return ptr_infolist;
        }
    }

    return NULL;
}

/*
 * Initialize info/infolist plugin API.
 */

void
plugin_api_info_init (void)
{
    /* WeeChat core info hooks */
    hook_info (NULL, "version",
               N_("WeeChat version"),
               NULL, &plugin_api_info_version_cb, NULL, NULL);
    hook_info (NULL, "version_number",
               N_("WeeChat version (as number)"),
               N_("version (optional, by default the version of the running "
                  "WeeChat is returned)"),
               &plugin_api_info_version_number_cb, NULL, NULL);
    hook_info (NULL, "version_git",
               N_("WeeChat git version (output of command \"git describe\" "
                  "for a development version only, empty for a stable "
                  "release)"),
               NULL, &plugin_api_info_version_git_cb, NULL, NULL);
    hook_info (NULL, "date",
               N_("WeeChat compilation date/time"),
               NULL, &plugin_api_info_date_cb, NULL, NULL);
    hook_info (NULL, "pid",
               N_("WeeChat PID (process ID)"),
               NULL, &plugin_api_info_pid_cb, NULL, NULL);
    hook_info (NULL, "dir_separator",
               N_("directory separator"),
               NULL, &plugin_api_info_dir_separator_cb, NULL, NULL);
    hook_info (NULL, "weechat_dir",
               N_("WeeChat directory "
                  "(*deprecated* since version 3.2, replaced by "
                  "\"weechat_config_dir\", \"weechat_data_dir\", "
                  "\"weechat_state_dir\" , \"weechat_cache_dir\" "
                  "and \"weechat_runtime_dir\")"),
               NULL, &plugin_api_info_weechat_data_dir_cb, NULL, NULL);
    hook_info (NULL, "weechat_config_dir",
               N_("WeeChat config directory"),
               NULL, &plugin_api_info_weechat_config_dir_cb, NULL, NULL);
    hook_info (NULL, "weechat_data_dir",
               N_("WeeChat data directory"),
               NULL, &plugin_api_info_weechat_data_dir_cb, NULL, NULL);
    hook_info (NULL, "weechat_state_dir",
               N_("WeeChat state directory"),
               NULL, &plugin_api_info_weechat_state_dir_cb, NULL, NULL);
    hook_info (NULL, "weechat_cache_dir",
               N_("WeeChat cache directory"),
               NULL, &plugin_api_info_weechat_cache_dir_cb, NULL, NULL);
    hook_info (NULL, "weechat_runtime_dir",
               N_("WeeChat runtime directory"),
               NULL, &plugin_api_info_weechat_runtime_dir_cb, NULL, NULL);
    hook_info (NULL, "weechat_libdir",
               N_("WeeChat \"lib\" directory"),
               NULL, &plugin_api_info_weechat_libdir_cb, NULL, NULL);
    hook_info (NULL, "weechat_sharedir",
               N_("WeeChat \"share\" directory"),
               NULL, &plugin_api_info_weechat_sharedir_cb, NULL, NULL);
    hook_info (NULL, "weechat_localedir",
               N_("WeeChat \"locale\" directory"),
               NULL, &plugin_api_info_weechat_localedir_cb, NULL, NULL);
    hook_info (NULL, "weechat_site",
               N_("WeeChat site"),
               NULL, &plugin_api_info_weechat_site_cb, NULL, NULL);
    hook_info (NULL, "weechat_site_download",
               N_("WeeChat site, download page"),
               NULL, &plugin_api_info_weechat_site_download_cb, NULL, NULL);
    hook_info (NULL, "weechat_upgrading",
               N_("1 if WeeChat is upgrading (command `/upgrade`)"),
               NULL, &plugin_api_info_weechat_upgrading_cb, NULL, NULL);
    hook_info (NULL, "weechat_headless",
               N_("1 if WeeChat is running headless"),
               NULL, &plugin_api_info_weechat_headless_cb, NULL, NULL);
    hook_info (NULL, "weechat_daemon",
               N_("1 if WeeChat is running in daemon mode "
                  "(headless, in background)"),
               NULL, &plugin_api_info_weechat_daemon_cb, NULL, NULL);
    hook_info (NULL, "auto_connect",
               N_("1 if automatic connection to servers is enabled, "
                  "0 if it has been disabled by the user "
                  "(option \"-a\" or \"--no-connect\")"),
               NULL, &plugin_api_info_auto_connect_cb, NULL, NULL);
    hook_info (NULL, "auto_load_scripts",
               N_("1 if scripts are automatically loaded, "
                  "0 if the auto-load has been disabled by the user "
                  "(option \"-s\" or \"--no-script\")"),
               NULL, &plugin_api_info_auto_load_scripts_cb, NULL, NULL);
    hook_info (NULL, "buffer",
               N_("buffer pointer"),
               N_("buffer full name"),
               &plugin_api_info_buffer_cb, NULL, NULL);
    hook_info (NULL, "charset_terminal",
               N_("terminal charset"),
               NULL, &plugin_api_info_charset_terminal_cb, NULL, NULL);
    hook_info (NULL, "charset_internal",
               N_("WeeChat internal charset"),
               NULL, &plugin_api_info_charset_internal_cb, NULL, NULL);
    hook_info (NULL, "locale",
               N_("locale used for translating messages"),
               NULL, &plugin_api_info_locale_cb, NULL, NULL);
    hook_info (NULL, "language",
               N_("language of translated messages (for example \"fr\" "
                  "or \"pt_BR\"), \"en\" if messages are not translated"),
               NULL, &plugin_api_info_language_cb, NULL, NULL);
    hook_info (NULL, "inactivity",
               N_("keyboard inactivity (seconds)"),
               NULL, &plugin_api_info_inactivity_cb, NULL, NULL);
    hook_info (NULL, "filters_enabled",
               N_("1 if filters are enabled"),
               NULL, &plugin_api_info_filters_enabled_cb, NULL, NULL);
    hook_info (NULL, "cursor_mode",
               N_("1 if cursor mode is enabled"),
               NULL, &plugin_api_info_cursor_mode_cb, NULL, NULL);
    hook_info (NULL, "mouse",
               N_("1 if mouse is enabled"),
               NULL, &plugin_api_info_mouse_cb, NULL, NULL);
    hook_info (NULL, "term_width",
               N_("width of terminal"),
               NULL, &plugin_api_info_term_width_cb, NULL, NULL);
    hook_info (NULL, "term_height",
               N_("height of terminal"),
               NULL, &plugin_api_info_term_height_cb, NULL, NULL);
    hook_info (NULL, "term_colors",
               N_("number of colors supported in terminal"),
               NULL, &plugin_api_info_term_colors_cb, NULL, NULL);
    hook_info (NULL, "term_color_pairs",
               N_("number of color pairs supported in terminal"),
               NULL, &plugin_api_info_term_color_pairs_cb, NULL, NULL);
    hook_info (NULL, "color_ansi_regex",
               N_("POSIX extended regular expression to search ANSI escape "
                  "codes"),
               NULL, &plugin_api_info_color_ansi_regex_cb, NULL, NULL);
    hook_info (NULL, "color_term2rgb",
               N_("terminal color (0-255) converted to RGB color"),
               N_("color (terminal color: 0-255)"),
               &plugin_api_info_color_term2rgb_cb, NULL, NULL);
    hook_info (NULL, "color_rgb2term",
               N_("RGB color converted to terminal color (0-255)"),
               N_("rgb,limit (limit is optional and is set to 256 by default)"),
               &plugin_api_info_color_rgb2term_cb, NULL, NULL);
    hook_info (NULL, "nick_color",
               N_("get nick color code"),
               N_("nickname;colors (colors is an optional comma-separated "
                  "list of colors to use; background is allowed for a color "
                  "with format text:background; if colors is present, WeeChat "
                  "options with nick colors and forced nick colors are "
                  "ignored)"),
               &plugin_api_info_nick_color_cb, NULL, NULL);
    hook_info (NULL, "nick_color_name",
               N_("get nick color name"),
               N_("nickname;colors (colors is an optional comma-separated "
                  "list of colors to use; background is allowed for a color "
                  "with format text:background; if colors is present, WeeChat "
                  "options with nick colors and forced nick colors are "
                  "ignored)"),
               &plugin_api_info_nick_color_name_cb, NULL, NULL);
    hook_info (NULL, "nick_color_ignore_case",
               N_("get nick color code, ignoring case"),
               N_("nickname;range;colors (range is a number of chars (see "
                  "function strcasecmp_range, 0 = convert to lower case without "
                   "using a range), colors is an optional comma-separated list "
                  "of colors to use; background is allowed for a color with "
                  "format text:background; if colors is present, WeeChat "
                  "options with nick colors and forced nick colors are "
                  "ignored)"),
               &plugin_api_info_nick_color_ignore_case_cb, NULL, NULL);
    hook_info (NULL, "nick_color_name_ignore_case",
               N_("get nick color name, ignoring case"),
               N_("nickname;range;colors (range is a number of chars (see "
                  "function strcasecmp_range, 0 = convert to lower case without "
                   "using a range), colors is an optional comma-separated list "
                  "of colors to use; background is allowed for a color with "
                  "format text:background; if colors is present, WeeChat "
                  "options with nick colors and forced nick colors are "
                  "ignored)"),
               &plugin_api_info_nick_color_name_ignore_case_cb, NULL, NULL);
    hook_info (NULL, "uptime",
               N_("WeeChat uptime (format: \"days:hh:mm:ss\")"),
               N_("\"days\" (number of days) or \"seconds\" (number of "
                  "seconds) (optional)"),
               &plugin_api_info_uptime_cb, NULL, NULL);
    hook_info (NULL, "uptime_current",
               N_("WeeChat uptime for the current process only (upgrades with "
                  "/upgrade command are ignored) (format: \"days:hh:mm:ss\")"),
               N_("\"days\" (number of days) or \"seconds\" (number of "
                  "seconds) (optional)"),
               &plugin_api_info_uptime_current_cb, NULL, NULL);
    hook_info (NULL, "totp_generate",
               N_("generate a Time-based One-Time Password (TOTP)"),
               N_("secret (in base32), timestamp (optional, current time by "
                  "default), number of digits (optional, between 4 and 10, "
                  "6 by default)"),
               &plugin_api_info_totp_generate_cb, NULL, NULL);
    hook_info (NULL, "totp_validate",
               N_("validate a Time-based One-Time Password (TOTP): 1 if TOTP "
                  "is correct, otherwise 0"),
               N_("secret (in base32), one-time password, "
                  "timestamp (optional, current time by default), number of "
                  "passwords before/after to test (optional, 0 by default), "
                  "number of digits (optional, between 4 and 10, 6 by "
                  "default)"),
               &plugin_api_info_totp_validate_cb, NULL, NULL);
    hook_info (NULL, "plugin_loaded",
               N_("1 if plugin is loaded"),
               N_("plugin name"),
               &plugin_api_info_plugin_loaded_cb, NULL, NULL);
    hook_info (NULL, "window",
               N_("window pointer"),
               N_("window number"),
               &plugin_api_info_window_cb, NULL, NULL);
    hook_info (NULL, "command_format_help",
               N_("help on the command (for display)"),
               N_("plugin,command (plugin is the name of plugin: core, irc, "
                  "etc.; command is the name of command without \"/\")"),
               &plugin_api_info_command_format_help_cb, NULL, NULL);

    /* WeeChat core info_hashtable hooks */
    hook_info_hashtable (NULL,
        "focus_info",
        N_("get focus info"),
        /* TRANSLATORS: please do not translate key names (enclosed by quotes). */
        N_("\"x\": x coordinate (string with integer >= 0), "
           "\"y\": y coordinate (string with integer >= 0)"),
        N_("see function \"hook_focus\" in Plugin API reference"),
        &gui_focus_info_hashtable_gui_focus_info_cb, NULL, NULL);
    /* Info (hashtable) with the secured data */
    hook_info_hashtable (
        NULL,
        "secured_data",
        N_("secured data"),
        NULL,
        N_("secured data: names and values (be careful: the values are "
           "sensitive data: do NOT print/log them anywhere)"),
        &plugin_api_info_hashtable_secured_data_cb, NULL, NULL);

    /* WeeChat core infolist hooks */
    hook_infolist (NULL, "bar",
                   N_("list of bars"),
                   N_("bar pointer (optional)"),
                   N_("bar name (wildcard \"*\" is allowed) (optional)"),
                   &plugin_api_infolist_bar_cb, NULL, NULL);
    hook_infolist (NULL, "bar_item",
                   N_("list of bar items"),
                   N_("bar item pointer (optional)"),
                   N_("bar item name (wildcard \"*\" is allowed) (optional)"),
                   &plugin_api_infolist_bar_item_cb, NULL, NULL);
    hook_infolist (NULL, "bar_window",
                   N_("list of bar windows"),
                   N_("bar window pointer (optional)"),
                   NULL,
                   &plugin_api_infolist_bar_window_cb, NULL, NULL);
    hook_infolist (NULL, "buffer",
                   N_("list of buffers"),
                   N_("buffer pointer (optional)"),
                   N_("buffer name (wildcard \"*\" is allowed) (optional)"),
                   &plugin_api_infolist_buffer_cb, NULL, NULL);
    hook_infolist (NULL, "buffer_lines",
                   N_("lines of a buffer"),
                   N_("buffer pointer"),
                   NULL,
                   &plugin_api_infolist_buffer_lines_cb, NULL, NULL);
    hook_infolist (NULL, "filter",
                   N_("list of filters"),
                   NULL,
                   N_("filter name (wildcard \"*\" is allowed) (optional)"),
                   &plugin_api_infolist_filter_cb, NULL, NULL);
    hook_infolist (NULL, "history",
                   N_("history of commands"),
                   N_("buffer pointer (if not set, return global history) (optional)"),
                   NULL,
                   &plugin_api_infolist_history_cb, NULL, NULL);
    hook_infolist (NULL, "hook",
                   N_("list of hooks"),
                   N_("hook pointer (optional)"),
                   N_("type,arguments (type is command/timer/.., arguments to "
                      "get only some hooks (wildcard \"*\" is allowed), "
                      "both are optional)"),
                   &plugin_api_infolist_hook_cb, NULL, NULL);
    hook_infolist (NULL, "hotlist",
                   N_("list of buffers in hotlist"),
                   NULL,
                   NULL,
                   &plugin_api_infolist_hotlist_cb, NULL, NULL);
    hook_infolist (NULL, "key",
                   N_("list of key bindings"),
                   NULL,
                   N_("context (\"default\", \"search\", \"cursor\" or "
                      "\"mouse\") (optional)"),
                   &plugin_api_infolist_key_cb, NULL, NULL);
    hook_infolist (NULL, "layout",
                   N_("list of layouts"),
                   NULL,
                   NULL,
                   &plugin_api_infolist_layout_cb, NULL, NULL);
    hook_infolist (NULL, "nicklist",
                   N_("nicks in nicklist for a buffer"),
                   N_("buffer pointer"),
                   N_("nick_xxx or group_xxx to get only nick/group xxx "
                      "(optional)"),
                   &plugin_api_infolist_nicklist_cb, NULL, NULL);
    hook_infolist (NULL, "option",
                   N_("list of options"),
                   NULL,
                   N_("option name (wildcard \"*\" is allowed) (optional)"),
                   &plugin_api_infolist_option_cb, NULL, NULL);
    hook_infolist (NULL, "plugin",
                   N_("list of plugins"),
                   N_("plugin pointer (optional)"),
                   N_("plugin name (wildcard \"*\" is allowed) (optional)"),
                   &plugin_api_infolist_plugin_cb, NULL, NULL);
    hook_infolist (NULL, "proxy",
                   N_("list of proxies"),
                   N_("proxy pointer (optional)"),
                   N_("proxy name (wildcard \"*\" is allowed) (optional)"),
                   &plugin_api_infolist_proxy_cb, NULL, NULL);
    hook_infolist (NULL, "url_options",
                   N_("options for URL"),
                   NULL,
                   NULL,
                   &plugin_api_infolist_url_options_cb, NULL, NULL);
    hook_infolist (NULL, "window",
                   N_("list of windows"),
                   N_("window pointer (optional)"),
                   N_("\"current\" for current window or a window number (optional)"),
                   &plugin_api_infolist_window_cb, NULL, NULL);
}
