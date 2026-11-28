/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* WeeChat command hook */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdlib.h>
#include <string.h>

#include "../weechat.h"
#include "../core-hook.h"
#include "../core-arraylist.h"
#include "../core-config.h"
#include "../core-hdata.h"
#include "../core-infolist.h"
#include "../core-list.h"
#include "../core-log.h"
#include "../core-string.h"
#include "../core-utf8.h"
#include "../../gui/gui-chat.h"
#include "../../gui/gui-color.h"
#include "../../gui/gui-filter.h"
#include "../../plugins/plugin.h"


/*
 * Return description of hook.
 *
 * Note: result must be freed after use.
 */

char *
hook_command_get_description (struct t_hook *hook)
{
    return strdup (HOOK_COMMAND(hook, command));
}

/*
 * Search for a command hook in list.
 *
 * Return pointer to hook found, NULL if not found.
 */

struct t_hook *
hook_command_search (struct t_weechat_plugin *plugin, const char *command)
{
    struct t_hook *ptr_hook;

    if (!command)
        return NULL;

    for (ptr_hook = weechat_hooks[HOOK_TYPE_COMMAND]; ptr_hook;
         ptr_hook = ptr_hook->next_hook)
    {
        if (!ptr_hook->deleted
            && (ptr_hook->plugin == plugin)
            && (strcmp (HOOK_COMMAND(ptr_hook, command), command) == 0))
            return ptr_hook;
    }

    /* Command hook not found for plugin */
    return NULL;
}

/*
 * Build variables/arrays that will be used for completion of commands
 * arguments.
 */

void
hook_command_build_completion (struct t_hook_command *hook_command)
{
    int i, j, k, length, num_items;
    struct t_weelist *list;
    char *completion, *pos_completion, *pos_double_pipe, *pos_start, *pos_end;
    char **items;
    const char *last_space, *ptr_template;

    completion = string_replace (hook_command->completion, "\n", " ");
    if (!completion)
        return;

    /* Split templates using "||" as separator. */
    hook_command->cplt_num_templates = 1;
    pos_completion = completion;
    while ((pos_double_pipe = strstr (pos_completion, "||")) != NULL)
    {
        hook_command->cplt_num_templates++;
        pos_completion = pos_double_pipe + 2;
    }
    hook_command->cplt_templates = malloc (hook_command->cplt_num_templates *
                                           sizeof (*hook_command->cplt_templates));
    for (i = 0; i < hook_command->cplt_num_templates; i++)
    {
        hook_command->cplt_templates[i] = NULL;
    }
    pos_completion = completion;
    i = 0;
    while (pos_completion)
    {
        pos_double_pipe = strstr (pos_completion, "||");
        if (!pos_double_pipe)
            pos_double_pipe = pos_completion + strlen (pos_completion);
        pos_start = pos_completion;
        pos_end = pos_double_pipe - 1;
        if (pos_end < pos_start)
        {
            hook_command->cplt_templates[i] = strdup ("");
        }
        else
        {
            while (pos_start[0] == ' ')
            {
                pos_start++;
            }
            pos_end = pos_double_pipe - 1;
            while ((pos_end > pos_start) && (pos_end[0] == ' '))
            {
                pos_end--;
            }
            hook_command->cplt_templates[i] = string_strndup (pos_start,
                                                              pos_end - pos_start + 1);
        }
        i++;
        if (!pos_double_pipe[0])
            pos_completion = NULL;
        else
            pos_completion = pos_double_pipe + 2;
    }

    /* For each template, split/count args. */
    hook_command->cplt_templates_static = malloc (hook_command->cplt_num_templates *
                                                  sizeof (*hook_command->cplt_templates_static));
    hook_command->cplt_template_num_args = malloc (hook_command->cplt_num_templates *
                                                   sizeof (*hook_command->cplt_template_num_args));
    hook_command->cplt_template_args = malloc (hook_command->cplt_num_templates *
                                               sizeof (*hook_command->cplt_template_args));
    hook_command->cplt_template_num_args_concat = 0;
    for (i = 0; i < hook_command->cplt_num_templates; i++)
    {
        /*
         * Build static part of template: it's first argument(s) which does not
         * contain "%".
         */
        last_space = NULL;
        ptr_template = hook_command->cplt_templates[i];
        while (ptr_template && ptr_template[0])
        {
            if (ptr_template[0] == ' ')
            {
                last_space = ptr_template;
                break;
            }
            else if (ptr_template[0] == '%')
                break;
            ptr_template = utf8_next_char (ptr_template);
        }
        if (last_space)
        {
            last_space--;
            while (last_space > hook_command->cplt_templates[i])
            {
                if (last_space[0] != ' ')
                    break;
            }
            if (last_space < hook_command->cplt_templates[i])
                last_space = NULL;
            else
                last_space++;
        }
        if (last_space)
            hook_command->cplt_templates_static[i] = string_strndup (hook_command->cplt_templates[i],
                                                                            last_space - hook_command->cplt_templates[i]);
        else
            hook_command->cplt_templates_static[i] = strdup (hook_command->cplt_templates[i]);

        /* Build arguments for each template. */
        hook_command->cplt_template_args[i] = string_split (
            hook_command->cplt_templates[i],
            " ",
            NULL,
            WEECHAT_STRING_SPLIT_STRIP_LEFT
            | WEECHAT_STRING_SPLIT_STRIP_RIGHT
            | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
            0,
            &(hook_command->cplt_template_num_args[i]));
        if (hook_command->cplt_template_num_args[i] > hook_command->cplt_template_num_args_concat)
            hook_command->cplt_template_num_args_concat = hook_command->cplt_template_num_args[i];
    }

    /*
     * Build strings with concatenation of items from different templates
     * for each argument: these strings will be used when completing argument
     * if we can't find which template to use (for example for first argument).
     */
    if (hook_command->cplt_template_num_args_concat == 0)
        hook_command->cplt_template_args_concat = NULL;
    else
    {
        hook_command->cplt_template_args_concat = malloc (hook_command->cplt_template_num_args_concat *
                                                          sizeof (*hook_command->cplt_template_args_concat));
        list = weelist_new ();
        for (i = 0; i < hook_command->cplt_template_num_args_concat; i++)
        {
            /* First compute length. */
            length = 1;
            for (j = 0; j < hook_command->cplt_num_templates; j++)
            {
                if (i < hook_command->cplt_template_num_args[j])
                    length += strlen (hook_command->cplt_template_args[j][i]) + 1;
            }
            /* Alloc memory. */
            hook_command->cplt_template_args_concat[i] = malloc (length);
            if (hook_command->cplt_template_args_concat[i])
            {
                /* Concatenate items with "|" as separator. */
                weelist_remove_all (list);
                hook_command->cplt_template_args_concat[i][0] = '\0';
                for (j = 0; j < hook_command->cplt_num_templates; j++)
                {
                    if (i < hook_command->cplt_template_num_args[j])
                    {
                        items = string_split (
                            hook_command->cplt_template_args[j][i],
                            "|",
                            NULL,
                            WEECHAT_STRING_SPLIT_STRIP_LEFT
                            | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                            | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                            0,
                            &num_items);
                        for (k = 0; k < num_items; k++)
                        {
                            if (!weelist_search (list, items[k]))
                            {
                                if (hook_command->cplt_template_args_concat[i][0])
                                    strcat (hook_command->cplt_template_args_concat[i], "|");
                                strcat (hook_command->cplt_template_args_concat[i],
                                        items[k]);
                                weelist_add (list, items[k], WEECHAT_LIST_POS_END,
                                             NULL);
                            }
                        }
                        string_free_split (items);
                    }
                }
            }
        }
        weelist_free (list);
    }

    free (completion);
}

