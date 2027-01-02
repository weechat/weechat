/*
 * SPDX-FileCopyrightText: 2008-2010 Dmitry Kobylin <fnfal@academ.tsc.ru>
 * SPDX-FileCopyrightText: 2008-2027 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Tcl plugin for WeeChat */

#define _GNU_SOURCE

#undef _

#include <dlfcn.h>
#include <tcl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <stdlib.h>
#include <string.h>

#include "../weechat-plugin.h"
#include "../plugin-script.h"
#include "weechat-tcl.h"
#include "weechat-tcl-api.h"


WEECHAT_PLUGIN_NAME(TCL_PLUGIN_NAME);
WEECHAT_PLUGIN_DESCRIPTION(N_("Support of tcl scripts"));
WEECHAT_PLUGIN_AUTHOR("Dmitry Kobylin <fnfal@academ.tsc.ru>");
WEECHAT_PLUGIN_VERSION(WEECHAT_VERSION);
WEECHAT_PLUGIN_LICENSE(WEECHAT_LICENSE);
WEECHAT_PLUGIN_PRIORITY(TCL_PLUGIN_PRIORITY);

/* Functions of Tcl < 8.6.11 have other names. */
#if (TCL_MAJOR_VERSION < 9) && !defined(Tcl_CreateChild)
#define Tcl_CreateChild Tcl_CreateSlave
#endif

struct t_weechat_plugin *weechat_tcl_plugin = NULL;

struct t_plugin_script_data tcl_data;

struct t_config_file *tcl_config_file = NULL;
struct t_config_option *tcl_config_look_check_license = NULL;
struct t_config_option *tcl_config_look_eval_keep_context = NULL;

int tcl_quiet = 0;

struct t_plugin_script *tcl_script_eval = NULL;
int tcl_eval_mode = 0;
int tcl_eval_send_input = 0;
int tcl_eval_exec_commands = 0;
struct t_gui_buffer *tcl_eval_buffer = NULL;
#define TCL_EVAL_SCRIPT                                                 \
    "proc script_tcl_eval {code} {\n"                                   \
    "    uplevel #0 $code\n"                                            \
    "}\n"                                                               \
    "\n"                                                                \
    "weechat::register \"" WEECHAT_SCRIPT_EVAL_NAME "\" \"\" \"1.0\" "  \
    "\"" WEECHAT_LICENSE "\" \"Evaluation of source code\" \"\" \"\"\n"

/* Name of the original tcl command "puts" (replaced by WeeChat). */
#define TCL_PUTS_ORIG "::weechat::__puts"

/* Name of the original tcl command "unknown" in the root interpreter. */
#define TCL_UNKNOWN_ORIG "::weechat::__unknown"

/* Root interpreter: interpreters of scripts are its children. */
Tcl_Interp *tcl_root_interp = NULL;
/* Number of interpreters created for scripts (used for their names). */
unsigned long tcl_interp_count = 0;

struct t_plugin_script *tcl_scripts = NULL;
struct t_plugin_script *last_tcl_script = NULL;
char **tcl_buffer_output = NULL;      /* output of eval                 */

/*
 * String used to execute action "install":
 * when signal "tcl_script_install" is received, name of string
 * is added to this string, to be installed later by a timer (when nothing is
 * running in script).
 */
char *tcl_action_install_list = NULL;

/*
 * String used to execute action "remove":
 * when signal "tcl_script_remove" is received, name of string
 * is added to this string, to be removed later by a timer (when nothing is
 * running in script).
 */
char *tcl_action_remove_list = NULL;

/*
 * String used to execute action "autoload":
 * when signal "tcl_script_autoload" is received, name of string
 * is added to this string, to autoload or disable autoload later by a timer
 * (when nothing is running in script).
 */
char *tcl_action_autoload_list = NULL;

Tcl_Interp* cinterp;


/*
 * Callback called for each key/value in a hashtable.
 */

void
weechat_tcl_hashtable_map_cb (void *data,
                              struct t_hashtable *hashtable,
                              const char *key,
                              const char *value)
{
    void **data_array;
    Tcl_Interp *interp;
    Tcl_Obj *dict;

    /* Make C compiler happy. */
    (void) hashtable;

    data_array = (void **)data;
    interp = data_array[0];
    dict = data_array[1];

    Tcl_DictObjPut (interp, dict,
                    Tcl_NewStringObj (key, -1),
                    Tcl_NewStringObj (value, -1));
}

/*
 * Convert a WeeChat hashtable to a tcl dict.
 */

Tcl_Obj *
weechat_tcl_hashtable_to_dict (Tcl_Interp *interp,
                               struct t_hashtable *hashtable)
{
    Tcl_Obj *dict;
    void *data[2];

    dict = Tcl_NewDictObj ();
    if (!dict)
        return NULL;

    data[0] = interp;
    data[1] = dict;

    weechat_hashtable_map_string (hashtable, &weechat_tcl_hashtable_map_cb,
                                  data);

    return dict;
}

/*
 * Convert a tcl dict to a WeeChat hashtable.
 *
 * If the value is not a dict, an empty hashtable is returned.
 *
 * Note: hashtable must be freed after use.
 */

struct t_hashtable *
weechat_tcl_dict_to_hashtable (Tcl_Interp *interp, Tcl_Obj *dict,
                               int size, const char *type_keys,
                               const char *type_values)
{
    struct t_hashtable *hashtable;
    Tcl_DictSearch search;
    Tcl_Obj *key, *value;
    int done;

    hashtable = weechat_hashtable_new (size, type_keys, type_values,
                                       NULL, NULL);
    if (!hashtable)
        return NULL;

    if (Tcl_DictObjFirst (interp, dict, &search, &key, &value, &done) == TCL_OK)
    {
        for (; !done ; Tcl_DictObjNext (&search, &key, &value, &done))
        {
            if (strcmp (type_values, WEECHAT_HASHTABLE_STRING) == 0)
            {
                weechat_hashtable_set (hashtable,
                                       Tcl_GetString (key),
                                       Tcl_GetString (value));
            }
            else if (strcmp (type_values, WEECHAT_HASHTABLE_POINTER) == 0)
            {
                weechat_hashtable_set (hashtable,
                                       Tcl_GetString (key),
                                       plugin_script_str2ptr (
                                           weechat_tcl_plugin,
                                           NULL, NULL,
                                           Tcl_GetString (value)));
            }
        }
        Tcl_DictObjDone (&search);
    }

    return hashtable;
}

