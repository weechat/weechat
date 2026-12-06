/*
 * SPDX-FileCopyrightText: 2003-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Alias plugin for WeeChat: command aliases */

#include <stdlib.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "../weechat-plugin.h"
#include "alias.h"
#include "alias-command.h"
#include "alias-completion.h"
#include "alias-config.h"
#include "alias-info.h"


WEECHAT_PLUGIN_NAME(ALIAS_PLUGIN_NAME);
WEECHAT_PLUGIN_DESCRIPTION(N_("Alias commands"));
WEECHAT_PLUGIN_AUTHOR("Sébastien Helleu <flashcode@flashtux.org>");
WEECHAT_PLUGIN_VERSION(WEECHAT_VERSION);
WEECHAT_PLUGIN_LICENSE(WEECHAT_LICENSE);
WEECHAT_PLUGIN_PRIORITY(ALIAS_PLUGIN_PRIORITY);

#define ALIAS_IS_ARG_NUMBER(number) ((number >= '1') && (number <= '9'))
#define ALIAS_IS_LOCAL_VAR_CHAR(c) (isalnum ((unsigned char)c) || (c == '_'))

struct t_weechat_plugin *weechat_alias_plugin = NULL;

struct t_alias *alias_list = NULL;
struct t_alias *last_alias = NULL;


/*
 * Check if an alias pointer is valid.
 *
 * Return:
 *   1: alias exists
 *   0; alias does not exist
 */

int
alias_valid (struct t_alias *alias)
{
    struct t_alias *ptr_alias;

    if (!alias)
        return 0;

    for (ptr_alias = alias_list; ptr_alias;
         ptr_alias = ptr_alias->next_alias)
    {
        if (ptr_alias == alias)
            return 1;
    }

    /* Alias not found */
    return 0;
}

/*
 * Search for an alias by name.
 *
 * Return pointer to alias found, NULL if not found.
 */

struct t_alias *
alias_search (const char *alias_name)
{
    struct t_alias *ptr_alias;

    if (!alias_name)
        return NULL;

    for (ptr_alias = alias_list; ptr_alias;
         ptr_alias = ptr_alias->next_alias)
    {
        if (strcmp (alias_name, ptr_alias->name) == 0)
            return ptr_alias;
    }
    return NULL;
}

/*
 * Add word (in range) to alias string.
 */

void
alias_string_add_word_range (char **alias, const char *start, const char *end)
{
    char *word;

    word = weechat_strndup (start, end - start);
    if (word)
    {
        weechat_string_dyn_concat (alias, word, -1);
        free (word);
    }
}

/*
 * Add some arguments to alias string.
 */

void
alias_string_add_arguments (char **alias, char **argv,
                            int arg_start, int arg_end)
{
    int i;

    for (i = arg_start; i <= arg_end; i++)
    {
        if (i != arg_start)
            weechat_string_dyn_concat (alias, " ", -1);
        weechat_string_dyn_concat (alias, argv[i], -1);
    }
}

/*
 * Replace arguments and buffer local variables in alias.
 *
 * Arguments replaced are (n and m in 1..9):
 *   $n   argument n
 *   $-m  arguments from 1 to m
 *   $n-  arguments from n to last
 *   $n-m arguments from n to m
 *   $*   all arguments
 *   $&   all arguments, with double quotes escaped (" replaced by \")
 *   $~   last argument
 *   $var local variable "var" of buffer (kept as-is if not found)
 *
 * A "$" preceded by a backslash is not replaced: "\$" becomes "$".
 *
 * Replacement is made in a single pass, so the user arguments inserted in
 * the alias are never evaluated (local variables are not replaced in user
 * arguments).
 *
 * If args_used is not NULL, it is set to 1 if at least one argument is
 * referenced in the alias, 0 otherwise.
 *
 * Example:
 *
 *   Parameters:
 *     alias_args = "$2 $1 '$3-'"
 *     user_args  = "abc def ghi jkl"
 *
 *   Result = "def abc 'ghi jkl'"
 *
 * Note: result must be freed after use.
 */

char *
alias_replace_args (const char *alias_args, const char *user_args,
                    struct t_gui_buffer *buffer, int *args_used)
{
    char **argv, **result, *temp, *local_var;
    const char *start, *pos, *pos_end_name, *ptr_value;
    int n, m, argc, offset, is_arg;

