/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Themes: named bundles of option overrides applied via /theme command */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "weechat.h"
#include "core-arraylist.h"
#include "core-config.h"
#include "core-config-file.h"
#include "core-dir.h"
#include "core-hashtable.h"
#include "core-hook.h"
#include "core-string.h"
#include "core-theme.h"
#include "core-version.h"
#include "../gui/gui-chat.h"
#include "../gui/gui-color.h"
#include "../gui/gui-window.h"
#include "../plugins/weechat-plugin.h"


struct t_theme *themes = NULL;
struct t_theme *last_theme = NULL;
int theme_applying = 0;


/*
 * Search for a theme by name in the in-memory registry.
 *
 * Return pointer to theme found, NULL if not found.
 */

struct t_theme *
theme_search (const char *name)
{
    struct t_theme *ptr_theme;

    if (!name)
        return NULL;

    for (ptr_theme = themes; ptr_theme; ptr_theme = ptr_theme->next_theme)
    {
        if (strcmp (ptr_theme->name, name) == 0)
            return ptr_theme;
    }
    return NULL;
}

/*
 * Build a "YYYY-MM-DD HH:MM:SS" timestamp string for "now" (local time).
 *
 * Note: result must be freed after use.
 */

char *
theme_format_now (void)
{
    time_t time_now;
    struct tm *local_time;
    char buf[32];

    time_now = time (NULL);
    local_time = localtime (&time_now);
    if (!local_time)
        return strdup ("");
    if (strftime (buf, sizeof (buf), "%Y-%m-%d %H:%M:%S", local_time) == 0)
        return strdup ("");
    return strdup (buf);
}

/*
 * Allocate a new theme with name and empty metadata; do not link it into
 * the registry.
 *
 * Return the new theme, NULL on error.
 */

struct t_theme *
theme_alloc (const char *name)
{
    struct t_theme *new_theme;

    new_theme = calloc (1, sizeof (*new_theme));
    if (!new_theme)
        return NULL;
    new_theme->name = strdup (name);
    new_theme->description = strdup ("");
    new_theme->date = theme_format_now ();
    new_theme->weechat_version = strdup (version_get_version ());
    if (!new_theme->name || !new_theme->description
        || !new_theme->date || !new_theme->weechat_version)
    {
        free (new_theme->name);
        free (new_theme->description);
        free (new_theme->date);
        free (new_theme->weechat_version);
        free (new_theme);
        return NULL;
    }
    return new_theme;
}

/*
 * Free one contribution (do not unlink from the parent theme list).
 */

void
theme_contribution_free (struct t_theme_contribution *contribution)
{
    if (!contribution)
        return;
    hashtable_free (contribution->overrides);
    free (contribution);
}

/*
 * Free a theme (do not unlink from registry; caller handles that).
 */

void
theme_free (struct t_theme *theme)
{
    struct t_theme_contribution *ptr_contribution, *next_contribution;

    if (!theme)
        return;
    ptr_contribution = theme->contributions;
    while (ptr_contribution)
    {
        next_contribution = ptr_contribution->next_contribution;
        theme_contribution_free (ptr_contribution);
        ptr_contribution = next_contribution;
    }
    free (theme->name);
    free (theme->description);
    free (theme->date);
    free (theme->weechat_version);
    free (theme);
}

/*
 * Merge entries from src into dst (overwrite duplicate keys).
 */

void
theme_merge_overrides_cb (void *data,
                          struct t_hashtable *hashtable,
                          const void *key,
                          const void *value)
{
    struct t_hashtable *dst = (struct t_hashtable *)data;

    /* Make C compiler happy. */
    (void) hashtable;

    hashtable_set (dst, (const char *)key, (const char *)value);
}

/*
 * Search the contribution belonging to the given (plugin, script) pair
 * in a theme's contribution list. Return NULL if not found.
 */

struct t_theme_contribution *
theme_search_contribution (struct t_theme *theme,
                           struct t_weechat_plugin *plugin,
                           const void *script)
{
    struct t_theme_contribution *ptr;

    if (!theme)
        return NULL;
    for (ptr = theme->contributions; ptr; ptr = ptr->next_contribution)
    {
        if ((ptr->plugin == plugin) && (ptr->script == script))
            return ptr;
    }
    return NULL;
}

/*
 * Allocate a new contribution and append it to a theme's list.
 *
 * Return the new contribution, NULL on error.
 */

struct t_theme_contribution *
theme_contribution_new (struct t_theme *theme,
                        struct t_weechat_plugin *plugin,
                        const void *script)
{
    struct t_theme_contribution *new_contribution;

    new_contribution = calloc (1, sizeof (*new_contribution));
    if (!new_contribution)
        return NULL;
    new_contribution->plugin = plugin;
    new_contribution->script = script;
    new_contribution->overrides = hashtable_new (32,
                                                 WEECHAT_HASHTABLE_STRING,
                                                 WEECHAT_HASHTABLE_STRING,
                                                 NULL, NULL);
    if (!new_contribution->overrides)
    {
        free (new_contribution);
        return NULL;
    }
    new_contribution->prev_contribution = theme->last_contribution;
    new_contribution->next_contribution = NULL;
    if (theme->last_contribution)
        theme->last_contribution->next_contribution = new_contribution;
    else
        theme->contributions = new_contribution;
    theme->last_contribution = new_contribution;
    return new_contribution;
}