/*
 * Search the script using a tcl interpreter.
 *
 * Returns pointer to script found, NULL if the interpreter is not used by a
 * registered script.
 */

struct t_plugin_script *
weechat_tcl_script_search_interp (Tcl_Interp *interp)
{
    return (struct t_plugin_script *)Tcl_GetAssocData (interp,
                                                       TCL_ASSOC_SCRIPT,
                                                       NULL);
}

/*
 * Free the output buffer of an interpreter (called when the interpreter is
 * deleted).
 */

void
weechat_tcl_output_free_cb (ClientData client_data, Tcl_Interp *interp)
{
    /* Make C compiler happy. */
    (void) interp;

    weechat_string_dyn_free ((char **)client_data, 1);
}

/*
 * Get the output buffer of an interpreter: the eval interpreter uses the
 * buffer "tcl_buffer_output", other interpreters have their own buffer,
 * created if "create" is 1.
 *
 * Returns pointer to output buffer, NULL if not found or error.
 */

char **
weechat_tcl_output_buffer (Tcl_Interp *interp, int create)
{
    char **buffer;

    if (tcl_script_eval && (tcl_script_eval->interpreter == interp))
        return tcl_buffer_output;

    buffer = (char **)Tcl_GetAssocData (interp, TCL_ASSOC_OUTPUT, NULL);
    if (!buffer && create)
    {
        buffer = weechat_string_dyn_alloc (256);
        if (buffer)
        {
            Tcl_SetAssocData (interp, TCL_ASSOC_OUTPUT,
                              &weechat_tcl_output_free_cb, buffer);
        }
    }

    return buffer;
}

/*
 * Flush output of an interpreter.
 */

void
weechat_tcl_output_flush (Tcl_Interp *interp)
{
    struct t_plugin_script *ptr_script;
    const char *ptr_command;
    char **buffer, *temp_buffer, *command;
    int eval;

    buffer = weechat_tcl_output_buffer (interp, 0);
    if (!buffer || !(*buffer)[0])
        return;

    eval = (tcl_eval_mode && (buffer == tcl_buffer_output));

    /* If there's no buffer, we catch the output, so there's no flush. */
    if (eval && !tcl_eval_buffer)
        return;

    temp_buffer = strdup (*buffer);
    if (!temp_buffer)
        return;

    weechat_string_dyn_copy (buffer, NULL);

    if (eval)
    {
        if (tcl_eval_send_input)
        {
            if (tcl_eval_exec_commands)
                ptr_command = temp_buffer;
            else
                ptr_command = weechat_string_input_for_buffer (temp_buffer);
            if (ptr_command)
            {
                weechat_command (tcl_eval_buffer, temp_buffer);
            }
            else
            {
                if (weechat_asprintf (&command,
                                      "%c%s",
                                      temp_buffer[0],
                                      temp_buffer) >= 0)
                {
                    weechat_command (tcl_eval_buffer,
                                     (command[0]) ? command : " ");
                    free (command);
                }
            }
        }
        else
        {
            weechat_printf (tcl_eval_buffer, "%s", temp_buffer);
        }
    }
    else
    {
        /* Script (no eval mode) */
        ptr_script = weechat_tcl_script_search_interp (interp);
        weechat_printf (
            NULL,
            weechat_gettext ("%s: stdout/stderr (%s): %s"),
            TCL_PLUGIN_NAME,
            (ptr_script) ? ptr_script->name : "?",
            temp_buffer);
    }

    free (temp_buffer);
}

/*
 * Redirection for stdout and stderr: replacement of tcl command "puts".
 *
 * Output to any other channel (or with invalid arguments) is sent to the
 * original tcl command "puts".
 */

int
weechat_tcl_output (ClientData clientData, Tcl_Interp *interp,
                    int objc, Tcl_Obj *const objv[])
{
    Tcl_Obj **new_objv;
    const char *ptr_channel;
    char **buffer, *ptr_msg, *ptr_newline;
    int i, rc, index_msg, newline;

    /* Make C compiler happy. */
    (void) clientData;

    ptr_channel = NULL;
    index_msg = -1;
    newline = 1;

    switch (objc)
    {
        case 2:
            /* puts string */
            index_msg = 1;
            break;
        case 3:
            /* puts -nonewline string || puts channel string */
            if (strcmp (Tcl_GetString (objv[1]), "-nonewline") == 0)
                newline = 0;
            else
                ptr_channel = Tcl_GetString (objv[1]);
            index_msg = 2;
            break;
        case 4:
            /* puts -nonewline channel string */
            if (strcmp (Tcl_GetString (objv[1]), "-nonewline") == 0)
            {
                newline = 0;
                ptr_channel = Tcl_GetString (objv[2]);
                index_msg = 3;
            }
            break;
    }

    if ((index_msg < 0)
        || (ptr_channel
            && (strcmp (ptr_channel, "stdout") != 0)
            && (strcmp (ptr_channel, "stderr") != 0)))
    {
        new_objv = malloc (objc * sizeof (*new_objv));
        if (!new_objv)
            return TCL_ERROR;
        new_objv[0] = Tcl_NewStringObj (TCL_PUTS_ORIG, -1);
        Tcl_IncrRefCount (new_objv[0]);
        for (i = 1; i < objc; i++)
        {
            new_objv[i] = objv[i];
        }
        rc = Tcl_EvalObjv (interp, objc, new_objv, 0);
        Tcl_DecrRefCount (new_objv[0]);
        free (new_objv);
        return rc;
    }

    buffer = weechat_tcl_output_buffer (interp, 1);
    if (!buffer)
        return TCL_ERROR;

    ptr_msg = Tcl_GetString (objv[index_msg]);
    while ((ptr_newline = strchr (ptr_msg, '\n')) != NULL)
    {
        weechat_string_dyn_concat (buffer, ptr_msg, ptr_newline - ptr_msg);
        weechat_tcl_output_flush (interp);
        ptr_msg = ++ptr_newline;
    }
    weechat_string_dyn_concat (buffer, ptr_msg, -1);
    if (newline)
        weechat_tcl_output_flush (interp);

    return TCL_OK;
}

/*
 * Redirect stdout and stderr in an interpreter: replace command "puts".
 */

void
weechat_tcl_redirect_output (Tcl_Interp *interp)
{
    Tcl_Eval (interp, "rename ::puts " TCL_PUTS_ORIG);
    Tcl_CreateObjCommand (interp, "::puts",
                          &weechat_tcl_output,
                          (ClientData) NULL,
                          (Tcl_CmdDeleteProc*)NULL);
}