    if (args_used)
        *args_used = 0;

    if (!alias_args || !user_args)
        return NULL;

    argv = weechat_string_split (user_args, " ", NULL,
                                 WEECHAT_STRING_SPLIT_STRIP_LEFT
                                 | WEECHAT_STRING_SPLIT_STRIP_RIGHT
                                 | WEECHAT_STRING_SPLIT_COLLAPSE_SEPS,
                                 0, &argc);

    result = weechat_string_dyn_alloc (128);
    start = alias_args;
    pos = start;
    while (pos && pos[0])
    {
        offset = 0;
        is_arg = 1;

        if ((pos[0] == '\\') && (pos[1] == '$'))
        {
            offset = 2;
            alias_string_add_word_range (result, start, pos);
            weechat_string_dyn_concat (result, "$", -1);
        }
        else
        {
            if (pos[0] == '$')
            {
                if (pos[1] == '*')
                {
                    /* Replace with all arguments. */
                    offset = 2;
                    if (pos > start)
                        alias_string_add_word_range (result, start, pos);
                    weechat_string_dyn_concat (result, user_args, -1);
                }
                else if (pos[1] == '&')
                {
                    /* Replace with all arguments, auto-escaping double quotes. */
                    offset = 2;
                    if (pos > start)
                        alias_string_add_word_range (result, start, pos);
                    temp = weechat_string_replace (user_args, "\"", "\\\"");
                    if (temp)
                    {
                        weechat_string_dyn_concat (result, temp, -1);
                        free (temp);
                    }
                }
                else if (pos[1] == '~')
                {
                    /* Replace with last argument. */
                    offset = 2;
                    if (pos > start)
                        alias_string_add_word_range (result, start, pos);
                    if (argc > 0)
                        weechat_string_dyn_concat (result, argv[argc - 1], -1);
                }
                else if ((pos[1] == '-') && ALIAS_IS_ARG_NUMBER(pos[2]))
                {
                    /* Replace with arguments 1 to m. */
                    offset = 3;
                    if (pos > start)
                        alias_string_add_word_range (result, start, pos);
                    if (pos[2] - '1' < argc)
                        m = pos[2] - '1';
                    else
                        m = argc - 1;
                    alias_string_add_arguments (result, argv, 0, m);
                }
                else if (ALIAS_IS_ARG_NUMBER(pos[1]))
                {
                    n = pos[1] - '1';
                    if (pos > start)
                        alias_string_add_word_range (result, start, pos);
                    if (pos[2] != '-')
                    {
                        /* Replace with argument n. */
                        offset = 2;
                        if (n < argc)
                            weechat_string_dyn_concat (result, argv[n], -1);
                    }
                    else
                    {
                        if (ALIAS_IS_ARG_NUMBER(pos[3]))
                        {
                            /* Replace with arguments n to m. */
                            offset = 4;
                            if (pos[3] - '1' < argc)
                                m = pos[3] - '1';
                            else
                                m = argc - 1;
                        }
                        else
                        {
                            /* Replace with arguments n to last. */
                            offset = 3;
                            m = argc - 1;
                        }
                        if (n < argc)
                            alias_string_add_arguments (result, argv, n, m);
                    }
                }
                else if (ALIAS_IS_LOCAL_VAR_CHAR(pos[1]))
                {
                    /* Replace with buffer local variable. */
                    is_arg = 0;
                    pos_end_name = pos + 1;
                    while (ALIAS_IS_LOCAL_VAR_CHAR(pos_end_name[0]))
                    {
                        pos_end_name++;
                    }
                    ptr_value = NULL;
                    if (weechat_asprintf (&local_var, "localvar_%.*s",
                                          (int)(pos_end_name - pos - 1),
                                          pos + 1) >= 0)
                    {
                        ptr_value = weechat_buffer_get_string (buffer,
                                                               local_var);
                        free (local_var);
                    }
                    if (ptr_value)
                    {
                        offset = pos_end_name - pos;
                        if (pos > start)
                            alias_string_add_word_range (result, start, pos);
                        weechat_string_dyn_concat (result, ptr_value, -1);
                    }
                }
            }
        }

        if (offset != 0)
        {
            if (is_arg && (pos[0] == '$') && args_used)
                *args_used = 1;
            pos += offset;
            start = pos;
        }
        else
            pos++;
    }

