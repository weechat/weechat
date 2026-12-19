/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Logger plugin for WeeChat: save buffer lines to disk files */

#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <sys/time.h>

#include "../weechat-plugin.h"
#include "logger.h"
#include "logger-backlog.h"
#include "logger-buffer.h"
#include "logger-command.h"
#include "logger-config.h"
#include "logger-info.h"
#include "logger-theme.h"


WEECHAT_PLUGIN_NAME(LOGGER_PLUGIN_NAME);
WEECHAT_PLUGIN_DESCRIPTION(N_("Log buffers to files"));
WEECHAT_PLUGIN_AUTHOR("Sébastien Helleu <flashcode@flashtux.org>");
WEECHAT_PLUGIN_VERSION(WEECHAT_VERSION);
WEECHAT_PLUGIN_LICENSE(WEECHAT_LICENSE);
WEECHAT_PLUGIN_PRIORITY(LOGGER_PLUGIN_PRIORITY);

struct t_weechat_plugin *weechat_logger_plugin = NULL;

struct t_hook *logger_hook_timer = NULL;    /* timer to flush log files     */
struct t_hook *logger_hook_print = NULL;


/*
 * Check conditions against a buffer.
 *
 * Return:
 *   1: conditions OK
 *   0: conditions not OK
 */

int
logger_check_conditions (struct t_gui_buffer *buffer, const char *conditions)
{
    struct t_hashtable *pointers, *options;
    char *result;
    int condition_ok;

    if (!buffer)
        return 0;

    /* Empty conditions = always true */
    if (!conditions || !conditions[0])
        return 1;

    pointers = weechat_hashtable_new (32,
                                      WEECHAT_HASHTABLE_STRING,
                                      WEECHAT_HASHTABLE_POINTER,
                                      NULL,
                                      NULL);
    if (pointers)
    {
        weechat_hashtable_set (pointers, "window",
                               weechat_window_search_with_buffer (buffer));
        weechat_hashtable_set (pointers, "buffer", buffer);
    }

    options = weechat_hashtable_new (32,
                                     WEECHAT_HASHTABLE_STRING,
                                     WEECHAT_HASHTABLE_STRING,
                                     NULL,
                                     NULL);
    if (options)
        weechat_hashtable_set (options, "type", "condition");

    result = weechat_string_eval_expression (conditions,
                                             pointers, NULL, options);
    condition_ok = (result && (strcmp (result, "1") == 0));
    free (result);

    weechat_hashtable_free (pointers);
    weechat_hashtable_free (options);

    return condition_ok;
}

/*
 * Get logger file path option.
 *
 * Special vars are replaced:
 *   - with call to function string_eval_path_home
 *   - date/time specifiers (see function util_strftimeval in Plugin API
 *     reference)
 *
 * Note: result must be freed after use.
 */

char *
logger_get_file_path (void)
{
    char *path, *path2;
    int length;
    struct timeval tv_now;
    struct t_hashtable *options;

    path = NULL;
    path2 = NULL;

    /* Evaluate path. */
    options = weechat_hashtable_new (
        32,
        WEECHAT_HASHTABLE_STRING,
        WEECHAT_HASHTABLE_STRING,
        NULL, NULL);
    if (options)
        weechat_hashtable_set (options, "directory", "data");
    path = weechat_string_eval_path_home (
        weechat_config_string (logger_config_file_path), NULL, NULL, options);
    weechat_hashtable_free (options);
    if (!path)
        goto end;

    /* Replace date/time specifiers in path. */
    length = strlen (path) + 256 + 1;
    path2 = malloc (length);
    if (!path2)
        goto end;
    gettimeofday (&tv_now, NULL);
    weechat_util_strftimeval (path2, length, path, &tv_now);

    if (weechat_logger_plugin->debug)
    {
        weechat_printf_date_tags (NULL, 0, "no_log",
                                  "%s: file path = \"%s\"",
                                  LOGGER_PLUGIN_NAME, path2);
    }

end:
    free (path);
    return path2;
}