/*
 * Execute a tcl function.
 */

void *
weechat_tcl_exec (struct t_plugin_script *script,
                  int ret_type, const char *function,
                  const char *format, void **argv)
{
    int argc, i, rc;
    int *ret_i;
    char *ret_cv;
    void *ret_val;
    Tcl_Obj *cmdlist;
    Tcl_Interp *interp;

    interp = (Tcl_Interp*)script->interpreter;

    if (function && function[0])
    {
        cmdlist = Tcl_NewListObj (0, NULL);
        Tcl_IncrRefCount (cmdlist); /* +1 */
        Tcl_ListObjAppendElement (interp, cmdlist, Tcl_NewStringObj (function,-1));
    }
    else
    {
        return NULL;
    }

    if (format && format[0])
    {
        argc = strlen (format);
        for (i = 0; i < argc; i++)
        {
            switch (format[i])
            {
                case 's': /* String */
                    Tcl_ListObjAppendElement (interp, cmdlist,
                                              Tcl_NewStringObj (argv[i], -1));
                    break;
                case 'i': /* Integer */
                    Tcl_ListObjAppendElement (interp, cmdlist,
                                              Tcl_NewIntObj (*((int *)argv[i])));
                    break;
                case 'h': /* Hash */
                    Tcl_ListObjAppendElement (interp, cmdlist,
                                              weechat_tcl_hashtable_to_dict (interp, argv[i]));
                    break;
            }
        }
    }

    script->running++;
    rc = Tcl_EvalObjEx (interp, cmdlist, TCL_EVAL_DIRECT);
    script->running--;

    weechat_tcl_output_flush (interp);

    if (rc == TCL_OK)
    {
        Tcl_DecrRefCount (cmdlist);  /* -1 */
        ret_val = NULL;
        if (ret_type == WEECHAT_SCRIPT_EXEC_STRING)
        {
            ret_cv = Tcl_GetString (Tcl_GetObjResult (interp));
            if (ret_cv)
                ret_val = (void *)strdup (ret_cv);
            else
                ret_val = NULL;
        }
        else if (ret_type == WEECHAT_SCRIPT_EXEC_POINTER)
        {
            ret_cv = Tcl_GetString (Tcl_GetObjResult (interp));
            if (ret_cv)
            {
                ret_val = plugin_script_str2ptr (weechat_tcl_plugin,
                                                 script->name, function,
                                                 ret_cv);
            }
            else
                ret_val = NULL;
        }
        else if ( ret_type == WEECHAT_SCRIPT_EXEC_INT
                  && Tcl_GetIntFromObj (interp, Tcl_GetObjResult (interp), &i) == TCL_OK)
        {
            ret_i = (int *)malloc (sizeof (*ret_i));
            if (ret_i)
                *ret_i = i;
            ret_val = (void *)ret_i;
        }
        else if (ret_type == WEECHAT_SCRIPT_EXEC_HASHTABLE)
        {
            ret_val = weechat_tcl_dict_to_hashtable (interp,
                                                     Tcl_GetObjResult (interp),
                                                     WEECHAT_SCRIPT_HASHTABLE_DEFAULT_SIZE,
                                                     WEECHAT_HASHTABLE_STRING,
                                                     WEECHAT_HASHTABLE_STRING);
        }

        if (ret_val)
            return ret_val;

        if (ret_type != WEECHAT_SCRIPT_EXEC_IGNORE)
        {
            weechat_printf (NULL,
                            weechat_gettext ("%s%s: function \"%s\" must "
                                             "return a valid value"),
                            weechat_prefix ("error"), TCL_PLUGIN_NAME,
                            function);
        }

        return NULL;
    }

    Tcl_DecrRefCount (cmdlist);  /* -1 */
    weechat_printf (NULL,
                    weechat_gettext ("%s%s: unable to run function \"%s\": %s"),
                    weechat_prefix ("error"), TCL_PLUGIN_NAME, function,
                    Tcl_GetString (Tcl_GetObjResult (interp)));

    return NULL;
}

/*
 * Search the script in which a command sent to the root interpreter must be
 * executed: the first script being executed that has this command (for
 * example a script which called command "update"), otherwise the first script
 * that has it.
 *
 * Commands in namespace "::tcl" are internal commands of Tcl, used by the root
 * interpreter itself: they are never searched in scripts.
 *
 * Return pointer to script found, NULL if not found.
 */

struct t_plugin_script *
weechat_tcl_search_script_with_command (const char *command)
{
    struct t_plugin_script *ptr_script;
    int running;

    if ((strncmp (command, "::tcl::", 7) == 0)
        || (strncmp (command, "tcl::", 5) == 0))
    {
        return NULL;
    }

    /* Search first in scripts being executed, then in other scripts. */
    for (running = 1; running >= 0; running--)
    {
        for (ptr_script = tcl_scripts; ptr_script;
             ptr_script = ptr_script->next_script)
        {
            if ((((ptr_script->running > 0) ? 1 : 0) == running)
                && ptr_script->interpreter
                && Tcl_FindCommand ((Tcl_Interp *)ptr_script->interpreter,
                                    command, NULL, TCL_GLOBAL_ONLY))
            {
                return ptr_script;
            }
        }
    }

    return NULL;
}

/*
 * Execute a command in the interpreter of a script, and copy the result to
 * another interpreter (with the error info and error code, if any).
 *
 * Return the Tcl return code of the command.
 */

int
weechat_tcl_eval_in_script (struct t_plugin_script *script, Tcl_Interp *interp,
                            int objc, Tcl_Obj *const objv[])
{
    Tcl_Interp *script_interp;
    Tcl_InterpState state;
    Tcl_Obj *options;
    int rc;

    script_interp = (Tcl_Interp *)script->interpreter;

    /*
     * The script may be running (for example in command "update"): its state
     * is restored after the execution of the command.
     */
    state = Tcl_SaveInterpState (script_interp, TCL_OK);

    script->running++;
    rc = Tcl_EvalObjv (script_interp, objc, objv, TCL_EVAL_GLOBAL);
    script->running--;

    weechat_tcl_output_flush (script_interp);

    Tcl_SetObjResult (interp, Tcl_GetObjResult (script_interp));
    if (rc != TCL_OK)
    {
        options = Tcl_GetReturnOptions (script_interp, rc);
        Tcl_IncrRefCount (options);
        rc = Tcl_SetReturnOptions (interp, options);
        Tcl_DecrRefCount (options);
    }

    (void) Tcl_RestoreInterpState (script_interp, state);

    return rc;
}