    if (pos > start)
        weechat_string_dyn_concat (result, start, -1);

    weechat_string_free_split (argv);

    return weechat_string_dyn_free (result, 0);
}

/*
 * Run command on buffer.
 */

void
alias_run_command (struct t_gui_buffer **buffer, const char *command)
{
    struct t_gui_buffer *old_current_buffer, *new_current_buffer;

    /* Save current buffer pointer. */
    old_current_buffer = weechat_current_buffer ();

    /* Execute command. */
    weechat_command (*buffer, command);

    /* Get new current buffer. */
    new_current_buffer = weechat_current_buffer ();

    /*
     * If current buffer was changed by command, then we'll use this one for
     * next commands in alias.
     */
    if (old_current_buffer != new_current_buffer)
        *buffer = new_current_buffer;
}

/*
 * Callback for alias: called when user uses an alias.
 */

int
alias_cb (const void *pointer, void *data,
          struct t_gui_buffer *buffer, int argc, char **argv,
          char **argv_eol)
{
    struct t_alias *ptr_alias;
    char **commands, **ptr_cmd, **ptr_next_cmd;
    char *args_replaced, **alias_command;
    int args_used, some_args_replaced;

    /* Make C compiler happy. */
    (void) data;
    (void) argv;

    ptr_alias = (struct t_alias *)pointer;

    if (ptr_alias->running)
    {
        weechat_printf (NULL,
                        _("%s%s: error, circular reference when calling "
                          "alias \"%s\""),
                        weechat_prefix ("error"), ALIAS_PLUGIN_NAME,
                        ptr_alias->name);
        return WEECHAT_RC_OK;
    }
    else
    {
        /* An alias can contain many commands separated by ';'. */
        commands = weechat_string_split_command (ptr_alias->command, ';');
        if (commands)
        {
            some_args_replaced = 0;
            ptr_alias->running = 1;
            for (ptr_cmd = commands; *ptr_cmd; ptr_cmd++)
            {
                ptr_next_cmd = ptr_cmd;
                ptr_next_cmd++;

                args_replaced = alias_replace_args (*ptr_cmd,
                                                    (argc > 1) ? argv_eol[1] : "",
                                                    buffer,
                                                    &args_used);
                if (args_used)
                    some_args_replaced = 1;

                /*
                 * If alias has arguments, they are now
                 * arguments of the last command in the list (if no $1,$2,..$*)
                 * was found.
                 */
                if ((*ptr_next_cmd == NULL) && argv_eol[1] && !some_args_replaced)
                {
                    alias_command = weechat_string_dyn_alloc (128);
                    if (alias_command)
                    {
                        if (!weechat_string_is_command_char (*ptr_cmd))
                            weechat_string_dyn_concat (alias_command, "/", -1);
                        weechat_string_dyn_concat (
                            alias_command,
                            (args_replaced) ? args_replaced : *ptr_cmd,
                            -1);
                        weechat_string_dyn_concat (alias_command, " ", -1);
                        weechat_string_dyn_concat (alias_command, argv_eol[1], -1);
                        alias_run_command (&buffer, *alias_command);
                        weechat_string_dyn_free (alias_command, 1);
                    }
                }
                else
                {
                    if (weechat_string_is_command_char (*ptr_cmd))
                    {
                        alias_run_command (&buffer,
                                           (args_replaced) ? args_replaced : *ptr_cmd);
                    }
                    else
                    {
                        alias_command = weechat_string_dyn_alloc (128);
                        if (alias_command)
                        {
                            weechat_string_dyn_concat (alias_command, "/", -1);
                            weechat_string_dyn_concat (
                                alias_command,
                                (args_replaced) ? args_replaced : *ptr_cmd,
                                -1);
                            alias_run_command (&buffer, *alias_command);
                            weechat_string_dyn_free (alias_command, 1);
                        }
                    }
                }

                free (args_replaced);
            }
            ptr_alias->running = 0;
            weechat_string_free_split_command (commands);
        }
    }
    return WEECHAT_RC_OK;
}

/*
 * Hook command for an alias.
 */