/*
 * Create logger directory.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
logger_create_directory (void)
{
    int rc;
    char *file_path;

    rc = 1;

    file_path = logger_get_file_path ();
    if (file_path)
    {
        if (!weechat_mkdir_parents (file_path, 0700))
        {
            weechat_printf_date_tags (
                NULL, 0, "no_log",
                _("%s%s: unable to create directory for logs "
                  "(\"%s\")"),
                weechat_prefix ("error"), LOGGER_PLUGIN_NAME,
                file_path);
            rc = 0;
        }
        free (file_path);
    }
    else
        rc = 0;

    return rc;
}

/*
 * Build full name of buffer.
 *
 * Note: result must be freed after use.
 */

char *
logger_build_option_name (struct t_gui_buffer *buffer)
{
    const char *plugin_name, *name;
    char *option_name;

    if (!buffer)
        return NULL;

    plugin_name = weechat_buffer_get_string (buffer, "plugin");
    name = weechat_buffer_get_string (buffer, "name");

    weechat_asprintf (&option_name, "%s.%s", plugin_name, name);

    return option_name;
}

/*
 * Get logging level for buffer.
 *
 * Return level between 0 and 9 (0 = logging disabled).
 */

int
logger_get_level_for_buffer (struct t_gui_buffer *buffer)
{
    const char *no_log;
    char *name, *option_name, *ptr_end;
    struct t_config_option *ptr_option;

    /* No log for buffer if local variable "no_log" is defined for buffer */
    no_log = weechat_buffer_get_string (buffer, "localvar_no_log");
    if (no_log && no_log[0])
        return 0;

    name = logger_build_option_name (buffer);
    if (!name)
        return LOGGER_LEVEL_DEFAULT;

    option_name = strdup (name);
    if (option_name)
    {
        ptr_end = option_name + strlen (option_name);
        while (ptr_end >= option_name)
        {
            ptr_option = logger_config_get_level (option_name);
            if (ptr_option)
            {
                free (option_name);
                free (name);
                return weechat_config_integer (ptr_option);
            }
            ptr_end--;
            while ((ptr_end >= option_name) && (ptr_end[0] != '.'))
            {
                ptr_end--;
            }
            if ((ptr_end >= option_name) && (ptr_end[0] == '.'))
                ptr_end[0] = '\0';
        }
        ptr_option = logger_config_get_level (option_name);

        free (option_name);
        free (name);

        if (ptr_option)
            return weechat_config_integer (ptr_option);
    }
    else
        free (name);

    /* Nothing found => return default level. */
    return LOGGER_LEVEL_DEFAULT;
}

/*
 * Get filename mask for a buffer.
 *
 * First tries with all arguments, then removes one by one to find mask (from
 * specific to general mask).
 */

const char *
logger_get_mask_for_buffer (struct t_gui_buffer *buffer)
{
    char *name, *option_name, *ptr_end;
    struct t_config_option *ptr_option;

    name = logger_build_option_name (buffer);
    if (!name)
        return NULL;

    option_name = strdup (name);
    if (option_name)
    {
        ptr_end = option_name + strlen (option_name);
        while (ptr_end >= option_name)
        {
            ptr_option = logger_config_get_mask (option_name);
            if (ptr_option)
            {
                free (option_name);
                free (name);
                return weechat_config_string (ptr_option);
            }
            ptr_end--;
            while ((ptr_end >= option_name) && (ptr_end[0] != '.'))
            {
                ptr_end--;
            }
            if ((ptr_end >= option_name) && (ptr_end[0] == '.'))
                ptr_end[0] = '\0';
        }
        ptr_option = logger_config_get_mask (option_name);

        free (option_name);
        free (name);

        if (ptr_option)
            return weechat_config_string (ptr_option);
    }
    else
        free (name);

    /* Nothing found => return default mask (if set). */
    if (weechat_config_string (logger_config_file_mask)
        && weechat_config_string (logger_config_file_mask)[0])
        return weechat_config_string (logger_config_file_mask);

    /* No default mask set */
    return NULL;
}

/*
 * Check if a string contains a directory separator (on Cygwin, a backslash is
 * also a directory separator).
 *
 * Return:
 *   1: string contains a directory separator
 *   0: string does not contain a directory separator
 */

int
logger_has_dir_separator (const char *string, const char *dir_separator)
{
    if (strstr (string, dir_separator))
        return 1;
#ifdef __CYGWIN__
    if (strchr (string, '\\'))
        return 1;
#endif /* __CYGWIN__ */
    return 0;
}