/*
 * Check if a command is the one set with "thread::errorproc", called by the
 * extension "Thread" when there is an error in a thread, with two arguments:
 * the thread id (like "tid0x7f0123456789") and the error.
 *
 * Return:
 *   1: command is the error procedure
 *   0: command is not the error procedure
 */

int
weechat_tcl_is_thread_errorproc (Tcl_Interp *interp,
                                 int objc, Tcl_Obj *const objv[])
{
    struct t_plugin_script *ptr_script;
    Tcl_Obj *command;
    int rc;

    if ((objc != 3) || (strncmp (Tcl_GetString (objv[1]), "tid", 3) != 0))
        return 0;

    /* The name is unknown if no script uses the extension any more. */
    ptr_script = weechat_tcl_search_script_with_command ("thread::errorproc");
    if (!ptr_script)
        return 1;

    command = Tcl_NewStringObj ("thread::errorproc", -1);
    Tcl_IncrRefCount (command);
    rc = weechat_tcl_eval_in_script (ptr_script, interp, 1, &command);
    Tcl_DecrRefCount (command);

    return ((rc == TCL_OK)
            && (strcmp (Tcl_GetString (Tcl_GetObjResult (interp)),
                        Tcl_GetString (objv[0])) == 0)) ? 1 : 0;
}

/*
 * Execute a command which does not exist in the root interpreter
 * (replacement of tcl command "unknown" in this interpreter).
 *
 * The extension "Thread" runs in the root interpreter the code sent by other
 * threads to the WeeChat thread, and the command set with "thread::errorproc":
 * the command is executed in the script that defines it, or with the original
 * command "unknown", which loads the commands of the Tcl library.
 *
 * An error in the command set with "thread::errorproc" (or if it is not found,
 * for example if the script has been unloaded) is displayed but not returned:
 * the extension would execute this command again, in an infinite loop.
 */

int
weechat_tcl_root_unknown (ClientData clientData, Tcl_Interp *interp,
                          int objc, Tcl_Obj *const objv[])
{
    struct t_plugin_script *ptr_script;
    const char *ptr_command;
    Tcl_Obj **new_objv, *error;
    int i, rc;

    /* Make C compiler happy. */
    (void) clientData;

    if (objc < 2)
        return TCL_OK;

    ptr_command = Tcl_GetString (objv[1]);

    ptr_script = weechat_tcl_search_script_with_command (ptr_command);
    if (ptr_script)
    {
        rc = weechat_tcl_eval_in_script (ptr_script, interp,
                                         objc - 1, objv + 1);
    }
    else if ((strcmp (ptr_command, "bgerror") == 0) && (objc == 3))
    {
        /* Background error, not handled by a script. */
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: error: %s"),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME,
                        Tcl_GetString (objv[2]));
        return TCL_OK;
    }
    else if (Tcl_FindCommand (interp, TCL_UNKNOWN_ORIG, NULL, TCL_GLOBAL_ONLY))
    {
        new_objv = malloc (objc * sizeof (*new_objv));
        if (!new_objv)
            return TCL_ERROR;
        new_objv[0] = Tcl_NewStringObj (TCL_UNKNOWN_ORIG, -1);
        Tcl_IncrRefCount (new_objv[0]);
        for (i = 1; i < objc; i++)
        {
            new_objv[i] = objv[i];
        }
        rc = Tcl_EvalObjv (interp, objc, new_objv, 0);
        Tcl_DecrRefCount (new_objv[0]);
        free (new_objv);
    }
    else
    {
        Tcl_ResetResult (interp);
        Tcl_AppendResult (interp, "invalid command name \"", ptr_command, "\"",
                          (char *)NULL);
        rc = TCL_ERROR;
    }

    if (rc != TCL_ERROR)
        return rc;

    error = Tcl_GetObjResult (interp);
    Tcl_IncrRefCount (error);
    if (weechat_tcl_is_thread_errorproc (interp, objc - 1, objv + 1))
    {
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: unable to run function \"%s\": %s"),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME,
                        ptr_command, Tcl_GetString (error));
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: error: %s"),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME,
                        Tcl_GetString (objv[3]));
        Tcl_ResetResult (interp);
        rc = TCL_OK;
    }
    Tcl_DecrRefCount (error);

    return rc;
}

/*
 * Create an interpreter for a script, as a child of the root interpreter.
 *
 * The name of the child, which is also a command in the root interpreter, is
 * generated: "__weechat_script1", "__weechat_script2", ...
 *
 * Return pointer to new interpreter, NULL if error.
 */

Tcl_Interp *
weechat_tcl_interp_new (void)
{
    char name[64];

    if (!tcl_root_interp)
        return NULL;

    tcl_interp_count++;
    snprintf (name, sizeof (name), "__weechat_script%lu", tcl_interp_count);

    return Tcl_CreateChild (tcl_root_interp, name, 0);
}

/*
 * Load a tcl script.
 *
 * If code is NULL, read and execute the file content.
 * If code is not NULL, execute it (the file is not read).
 *
 * Return pointer to new registered script, NULL if error.
 */