void
alias_hook_command (struct t_alias *alias)
{
    char *str_priority_name, *str_completion;
    const char *ptr_command;

    if (alias->hook)
    {
        weechat_unhook (alias->hook);
        alias->hook = NULL;
    }

    /*
     * Build string with priority and name: the alias priority is 2000, which
     * is greater than default one (1000), so the alias is executed before a
     * command (if a command with same name exists in core or in another plugin).
     */
    weechat_asprintf (&str_priority_name, "2000|%s", alias->name);

    /*
     * If alias has no custom completion, then default is to complete with
     * completion template of target command, for example if alias is
     * "/alias add test /buffer", then str_completion will be "%%buffer".
     */
    str_completion = NULL;
    if (!alias->completion)
    {
        ptr_command = (weechat_string_is_command_char (alias->command)) ?
            weechat_utf8_next_char (alias->command) : alias->command;
        weechat_asprintf (&str_completion, "%%%%%s",
                          (ptr_command) ? ptr_command : "");
    }

    alias->hook = weechat_hook_command (
        (str_priority_name) ? str_priority_name : alias->name,
        alias->command,
        NULL, NULL,
        (str_completion) ? str_completion : alias->completion,
        &alias_cb, alias, NULL);
    weechat_hook_set (alias->hook, "keep_spaces_right", "1");

    free (str_priority_name);
    free (str_completion);
}

/*
 * Search for position of alias (to keep aliases sorted by name).
 */

struct t_alias *
alias_find_pos (const char *name)
{
    struct t_alias *ptr_alias;

    for (ptr_alias = alias_list; ptr_alias; ptr_alias = ptr_alias->next_alias)
    {
        if (weechat_strcmp (name, ptr_alias->name) < 0)
            return ptr_alias;
    }

    /* Position not found (we will add to the end of list) */
    return NULL;
}

/*
 * Insert alias in list of aliases.
 */

void
alias_insert (struct t_alias *alias)
{
    struct t_alias *pos_alias;

    if (alias_list)
    {
        pos_alias = alias_find_pos (alias->name);
        if (pos_alias)
        {
            /* Insert alias into the list (before alias found). */
            alias->prev_alias = pos_alias->prev_alias;
            alias->next_alias = pos_alias;
            if (pos_alias->prev_alias)
                (pos_alias->prev_alias)->next_alias = alias;
            else
                alias_list = alias;
            pos_alias->prev_alias = alias;
        }
        else
        {
            /* Add alias to end of list. */
            alias->prev_alias = last_alias;
            alias->next_alias = NULL;
            last_alias->next_alias = alias;
            last_alias = alias;
        }
    }
    else
    {
        alias->prev_alias = NULL;
        alias->next_alias = NULL;
        alias_list = alias;
        last_alias = alias;
    }
}

/*
 * Remove alias from list of aliases.
 */

void
alias_remove_from_list (struct t_alias *alias)
{
    if (last_alias == alias)
        last_alias = alias->prev_alias;
    if (alias->prev_alias)
        (alias->prev_alias)->next_alias = alias->next_alias;
    else
        alias_list = alias->next_alias;
    if (alias->next_alias)
        (alias->next_alias)->prev_alias = alias->prev_alias;
}

/*
 * Rename an alias.
 *
 * Return:
 *   1: OK
 *   0: error (invalid new name or alias already existing with new name)
 */

int
alias_rename (struct t_alias *alias, const char *new_name)
{
    struct t_config_option *ptr_option;

    if (!alias || !alias_name_valid (new_name) || alias_search (new_name))
        return 0;

    /* Rename options. */
    ptr_option = weechat_config_search_option (
        alias_config_file,
        alias_config_section_cmd,
        alias->name);
    if (ptr_option)
        weechat_config_option_rename (ptr_option, new_name);
    ptr_option = weechat_config_search_option (
        alias_config_file,
        alias_config_section_completion,
        alias->name);
    if (ptr_option)
        weechat_config_option_rename (ptr_option, new_name);

    /* Rename alias. */
    free (alias->name);
    alias->name = strdup (new_name);

    /* Hook command again. */
    alias_hook_command (alias);

    /* Move alias in list (to keep list sorted). */
    alias_remove_from_list (alias);
    alias_insert (alias);

    return 1;
}

/*
 * Free an alias and remove it from list.
 */