/*
 * Register a contribution to a theme.
 *
 * Identity is the (plugin, script) pair:
 *   - plugin == NULL && script == NULL  => core
 *   - plugin != NULL && script == NULL  => plugin-level
 *   - plugin != NULL && script != NULL  => individual script
 *
 * If a contribution for the same (plugin, script) already exists under
 * the named theme, the new overrides are merged into it (later keys
 * win). Otherwise a new contribution is appended. Across distinct
 * contributors, contributions are applied in list order at apply-time
 * (later contributions override earlier ones for duplicate keys).
 *
 * The "overrides" hashtable passed in is read-only here; the caller
 * retains ownership and may free it after the call.
 *
 * Return pointer to the theme (existing or newly created), NULL on error.
 */

struct t_theme *
theme_register (struct t_weechat_plugin *plugin,
                const void *script,
                const char *name,
                struct t_hashtable *overrides)
{
    struct t_theme *theme;
    struct t_theme_contribution *contribution;

    if (!name || !name[0])
        return NULL;

    theme = theme_search (name);
    if (!theme)
    {
        theme = theme_alloc (name);
        if (!theme)
            return NULL;
        theme->prev_theme = last_theme;
        theme->next_theme = NULL;
        if (last_theme)
            last_theme->next_theme = theme;
        else
            themes = theme;
        last_theme = theme;
    }

    if (overrides)
    {
        contribution = theme_search_contribution (theme, plugin, script);
        if (!contribution)
        {
            contribution = theme_contribution_new (theme, plugin, script);
            if (!contribution)
                return theme;  /* Theme exists but contribution failed. */
        }
        hashtable_map (overrides,
                       &theme_merge_overrides_cb,
                       contribution->overrides);
    }

    return theme;
}

/*
 * Drop one contribution from a theme (unlink and free it).
 */

void
theme_drop_contribution (struct t_theme *theme,
                         struct t_theme_contribution *contribution)
{
    if (!theme || !contribution)
        return;
    if (contribution->prev_contribution)
    {
        contribution->prev_contribution->next_contribution =
            contribution->next_contribution;
    }
    else
    {
        theme->contributions = contribution->next_contribution;
    }
    if (contribution->next_contribution)
    {
        contribution->next_contribution->prev_contribution =
            contribution->prev_contribution;
    }
    else
    {
        theme->last_contribution = contribution->prev_contribution;
    }
    theme_contribution_free (contribution);
}

/*
 * Drop all contributions owned by a given plugin (across every theme).
 * Called from the plugin-unload lifecycle.
 *
 * Contributions whose script is non-NULL are kept (they belong to
 * individual scripts and are cleaned up separately on script unload).
 */

void
theme_unregister_plugin (struct t_weechat_plugin *plugin)
{
    struct t_theme *ptr_theme;
    struct t_theme_contribution *ptr_contribution, *next_contribution;

    if (!plugin)
        return;
    for (ptr_theme = themes; ptr_theme; ptr_theme = ptr_theme->next_theme)
    {
        ptr_contribution = ptr_theme->contributions;
        while (ptr_contribution)
        {
            next_contribution = ptr_contribution->next_contribution;
            if ((ptr_contribution->plugin == plugin)
                && (ptr_contribution->script == NULL))
            {
                theme_drop_contribution (ptr_theme, ptr_contribution);
            }
            ptr_contribution = next_contribution;
        }
    }
}

/*
 * Drop all contributions owned by a given script (across every theme).
 * Called from the script-unload lifecycle.
 */

void
theme_unregister_script (struct t_weechat_plugin *plugin,
                         const void *script)
{
    struct t_theme *ptr_theme;
    struct t_theme_contribution *ptr_contribution, *next_contribution;

    if (!plugin || !script)
        return;
    for (ptr_theme = themes; ptr_theme; ptr_theme = ptr_theme->next_theme)
    {
        ptr_contribution = ptr_theme->contributions;
        while (ptr_contribution)
        {
            next_contribution = ptr_contribution->next_contribution;
            if ((ptr_contribution->plugin == plugin)
                && (ptr_contribution->script == script))
            {
                theme_drop_contribution (ptr_theme, ptr_contribution);
            }
            ptr_contribution = next_contribution;
        }
    }
}

/*
 * Return the total number of overrides across all contributions of a
 * theme. Duplicate keys (across contributions) are counted multiple
 * times; the actual merged-unique count is at most this number.
 */

int
theme_overrides_count (struct t_theme *theme)
{
    struct t_theme_contribution *ptr;
    int n;

    if (!theme)
        return 0;
    n = 0;
    for (ptr = theme->contributions; ptr; ptr = ptr->next_contribution)
        n += ptr->overrides->items_count;
    return n;
}

/*
 * Return the effective value of an option override across the theme's
 * contributions (later contributions win), NULL if no contribution provides
 * the key.
 */

