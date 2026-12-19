/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* WeeChat URL hook */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/wait.h>
#include <poll.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>

#include "../weechat.h"
#include "../core-hook.h"
#include "../core-hashtable.h"
#include "../core-hdata.h"
#include "../core-infolist.h"
#include "../core-log.h"
#include "../core-string.h"
#include "../core-url.h"
#include "../../gui/gui-chat.h"
#include "../../plugins/plugin.h"


/*
 * Return description of hook.
 *
 * Note: result must be freed after use.
 */

char *
hook_url_get_description (struct t_hook *hook)
{
    char str_desc[1024];

    snprintf (str_desc, sizeof (str_desc),
              "URL: \"%s\", thread id: %d",
              HOOK_URL(hook, url),
              0);

    return strdup (str_desc);
}

/*
 * Display keys and values of a hashtable.
 */

void
hook_url_hashtable_map_cb (void *data, struct t_hashtable *hashtable,
                           const void *key, const void *value)
{
    /* Make C compiler happy. */
    (void) data;
    (void) hashtable;

    gui_chat_printf (NULL, "    %s: \"%s\"",
                     (const char *)key,
                     (const char *)value);
}

/*
 * Run callback of url hook.
 */

void
hook_url_run_callback (struct t_hook *hook)
{
    if (url_debug)
    {
        gui_chat_printf (NULL, "Running hook_url callback for URL \"%s\":",
                         HOOK_URL(hook, url));
        gui_chat_printf (NULL, "  options:");
        hashtable_map (HOOK_URL(hook, options), &hook_url_hashtable_map_cb, NULL);
        gui_chat_printf (NULL, "  output:");
        hashtable_map (HOOK_URL(hook, output), &hook_url_hashtable_map_cb, NULL);
    }

    (void) (HOOK_URL(hook, callback))
        (hook->callback_pointer,
         hook->callback_data,
         HOOK_URL(hook, url),
         HOOK_URL(hook, options),
         HOOK_URL(hook, output));
}

/*
 * Thread cleanup function: mark thread as not running anymore.
 */

void
hook_url_thread_cleanup (void *hook_pointer)
{
    struct t_hook *hook;
    ssize_t num_written;

    hook = (struct t_hook *)hook_pointer;

    HOOK_URL(hook, thread_running) = 0;

    /* Wake up the main thread (see function hook_url_fd_cb). */
    if (HOOK_URL(hook, thread_pipe_write) >= 0)
    {
        num_written = write (HOOK_URL(hook, thread_pipe_write), "x", 1);
        (void) num_written;
    }
}

/*
 * URL transfer (in a separate thread).
 */

void *
hook_url_transfer_thread (void *hook_pointer)
{
    struct t_hook *hook;
    int url_rc;
    char str_error_code[12];

    hook = (struct t_hook *)hook_pointer;

    pthread_cleanup_push (&hook_url_thread_cleanup, hook);

    url_rc = weeurl_download (HOOK_URL(hook, url),
                              HOOK_URL(hook, options),
                              HOOK_URL(hook, timeout),
                              HOOK_URL(hook, output),
                              &(HOOK_URL(hook, stop_transfer)));

    if (url_rc != 0)
    {
        snprintf (str_error_code, sizeof (str_error_code), "%d", url_rc);
        hashtable_set (HOOK_URL(hook, output), "error_code", str_error_code);
    }

    pthread_cleanup_pop (1);

    pthread_exit (NULL);
}

/*
 * Check if transfer thread has ended: if so, run the callback and remove the
 * URL hook (if not already removed by the callback).
 *
 * Return:
 *   1: transfer thread has ended (hook removed)
 *   0: transfer thread is still running
 */