/*
 * Get expanded mask for a buffer.
 *
 * Special vars are replaced:
 *   - local variables of buffer ($plugin, $name, ..)
 *   - date/time specifiers (see function util_strftimeval in Plugin API
 *     reference)
 *
 * Each directory level of the mask is converted to lower case (if option
 * logger.file.name_lower_case is on), then the directory separators in values
 * of local variables are replaced, and a level which becomes "." or ".." is
 * replaced as well, so that local variables can not change the directory of
 * the log file.
 *
 * Note: result must be freed after use.
 */

char *
logger_get_mask_expanded (struct t_gui_buffer *buffer, const char *mask)
{
    char *mask2, *mask3, *dir_separator, *replacement_char;
    char *expanded, *replaced, *lower, **items;
    const char *ptr_replacement_separator, *ptr_replacement_dot;
    int length, i, num_items, lower_case;
    struct timeval tv_now;

    mask2 = NULL;
    mask3 = NULL;
    replacement_char = NULL;
    items = NULL;
    num_items = 0;

    dir_separator = weechat_info_get ("dir_separator", "");
    if (!dir_separator)
        return NULL;

    /* Replace date/time specifiers in mask. */
    length = strlen (mask) + 256 + 1;
    mask2 = malloc (length);
    if (!mask2)
        goto end;
    gettimeofday (&tv_now, NULL);
    weechat_util_strftimeval (mask2, length, mask, &tv_now);

    lower_case = weechat_config_boolean (logger_config_file_name_lower_case);

    /*
     * The replacement char is converted to lower case as well, because it
     * is used after the conversion of directory levels.
     */
    replacement_char = (lower_case) ?
        weechat_string_tolower (
            weechat_config_string (logger_config_file_replacement_char)) :
        strdup (weechat_config_string (logger_config_file_replacement_char));
    if (!replacement_char)
        goto end;

    /*
     * Replacement for the directory separators in values of local variables:
     * the replacement char, unless it contains a directory separator, which
     * would add a directory level to the path of the log file.
     */
    ptr_replacement_separator = (!logger_has_dir_separator (
                                     replacement_char, dir_separator)) ?
        replacement_char : "_";

    /*
     * Replacement for the dots of a directory level which is "." or ".." after
     * expansion of local variables, and for a level which is empty after
     * expansion: the replacement char, unless it is empty or contains a dot
     * or a directory separator, which would not prevent the level from
     * referring to the current or parent directory.
     */
    ptr_replacement_dot = (replacement_char[0]
                           && !strchr (replacement_char, '.')
                           && !logger_has_dir_separator (replacement_char,
                                                         dir_separator)) ?
        replacement_char : "_";

    /*
     * Local variables are expanded in each directory level of the mask
     * separately: their values are not trusted (for example an IRC channel
     * name is chosen by the server), so any directory separator they contain
     * is replaced by the replacement char, and only the separators coming from
     * the mask itself are kept when the levels are joined again; this way a
     * buffer local variable can not add a directory level to the path of the
     * log file.
     */
    items = weechat_string_split (mask2, dir_separator, NULL, 0, 0, &num_items);
    if (items)
    {
        for (i = 0; i < num_items; i++)
        {
            expanded = weechat_buffer_string_replace_local_var (buffer,
                                                                items[i]);
            if (!expanded)
                goto end;
            /*
             * Conversion to lower case is done before the checks below, so
             * that they are done on the final chars of the level.
             */
            if (lower_case)
            {
                lower = weechat_string_tolower (expanded);
                free (expanded);
                if (!lower)
                    goto end;
                expanded = lower;
            }
            replaced = weechat_string_replace (expanded, dir_separator,
                                               ptr_replacement_separator);
            free (expanded);
            if (!replaced)
                goto end;
#ifdef __CYGWIN__
            /* Backslash is also a directory separator on Cygwin. */
            expanded = replaced;
            replaced = weechat_string_replace (expanded, "\\",
                                               ptr_replacement_separator);
            free (expanded);
            if (!replaced)
                goto end;
#endif /* __CYGWIN__ */
            /*
             * A directory level which becomes "." or ".." after expansion
             * would refer to the current or parent directory: its dots are
             * replaced (the levels "." and ".." of the mask itself are kept).
             */
            if ((strcmp (items[i], ".") != 0)
                && (strcmp (items[i], "..") != 0)
                && ((strcmp (replaced, ".") == 0)
                    || (strcmp (replaced, "..") == 0)))
            {
                expanded = replaced;
                replaced = weechat_string_replace (expanded, ".",
                                                   ptr_replacement_dot);
                free (expanded);
                if (!replaced)
                    goto end;
            }
            /*
             * A directory level which becomes empty after expansion would
             * remove a level from the path (or make the path absolute if it
             * is the first level): it is replaced as well (the empty levels
             * of the mask itself are kept).
             */
            if (!replaced[0] && items[i][0])
            {
                free (replaced);
                replaced = strdup (ptr_replacement_dot);
                if (!replaced)
                    goto end;
            }
            free (items[i]);
            items[i] = replaced;
        }
        mask3 = weechat_string_rebuild_split_string ((const char **)items,
                                                     dir_separator, 0, -1);
    }
    else
    {
        /* Empty mask */
        mask3 = strdup (mask2);
    }
    if (!mask3)
        goto end;

    if (weechat_logger_plugin->debug)
    {
        weechat_printf_date_tags (NULL, 0, "no_log",
                                  "%s: buffer = \"%s\", mask = \"%s\", "
                                  "decoded mask = \"%s\"",
                                  LOGGER_PLUGIN_NAME,
                                  weechat_buffer_get_string (buffer, "name"),
                                  mask, mask3);
    }

end:
    free (dir_separator);
    free (mask2);
    weechat_string_free_split (items);
    free (replacement_char);

    return mask3;
}