struct t_plugin_script *
weechat_tcl_load (const char *filename, const char *code)
{
    struct t_plugin_script *new_script, *ptr_script;
    Tcl_Interp *interp;
    struct stat buf;
    int rc;

    if (!code && (stat (filename, &buf) != 0))
    {
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: script \"%s\" not found"),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME, filename);
        return NULL;
    }

    if ((weechat_tcl_plugin->debug >= 2) || !tcl_quiet)
    {
        weechat_printf (NULL,
                        weechat_gettext ("%s: loading script \"%s\""),
                        TCL_PLUGIN_NAME, filename);
    }

    new_script = NULL;

    if (!(interp = weechat_tcl_interp_new ())) {
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: unable to create new "
                                         "interpreter"),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME);
        if (tcl_root_interp)
        {
            weechat_printf (NULL,
                            weechat_gettext ("%s%s: error: %s"),
                            weechat_prefix ("error"), TCL_PLUGIN_NAME,
                            Tcl_GetString (Tcl_GetObjResult (tcl_root_interp)));
        }
        goto end;
    }

    /* Filename used by function "register" while the code is executed. */
    Tcl_SetAssocData (interp, TCL_ASSOC_FILENAME, NULL, (ClientData)filename);

    weechat_tcl_api_init (interp);

    weechat_tcl_redirect_output (interp);

    if (code)
    {
        /* Execute code without reading file. */
        rc = Tcl_EvalEx (interp, code, -1, TCL_EVAL_GLOBAL);
    }
    else
    {
        /* Read and execute code from file. */
        rc = Tcl_EvalFile (interp, filename);
    }

    Tcl_DeleteAssocData (interp, TCL_ASSOC_FILENAME);

    /* Script registered by the code executed (NULL if not registered). */
    ptr_script = weechat_tcl_script_search_interp (interp);

    weechat_tcl_output_flush (interp);

    if (rc != TCL_OK)
    {
        if (code)
        {
            weechat_printf (NULL,
                            weechat_gettext ("%s%s: unable to execute source "
                                             "code"),
                            weechat_prefix ("error"), TCL_PLUGIN_NAME);
            weechat_printf (NULL,
                            weechat_gettext ("%s%s: error: %s"),
                            weechat_prefix ("error"), TCL_PLUGIN_NAME,
                            Tcl_GetString (Tcl_GetObjResult (interp)));
        }
        else
        {
            weechat_printf (NULL,
                            weechat_gettext ("%s%s: error occurred while "
                                             "parsing file \"%s\": %s"),
                            weechat_prefix ("error"), TCL_PLUGIN_NAME,
                            filename,
                            Tcl_GetString (Tcl_GetObjResult (interp)));
        }

        /* If script was registered, remove it from list. */
        if (ptr_script)
        {
            Tcl_DeleteAssocData (interp, TCL_ASSOC_SCRIPT);
            plugin_script_remove (weechat_tcl_plugin,
                                  &tcl_scripts, &last_tcl_script,
                                  ptr_script);
        }
        Tcl_DeleteInterp (interp);

        goto end;
    }

    if (!ptr_script)
    {
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: function \"register\" not "
                                         "found (or failed) in file \"%s\""),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME, filename);
        Tcl_DeleteInterp (interp);
        goto end;
    }

    /*
     * Set input/close callbacks for buffers created by this script
     * (to restore callbacks after upgrade).
     */
    plugin_script_set_buffer_callbacks (weechat_tcl_plugin,
                                        tcl_scripts,
                                        ptr_script,
                                        &weechat_tcl_api_buffer_input_data_cb,
                                        &weechat_tcl_api_buffer_close_cb);

    (void) weechat_hook_signal_send ("tcl_script_loaded",
                                     WEECHAT_HOOK_SIGNAL_STRING,
                                     ptr_script->filename);

    new_script = ptr_script;

    /* Script is loaded: it can now be unloaded. */
    new_script->running--;

end:
    return new_script;
}

/*
 * Callback for weechat_script_auto_load() function.
 */

void
weechat_tcl_load_cb (void *data, const char *filename)
{
    const char *pos_dot;

    /* Make C compiler happy. */
    (void) data;

    pos_dot = strrchr (filename, '.');
    if (pos_dot && (strcmp (pos_dot, ".tcl") == 0))
        weechat_tcl_load (filename, NULL);
}

/*
 * Unload a tcl script.
 */

void
weechat_tcl_unload (struct t_plugin_script *script)
{
    Tcl_Interp* interp;
    int *rc;
    char *filename;

    if ((weechat_tcl_plugin->debug >= 2) || !tcl_quiet)
    {
        weechat_printf (NULL,
                        weechat_gettext ("%s: unloading script \"%s\""),
                        TCL_PLUGIN_NAME, script->name);
    }

    if (script->shutdown_func && script->shutdown_func[0])
    {
        rc = (int *)weechat_tcl_exec (script,
                                      WEECHAT_SCRIPT_EXEC_INT,
                                      script->shutdown_func,
                                      NULL, NULL);
        free (rc);
    }

    filename = strdup (script->filename);
    interp = (Tcl_Interp*)script->interpreter;

    /*
     * Display the last line if it does not end with a newline (output of
     * eval is kept: it is returned by info "tcl_eval").
     */
    if (script != tcl_script_eval)
        weechat_tcl_output_flush (interp);

    /* API functions called while the interpreter is deleted find no script. */
    Tcl_DeleteAssocData (interp, TCL_ASSOC_SCRIPT);

    plugin_script_remove (weechat_tcl_plugin, &tcl_scripts, &last_tcl_script, script);

    Tcl_DeleteInterp (interp);

    (void) weechat_hook_signal_send ("tcl_script_unloaded",
                                     WEECHAT_HOOK_SIGNAL_STRING, filename);
    free (filename);
}

/*
 * Unload a tcl script by name.
 */

void
weechat_tcl_unload_name (const char *name)
{
    struct t_plugin_script *ptr_script;

    ptr_script = plugin_script_search (tcl_scripts, name);
    if (ptr_script)
    {
        weechat_tcl_unload (ptr_script);
        if (!tcl_quiet)
        {
            weechat_printf (NULL,
                            weechat_gettext ("%s: script \"%s\" unloaded"),
                            TCL_PLUGIN_NAME, name);
        }
    }
    else
    {
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: script \"%s\" not loaded"),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME, name);
    }
}

/*
 * Unload all tcl scripts.
 */

void
weechat_tcl_unload_all (void)
{
    while (tcl_scripts)
    {
        weechat_tcl_unload (tcl_scripts);
    }
}

/*
 * Reload a tcl script by name.
 */

void
weechat_tcl_reload_name (const char *name)
{
    struct t_plugin_script *ptr_script;
    char *filename;

    ptr_script = plugin_script_search (tcl_scripts, name);
    if (ptr_script)
    {
        filename = strdup (ptr_script->filename);
        if (filename)
        {
            weechat_tcl_unload (ptr_script);
            if (!tcl_quiet)
            {
                weechat_printf (NULL,
                                weechat_gettext ("%s: script \"%s\" unloaded"),
                                TCL_PLUGIN_NAME, name);
            }
            weechat_tcl_load (filename, NULL);
            free (filename);
        }
    }
    else
    {
        weechat_printf (NULL,
                        weechat_gettext ("%s%s: script \"%s\" not loaded"),
                        weechat_prefix ("error"), TCL_PLUGIN_NAME, name);
    }
}