const char *
theme_get_override (struct t_theme *theme, const char *option_name)
{
    struct t_theme_contribution *ptr;
    const char *value, *latest;

    if (!theme || !option_name)
        return NULL;
    latest = NULL;
    for (ptr = theme->contributions; ptr; ptr = ptr->next_contribution)
    {
        value = (const char *)hashtable_get (ptr->overrides, option_name);
        if (value)
            latest = value;
    }
    return latest;
}

/*
 * Compare two themes by name (callback used by arraylist sort).
 *
 * Return negative, zero, or positive value (like strcmp).
 */

int
theme_list_cmp_cb (void *data, struct t_arraylist *arraylist,
                   void *pointer1, void *pointer2)
{
    /* Make C compiler happy. */
    (void) data;
    (void) arraylist;

    return strcmp (((struct t_theme *)pointer1)->name,
                   ((struct t_theme *)pointer2)->name);
}

/*
 * Return an arraylist of t_theme * for all registered themes (built-ins).
 *
 * The returned arraylist owns no data; callers must not free its items.
 * Return NULL on allocation failure.
 */

struct t_arraylist *
theme_list (void)
{
    struct t_arraylist *list;
    struct t_theme *ptr_theme;

    list = arraylist_new (8, 1, 0, &theme_list_cmp_cb, NULL, NULL, NULL);
    if (!list)
        return NULL;

    for (ptr_theme = themes; ptr_theme; ptr_theme = ptr_theme->next_theme)
        arraylist_add (list, ptr_theme);

    return list;
}

/*
 * Check whether a name can be used for a user theme file.
 *
 * The name is turned into "<weechat_config_dir>/themes/<name>.theme", so it
 * must not be empty, must not be "." or ".." and must not contain a directory
 * separator (which would point outside the themes directory) or a control
 * character (which would break the line-based file format).
 *
 * Return 1 if the name is valid, 0 if it is not.
 */

int
theme_name_is_valid (const char *name)
{
    const char *ptr_name;

    if (!name || !name[0])
        return 0;

    if ((strcmp (name, ".") == 0) || (strcmp (name, "..") == 0))
        return 0;

    for (ptr_name = name; ptr_name[0]; ptr_name++)
    {
        if ((ptr_name[0] == '/') || (ptr_name[0] == DIR_SEPARATOR_CHAR)
            || ((unsigned char)ptr_name[0] < 32))
        {
            return 0;
        }
    }

    return 1;
}

/*
 * Check that a name can be used for a user theme file (see
 * theme_name_is_valid) and display an error if it cannot; no error is
 * displayed for a NULL or empty name (callers reject it silently).
 *
 * Return 1 if the name is valid, 0 if it is not.
 */