int
hook_url_check_end (struct t_hook *hook)
{
    const char *ptr_error;

    if (hook->deleted || HOOK_URL(hook, thread_running))
        return 0;

    hook_url_run_callback (hook);
    if (hook->deleted)
        return 1;
    ptr_error = hashtable_get (HOOK_URL(hook, output), "error");
    if ((weechat_debug_core >= 1) && ptr_error && ptr_error[0])
    {
        gui_chat_printf (
            NULL,
            _("%sURL transfer error: %s (URL: \"%s\")"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            ptr_error,
            HOOK_URL(hook, url));
    }
    unhook (hook);

    return 1;
}

/*
 * Callback called when the transfer thread has ended (data written in pipe).
 */

int
hook_url_fd_cb (const void *pointer, void *data, int fd)
{
    struct t_hook *hook;
    char buffer[16];
    ssize_t num_read;

    /* Make C compiler happy. */
    (void) data;

    hook = (struct t_hook *)pointer;

    num_read = read (fd, buffer, sizeof (buffer));
    (void) num_read;

    (void) hook_url_check_end (hook);

    return WEECHAT_RC_OK;
}

/*
 * Check if thread is still alive.
 *
 * On timeout (last call to the timer), the thread is stopped, the callback is
 * called with the timeout error and the hook is removed (if not already
 * removed by the callback).
 */

int
hook_url_timer_cb (const void *pointer, void *data, int remaining_calls)
{
    struct t_hook *hook;
    char str_error[1024];
    void *retval;

    /* Make C compiler happy. */
    (void) data;
    (void) remaining_calls;

    hook = (struct t_hook *)pointer;

    if (hook->deleted)
        return WEECHAT_RC_OK;

    if (hook_url_check_end (hook))
        return WEECHAT_RC_OK;

    if (remaining_calls == 0)
    {
        /*
         * Stop the thread before the callback, so that it does not update
         * the output during the callback (and so that the callback is not
         * called again when the hook is removed).
         */
        pthread_cancel (HOOK_URL(hook, thread_id));
        pthread_join (HOOK_URL(hook, thread_id), &retval);
        HOOK_URL(hook, thread_created) = 0;
        HOOK_URL(hook, thread_running) = 0;
        if (!hashtable_has_key (HOOK_URL(hook, output), "error_code"))
        {
            snprintf (str_error, sizeof (str_error),
                      URL_ERROR_TIMEOUT " (%.3fs)",
                      ((float)HOOK_URL(hook, timeout)) / 1000);
            hashtable_set (HOOK_URL(hook, output), "error", str_error);
            hashtable_set (HOOK_URL(hook, output), "error_code", "6");
        }
        hook_url_run_callback (hook);
        if (hook->deleted)
            return WEECHAT_RC_OK;
        if (weechat_debug_core >= 1)
        {
            gui_chat_printf (
                NULL,
                _("End of URL transfer '%s', timeout reached (%.3fs)"),
                HOOK_URL(hook, url),
                ((float)HOOK_URL(hook, timeout)) / 1000);
        }
        unhook (hook);
    }

    return WEECHAT_RC_OK;
}

/*
 * Start transfer for an URL hook.
 *
 * If the thread can not be created, the callback is called with the error and
 * the hook must then be removed by the caller.
 *
 * Return:
 *   1: transfer started
 *   0: error (the callback has been called with the error)
 */

int
hook_url_transfer (struct t_hook *hook)
{
    int rc, timeout, max_calls, pipes[2];
    long interval;
    char str_error[1024], str_error_code_pthread[12];

    /*
     * Create pipe written by the thread when it ends, so that the callback is
     * called right away (if the pipe can not be created, the timer is used to
     * detect the end of the thread).
     */
    if (pipe (pipes) == 0)
    {
        (void) fcntl (pipes[0], F_SETFD, FD_CLOEXEC);
        (void) fcntl (pipes[1], F_SETFD, FD_CLOEXEC);
        HOOK_URL(hook, thread_pipe_read) = pipes[0];
        HOOK_URL(hook, thread_pipe_write) = pipes[1];
        HOOK_URL(hook, hook_fd) = hook_fd (hook->plugin,
                                           HOOK_URL(hook, thread_pipe_read),
                                           1, 0, 0,
                                           &hook_url_fd_cb,
                                           hook,
                                           NULL);
    }

    HOOK_URL(hook, thread_running) = 1;

    /* Create thread. */
    rc = pthread_create (&(HOOK_URL(hook, thread_id)), NULL,
                         &hook_url_transfer_thread, hook);
    if (rc != 0)
    {
        snprintf (str_error, sizeof (str_error),
                  "error calling pthread_create (%d)", rc);
        snprintf (str_error_code_pthread, sizeof (str_error_code_pthread),
                  "%d", rc);
        hashtable_set (HOOK_URL(hook, output), "error", str_error);
        hashtable_set (HOOK_URL(hook, output), "error_code", "100");
        hashtable_set (HOOK_URL(hook, output), "error_code_pthread",
                       str_error_code_pthread);
        HOOK_URL(hook, thread_running) = 0;
        if (weechat_debug_core >= 1)
        {
            gui_chat_printf (NULL,
                             _("%sError running thread in hook_url: %s (URL: \"%s\")"),
                             gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                             strerror (rc),
                             HOOK_URL(hook, url));
        }
        /*
         * The hook is removed by the caller: flag it as deleted during the
         * callback so that it is not removed if the callback removes it
         * (in a hook execution, so that the hook is not freed if the callback
         * ends another hook execution).
         */
        hook_exec_start ();
        hook->deleted = 1;
        hook_url_run_callback (hook);
        hook->deleted = 0;
        hook_exec_end ();
        return 0;
    }

    /* Main thread */
    HOOK_URL(hook, thread_created) = 1;
    timeout = HOOK_URL(hook, timeout);
    interval = 100;
    max_calls = 0;
    if (timeout > 0)
    {
        if (timeout <= 100)
        {
            interval = timeout + 50;
            max_calls = 1;
        }
        else
        {
            interval = 100;
            max_calls = timeout / 100;
            if (timeout % 100 == 0)
                max_calls++;
            max_calls++;
        }
    }
    HOOK_URL(hook, hook_timer) = hook_timer (hook->plugin,
                                             interval, 0, max_calls,
                                             &hook_url_timer_cb,
                                             hook,
                                             NULL);

    return 1;
}

/*
 * Hook a URL.
 *
 * Return pointer to new hook, NULL if error (if the transfer can not be
 * started, the callback is called with the error before NULL is returned,
 * and the callback data is not freed).
 */

struct t_hook *
hook_url (struct t_weechat_plugin *plugin,
          const char *url,
          struct t_hashtable *options,
          int timeout,
          t_hook_callback_url *callback,
          const void *callback_pointer,
          void *callback_data)
{
    struct t_hook *new_hook;
    struct t_hook_url *new_hook_url;

    new_hook = NULL;
    new_hook_url = NULL;

    if (!url || !url[0] || !callback)
        goto error;

    new_hook = malloc (sizeof (*new_hook));
    if (!new_hook)
        goto error;

    new_hook_url = malloc (sizeof (*new_hook_url));
    if (!new_hook_url)
        goto error;

    hook_init_data (new_hook, plugin, HOOK_TYPE_URL, HOOK_PRIORITY_DEFAULT,
                    callback_pointer, callback_data);

    new_hook->hook_data = new_hook_url;
    new_hook_url->callback = callback;
    new_hook_url->url = strdup (url);
    new_hook_url->options = (options) ? hashtable_dup (options) : NULL;
    new_hook_url->timeout = timeout;
    new_hook_url->stop_transfer = 0;
    new_hook_url->thread_id = 0;
    new_hook_url->thread_created = 0;
    new_hook_url->thread_running = 0;
    new_hook_url->thread_pipe_read = -1;
    new_hook_url->thread_pipe_write = -1;
    new_hook_url->hook_fd = NULL;
    new_hook_url->hook_timer = NULL;
    new_hook_url->output = hashtable_new (32,
                                          WEECHAT_HASHTABLE_STRING,
                                          WEECHAT_HASHTABLE_STRING,
                                          NULL, NULL);
    hook_add_to_list (new_hook);

    if (weechat_debug_core >= 1)
    {
        gui_chat_printf (NULL,
                         "debug: hook_url: url=\"%s\", "
                         "options=\"%s\", timeout=%d",
                         new_hook_url->url,
                         hashtable_get_string (new_hook_url->options,
                                               "keys_values"),
                         new_hook_url->timeout);
    }

    if (!hook_url_transfer (new_hook))
    {
        /*
         * The callback has been called with the error: remove the hook,
         * but keep the callback data, which is freed by the caller.
         */
        new_hook->callback_data = NULL;
        unhook (new_hook);
        return NULL;
    }

    return new_hook;

error:
    free (new_hook);
    free (new_hook_url);
    return NULL;
}

/*
 * Free data in a url hook.
 *
 * If the transfer is still in progress, it is stopped and the callback is
 * called with the error "transfer stopped" (if no other error is set).
 */

void
hook_url_free_data (struct t_hook *hook)
{
    void *retval;

    if (!hook || !hook->hook_data)
        return;

    /* Stop transfer if it's still active. */
    if (HOOK_URL(hook, thread_created) && HOOK_URL(hook, thread_running))
    {
        /*
         * Ask the thread to stop the transfer, then stop the thread (if still
         * running) before the callback, so that it does not update the output
         * during the callback.
         */
        HOOK_URL(hook, stop_transfer) = 1;
        usleep (10000);
        pthread_cancel (HOOK_URL(hook, thread_id));
        pthread_join (HOOK_URL(hook, thread_id), &retval);
        HOOK_URL(hook, thread_created) = 0;
        HOOK_URL(hook, thread_running) = 0;
        if (!hashtable_has_key (HOOK_URL(hook, output), "error_code"))
        {
            hashtable_set (HOOK_URL(hook, output), "error", "transfer stopped");
            hashtable_set (HOOK_URL(hook, output), "error_code", "5");
        }
        /*
         * The hook is being removed: flag it as deleted during the callback
         * so that it is not removed again if the callback removes it
         * (in a hook execution, so that the hook is not freed if the callback
         * ends another hook execution).
         */
        hook_exec_start ();
        hook->deleted = 1;
        hook_url_run_callback (hook);
        hook->deleted = 0;
        hook_exec_end ();
        if (weechat_debug_core >= 1)
        {
            gui_chat_printf (
                NULL,
                _("End of URL transfer '%s', transfer stopped"),
                HOOK_URL(hook, url));
        }
    }

    if (HOOK_URL(hook, url))
    {
        free (HOOK_URL(hook, url));
        HOOK_URL(hook, url) = NULL;
    }
    if (HOOK_URL(hook, options))
    {
        hashtable_free (HOOK_URL(hook, options));
        HOOK_URL(hook, options) = NULL;
    }
    if (HOOK_URL(hook, hook_fd))
    {
        unhook (HOOK_URL(hook, hook_fd));
        HOOK_URL(hook, hook_fd) = NULL;
    }
    if (HOOK_URL(hook, hook_timer))
    {
        unhook (HOOK_URL(hook, hook_timer));
        HOOK_URL(hook, hook_timer) = NULL;
    }
    if (HOOK_URL(hook, thread_running))
    {
        pthread_cancel (HOOK_URL(hook, thread_id));
        HOOK_URL(hook, thread_running) = 0;
    }
    if (HOOK_URL(hook, thread_created))
        pthread_join (HOOK_URL(hook, thread_id), &retval);
    /* Pipe is closed after the end of thread, which writes in it. */
    if (HOOK_URL(hook, thread_pipe_read) >= 0)
    {
        close (HOOK_URL(hook, thread_pipe_read));
        HOOK_URL(hook, thread_pipe_read) = -1;
    }
    if (HOOK_URL(hook, thread_pipe_write) >= 0)
    {
        close (HOOK_URL(hook, thread_pipe_write));
        HOOK_URL(hook, thread_pipe_write) = -1;
    }
    if (HOOK_URL(hook, output))
    {
        hashtable_free (HOOK_URL(hook, output));
        HOOK_URL(hook, output) = NULL;
    }

    free (hook->hook_data);
    hook->hook_data = NULL;
}

/*
 * Return hdata for url hook.
 */

struct t_hdata *
hook_url_hdata_hook_url_cb (const void *pointer, void *data,
                            const char *hdata_name)
{
    struct t_hdata *hdata;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    hdata = hdata_new (NULL, hdata_name, NULL, NULL, 0, 0, NULL, NULL);
    if (hdata)
    {
        HDATA_VAR(struct t_hook_url, callback, POINTER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, url, STRING, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, options, HASHTABLE, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, timeout, LONG, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, thread_id, LONG, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, thread_created, INTEGER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, thread_running, INTEGER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, thread_pipe_read, INTEGER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, thread_pipe_write, INTEGER, 0, NULL, NULL);
        HDATA_VAR(struct t_hook_url, hook_fd, POINTER, 0, NULL, "hook");
        HDATA_VAR(struct t_hook_url, hook_timer, POINTER, 0, NULL, "hook");
        HDATA_VAR(struct t_hook_url, output, HASHTABLE, 0, NULL, NULL);
    }
    return hdata;
}

/*
 * Add url hook data in the infolist item.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
hook_url_add_to_infolist (struct t_infolist_item *item,
                          struct t_hook *hook)
{
    if (!item || !hook || !hook->hook_data)
        return 0;

    if (!infolist_new_var_pointer (item, "callback", HOOK_URL(hook, callback)))
        return 0;
    if (!infolist_new_var_string (item, "url", HOOK_URL(hook, url)))
        return 0;
    if (!infolist_new_var_string (item, "options", hashtable_get_string (HOOK_URL(hook, options), "keys_values")))
        return 0;
    if (!infolist_new_var_long (item, "timeout", HOOK_URL(hook, timeout)))
        return 0;
    if (!infolist_new_var_integer (item, "stop_transfer", HOOK_URL(hook, stop_transfer)))
        return 0;
    if (!infolist_new_var_integer (item, "thread_created", (int)(HOOK_URL(hook, thread_created))))
        return 0;
    if (!infolist_new_var_integer (item, "thread_running", (int)(HOOK_URL(hook, thread_running))))
        return 0;
    if (!infolist_new_var_integer (item, "thread_pipe_read", HOOK_URL(hook, thread_pipe_read)))
        return 0;
    if (!infolist_new_var_integer (item, "thread_pipe_write", HOOK_URL(hook, thread_pipe_write)))
        return 0;
    if (!infolist_new_var_pointer (item, "hook_fd", HOOK_URL(hook, hook_fd)))
        return 0;
    if (!infolist_new_var_pointer (item, "hook_timer", HOOK_URL(hook, hook_timer)))
        return 0;
    if (!infolist_new_var_string (item, "output", hashtable_get_string (HOOK_URL(hook, output), "keys_values")))
        return 0;

    return 1;
}

/*
 * Print url hook data in WeeChat log file (usually for crash dump).
 */

void
hook_url_print_log (struct t_hook *hook)
{
    if (!hook || !hook->hook_data)
        return;

    log_printf ("  url data:");
    log_printf ("    callback. . . . . . . : %p", HOOK_URL(hook, callback));
    log_printf ("    url . . . . . . . . . : '%s'", HOOK_URL(hook, url));
    log_printf ("    options . . . . . . . : %p (hashtable: '%s')",
                HOOK_URL(hook, options),
                hashtable_get_string (HOOK_URL(hook, options),
                                      "keys_values"));
    log_printf ("    timeout . . . . . . . : %ld", HOOK_URL(hook, timeout));
    log_printf ("    stop_transfer . . . . : %d", HOOK_URL(hook, stop_transfer));
    log_printf ("    thread_created. . . . : %d", (int)HOOK_URL(hook, thread_created));
    log_printf ("    thread_running. . . . : %d", (int)HOOK_URL(hook, thread_running));
    log_printf ("    thread_pipe_read. . . : %d", HOOK_URL(hook, thread_pipe_read));
    log_printf ("    thread_pipe_write . . : %d", HOOK_URL(hook, thread_pipe_write));
    log_printf ("    hook_fd . . . . . . . : %p", HOOK_URL(hook, hook_fd));
    log_printf ("    hook_timer. . . . . . : %p", HOOK_URL(hook, hook_timer));
    log_printf ("    output. . . . . . . . : %p (hashtable: '%s')",
                HOOK_URL(hook, output),
                hashtable_get_string (HOOK_URL(hook, output),
                                      "keys_values"));
}