/*
 * Evaluate TCL source code.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
weechat_tcl_eval (struct t_gui_buffer *buffer, int send_to_buffer_as_input,
                  int exec_commands, const char *code)
{
    void *func_argv[1], *result;
    int old_tcl_quiet;

    if (!tcl_script_eval)
    {
        old_tcl_quiet = tcl_quiet;
        tcl_quiet = 1;
        tcl_script_eval = weechat_tcl_load (WEECHAT_SCRIPT_EVAL_NAME,
                                            TCL_EVAL_SCRIPT);
        tcl_quiet = old_tcl_quiet;
        if (!tcl_script_eval)
            return 0;
    }

    weechat_tcl_output_flush (tcl_script_eval->interpreter);

    tcl_eval_mode = 1;
    tcl_eval_send_input = send_to_buffer_as_input;
    tcl_eval_exec_commands = exec_commands;
    tcl_eval_buffer = buffer;

    func_argv[0] = (char *)code;
    result = weechat_tcl_exec (tcl_script_eval,
                               WEECHAT_SCRIPT_EXEC_IGNORE,
                               "script_tcl_eval",
                               "s", func_argv);
    /* Result is ignored. */
    free (result);

    weechat_tcl_output_flush (tcl_script_eval->interpreter);

    tcl_eval_mode = 0;
    tcl_eval_send_input = 0;
    tcl_eval_exec_commands = 0;
    tcl_eval_buffer = NULL;

    if (!weechat_config_boolean (tcl_config_look_eval_keep_context))
    {
        old_tcl_quiet = tcl_quiet;
        tcl_quiet = 1;
        weechat_tcl_unload (tcl_script_eval);
        tcl_quiet = old_tcl_quiet;
        tcl_script_eval = NULL;
    }

    return 1;
}

/*
 * Callback for command "/tcl".
 */

int
weechat_tcl_command_cb (const void *pointer, void *data,
                        struct t_gui_buffer *buffer,
                         int argc, char **argv, char **argv_eol)
{
    char *ptr_name, *ptr_code, *path_script;
    int i, send_to_buffer_as_input, exec_commands, old_tcl_quiet;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    /*
     * Unloading a script while one of its functions is running would crash
     * WeeChat: in this case the command is executed later.
     */
    if (plugin_script_delay_unload (weechat_tcl_plugin, tcl_scripts,
                                    buffer, argc, argv, argv_eol))
    {
        return WEECHAT_RC_OK;
    }

    if (argc == 1)
    {
        plugin_script_display_list (weechat_tcl_plugin, tcl_scripts,
                                    NULL, 0);
    }
    else if (argc == 2)
    {
        if (weechat_strcmp (argv[1], "list") == 0)
        {
            plugin_script_display_list (weechat_tcl_plugin, tcl_scripts,
                                        NULL, 0);
        }
        else if (weechat_strcmp (argv[1], "listfull") == 0)
        {
            plugin_script_display_list (weechat_tcl_plugin, tcl_scripts,
                                        NULL, 1);
        }
        else if (weechat_strcmp (argv[1], "autoload") == 0)
        {
            plugin_script_auto_load (weechat_tcl_plugin, &weechat_tcl_load_cb);
        }
        else if (weechat_strcmp (argv[1], "reload") == 0)
        {
            weechat_tcl_unload_all ();
            plugin_script_auto_load (weechat_tcl_plugin, &weechat_tcl_load_cb);
        }
        else if (weechat_strcmp (argv[1], "unload") == 0)
        {
            weechat_tcl_unload_all ();
        }
        else if (weechat_strcmp (argv[1], "version") == 0)
        {
            plugin_script_display_interpreter (weechat_tcl_plugin, 0);
        }
        else
            WEECHAT_COMMAND_ERROR;
    }
    else
    {
        if (weechat_strcmp (argv[1], "list") == 0)
        {
            plugin_script_display_list (weechat_tcl_plugin, tcl_scripts,
                                        argv_eol[2], 0);
        }
        else if (weechat_strcmp (argv[1], "listfull") == 0)
        {
            plugin_script_display_list (weechat_tcl_plugin, tcl_scripts,
                                        argv_eol[2], 1);
        }
        else if ((weechat_strcmp (argv[1], "load") == 0)
                 || (weechat_strcmp (argv[1], "reload") == 0)
                 || (weechat_strcmp (argv[1], "unload") == 0))
        {
            old_tcl_quiet = tcl_quiet;
            ptr_name = argv_eol[2];
            if (strncmp (ptr_name, "-q ", 3) == 0)
            {
                tcl_quiet = 1;
                ptr_name += 3;
                while (ptr_name[0] == ' ')
                {
                    ptr_name++;
                }
            }
            if (weechat_strcmp (argv[1], "load") == 0)
            {
                /* Load tcl script. */
                path_script = plugin_script_search_path (weechat_tcl_plugin,
                                                         ptr_name, 1);
                weechat_tcl_load ((path_script) ? path_script : ptr_name,
                                  NULL);
                free (path_script);
            }
            else if (weechat_strcmp (argv[1], "reload") == 0)
            {
                /* Reload one tcl script. */
                weechat_tcl_reload_name (ptr_name);
            }
            else if (weechat_strcmp (argv[1], "unload") == 0)
            {
                /* Unload tcl script. */
                weechat_tcl_unload_name (ptr_name);
            }
            tcl_quiet = old_tcl_quiet;
        }
        else if (weechat_strcmp (argv[1], "eval") == 0)
        {
            send_to_buffer_as_input = 0;
            exec_commands = 0;
            ptr_code = argv_eol[2];
            for (i = 2; i < argc; i++)
            {
                if (argv[i][0] == '-')
                {
                    if (strcmp (argv[i], "-o") == 0)
                    {
                        if (i + 1 >= argc)
                            WEECHAT_COMMAND_ERROR;
                        send_to_buffer_as_input = 1;
                        exec_commands = 0;
                        ptr_code = argv_eol[i + 1];
                    }
                    else if (strcmp (argv[i], "-oc") == 0)
                    {
                        if (i + 1 >= argc)
                            WEECHAT_COMMAND_ERROR;
                        send_to_buffer_as_input = 1;
                        exec_commands = 1;
                        ptr_code = argv_eol[i + 1];
                    }
                }
                else
                    break;
            }
            if (!weechat_tcl_eval (buffer, send_to_buffer_as_input,
                                   exec_commands, ptr_code))
                WEECHAT_COMMAND_ERROR;
        }
        else
            WEECHAT_COMMAND_ERROR;
    }

    return WEECHAT_RC_OK;
}

/*
 * Add tcl scripts to completion list.
 */

int
weechat_tcl_completion_cb (const void *pointer, void *data,
                           const char *completion_item,
                            struct t_gui_buffer *buffer,
                            struct t_gui_completion *completion)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) completion_item;
    (void) buffer;

    plugin_script_completion (weechat_tcl_plugin, completion, tcl_scripts);

    return WEECHAT_RC_OK;
}