/*
 * Remove all raw markers from a string: converts "raw[xxx]" to "xxx".
 *
 * Note: result must be freed after use.
 */

char *
hook_command_remove_raw_markers (const char *string)
{
    const char *ptr_string, *pos_raw, *pos_end;
    char **result;

    if (!string)
        return NULL;

    result = string_dyn_alloc (128);
    if (!result)
        return NULL;

    ptr_string = string;

    while (ptr_string[0])
    {
        pos_raw = strstr (ptr_string, "raw[");
        if (!pos_raw)
        {
            string_dyn_concat (result, ptr_string, -1);
            break;
        }
        pos_end = strchr (pos_raw, ']');
        if (!pos_end)
        {
            string_dyn_concat (result, ptr_string, -1);
            break;
        }
        if (pos_raw > ptr_string)
            string_dyn_concat (result, ptr_string, pos_raw - ptr_string);
        if (pos_end > pos_raw + 4)
            string_dyn_concat (result, pos_raw + 4, pos_end - pos_raw - 4);
        ptr_string = pos_end + 1;
    }

    return string_dyn_free (result, 0);
}

/*
 * Free an argument description.
 */

void
hook_command_arraylist_arg_desc_free (void *data, struct t_arraylist *arraylist,
                                      void *pointer)
{
    /* Make C compiler happy. */
    (void) data;
    (void) arraylist;

    free (pointer);
}

/*
 * Format and translates arguments description of a command.
 *
 * Note: result must be freed after use.
 */