int
theme_check_name (const char *name)
{
    if (theme_name_is_valid (name))
        return 1;

    if (name && name[0])
    {
        gui_chat_printf (NULL,
                         _("%sInvalid theme name \"%s\" (expected a name, "
                           "not a path)"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         name);
    }

    return 0;
}

/*
 * Build the on-disk path for a user theme:
 * "<weechat_config_dir>/themes/<name>.theme".
 *
 * Return NULL on error or if the name cannot be used for a theme file.
 *
 * Note: result must be freed after use.
 */

char *
theme_user_file_path (const char *name)
{
    char *path = NULL;

    if (!theme_name_is_valid (name))
        return NULL;
    string_asprintf (&path, "%s/themes/%s.theme",
                     weechat_config_dir, name);
    return path;
}

/*
 * Build a unique backup theme name "backup-YYYYMMDD-HHMMSS-uuuuuu".
 *
 * Return NULL on error.
 *
 * Note: result must be freed after use.
 */

char *
theme_make_backup_name (void)
{
    struct timeval tv;
    struct tm *local_time;
    char buf[128];

    if (gettimeofday (&tv, NULL) != 0)
        return NULL;
    local_time = localtime (&tv.tv_sec);
    if (!local_time)
        return NULL;
    snprintf (buf, sizeof (buf),
              "backup-%04d%02d%02d-%02d%02d%02d-%06ld",
              local_time->tm_year + 1900,
              local_time->tm_mon + 1,
              local_time->tm_mday,
              local_time->tm_hour,
              local_time->tm_min,
              local_time->tm_sec,
              (long)tv.tv_usec);
    return strdup (buf);
}

/*
 * Write a snapshot of themable options to a .theme file at
 * "<weechat_config_dir>/themes/<name>.theme".
 *
 * The themes directory is created if missing.
 *
 * The file contains an [info] section (name, description, date, weechat version)
 * followed by an [options] section. Every themable option is always
 * written (full snapshot), so a theme file is self-contained and round-trips
 * exactly, regardless of the current configuration.
 *
 * Return path to saved file on success, NULL on error (an error is displayed
 * if the file cannot be written).
 *
 * Note: result must be freed after use.
 */

char *
theme_write_file (const char *name, const char *description)
{
    char *path, *dir, *value, *now;
    FILE *file;
    struct t_config_file *ptr_config;
    struct t_config_section *ptr_section;
    struct t_config_option *ptr_option;
    int write_error;

    if (!theme_name_is_valid (name))
        return NULL;

    path = NULL;
    dir = NULL;
    string_asprintf (&dir, "%s/themes", weechat_config_dir);
    if (!dir)
        return NULL;
    if (!dir_mkdir (dir, 0755))
    {
        gui_chat_printf (NULL,
                         _("%sUnable to create directory \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         dir);
        free (dir);
        return NULL;
    }
    free (dir);

    path = theme_user_file_path (name);
    if (!path)
        return NULL;

    file = fopen (path, "w");
    if (!file)
    {
        gui_chat_printf (NULL,
                         _("%sUnable to write theme file \"%s\" (%s)"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         path, strerror (errno));
        free (path);
        return NULL;
    }

    now = theme_format_now ();
    fprintf (file, "[info]\n");
    fprintf (file, "name = \"%s\"\n", name);
    fprintf (file, "description = \"%s\"\n",
             (description) ? description : "");
    fprintf (file, "date = \"%s\"\n", (now) ? now : "");
    fprintf (file, "weechat = \"%s\"\n", version_get_version ());
    fprintf (file, "\n[options]\n");
    free (now);

    for (ptr_config = config_files; ptr_config;
         ptr_config = ptr_config->next_config)
    {
        for (ptr_section = ptr_config->sections; ptr_section;
             ptr_section = ptr_section->next_section)
        {
            for (ptr_option = ptr_section->options; ptr_option;
                 ptr_option = ptr_option->next_option)
            {
                if (!ptr_option->themable)
                    continue;
                value = config_file_option_value_to_string (
                    ptr_option, 0, 0, 1);
                fprintf (file, "%s.%s.%s = %s\n",
                         ptr_config->name, ptr_section->name,
                         ptr_option->name,
                         (value) ? value : "\"\"");
                free (value);
            }
        }
    }

    /*
     * Catch a write error (for example a full disk): the partial file is
     * removed, so that it cannot be applied later as a truncated theme.
     */
    write_error = (ferror (file)) ? 1 : 0;
    if (fclose (file) != 0)
        write_error = 1;
    if (write_error)
    {
        gui_chat_printf (NULL,
                         _("%sUnable to write theme file \"%s\" (%s)"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         path, strerror (errno));
        unlink (path);
        free (path);
        return NULL;
    }

    return path;
}

/*
 * Create a timestamped backup theme file with the current themable state.
 *
 * Return the backup name, NULL on failure.
 *
 * Note: result must be freed after use.
 */

char *
theme_make_backup (void)
{
    char *name, *path;

    name = theme_make_backup_name ();
    if (!name)
        return NULL;
    path = theme_write_file (name, _("Automatic backup"));
    if (!path)
    {
        free (name);
        return NULL;
    }
    free (path);
    return name;
}

/*
 * Check if a full option name ("config.section.option") matches a list of
 * masks (negative masks "!mask" are allowed, see string_match_list).
 *
 * If the list contains only negative masks (or is empty), all options match
 * except the ones matching a negative mask.
 *
 * Return:
 *   1: option name matches masks, or masks is NULL (all options match)
 *   0: option name does not match masks
 */

int
theme_option_match_masks (const char *option_name, const char **masks)
{
    const char **ptr_mask;

    if (!masks)
        return 1;

    if (!option_name)
        return 0;

    for (ptr_mask = masks; *ptr_mask; ptr_mask++)
    {
        if ((*ptr_mask)[0] != '!')
            return string_match_list (option_name, masks, 1);
    }

    /* Only negative masks: all options match except the excluded ones. */
    for (ptr_mask = masks; *ptr_mask; ptr_mask++)
    {
        if (string_match (option_name, *ptr_mask + 1, 1))
            return 0;
    }

    return 1;
}

/*
 * Apply one override entry (callback for hashtable_map during apply).
 *
 * Argument "data" is a pointer to a struct t_theme_filter (can be NULL to
 * apply all entries): entries not matching the masks are silently skipped,
 * as well as options that have been changed when only_default is set.
 *
 * Refuse entries pointing to options that do not exist or that are not
 * themable, logging a warning to the core buffer; the apply itself still
 * proceeds with the remaining entries.
 */

void
theme_apply_set_option_cb (void *data,
                           struct t_hashtable *hashtable,
                           const void *key,
                           const void *value)
{
    struct t_theme_filter *filter;
    struct t_config_option *option = NULL;

    /* Make C compiler happy. */
    (void) hashtable;

    filter = (struct t_theme_filter *)data;

    if (filter
        && !theme_option_match_masks ((const char *)key, filter->masks))
    {
        return;
    }

    config_file_search_with_string ((const char *)key,
                                    NULL, NULL, &option, NULL);
    if (!option)
    {
        gui_chat_printf (NULL,
                         _("%sTheme: option \"%s\" not found, skipped"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         (const char *)key);
        return;
    }
    if (!option->themable)
    {
        gui_chat_printf (
            NULL,
            _("%sTheme: option \"%s\" is not themable, skipped"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            (const char *)key);
        return;
    }
    if (filter && filter->only_default
        && config_file_option_has_changed (option))
    {
        return;
    }
    config_file_option_set (option, (const char *)value, 1);
}

/*
 * Strip one optional pair of matching surrounding quotes (' or ") from
 * the in-place string.
 *
 * Return a pointer that may differ from the input (advance past an opening quote).
 */

char *
theme_file_strip_quotes (char *value)
{
    size_t len;

    if (!value)
        return value;
    len = strlen (value);
    if ((len >= 2)
        && (((value[0] == '"') && (value[len - 1] == '"'))
            || ((value[0] == '\'') && (value[len - 1] == '\''))))
    {
        value[len - 1] = '\0';
        return value + 1;
    }
    return value;
}

/*
 * Parse a .theme file into a transient t_theme.
 *
 * The file uses two INI-like sections: [info] (keys: name, description,
 * date, weechat) and [options] (key = full option name like
 * "irc.color.input_nick", value = string). Unknown [info] keys produce a
 * warning and are ignored; unknown sections produce a warning and the
 * lines in them are skipped.
 *
 * Return a heap-allocated t_theme (caller frees with theme_free), or
 * NULL if the file cannot be opened.
 */

struct t_theme *
theme_file_parse (const char *path)
{
    FILE *file;
    char *line, *ptr, *end, *eq, *key, *value;
    size_t line_size;
    int line_number, in_options;
    struct t_theme *theme;
    struct t_theme_contribution *contribution;

    if (!path)
        return NULL;

    file = fopen (path, "r");
    if (!file)
        return NULL;

    theme = theme_alloc ("");
    if (!theme)
    {
        fclose (file);
        return NULL;
    }
    /*
     * File themes carry a single anonymous (plugin=NULL, script=NULL)
     * contribution holding everything in the [options] section.
     */
    contribution = theme_contribution_new (theme, NULL, NULL);
    if (!contribution)
    {
        theme_free (theme);
        fclose (file);
        return NULL;
    }
    /* Clear the placeholder name; the file should provide it. */
    free (theme->name);
    theme->name = NULL;
    /* Description/date/weechat_version come from the file too. */
    free (theme->description);
    theme->description = NULL;
    free (theme->date);
    theme->date = NULL;
    free (theme->weechat_version);
    theme->weechat_version = NULL;

    line_number = 0;
    in_options = 0;
    /* Read whole lines, whatever their length (stop on EOF or error). */
    line = NULL;
    line_size = 0;
    while (getline (&line, &line_size, file) >= 0)
    {
        line_number++;

        /* Trim trailing CR / LF. */
        end = strchr (line, '\r');
        if (end)
            *end = '\0';
        end = strchr (line, '\n');
        if (end)
            *end = '\0';

        /* Skip leading whitespace. */
        ptr = line;
        while ((ptr[0] == ' ') || (ptr[0] == '\t'))
            ptr++;

        /* Skip empty lines and comments. */
        if (!ptr[0] || (ptr[0] == '#'))
            continue;

        /* Section header */
        if (ptr[0] == '[')
        {
            end = strchr (ptr, ']');
            if (!end)
            {
                gui_chat_printf (
                    NULL,
                    _("%s%s: line %d: malformed section header"),
                    gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                    path, line_number);
                continue;
            }
            *end = '\0';
            if (strcmp (ptr + 1, "info") == 0)
            {
                in_options = 0;
            }
            else if (strcmp (ptr + 1, "options") == 0)
            {
                in_options = 1;
            }
            else
            {
                gui_chat_printf (
                    NULL,
                    _("%s%s: line %d: ignoring unknown section \"%s\""),
                    gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                    path, line_number, ptr + 1);
                in_options = -1;  /* Skip lines until next known section. */
            }
            continue;
        }

        if (in_options < 0)
            continue;

        /* "key = value" */
        eq = strchr (ptr, '=');
        if (!eq)
        {
            gui_chat_printf (
                NULL,
                _("%s%s: line %d: missing '=' separator"),
                gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                path, line_number);
            continue;
        }

        /* Trim key. */
        key = ptr;
        end = eq - 1;
        while ((end > key) && ((end[0] == ' ') || (end[0] == '\t')))
            end--;
        end[1] = '\0';

        /* Trim value. */
        value = eq + 1;
        while ((value[0] == ' ') || (value[0] == '\t'))
            value++;
        end = value + strlen (value) - 1;
        while ((end > value) && ((end[0] == ' ') || (end[0] == '\t')))
            end--;
        end[1] = '\0';

        value = theme_file_strip_quotes (value);

        if (in_options)
        {
            hashtable_set (contribution->overrides, key, value);
        }
        else
        {
            /* [info] section */
            if (strcmp (key, "name") == 0)
            {
                free (theme->name);
                theme->name = strdup (value);
            }
            else if (strcmp (key, "description") == 0)
            {
                free (theme->description);
                theme->description = strdup (value);
            }
            else if (strcmp (key, "date") == 0)
            {
                free (theme->date);
                theme->date = strdup (value);
            }
            else if (strcmp (key, "weechat") == 0)
            {
                free (theme->weechat_version);
                theme->weechat_version = strdup (value);
            }
            else
            {
                gui_chat_printf (
                    NULL,
                    _("%s%s: line %d: ignoring unknown [info] key \"%s\""),
                    gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                    path, line_number, key);
            }
        }
    }
    free (line);
    fclose (file);

    if (!theme->name)
        theme->name = strdup ("");
    if (!theme->description)
        theme->description = strdup ("");
    if (!theme->date)
        theme->date = strdup ("");
    if (!theme->weechat_version)
        theme->weechat_version = strdup ("");

    return theme;
}

/*
 * Apply a theme: a user theme file or a theme registered in memory.
 *
 * If masks is not NULL (NULL-terminated list of masks on full option names,
 * negative masks "!mask" allowed), only the options matching the masks are
 * changed. If only_default is 1, only the options with their default value
 * are changed (options changed by the user are kept).
 *
 * The active-theme label (weechat.look.theme) is set to the theme name only
 * for a full apply (masks is NULL and only_default is 0).
 *
 * If weechat.look.theme_backup is on (and the target name does not begin
 * with "backup-"), a backup file is written first; on backup failure the
 * apply is aborted before any option is changed.
 *
 * Iterate the theme's overrides with theme_applying=1 so the per-option
 * change callbacks skip their gui refresh; a single refresh is performed
 * at the end.
 *
 * Return:
 *   WEECHAT_RC_OK: success
 *   WEECHAT_RC_ERROR: theme name is unknown or the backup could not be created
 */

int
theme_apply (const char *name, const char **masks, int only_default)
{
    struct t_theme_filter filter;
    struct t_theme *file_theme = NULL;
    struct t_theme *theme = NULL;
    struct t_theme_contribution *ptr_contribution;
    char *path = NULL;
    char *backup_name = NULL;

    if (!name || !name[0])
        return WEECHAT_RC_ERROR;

    /*
     * Resolution: a user file with the given name shadows any built-in
     * of the same name. Read the file transiently (parse, apply, free)
     * so user themes have no steady-state memory footprint.
     */
    path = theme_user_file_path (name);
    if (path)
        file_theme = theme_file_parse (path);
    free (path);
    if (file_theme)
    {
        theme = file_theme;
    }
    else
    {
        theme = theme_search (name);
        if (!theme)
        {
            gui_chat_printf (NULL,
                             _("%sTheme \"%s\" not found"),
                             gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                             name);
            return WEECHAT_RC_ERROR;
        }
    }

    /* Create a backup of current themable state, if enabled. */
    if (CONFIG_BOOLEAN(config_look_theme_backup)
        && (strncmp (name, "backup-", 7) != 0))
    {
        backup_name = theme_make_backup ();
        if (!backup_name)
        {
            theme_free (file_theme);
            gui_chat_printf (
                NULL,
                _("%sUnable to create theme backup; aborting apply "
                  "(disable option weechat.look.theme_backup to force)"),
                gui_chat_prefix[GUI_CHAT_PREFIX_ERROR]);
            return WEECHAT_RC_ERROR;
        }
    }

    /*
     * Apply each contribution in order; per-option refreshes are
     * suppressed via the theme_applying flag (see config_change_color).
     * Later contributions naturally win for duplicate keys because
     * config_file_option_set is called for each in sequence.
     */
    filter.masks = masks;
    filter.only_default = only_default;
    theme_applying = 1;
    for (ptr_contribution = theme->contributions; ptr_contribution;
         ptr_contribution = ptr_contribution->next_contribution)
    {
        hashtable_map (ptr_contribution->overrides,
                       &theme_apply_set_option_cb, &filter);
    }
    theme_applying = 0;

    /* file_theme (if any) is transient: discard now. */
    theme_free (file_theme);

    /* Single refresh at the end */
    if (gui_init_ok)
    {
        gui_color_init_weechat ();
        gui_window_ask_refresh (1);
    }

    /* Persist the active theme label (only for a full apply). */
    if (!masks && !only_default)
        config_file_option_set (config_look_theme, name, 1);

    /* Tell the user about the backup. */
    if (backup_name)
    {
        gui_chat_printf (
            NULL,
            _("Previous state saved as theme \"%s\"; to restore: "
              "/theme apply %s"),
            backup_name, backup_name);
        free (backup_name);
    }

    hook_signal_send ("theme_applied",
                      WEECHAT_HOOK_SIGNAL_STRING, (char *)name);

    return WEECHAT_RC_OK;
}

/*
 * Reset every themable option to its default value.
 *
 * If masks is not NULL (NULL-terminated list of masks on full option names,
 * negative masks "!mask" allowed), only the options matching the masks are
 * reset.
 *
 * Same backup-first safety as theme_apply: if weechat.look.theme_backup
 * is on, a backup file is written before any option is touched, and the
 * reset is aborted if the backup cannot be written. For a full reset (masks
 * is NULL), the active-theme label (weechat.look.theme) is reset to its
 * default (empty string).
 *
 * Return WEECHAT_RC_OK on success, WEECHAT_RC_ERROR if the backup is
 * required but failed.
 */

int
theme_reset (const char **masks)
{
    struct t_config_file *ptr_config;
    struct t_config_section *ptr_section;
    struct t_config_option *ptr_option;
    char *backup_name = NULL, *option_name;

    if (CONFIG_BOOLEAN(config_look_theme_backup))
    {
        backup_name = theme_make_backup ();
        if (!backup_name)
        {
            gui_chat_printf (
                NULL,
                _("%sUnable to create theme backup; aborting reset "
                  "(disable option weechat.look.theme_backup to force)"),
                gui_chat_prefix[GUI_CHAT_PREFIX_ERROR]);
            return WEECHAT_RC_ERROR;
        }
    }

    /*
     * Reset every themable option to its default value; per-option gui
     * refreshes are suppressed via theme_applying.
     */
    theme_applying = 1;
    for (ptr_config = config_files; ptr_config;
         ptr_config = ptr_config->next_config)
    {
        for (ptr_section = ptr_config->sections; ptr_section;
             ptr_section = ptr_section->next_section)
        {
            for (ptr_option = ptr_section->options; ptr_option;
                 ptr_option = ptr_option->next_option)
            {
                if (!ptr_option->themable)
                    continue;
                if (masks)
                {
                    if (string_asprintf (&option_name, "%s.%s.%s",
                                         ptr_config->name,
                                         ptr_section->name,
                                         ptr_option->name) < 0)
                    {
                        continue;
                    }
                    if (!theme_option_match_masks (option_name, masks))
                    {
                        free (option_name);
                        continue;
                    }
                    free (option_name);
                }
                config_file_option_reset (ptr_option, 1);
            }
        }
    }
    theme_applying = 0;

    if (gui_init_ok)
    {
        gui_color_init_weechat ();
        gui_window_ask_refresh (1);
    }

    /* Clear active-theme label (only for a full reset). */
    if (!masks)
        config_file_option_reset (config_look_theme, 1);

    if (backup_name)
    {
        gui_chat_printf (
            NULL,
            _("Previous state saved as theme \"%s\"; to restore: "
              "/theme apply %s"),
            backup_name, backup_name);
        free (backup_name);
    }

    hook_signal_send ("theme_applied",
                      WEECHAT_HOOK_SIGNAL_STRING, (char *)"");

    return WEECHAT_RC_OK;
}

/*
 * Save the current themable options to a user theme file.
 *
 * Refuse names that cannot be used for a theme file (see
 * theme_name_is_valid), that match a built-in theme (registered via API)
 * or that start with "backup-" (reserved for automatic backups). Every
 * themable option is written (full snapshot), so the file is
 * self-contained and round-trips exactly.
 *
 * Return WEECHAT_RC_OK on success, WEECHAT_RC_ERROR on validation or
 * I/O failure.
 */

int
theme_save (const char *name)
{
    char *path;

    if (!name || !name[0])
        return WEECHAT_RC_ERROR;

    if (!theme_check_name (name))
        return WEECHAT_RC_ERROR;

    if (strncmp (name, "backup-", 7) == 0)
    {
        gui_chat_printf (
            NULL,
            _("%sName \"%s\" is reserved for automatic backups"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            name);
        return WEECHAT_RC_ERROR;
    }

    if (theme_search (name))
    {
        gui_chat_printf (
            NULL,
            _("%sName \"%s\" is reserved for a built-in theme"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            name);
        return WEECHAT_RC_ERROR;
    }

    path = theme_write_file (name, NULL);
    if (!path)
    {
        gui_chat_printf (NULL,
                         _("%sFailed to save theme \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         name);
        return WEECHAT_RC_ERROR;
    }

    gui_chat_printf (NULL, _("Theme saved to: %s"), path);
    free (path);
    return WEECHAT_RC_OK;
}

/*
 * Rename a user theme file.
 *
 * Refuse names that cannot be used for a theme file (see
 * theme_name_is_valid), refuse to rename a built-in (no file) or to a
 * name reserved for built-ins or automatic backups. The target name
 * must not already exist on disk. The file content is copied with the
 * [info] name field rewritten so the parsed theme name stays consistent
 * with the new filename. If "weechat.look.theme" was pointing at the old
 * name, it is updated to the new name.
 *
 * Return WEECHAT_RC_OK on success, WEECHAT_RC_ERROR on validation or
 * I/O failure (in which case no file is created or removed).
 */

int
theme_rename (const char *old_name, const char *new_name)
{
    char *old_path, *new_path, *line;
    size_t line_size;
    FILE *fin, *fout;
    const char *trimmed;
    int in_info, name_done, fd, io_error;

    if (!old_name || !old_name[0] || !new_name || !new_name[0])
        return WEECHAT_RC_ERROR;

    if (!theme_check_name (old_name) || !theme_check_name (new_name))
        return WEECHAT_RC_ERROR;

    if (theme_search (old_name))
    {
        gui_chat_printf (NULL,
                         _("%sCannot rename built-in theme \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         old_name);
        return WEECHAT_RC_ERROR;
    }

    if (strcmp (old_name, new_name) == 0)
    {
        gui_chat_printf (NULL,
                         _("%sNew name is the same as old name"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR]);
        return WEECHAT_RC_ERROR;
    }

    if (strncmp (new_name, "backup-", 7) == 0)
    {
        gui_chat_printf (NULL,
                         _("%sName \"%s\" is reserved for automatic backups"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         new_name);
        return WEECHAT_RC_ERROR;
    }

    if (theme_search (new_name))
    {
        gui_chat_printf (NULL,
                         _("%sName \"%s\" is reserved for a built-in theme"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         new_name);
        return WEECHAT_RC_ERROR;
    }

    old_path = theme_user_file_path (old_name);
    if (!old_path)
        return WEECHAT_RC_ERROR;
    new_path = theme_user_file_path (new_name);
    if (!new_path)
    {
        free (old_path);
        return WEECHAT_RC_ERROR;
    }

    fin = fopen (old_path, "r");
    if (!fin)
    {
        gui_chat_printf (NULL,
                         _("%sTheme \"%s\" not found"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         old_name);
        free (old_path);
        free (new_path);
        return WEECHAT_RC_ERROR;
    }

    fd = open (new_path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0)
    {
        if (errno == EEXIST)
        {
            gui_chat_printf (NULL,
                             _("%sTheme \"%s\" already exists"),
                             gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                             new_name);
        }
        else
        {
            gui_chat_printf (NULL,
                             _("%sFailed to rename theme \"%s\" to \"%s\""),
                             gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                             old_name, new_name);
        }
        fclose (fin);
        free (old_path);
        free (new_path);
        return WEECHAT_RC_ERROR;
    }
    fout = fdopen (fd, "w");
    if (!fout)
    {
        close (fd);
        unlink (new_path);
        fclose (fin);
        gui_chat_printf (NULL,
                         _("%sFailed to rename theme \"%s\" to \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         old_name, new_name);
        free (old_path);
        free (new_path);
        return WEECHAT_RC_ERROR;
    }

    in_info = 0;
    name_done = 0;
    /* Read whole lines, whatever their length (stop on EOF or error). */
    line = NULL;
    line_size = 0;
    while (getline (&line, &line_size, fin) >= 0)
    {
        trimmed = line;
        while (*trimmed == ' ' || *trimmed == '\t')
            trimmed++;
        if (*trimmed == '[')
        {
            in_info = (strncmp (trimmed, "[info]", 6) == 0);
            fputs (line, fout);
            continue;
        }
        if (in_info && !name_done
            && trimmed[0] == 'n' && trimmed[1] == 'a'
            && trimmed[2] == 'm' && trimmed[3] == 'e'
            && (trimmed[4] == ' ' || trimmed[4] == '\t' || trimmed[4] == '='))
        {
            fprintf (fout, "name = \"%s\"\n", new_name);
            name_done = 1;
            continue;
        }
        fputs (line, fout);
    }
    free (line);
    /*
     * Check read/write errors before removing the old file (the end of file
     * must be reached, also if getline failed without setting the error
     * indicator of the stream): on error, the new file (possibly truncated)
     * is removed and the old one is kept.
     */
    io_error = (!feof (fin) || ferror (fin) || ferror (fout)) ? 1 : 0;
    fclose (fin);
    if (fclose (fout) != 0)
        io_error = 1;
    if (io_error || (unlink (old_path) != 0))
    {
        unlink (new_path);
        gui_chat_printf (NULL,
                         _("%sFailed to rename theme \"%s\" to \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         old_name, new_name);
        free (old_path);
        free (new_path);
        return WEECHAT_RC_ERROR;
    }

    if (strcmp (CONFIG_STRING(config_look_theme), old_name) == 0)
        config_file_option_set (config_look_theme, new_name, 1);

    gui_chat_printf (NULL,
                     _("Theme \"%s\" renamed to \"%s\""),
                     old_name, new_name);

    free (old_path);
    free (new_path);
    return WEECHAT_RC_OK;
}

/*
 * Delete a user theme file.
 *
 * Refuse names that cannot be used for a theme file (see
 * theme_name_is_valid) and names registered as built-in themes (they have
 * no file).
 *
 * Return WEECHAT_RC_OK on success, WEECHAT_RC_ERROR otherwise.
 */

int
theme_delete (const char *name)
{
    char *path;

    if (!name || !name[0])
        return WEECHAT_RC_ERROR;

    if (!theme_check_name (name))
        return WEECHAT_RC_ERROR;

    if (theme_search (name))
    {
        gui_chat_printf (
            NULL,
            _("%sCannot delete built-in theme \"%s\""),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            name);
        return WEECHAT_RC_ERROR;
    }

    path = theme_user_file_path (name);
    if (!path)
        return WEECHAT_RC_ERROR;

    if (unlink (path) != 0)
    {
        gui_chat_printf (NULL,
                         _("%sFailed to delete theme \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         name);
        free (path);
        return WEECHAT_RC_ERROR;
    }

    gui_chat_printf (NULL,
                     _("Theme deleted: %s"),
                     name);
    free (path);
    return WEECHAT_RC_OK;
}

/*
 * Initialize the theme subsystem.
 *
 * The registry starts empty; built-in themes are registered later (by
 * core and by plugins/scripts at their own init time).
 */

void
theme_init (void)
{
    themes = NULL;
    last_theme = NULL;
    theme_applying = 0;
}

/*
 * Free all registered themes and clear the registry.
 */

void
theme_end (void)
{
    struct t_theme *ptr_theme, *next_theme;

    ptr_theme = themes;
    while (ptr_theme)
    {
        next_theme = ptr_theme->next_theme;
        theme_free (ptr_theme);
        ptr_theme = next_theme;
    }
    themes = NULL;
    last_theme = NULL;
}