/*
 * Return hdata for tcl scripts.
 */

struct t_hdata *
weechat_tcl_hdata_cb (const void *pointer, void *data,
                      const char *hdata_name)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    return plugin_script_hdata_script (weechat_plugin,
                                       &tcl_scripts, &last_tcl_script,
                                       hdata_name);
}

/*
 * Return tcl info "tcl_eval".
 */

char *
weechat_tcl_info_eval_cb (const void *pointer, void *data,
                          const char *info_name,
                          const char *arguments)
{
    char *output;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;

    weechat_tcl_eval (NULL, 0, 0, (arguments) ? arguments : "");
    output = strdup (*tcl_buffer_output);
    weechat_string_dyn_copy (tcl_buffer_output, NULL);

    return output;
}

/*
 * Return infolist with tcl scripts.
 */

struct t_infolist *
weechat_tcl_infolist_cb (const void *pointer, void *data,
                         const char *infolist_name,
                         void *obj_pointer, const char *arguments)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    if (!infolist_name || !infolist_name[0])
        return NULL;

    if (strcmp (infolist_name, "tcl_script") == 0)
    {
        return plugin_script_infolist_list_scripts (weechat_tcl_plugin,
                                                    tcl_scripts, obj_pointer,
                                                    arguments);
    }

    return NULL;
}

/*
 * Dump tcl plugin data in WeeChat log file.
 */

int
weechat_tcl_signal_debug_dump_cb (const void *pointer, void *data,
                                  const char *signal,
                                  const char *type_data, void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    if (!signal_data || (strcmp ((char *)signal_data, TCL_PLUGIN_NAME) == 0))
    {
        plugin_script_print_log (weechat_tcl_plugin, tcl_scripts);
    }

    return WEECHAT_RC_OK;
}

/*
 * Timer for executing actions.
 */

int
weechat_tcl_timer_action_cb (const void *pointer, void *data,
                             int remaining_calls)
{
    /* Make C compiler happy. */
    (void) data;
    (void) remaining_calls;

    if (pointer)
    {
        if (pointer == &tcl_action_install_list)
        {
            plugin_script_action_install (weechat_tcl_plugin,
                                          &tcl_scripts,
                                          &weechat_tcl_unload,
                                          &weechat_tcl_load,
                                          &tcl_quiet,
                                          &tcl_action_install_list);
        }
        else if (pointer == &tcl_action_remove_list)
        {
            plugin_script_action_remove (weechat_tcl_plugin,
                                         &tcl_scripts,
                                         &weechat_tcl_unload,
                                         &tcl_quiet,
                                         &tcl_action_remove_list);
        }
        else if (pointer == &tcl_action_autoload_list)
        {
            plugin_script_action_autoload (weechat_tcl_plugin,
                                           &tcl_quiet,
                                           &tcl_action_autoload_list);
        }
    }

    return WEECHAT_RC_OK;
}

/*
 * Callback called when a script action is asked (install/remove a script).
 */

int
weechat_tcl_signal_script_action_cb (const void *pointer, void *data,
                                     const char *signal,
                                     const char *type_data,
                                     void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    if (strcmp (type_data, WEECHAT_HOOK_SIGNAL_STRING) == 0)
    {
        if (strcmp (signal, "tcl_script_install") == 0)
        {
            plugin_script_action_add (&tcl_action_install_list,
                                      (const char *)signal_data);
            weechat_hook_timer (1, 0, 1,
                                &weechat_tcl_timer_action_cb,
                                &tcl_action_install_list, NULL);
        }
        else if (strcmp (signal, "tcl_script_remove") == 0)
        {
            plugin_script_action_add (&tcl_action_remove_list,
                                      (const char *)signal_data);
            weechat_hook_timer (1, 0, 1,
                                &weechat_tcl_timer_action_cb,
                                &tcl_action_remove_list, NULL);
        }
        else if (strcmp (signal, "tcl_script_autoload") == 0)
        {
            plugin_script_action_add (&tcl_action_autoload_list,
                                      (const char *)signal_data);
            weechat_hook_timer (1, 0, 1,
                                &weechat_tcl_timer_action_cb,
                                &tcl_action_autoload_list, NULL);
        }
    }

    return WEECHAT_RC_OK;
}

/*
 * Set the standard channels of Tcl (stdin, stdout, stderr) to "/dev/null",
 * so that scripts do not read or write the terminal used by WeeChat.
 *
 * The standard channels are specific to each thread: the ones of threads
 * created by scripts (with the Tcl extension "Thread") are not changed.
 *
 * Output of command "puts" on stdout and stderr is still displayed in WeeChat
 * (see function weechat_tcl_output).
 */

void
weechat_tcl_std_channels_init (void)
{
    int types[3] = { TCL_STDIN, TCL_STDOUT, TCL_STDERR };
    Tcl_Channel channel;
    int i;

    for (i = 0; i < 3; i++)
    {
        channel = Tcl_OpenFileChannel (NULL, "/dev/null",
                                       (types[i] == TCL_STDIN) ? "r" : "w",
                                       0);
        if (channel)
        {
            Tcl_SetStdChannel (channel, types[i]);
            /* Add a reference, removed when the plugin is unloaded. */
            Tcl_RegisterChannel (NULL, channel);
            /* Root interpreter kept after unload of the plugin. */
            if (tcl_root_interp
                && !Tcl_IsChannelRegistered (tcl_root_interp, channel))
            {
                Tcl_RegisterChannel (tcl_root_interp, channel);
            }
        }
    }
}

/*
 * Release the standard channels of Tcl (stdin, stdout, stderr), set by
 * function weechat_tcl_std_channels_init.
 */

void
weechat_tcl_std_channels_end (void)
{
    int types[3] = { TCL_STDIN, TCL_STDOUT, TCL_STDERR };
    Tcl_Channel channel;
    int i;

    for (i = 0; i < 3; i++)
    {
        /* The channel is NULL if it has been closed by a script. */
        channel = Tcl_GetStdChannel (types[i]);
        if (channel)
        {
            if (tcl_root_interp
                && Tcl_IsChannelRegistered (tcl_root_interp, channel))
            {
                Tcl_UnregisterChannel (tcl_root_interp, channel);
            }
            Tcl_UnregisterChannel (NULL, channel);
        }
    }
}