char *
hook_command_format_args_description (const char *args_description)
{
    struct t_arraylist *args;
    const char *pos, *ptr_line;
    char **lines, **result, *arg_translated, *arg_name, *line_translated;
    int i, j, num_lines, length, max_length_arg, size, line_after_args;
    int lines_added;

    if (!args_description)
        return NULL;

    if (!args_description[0])
        return strdup (args_description);

    /* If args description is not formatted, translate the whole string. */
    if (strncmp (args_description,
                 WEECHAT_HOOK_COMMAND_STR_FORMATTED "\n",
                 strlen (WEECHAT_HOOK_COMMAND_STR_FORMATTED) + 1) != 0)
    {
        return strdup (_(args_description));
    }

    /* Translate line by line and indent properly arguments. */
    result = NULL;
    lines = NULL;
    args = NULL;

    result = string_dyn_alloc (1024);
    if (!result)
        goto error;

    lines = string_split (args_description, "\n", NULL, 0, 0, &num_lines);
    if (!lines)
        goto error;

    if (num_lines == 0)
    {
        string_free_split (lines);
        return string_dyn_free (result, 0);
    }

    args = arraylist_new (num_lines, 0, 1,
                          NULL, NULL,
                          &hook_command_arraylist_arg_desc_free, NULL);
    if (!args)
        goto error;

    /* Store description of arguments and find longest argument name on screen. */
    line_after_args = -1;
    max_length_arg = 0;
    for (i = 0; i < num_lines; i++)
    {
        if (!lines[i][0])
        {
            line_after_args = i;
            break;
        }
        if (strcmp (lines[i], WEECHAT_HOOK_COMMAND_STR_FORMATTED) == 0)
            continue;
        arg_translated = hook_command_remove_raw_markers (_(lines[i]));
        if (!arg_translated)
            continue;
        arraylist_add (args, arg_translated);
        if ((strncmp (arg_translated, "> ", 2) == 0)
            || (strncmp (arg_translated, ">> ", 3) == 0))
            continue;
        pos = strchr (arg_translated, ':');
        if (!pos)
            continue;
        arg_name = string_strndup (arg_translated, pos - arg_translated);
        if (arg_name)
        {
            length = utf8_strlen_screen (arg_name);
            if (length > max_length_arg)
                max_length_arg = length;
            free (arg_name);
        }
    }

    /* Add arguments with their description. */
    lines_added = 0;
    size = arraylist_size (args);
    for (i = 0; i < size; i++)
    {
        ptr_line = (const char *)arraylist_get (args, i);
        if (!ptr_line)
            continue;
        if (lines_added > 0)
            string_dyn_concat (result, "\n", -1);
        if (strncmp (ptr_line, "> ", 2) == 0)
        {
            /* Indented line: after the argument name */
            for (j = 0; j < max_length_arg + 2; j++)
            {
                string_dyn_concat (result, " ", -1);
            }
            ptr_line += 2;
        }
        else if (strncmp (ptr_line, ">> ", 3) == 0)
        {
            /* Indented line: after the argument name (+ 2 spaces) */
            for (j = 0; j < max_length_arg + 4; j++)
            {
                string_dyn_concat (result, " ", -1);
            }
            ptr_line += 3;
        }
        else
        {
            pos = strchr (ptr_line, ':');
            if (pos)
            {
                arg_name = string_strndup (ptr_line, pos - ptr_line);
                if (arg_name)
                {
                    length = utf8_strlen_screen (arg_name);
                    for (j = length; j < max_length_arg; j++)
                    {
                        string_dyn_concat (result, " ", -1);
                    }
                    free (arg_name);
                }
            }
        }
        string_dyn_concat (result, ptr_line, -1);
        lines_added++;
    }

    /* Add additional description (after arguments). */
    if (line_after_args >= 0)
    {
        for (i = line_after_args; i < num_lines; i++)
        {
            if (lines_added > 0)
                string_dyn_concat (result, "\n", -1);
            if (lines[i][0])
            {
                line_translated = hook_command_remove_raw_markers (_(lines[i]));
                if (line_translated)
                {
                    string_dyn_concat (result, line_translated, -1);
                    lines_added++;
                    free (line_translated);
                }
            }
        }
    }

    arraylist_free (args);
    string_free_split (lines);

    return string_dyn_free (result, 0);

error:
    arraylist_free (args);
    string_dyn_free (result, 1);
    string_free_split (lines);
    return NULL;
}

/*
 * Format help of a command: plugin and command name with arguments (one line
 * per variant of arguments), description and description of arguments.
 *
 * The result contains WeeChat color codes and does not end with a newline.
 *
 * Return NULL if hook is NULL or in case of error.
 *
 * Note: result must be freed after use.
 */