void
alias_free (struct t_alias *alias)
{
    if (!alias)
        return;

    alias_remove_from_list (alias);

    /* Free data. */
    weechat_unhook (alias->hook);
    free (alias->name);
    free (alias->command);
    free (alias->completion);

    free (alias);
}

/*
 * Free all aliases.
 */

void
alias_free_all (void)
{
    while (alias_list)
    {
        alias_free (alias_list);
    }
}

/*
 * Update completion for an alias.
 */

void
alias_update_completion (struct t_alias *alias, const char *completion)
{
    /* Update completion in alias. */
    free (alias->completion);
    alias->completion = (completion) ? strdup (completion) : NULL;

    /* Hook command again, with new completion. */
    alias_hook_command (alias);
}

/*
 * Check if an alias name is valid: it must contain neither slashes nor spaces.
 *
 * Return:
 *   1: name is valid
 *   0: name is invalid
 */

int
alias_name_valid (const char *name)
{
    if (!name || !name[0])
        return 0;

    /* No spaces allowed */
    if (strchr (name, ' '))
        return 0;

    /* No slashes allowed */
    if (strchr (name, '/'))
        return 0;

    /* Name is valid */
    return 1;
}

/*
 * Create a new alias and adds it to alias list.
 *
 * Return pointer to new alias, NULL if error.
 */

struct t_alias *
alias_new (const char *name, const char *command, const char *completion)
{
    struct t_alias *new_alias, *ptr_alias;

    if (!alias_name_valid (name))
    {
        weechat_printf (NULL,
                        _("%s%s: invalid alias name: \"%s\""),
                        weechat_prefix ("error"), ALIAS_PLUGIN_NAME,
                        name);
        return NULL;
    }

    if (!command || !command[0])
        return NULL;

    while (name && weechat_string_is_command_char (name))
    {
        name = weechat_utf8_next_char (name);
    }

    if (!name || !name[0])
    {
        weechat_printf (NULL,
                        _("%s%s: invalid alias name: \"%s\""),
                        weechat_prefix ("error"), ALIAS_PLUGIN_NAME,
                        "");
        return NULL;
    }

    ptr_alias = alias_search (name);
    alias_free (ptr_alias);

    new_alias = malloc (sizeof (*new_alias));
    if (new_alias)
    {
        new_alias->hook = NULL;
        new_alias->name = strdup (name);
        new_alias->command = strdup (command);
        new_alias->completion = (completion) ? strdup (completion) : NULL;
        new_alias->running = 0;

        alias_hook_command (new_alias);

        alias_insert (new_alias);
    }

    return new_alias;
}

/*
 * Add an alias in an infolist.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
alias_add_to_infolist (struct t_infolist *infolist, struct t_alias *alias)
{
    struct t_infolist_item *ptr_item;

    if (!infolist || !alias)
        return 0;

    ptr_item = weechat_infolist_new_item (infolist);
    if (!ptr_item)
        return 0;

    if (!weechat_infolist_new_var_pointer (ptr_item, "hook", alias->hook))
        return 0;
    if (!weechat_infolist_new_var_string (ptr_item, "name", alias->name))
        return 0;
    if (!weechat_infolist_new_var_string (ptr_item, "command", alias->command))
        return 0;
    if (!weechat_infolist_new_var_string (ptr_item, "completion", alias->completion))
        return 0;
    if (!weechat_infolist_new_var_integer (ptr_item, "running", alias->running))
        return 0;

    return 1;
}

/*
 * Initialize alias plugin.
 */

int
weechat_plugin_init (struct t_weechat_plugin *plugin, int argc, char *argv[])
{
    /* Make C compiler happy. */
    (void) argc;
    (void) argv;

    weechat_plugin = plugin;

    if (!alias_config_init ())
        return WEECHAT_RC_ERROR;

    alias_config_read ();

    alias_command_init ();

    alias_completion_init ();

    alias_info_init ();

    return WEECHAT_RC_OK;
}

/*
 * End alias plugin.
 */

int
weechat_plugin_end (struct t_weechat_plugin *plugin)
{
    /* Make C compiler happy. */
    (void) plugin;

    alias_config_write ();
    alias_free_all ();
    weechat_config_free (alias_config_file);

    return WEECHAT_RC_OK;
}