/*
 * Keep the plugin and the Tcl library in memory when the plugin is unloaded.
 *
 * Threads created by a script (extension "Thread") can still run code of the
 * library after the plugin is unloaded, and Tcl ≥ 9.0 does not close the file
 * descriptors used by its event loop: without this, WeeChat can crash and file
 * descriptors are leaked each time the plugin is reloaded.
 *
 * The plugin is kept so that the root interpreter is kept too: extension
 * "Thread" runs the Tcl code sent to the WeeChat thread by other threads in
 * the root interpreter, and keeps a pointer to it after the plugin is
 * unloaded. The Tcl library, used by the plugin, is kept with it.
 *
 * Do nothing if the system does not support flag RTLD_NODELETE.
 */

void
weechat_tcl_keep_plugin (void)
{
#ifdef RTLD_NODELETE
    const char *ptr_filename;
    Dl_info dl_info;

    /*
     * The address of a function specific to this plugin is used: other
     * plugins have a function "weechat_plugin_init".
     */
    if (!dladdr ((void *)weechat_tcl_keep_plugin, &dl_info))
        return;

    /*
     * The file name is read through a pointer: dli_fname is a pointer on
     * most systems (may be NULL), but an array on Cygwin.
     */
    ptr_filename = dl_info.dli_fname;
    if (ptr_filename && ptr_filename[0])
        dlopen (ptr_filename, RTLD_NOW | RTLD_NODELETE);
#endif /* RTLD_NODELETE */
}

/*
 * Create the root interpreter, parent of interpreters of scripts, or use the
 * one created before the plugin was unloaded (it is never deleted).
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
weechat_tcl_root_interp_init (void)
{
    if (tcl_root_interp)
        return 1;

    tcl_root_interp = Tcl_CreateInterp ();
    if (!tcl_root_interp)
        return 0;

    /* Load the Tcl library (required by some commands, for example "clock"). */
    (void) Tcl_Init (tcl_root_interp);

    weechat_tcl_redirect_output (tcl_root_interp);

    /* Execute in scripts the commands which are not in this interpreter. */
    Tcl_Eval (tcl_root_interp, "rename ::unknown " TCL_UNKNOWN_ORIG);
    Tcl_CreateObjCommand (tcl_root_interp, "::unknown",
                          &weechat_tcl_root_unknown,
                          (ClientData) NULL,
                          (Tcl_CmdDeleteProc*)NULL);

    return 1;
}

/*
 * Initialize tcl plugin.
 */

int
weechat_plugin_init (struct t_weechat_plugin *plugin, int argc, char *argv[])
{
    int old_tcl_quiet;

    /* Make C compiler happy. */
    (void) argc;
    (void) argv;

    weechat_tcl_plugin = plugin;

    tcl_quiet = 0;
    tcl_eval_mode = 0;
    tcl_eval_send_input = 0;
    tcl_eval_exec_commands = 0;

    weechat_tcl_keep_plugin ();

    /*
     * Initialize the Tcl library (required by Tcl ≥ 9.1), before any Tcl
     * interpreter is created.
     */
    Tcl_FindExecutable (NULL);

    weechat_tcl_std_channels_init ();

    /* Set interpreter name and version. */
    weechat_hashtable_set (plugin->variables, "interpreter_name",
                           plugin->name);
#ifdef TCL_VERSION
    weechat_hashtable_set (plugin->variables, "interpreter_version",
                           TCL_VERSION);
#else
    weechat_hashtable_set (plugin->variables, "interpreter_version",
                           "");
#endif /* TCL_VERSION */

    /* Initialize stdout/stderr buffer. */
    tcl_buffer_output = weechat_string_dyn_alloc (256);
    if (!tcl_buffer_output)
        return WEECHAT_RC_ERROR;

    tcl_data.config_file = &tcl_config_file;
    tcl_data.config_look_check_license = &tcl_config_look_check_license;
    tcl_data.config_look_eval_keep_context = &tcl_config_look_eval_keep_context;
    tcl_data.scripts = &tcl_scripts;
    tcl_data.last_script = &last_tcl_script;
    tcl_data.callback_command = &weechat_tcl_command_cb;
    tcl_data.callback_completion = &weechat_tcl_completion_cb;
    tcl_data.callback_hdata = &weechat_tcl_hdata_cb;
    tcl_data.callback_info_eval = &weechat_tcl_info_eval_cb;
    tcl_data.callback_infolist = &weechat_tcl_infolist_cb;
    tcl_data.callback_signal_debug_dump = &weechat_tcl_signal_debug_dump_cb;
    tcl_data.callback_signal_script_action = &weechat_tcl_signal_script_action_cb;
    tcl_data.callback_load_file = &weechat_tcl_load_cb;
    tcl_data.init_before_autoload = NULL;
    tcl_data.unload_all = &weechat_tcl_unload_all;

    if (!weechat_tcl_root_interp_init ())
    {
        weechat_string_dyn_free (tcl_buffer_output, 1);
        tcl_buffer_output = NULL;
        return WEECHAT_RC_ERROR;
    }

    old_tcl_quiet = tcl_quiet;
    tcl_quiet = 1;
    plugin_script_init (weechat_tcl_plugin, &tcl_data);
    tcl_quiet = old_tcl_quiet;

    plugin_script_display_short_list (weechat_tcl_plugin,
                                      tcl_scripts);

    /* Initialization OK */
    return WEECHAT_RC_OK;
}

/*
 * End tcl plugin.
 */

int
weechat_plugin_end (struct t_weechat_plugin *plugin)
{
    int old_tcl_quiet;

    /* unload all scripts */
    old_tcl_quiet = tcl_quiet;
    tcl_quiet = 1;
    if (tcl_script_eval)
    {
        weechat_tcl_unload (tcl_script_eval);
        tcl_script_eval = NULL;
    }
    plugin_script_end (plugin, &tcl_data);
    tcl_quiet = old_tcl_quiet;

    weechat_tcl_std_channels_end ();

    /* Free some data. */
    if (tcl_action_install_list)
    {
        free (tcl_action_install_list);
        tcl_action_install_list = NULL;
    }
    if (tcl_action_remove_list)
    {
        free (tcl_action_remove_list);
        tcl_action_remove_list = NULL;
    }
    if (tcl_action_autoload_list)
    {
        free (tcl_action_autoload_list);
        tcl_action_autoload_list = NULL;
    }
    weechat_string_dyn_free (tcl_buffer_output, 1);
    tcl_buffer_output = NULL;

    return WEECHAT_RC_OK;
}