char *
hook_command_format_help (struct t_hook *hook)
{
    char **result, *string, *temp, str_format[64], *ptr_string, *pos_double_pipe;
    char *pos_end, *args_desc, empty_string[1] = { '\0' };
    int length, first_line_displayed;

    if (!hook)
        return NULL;

    result = string_dyn_alloc (1024);
    if (!result)
        return NULL;

    length = utf8_strlen_screen (plugin_get_name (hook->plugin)) +
        ((hook->subplugin && hook->subplugin[0]) ? utf8_strlen_screen (hook->subplugin) + 1 : 0) +
        utf8_strlen_screen (HOOK_COMMAND(hook, command)) + 7;
    snprintf (str_format, sizeof (str_format),
              "%%-%ds%%s", length);
    first_line_displayed = 0;
    ptr_string = (HOOK_COMMAND(hook, args) && HOOK_COMMAND(hook, args)[0]) ?
        _(HOOK_COMMAND(hook, args)) : empty_string;
    while (ptr_string)
    {
        string = NULL;
        pos_double_pipe = strstr (ptr_string, "||");
        if (pos_double_pipe)
        {
            pos_end = pos_double_pipe - 1;
            while ((pos_end > ptr_string) && (pos_end[0] == ' '))
            {
                pos_end--;
            }
            string = string_strndup (ptr_string,
                                     pos_end - ptr_string + 1);
        }
        if (first_line_displayed)
        {
            if (string_asprintf (&temp, str_format, " ",
                                 (string) ? string : ptr_string) >= 0)
            {
                string_dyn_concat (result, "\n", -1);
                string_dyn_concat (result, temp, -1);
                free (temp);
            }
        }
        else
        {
            if (string_asprintf (
                    &temp,
                    "%s[%s%s%s%s%s%s%s]  %s/%s  %s%s",
                    GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS),
                    GUI_COLOR(GUI_COLOR_CHAT),
                    plugin_get_name (hook->plugin),
                    (hook->subplugin && hook->subplugin[0]) ? GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS) : "",
                    (hook->subplugin && hook->subplugin[0]) ? "/" : "",
                    (hook->subplugin && hook->subplugin[0]) ? GUI_COLOR(GUI_COLOR_CHAT) : "",
                    (hook->subplugin && hook->subplugin[0]) ? hook->subplugin : "",
                    GUI_COLOR(GUI_COLOR_CHAT_DELIMITERS),
                    GUI_COLOR(GUI_COLOR_CHAT_BUFFER),
                    HOOK_COMMAND(hook, command),
                    GUI_COLOR(GUI_COLOR_CHAT),
                    (string) ? string : ptr_string) >= 0)
            {
                string_dyn_concat (result, temp, -1);
                free (temp);
            }
            first_line_displayed = 1;
        }
        free (string);

        if (pos_double_pipe)
        {
            ptr_string = pos_double_pipe + 2;
            while (ptr_string[0] == ' ')
            {
                ptr_string++;
            }
        }
        else
            ptr_string = NULL;
    }
    if (HOOK_COMMAND(hook, description) && HOOK_COMMAND(hook, description)[0])
    {
        string_dyn_concat (result, "\n\n", -1);
        string_dyn_concat (result, _(HOOK_COMMAND(hook, description)), -1);
    }
    args_desc = hook_command_format_args_description (
        HOOK_COMMAND(hook, args_description));
    if (args_desc && args_desc[0])
    {
        string_dyn_concat (result, "\n\n", -1);
        string_dyn_concat (result, args_desc, -1);
    }
    free (args_desc);

    return string_dyn_free (result, 0);
}

/*
 * Hook a command.
 *
 * Return pointer to new hook, NULL if error.
 */