/*
 * Build log filename for a buffer.
 *
 * Note: result must be freed after use.
 */

char *
logger_get_filename (struct t_gui_buffer *buffer)
{
    char *res, *mask_expanded, *file_path, *dir_separator;
    const char *mask;

    res = NULL;
    mask_expanded = NULL;
    file_path = NULL;

    dir_separator = weechat_info_get ("dir_separator", "");
    if (!dir_separator)
        return NULL;

    /* Get filename mask for buffer. */
    mask = logger_get_mask_for_buffer (buffer);
    if (!mask)
    {
        weechat_printf_date_tags (
            NULL, 0, "no_log",
            _("%s%s: unable to find filename mask for buffer "
              "\"%s\", logging is disabled for this buffer"),
            weechat_prefix ("error"), LOGGER_PLUGIN_NAME,
            weechat_buffer_get_string (buffer, "name"));
        free (dir_separator);
        return NULL;
    }

    mask_expanded = logger_get_mask_expanded (buffer, mask);
    if (!mask_expanded)
        goto end;

    file_path = logger_get_file_path ();
    if (!file_path)
        goto end;

    /* Build string with path + mask. */
    weechat_asprintf (
        &res,
        "%s%s%s",
        file_path,
        (!file_path[0]
         || (file_path[strlen (file_path) - 1] == dir_separator[0])) ?
        "" : dir_separator,
        mask_expanded);

end:
    free (dir_separator);
    free (mask_expanded);
    free (file_path);

    return res;
}

/*
 * Callback for signal "buffer_opened".
 */