struct t_hook *
hook_command (struct t_weechat_plugin *plugin, const char *command,
              const char *description,
              const char *args, const char *args_description,
              const char *completion,
              t_hook_callback_command *callback,
              const void *callback_pointer,
              void *callback_data)
{
    struct t_hook *new_hook;
    struct t_hook_command *new_hook_command;
    int priority;
    const char *ptr_command;

    if (!callback)
        return NULL;

    if (hook_command_search (plugin, command))
    {
        gui_chat_printf (NULL,
                         _("%sAnother command \"%s\" already exists for "
                           "plugin \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         command,
                         plugin_get_name (plugin));
        return NULL;
    }

    new_hook = malloc (sizeof (*new_hook));
    if (!new_hook)
        return NULL;
    new_hook_command = malloc (sizeof (*new_hook_command));
    if (!new_hook_command)
    {
        free (new_hook);
        return NULL;
    }

    string_get_priority_and_name (command, &priority, &ptr_command,
                                  HOOK_PRIORITY_DEFAULT);
    hook_init_data (new_hook, plugin, HOOK_TYPE_COMMAND, priority,
                    callback_pointer, callback_data);

    new_hook->hook_data = new_hook_command;
    new_hook_command->callback = callback;
    new_hook_command->command = strdup ((ptr_command) ? ptr_command :
                                        ((command) ? command : ""));
    new_hook_command->description = strdup ((description) ? description : "");
    new_hook_command->args = strdup ((args) ? args : "");
    new_hook_command->args_description = strdup ((args_description) ?
                                                 args_description : "");
    new_hook_command->completion = strdup ((completion) ? completion : "");

    /* Build completion variables for command. */
    new_hook_command->cplt_num_templates = 0;
    new_hook_command->cplt_templates = NULL;
    new_hook_command->cplt_templates_static = NULL;
    new_hook_command->cplt_template_num_args = NULL;
    new_hook_command->cplt_template_args = NULL;
    new_hook_command->cplt_template_num_args_concat = 0;
    new_hook_command->cplt_template_args_concat = NULL;
    hook_command_build_completion (new_hook_command);

    new_hook_command->keep_spaces_right = 0;

    hook_add_to_list (new_hook);

    return new_hook;
}

/*
 * Execute a command hook.
 *
 * Return:
 *   HOOK_COMMAND_EXEC_OK: command executed successfully
 *   HOOK_COMMAND_EXEC_ERROR: command executed and failed
 *   HOOK_COMMAND_EXEC_NOT_FOUND: command not found
 *   HOOK_COMMAND_EXEC_AMBIGUOUS_PLUGINS: command is ambiguous (same command
 *     exists for another plugin, and we don't know which one to run)
 *   HOOK_COMMAND_EXEC_AMBIGUOUS_INCOMPLETE: command is ambiguous (incomplete
 *     command and multiple commands start with this name)
 *   HOOK_COMMAND_EXEC_RUNNING: command is already running
 */

int
hook_command_exec (struct t_gui_buffer *buffer, int any_plugin,
                   struct t_weechat_plugin *plugin, const char *string)
{
    struct t_hook *ptr_hook, *next_hook;
    struct t_hook *hook_plugin, *hook_other_plugin, *hook_other_plugin2;
    struct t_hook *hook_incomplete_command;
    struct t_hook_exec_cb hook_exec_cb;
    char **argv, **argv_eol, *command_name;
    const char *ptr_string, *pos;
    int argc, rc, length_command_name, allow_incomplete_commands;
    int count_other_plugin, count_incomplete_commands, flags;

    if (!buffer || !string || !string[0])
        return HOOK_COMMAND_EXEC_NOT_FOUND;

    if (hook_command_run_exec (buffer, string) == WEECHAT_RC_OK_EAT)
        return HOOK_COMMAND_EXEC_OK;

    ptr_string = utf8_next_char (string);
    pos = strchr (ptr_string, ' ');
    command_name = (pos) ?
        string_strndup (ptr_string, pos - ptr_string) : strdup (ptr_string);
    if (!command_name)
        return HOOK_COMMAND_EXEC_NOT_FOUND;
    length_command_name = utf8_strlen (command_name);

    hook_exec_start ();

    hook_plugin = NULL;
    hook_other_plugin = NULL;
    hook_other_plugin2 = NULL;
    hook_incomplete_command = NULL;
    count_other_plugin = 0;
    allow_incomplete_commands = CONFIG_BOOLEAN(config_look_command_incomplete);
    count_incomplete_commands = 0;
    ptr_hook = weechat_hooks[HOOK_TYPE_COMMAND];
    while (ptr_hook)
    {
        next_hook = ptr_hook->next_hook;

        if (!ptr_hook->deleted)
        {
            if (strcmp (command_name, HOOK_COMMAND(ptr_hook, command)) == 0)
            {
                if (ptr_hook->plugin == plugin)
                {
                    if (!hook_plugin)
                        hook_plugin = ptr_hook;
                }
                else
                {
                    if (any_plugin)
                    {
                        if (!hook_other_plugin)
                            hook_other_plugin = ptr_hook;
                        else if (!hook_other_plugin2)
                            hook_other_plugin2 = ptr_hook;
                        count_other_plugin++;
                    }
                }
            }
            else if (allow_incomplete_commands
                     && (string_strncmp (command_name,
                                         HOOK_COMMAND(ptr_hook, command),
                                         length_command_name) == 0))
            {
                hook_incomplete_command = ptr_hook;
                count_incomplete_commands++;
            }
        }

        ptr_hook = next_hook;
    }

    rc = HOOK_COMMAND_EXEC_NOT_FOUND;
    ptr_hook = NULL;

    if (hook_plugin || hook_other_plugin)
    {
        if (!hook_plugin && (count_other_plugin > 1)
            && (hook_other_plugin->priority == hook_other_plugin2->priority))
        {
            /*
             * Ambiguous: no command for current plugin, but more than one
             * command was found for other plugins with the same priority
             * => we don't know which one to run!
             */
            rc = HOOK_COMMAND_EXEC_AMBIGUOUS_PLUGINS;
        }
        else
        {
            if (hook_plugin && hook_other_plugin)
            {
                /*
                 * If we have a command in current plugin and another plugin,
                 * choose the command with the higher priority (if priority
                 * is the same, always choose the command for the current
                 * plugin).
                 */
                ptr_hook = (hook_other_plugin->priority > hook_plugin->priority) ?
                    hook_other_plugin : hook_plugin;
            }
            else
            {
                /*
                 * Choose the command for current plugin, if found, otherwise
                 * use command found in another plugin.
                 */
                ptr_hook = (hook_plugin) ? hook_plugin : hook_other_plugin;
            }
        }
    }
    else if (hook_incomplete_command)
    {
        if (count_incomplete_commands == 1)
            ptr_hook = hook_incomplete_command;
        else
            rc = HOOK_COMMAND_EXEC_AMBIGUOUS_INCOMPLETE;
    }

    /* Execute the command for the hook found. */
    if (ptr_hook)
    {
        if (ptr_hook->running >= HOOK_COMMAND_MAX_CALLS)
        {
            /* Loop in execution of command => do NOT execute again. */
            rc = HOOK_COMMAND_EXEC_RUNNING;
        }
        else
        {
            /* Split arguments. */
            argv = string_split (string, " ", NULL,
                                 WEECHAT_STRING_SPLIT_STRIP_LEFT
                                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                 0, &argc);
            if (argc == 0)
            {
                string_free_split (argv);
                rc = HOOK_COMMAND_EXEC_NOT_FOUND;
                goto end;
            }
            flags = WEECHAT_STRING_SPLIT_STRIP_LEFT
                | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS
                | WEECHAT_STRING_SPLIT_KEEP_EOL;
            if (!HOOK_COMMAND(ptr_hook, keep_spaces_right))
                flags |= WEECHAT_STRING_SPLIT_STRIP_RIGHT;
            argv_eol = string_split (string, " ", NULL, flags, 0, NULL);

            /* Execute the command. */
            hook_callback_start (ptr_hook, &hook_exec_cb);
            rc = (int) (HOOK_COMMAND(ptr_hook, callback))
                (ptr_hook->callback_pointer,
                 ptr_hook->callback_data,
                 buffer,
                 argc,
                 argv,
                 argv_eol);
            hook_callback_end (ptr_hook, &hook_exec_cb);
            if (rc == WEECHAT_RC_ERROR)
                rc = HOOK_COMMAND_EXEC_ERROR;
            else
                rc = HOOK_COMMAND_EXEC_OK;

            string_free_split (argv);
            string_free_split (argv_eol);
        }
    }

end:
    free (command_name);

    hook_exec_end ();

    return rc;
}

/*
 * Get relevance for cmd2 (existing command) compared to cmd1 (non-existing
 * command).
 *
 * Both commands are in lower case.
 *
 * Return a number based on the Levenshtein distance between two commands,
 * lower is better.
 */

int
hook_command_similar_get_relevance (const char *cmd1, int length_cmd1,
                                    const char *cmd2, int length_cmd2)
{
    const char *pos;
    int relevance;

    /* Perfect match if commands are the same (different case). */
    if (strcmp (cmd1, cmd2) == 0)
        return HOOK_COMMAND_SIMILAR_DIFF_CASE_ONLY;

    /* Init relevance with Levenshtein distance (lower is better). */
    relevance = string_levenshtein (cmd1, cmd2, 1);

    /* Bonus if one command includes the other. */
    pos = (length_cmd1 < length_cmd2) ?
        strstr (cmd2, cmd1) : strstr (cmd1, cmd2);
    if (pos)
    {
        relevance /= 4;
        /* Extra bonus if match is at beginning. */
        if ((pos == cmd1) || (pos == cmd2))
            relevance -= 2;
    }
    else
    {
        /* Down-rank if no chars in common between two words. */
        if (string_get_common_bytes_count (cmd1, cmd2) == 0)
            relevance *= 2;
    }

    return relevance;
}

/*
 * Compare similar commands to sort them by relevance (lower number first:
 * best relevance).
 */

int
hook_command_similar_cmp_cb (void *data, struct t_arraylist *arraylist,
                             void *pointer1, void *pointer2)
{
    struct t_hook_command_similar *ptr_cmd1, *ptr_cmd2;

    /* Make C compiler happy. */
    (void) data;
    (void) arraylist;

    ptr_cmd1 = (struct t_hook_command_similar *)pointer1;
    ptr_cmd2 = (struct t_hook_command_similar *)pointer2;

    if (ptr_cmd1->relevance < ptr_cmd2->relevance)
        return -1;

    if (ptr_cmd1->relevance > ptr_cmd2->relevance)
        return 1;

    return string_strcasecmp (ptr_cmd1->command, ptr_cmd2->command);
}

/*
 * Free a similar command.
 */

void
hook_command_similar_free_cb (void *data, struct t_arraylist *arraylist,
                              void *pointer)
{
    /* Make C compiler happy. */
    (void) data;
    (void) arraylist;

    free (pointer);
}

/*
 * Build an arraylist with similar commands.
 *
 * Note: result must be freed after use.
 */

struct t_arraylist *
hook_command_build_list_similar_commands (const char *command)
{
    struct t_arraylist *list_commands;
    struct t_hook *ptr_hook;
    struct t_hook_command_similar *cmd_similar;
    char *cmd1, *cmd2;
    int length_cmd1, length_cmd2, relevance;

    cmd1 = string_tolower (command);
    if (!cmd1)
        return NULL;

    length_cmd1 = strlen (cmd1);

    list_commands = arraylist_new (64, 1, 0,
                                   &hook_command_similar_cmp_cb, NULL,
                                   &hook_command_similar_free_cb, NULL);

    for (ptr_hook = weechat_hooks[HOOK_TYPE_COMMAND]; ptr_hook;
         ptr_hook = ptr_hook->next_hook)
    {
        if (ptr_hook->deleted)
            continue;
        cmd2 = string_tolower (HOOK_COMMAND(ptr_hook, command));
        if (!cmd2)
            continue;
        length_cmd2 = strlen (cmd2);
        relevance = hook_command_similar_get_relevance (cmd1, length_cmd1,
                                                        cmd2, length_cmd2);
        cmd_similar = (struct t_hook_command_similar *)malloc (
            sizeof (*cmd_similar));
        if (cmd_similar)
        {
            cmd_similar->command = HOOK_COMMAND(ptr_hook, command);
            cmd_similar->relevance = relevance;
        }
        arraylist_add (list_commands, cmd_similar);
        free (cmd2);
    }

    free (cmd1);

    return list_commands;
}

/*
 * Display an error on unknown command, with a list of existing similar
 * command names.
 */

void
hook_command_display_error_unknown (const char *command)
{
    struct t_arraylist *list_commands;
    struct t_hook_command_similar *cmd_similar;
    char **str_commands;
    int i, list_size, found, found_diff_case_only;

    if (!command || !command[0])
        return;

    list_commands = hook_command_build_list_similar_commands (command);
    if (!list_commands)
        return;

    str_commands = string_dyn_alloc (256);
    if (!str_commands)
    {
        arraylist_free (list_commands);
        return;
    }

    found = 0;
    found_diff_case_only = 0;
    list_size = arraylist_size (list_commands);
    for (i = 0; i < list_size; i++)
    {
        cmd_similar = (struct t_hook_command_similar *)arraylist_get (
            list_commands, i);
        if (cmd_similar->relevance >= 3)
            break;
        if (found > 0)
            string_dyn_concat (str_commands, ", ", -1);
        string_dyn_concat (str_commands, cmd_similar->command, -1);
        found++;
        if (cmd_similar->relevance == HOOK_COMMAND_SIMILAR_DIFF_CASE_ONLY)
            found_diff_case_only++;
        if (found >= 5)
            break;
    }
    if (found == 0)
        string_dyn_concat (str_commands, "-", -1);

    gui_chat_printf_date_tags (
        NULL,
        0, GUI_FILTER_TAG_NO_FILTER,
        (found_diff_case_only > 0) ?
        _("%sUnknown command \"%s\" (commands are case-sensitive, "
          "type /help for help), "
          "commands with similar name: %s") :
        _("%sUnknown command \"%s\" (type /help for help), "
          "commands with similar name: %s"),
        gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
        command,
        *str_commands);

    string_dyn_free (str_commands, 1);
    arraylist_free (list_commands);
}

/*
 * Free data in a command hook.
 */

void
hook_command_free_data (struct t_hook *hook)
{
    int i;

    if (!hook || !hook->hook_data)
        return;

    if (HOOK_COMMAND(hook, command))
    {
        free (HOOK_COMMAND(hook, command));
        HOOK_COMMAND(hook, command) = NULL;
    }
    if (HOOK_COMMAND(hook, description))
    {
        free (HOOK_COMMAND(hook, description));
        HOOK_COMMAND(hook, description) = NULL;
    }
    if (HOOK_COMMAND(hook, args))
    {
        free (HOOK_COMMAND(hook, args));
        HOOK_COMMAND(hook, args) = NULL;
    }
    if (HOOK_COMMAND(hook, args_description))
    {
        free (HOOK_COMMAND(hook, args_description));
        HOOK_COMMAND(hook, args_description) = NULL;
    }
    if (HOOK_COMMAND(hook, completion))
    {
        free (HOOK_COMMAND(hook, completion));
        HOOK_COMMAND(hook, completion) = NULL;
    }
    if (HOOK_COMMAND(hook, cplt_templates))
    {
        for (i = 0; i < HOOK_COMMAND(hook, cplt_num_templates); i++)
        {
            free (HOOK_COMMAND(hook, cplt_templates)[i]);
            free (HOOK_COMMAND(hook, cplt_templates_static)[i]);
            string_free_split (HOOK_COMMAND(hook, cplt_template_args)[i]);
        }
        free (HOOK_COMMAND(hook, cplt_templates));
    }
    if (HOOK_COMMAND(hook, cplt_templates_static))
    {
        free (HOOK_COMMAND(hook, cplt_templates_static));
        HOOK_COMMAND(hook, cplt_templates_static) = NULL;
    }
    if (HOOK_COMMAND(hook, cplt_template_num_args))
    {
        free (HOOK_COMMAND(hook, cplt_template_num_args));
        HOOK_COMMAND(hook, cplt_template_num_args) = NULL;
    }
    if (HOOK_COMMAND(hook, cplt_template_args))
    {
        free (HOOK_COMMAND(hook, cplt_template_args));
        HOOK_COMMAND(hook, cplt_template_args) = NULL;
    }
    if (HOOK_COMMAND(hook, cplt_template_args_concat))
    {
        for (i = 0;
             i < HOOK_COMMAND(hook, cplt_template_num_args_concat);
             i++)
        {
            free (HOOK_COMMAND(hook, cplt_template_args_concat[i]));
        }
        free (HOOK_COMMAND(hook, cplt_template_args_concat));
        HOOK_COMMAND(hook, cplt_template_args_concat) = NULL;
    }

    free (hook->hook_data);
    hook->hook_data = NULL;
}

/*
 * Return hdata for command hook.
 */

struct t_hdata *
hook_command_hdata_hook_command_cb (const void *pointer, void *data,
                                    const char *hdata_name)
{
    struct t_hdata *hdata;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    hdata = hdata_new (NULL, hdata_name, NULL, NULL, 0, 0, NULL, NULL);
    if (hdata)
    {
        HDATA_VAR(struct t_hook_command, callback, POINTER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, command, STRING, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, description, STRING, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, args, STRING, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, args_description, STRING, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, completion, STRING, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, cplt_num_templates, INTEGER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, cplt_templates, POINTER, 0, "*,cplt_num_templates", NULL);
        HDATA_VAR(struct t_hook_command, cplt_templates_static, POINTER, 0, "*,cplt_num_templates", NULL);
        HDATA_VAR(struct t_hook_command, cplt_template_num_args, INTEGER, 0, "*,cplt_num_templates", NULL);
        HDATA_VAR(struct t_hook_command, cplt_template_args, POINTER, 0, "*,cplt_num_templates", NULL);
        HDATA_VAR(struct t_hook_command, cplt_template_num_args_concat, INTEGER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_command, cplt_template_args_concat, POINTER, 0, "*,cplt_template_num_args_concat", NULL);
        HDATA_VAR(struct t_hook_command, keep_spaces_right, INTEGER, 0, NULL, NULL);
    }
    return hdata;
}

/*
 * Add command hook data in the infolist item.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
hook_command_add_to_infolist (struct t_infolist_item *item,
                              struct t_hook *hook)
{
    char *args_desc_nls;

    if (!item || !hook || !hook->hook_data)
        return 0;

    if (!infolist_new_var_pointer (item, "callback", HOOK_COMMAND(hook, callback)))
        return 0;
    if (!infolist_new_var_string (item, "command", HOOK_COMMAND(hook, command)))
        return 0;
    if (!infolist_new_var_string (item, "description",
                                  HOOK_COMMAND(hook, description)))
        return 0;
    if (!infolist_new_var_string (item, "description_nls",
                                  (HOOK_COMMAND(hook, description)
                                   && HOOK_COMMAND(hook, description)[0]) ?
                                  _(HOOK_COMMAND(hook, description)) : ""))
        return 0;
    if (!infolist_new_var_string (item, "args",
                                  HOOK_COMMAND(hook, args)))
        return 0;
    if (!infolist_new_var_string (item, "args_nls",
                                  (HOOK_COMMAND(hook, args)
                                   && HOOK_COMMAND(hook, args)[0]) ?
                                  _(HOOK_COMMAND(hook, args)) : ""))
        return 0;
    if (!infolist_new_var_string (item, "args_description",
                                  HOOK_COMMAND(hook, args_description)))
        return 0;
    args_desc_nls = hook_command_format_args_description (
        HOOK_COMMAND(hook, args_description));
    if (!infolist_new_var_string (item, "args_description_nls",
                                  (args_desc_nls) ? args_desc_nls : ""))
    {
        free (args_desc_nls);
        return 0;
    }
    free (args_desc_nls);
    if (!infolist_new_var_string (item, "completion", HOOK_COMMAND(hook, completion)))
        return 0;
    if (!infolist_new_var_integer (item, "keep_spaces_right", HOOK_COMMAND(hook, keep_spaces_right)))
        return 0;

    return 1;
}

/*
 * Print command hook data in WeeChat log file (usually for crash dump).
 */

void
hook_command_print_log (struct t_hook *hook)
{
    int i, j;

    if (!hook || !hook->hook_data)
        return;

    log_printf ("  command data:");
    log_printf ("    callback. . . . . . . : %p", HOOK_COMMAND(hook, callback));
    log_printf ("    command . . . . . . . : '%s'", HOOK_COMMAND(hook, command));
    log_printf ("    description . . . . . : '%s'", HOOK_COMMAND(hook, description));
    log_printf ("    args. . . . . . . . . : '%s'", HOOK_COMMAND(hook, args));
    log_printf ("    args_description. . . : '%s'", HOOK_COMMAND(hook, args_description));
    log_printf ("    completion. . . . . . : '%s'", HOOK_COMMAND(hook, completion));
    log_printf ("    cplt_num_templates. . : %d", HOOK_COMMAND(hook, cplt_num_templates));
    for (i = 0; i < HOOK_COMMAND(hook, cplt_num_templates); i++)
    {
        log_printf ("    cplt_templates[%04d] . . . : '%s'",
                    i, HOOK_COMMAND(hook, cplt_templates)[i]);
        log_printf ("    cplt_templates_static[%04d]: '%s'",
                    i, HOOK_COMMAND(hook, cplt_templates_static)[i]);
        log_printf ("      num_args. . . . . . : %d",
                    HOOK_COMMAND(hook, cplt_template_num_args)[i]);
        for (j = 0; j < HOOK_COMMAND(hook, cplt_template_num_args)[i]; j++)
        {
            log_printf ("      args[%04d]. . . . . : '%s'",
                        j, HOOK_COMMAND(hook, cplt_template_args)[i][j]);
        }
    }
    log_printf ("    num_args_concat . . . : %d", HOOK_COMMAND(hook, cplt_template_num_args_concat));
    for (i = 0; i < HOOK_COMMAND(hook, cplt_template_num_args_concat); i++)
    {
        log_printf ("    args_concat[%04d] . . : '%s'",
                    i, HOOK_COMMAND(hook, cplt_template_args_concat)[i]);
    }
    log_printf ("    keep_spaces_right . . : %d", HOOK_COMMAND(hook, keep_spaces_right));
}