int
logger_buffer_opened_signal_cb (const void *pointer, void *data,
                                const char *signal,
                                const char *type_data, void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    logger_buffer_start (signal_data, 1);

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "buffer_closing".
 */

int
logger_buffer_closing_signal_cb (const void *pointer, void *data,
                                 const char *signal,
                                 const char *type_data, void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    logger_buffer_stop (logger_buffer_search_buffer (signal_data), 1);

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "buffer_renamed".
 */

int
logger_buffer_renamed_signal_cb (const void *pointer, void *data,
                                 const char *signal,
                                 const char *type_data, void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    logger_buffer_stop (logger_buffer_search_buffer (signal_data), 1);
    logger_buffer_start (signal_data, 1);

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "logger_start".
 */

int
logger_start_signal_cb (const void *pointer, void *data,
                        const char *signal, const char *type_data,
                        void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    logger_buffer_start (signal_data, 1);

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "logger_stop".
 */

int
logger_stop_signal_cb (const void *pointer, void *data,
                       const char *signal, const char *type_data,
                       void *signal_data)
{
    struct t_logger_buffer *ptr_logger_buffer;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    ptr_logger_buffer = logger_buffer_search_buffer (signal_data);
    if (ptr_logger_buffer)
        logger_buffer_stop (ptr_logger_buffer, 0);

    return WEECHAT_RC_OK;
}

/*
 * Callback for signal "day_changed".
 */

int
logger_day_changed_signal_cb (const void *pointer, void *data,
                              const char *signal,
                              const char *type_data, void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    logger_buffer_adjust_log_filenames ();

    return WEECHAT_RC_OK;
}

/*
 * Get info with tags of line: log level and if prefix is a nick.
 */

void
logger_get_line_tag_info (int tags_count, const char **tags,
                          int *log_level, int *prefix_is_nick)
{
    int i, log_level_set, prefix_is_nick_set;

    if (log_level)
        *log_level = LOGGER_LEVEL_DEFAULT;
    if (prefix_is_nick)
        *prefix_is_nick = 0;

    log_level_set = 0;
    prefix_is_nick_set = 0;

    for (i = 0; i < tags_count; i++)
    {
        if (log_level && !log_level_set)
        {
            if (strcmp (tags[i], "no_log") == 0)
            {
                /* Log disabled on line: set level to -1. */
                *log_level = -1;
                log_level_set = 1;
            }
            else if (strncmp (tags[i], "log", 3) == 0)
            {
                /* Set log level for line. */
                if (isdigit ((unsigned char)tags[i][3]))
                {
                    *log_level = (tags[i][3] - '0');
                    log_level_set = 1;
                }
            }
        }
        if (prefix_is_nick && !prefix_is_nick_set)
        {
            if (strncmp (tags[i], "prefix_nick", 11) == 0)
            {
                *prefix_is_nick = 1;
                prefix_is_nick_set = 1;
            }
        }
    }
}

/*
 * Concatenate a string to a dynamic string, starting each new line ('\r' or
 * '\n' in string) with "line_start".
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
logger_dyn_concat_lines (char **dyn_string, const char *string,
                         const char *line_start)
{
    const char *pos_eol;

    while (1)
    {
        pos_eol = strpbrk (string, "\r\n");
        if (!pos_eol)
            return weechat_string_dyn_concat (dyn_string, string, -1);
        if (!weechat_string_dyn_concat (dyn_string, string, pos_eol - string)
            || !weechat_string_dyn_concat (dyn_string, "\n", -1)
            || !weechat_string_dyn_concat (dyn_string, line_start, -1))
        {
            return 0;
        }
        string = pos_eol + 1;
    }
}

/*
 * Build the message to write in log file: the line start (date and prefix)
 * followed by the message.
 *
 * Each char '\r' or '\n' in message starts a new line in the log file:
 *   - if split == 1: the new line starts with the line start (date and prefix),
 *     so each line of message is a full log record
 *   - if split == 0: the new line starts with two tabs (empty date and prefix),
 *     so that it can not be parsed as a new log record and the backlog can
 *     rebuild the multiline message.
 *
 * A char '\r' or '\n' in line start (for example in prefix) starts a new line
 * with two tabs, whatever the value of "split".
 *
 * Note: result must be freed after use.
 */

char *
logger_build_message (const char *line_start, const char *message, int split)
{
    char **start, **result;

    if (!line_start || !message)
        return NULL;

    start = weechat_string_dyn_alloc (strlen (line_start) + 1);
    result = weechat_string_dyn_alloc (strlen (line_start) + strlen (message) + 1);
    if (!start || !result)
        goto error;

    if (!logger_dyn_concat_lines (start, line_start, "\t\t")
        || !weechat_string_dyn_concat (result, *start, -1)
        || !logger_dyn_concat_lines (result, message,
                                     (split) ? *start : "\t\t"))
    {
        goto error;
    }

    weechat_string_dyn_free (start, 1);
    return weechat_string_dyn_free (result, 0);

error:
    if (start)
        weechat_string_dyn_free (start, 1);
    if (result)
        weechat_string_dyn_free (result, 1);
    return NULL;
}

/*
 * Callback for print hooked.
 */

int
logger_print_cb (const void *pointer, void *data,
                 struct t_gui_buffer *buffer, time_t date, int date_usec,
                 int tags_count, const char **tags,
                 int displayed, int highlight,
                 const char *prefix, const char *message)
{
    struct t_logger_buffer *ptr_logger_buffer;
    struct timeval tv;
    char buf_time[256], *prefix_ansi, *message_ansi, *line_start, *log_message;
    const char *ptr_prefix, *ptr_message;
    int line_log_level, prefix_is_nick, color_lines;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) displayed;
    (void) highlight;

    logger_get_line_tag_info (tags_count, tags, &line_log_level,
                              &prefix_is_nick);
    if (line_log_level < 0)
        return WEECHAT_RC_OK;

    ptr_logger_buffer = logger_buffer_search_buffer (buffer);
    if (ptr_logger_buffer
        && ptr_logger_buffer->log_enabled
        && (date > 0)
        && (line_log_level <= ptr_logger_buffer->log_level))
    {
        prefix_ansi = NULL;
        message_ansi = NULL;
        line_start = NULL;
        color_lines = weechat_config_boolean (logger_config_file_color_lines);
        if (color_lines)
        {
            prefix_ansi = weechat_hook_modifier_exec ("color_encode_ansi",
                                                      NULL, prefix);
            message_ansi = weechat_hook_modifier_exec ("color_encode_ansi",
                                                      NULL, message);
            ptr_prefix = prefix_ansi;
            ptr_message = message_ansi;
        }
        else
        {
            ptr_prefix = prefix;
            ptr_message = message;
        }
        tv.tv_sec = date;
        tv.tv_usec = date_usec;
        weechat_util_strftimeval (
            buf_time, sizeof (buf_time),
            weechat_config_string (logger_config_file_time_format),
            &tv);

        if (weechat_asprintf (
                &line_start,
                "%s\t%s%s%s\t%s",
                buf_time,
                (ptr_prefix && prefix_is_nick) ? weechat_config_string (logger_config_file_nick_prefix) : "",
                (ptr_prefix) ? ptr_prefix : "",
                (ptr_prefix && prefix_is_nick) ? weechat_config_string (logger_config_file_nick_suffix) : "",
                (color_lines) ? "\x1B[0m" : "") >= 0)
        {
            log_message = logger_build_message (
                line_start,
                (ptr_message) ? ptr_message : "",
                weechat_config_boolean (logger_config_file_split_multiline));
            if (log_message)
                logger_buffer_write_line (ptr_logger_buffer, "%s", log_message);
            free (log_message);
        }

        free (prefix_ansi);
        free (message_ansi);
        free (line_start);
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback for logger timer.
 */

int
logger_timer_cb (const void *pointer, void *data, int remaining_calls)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) remaining_calls;

    logger_buffer_flush ();

    return WEECHAT_RC_OK;
}

/*
 * Initialize logger plugin.
 */

int
weechat_plugin_init (struct t_weechat_plugin *plugin, int argc, char *argv[])
{
    /* Make C compiler happy. */
    (void) argc;
    (void) argv;

    weechat_plugin = plugin;

    if (!logger_config_init ())
        return WEECHAT_RC_ERROR;

    logger_config_read ();

    logger_theme_init ();

    logger_command_init ();

    logger_buffer_start_all (1);

    weechat_hook_signal ("buffer_opened",
                         &logger_buffer_opened_signal_cb, NULL, NULL);
    weechat_hook_signal ("buffer_closing",
                         &logger_buffer_closing_signal_cb, NULL, NULL);
    weechat_hook_signal ("buffer_renamed",
                         &logger_buffer_renamed_signal_cb, NULL, NULL);
    weechat_hook_signal ("logger_backlog",
                         &logger_backlog_signal_cb, NULL, NULL);
    weechat_hook_signal ("logger_start",
                         &logger_start_signal_cb, NULL, NULL);
    weechat_hook_signal ("logger_stop",
                         &logger_stop_signal_cb, NULL, NULL);
    weechat_hook_signal ("day_changed",
                         &logger_day_changed_signal_cb, NULL, NULL);

    logger_config_color_lines_change (NULL, NULL, NULL);

    logger_info_init ();

    return WEECHAT_RC_OK;
}

/*
 * End logger plugin.
 */

int
weechat_plugin_end (struct t_weechat_plugin *plugin)
{
    /* Make C compiler happy. */
    (void) plugin;

    if (logger_hook_print)
    {
        weechat_unhook (logger_hook_print);
        logger_hook_print = NULL;
    }

    if (logger_hook_timer)
    {
        weechat_unhook (logger_hook_timer);
        logger_hook_timer = NULL;
    }

    logger_config_write ();

    logger_buffer_stop_all (1);

    logger_config_free ();

    return WEECHAT_RC_OK;
}
