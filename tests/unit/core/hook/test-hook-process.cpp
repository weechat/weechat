/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test hook process functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include "src/core/weechat.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/plugins/weechat-plugin.h"

extern int hook_exec_recursion;
extern void hook_process_send_buffers (struct t_hook *hook_process,
                                       int callback_rc);
extern void hook_process_add_to_buffer (struct t_hook *hook_process,
                                        int index_buffer,
                                        const char *buffer, int size);
extern void hook_process_child_read (struct t_hook *hook_process, int fd,
                                     int index_buffer,
                                     struct t_hook **hook_fd);
extern int hook_process_child_read_stdout_cb (const void *pointer,
                                              void *data, int fd);
extern int hook_process_child_read_stderr_cb (const void *pointer,
                                              void *data, int fd);
extern int hook_process_check_end (struct t_hook *hook_process);
extern int hook_process_timer_cb (const void *pointer, void *data,
                                  int remaining_calls);
extern void hook_process_get_timer (long timeout, long *interval,
                                    int *max_calls);
}

int hook_process_test_cb_count = 0;
int hook_process_test_cb_rc = 0;
char *hook_process_test_cb_out = NULL;
char *hook_process_test_cb_err = NULL;
struct t_hook *hook_process_test_unhook = NULL;

TEST_GROUP(HookProcess)
{
    /*
     * Run the function of a command "func:xxx" in the child process.
     *
     * Return the exit code of the child process.
     */

    static int
    test_process_child (const char *command)
    {
        char buffer[256];
        size_t num_read;

        if (strcmp (command, "func:out_err") == 0)
        {
            fputs ("out", stdout);
            fputs ("err", stderr);
            return 3;
        }
        if (strcmp (command, "func:stdin") == 0)
        {
            while ((num_read = fread (buffer, 1, sizeof (buffer), stdin)) > 0)
            {
                fwrite (buffer, 1, num_read, stdout);
            }
            return 0;
        }
        if (strcmp (command, "func:pause") == 0)
        {
            /* Wait until the process is killed. */
            while (1)
            {
                pause ();
            }
        }
        return 2;
    }

    /*
     * Callback for the process hook: save the return code and output
     * (in the child process for a command "func:xxx", run the function).
     */

    static int
    test_process_cb (const void *pointer, void *data, const char *command,
                     int return_code, const char *out, const char *err)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;

        if (return_code == WEECHAT_HOOK_PROCESS_CHILD)
            return test_process_child (command);

        hook_process_test_cb_count++;
        hook_process_test_cb_rc = return_code;
        free (hook_process_test_cb_out);
        hook_process_test_cb_out = (out) ? strdup (out) : NULL;
        free (hook_process_test_cb_err);
        hook_process_test_cb_err = (err) ? strdup (err) : NULL;

        return WEECHAT_RC_OK;
    }

    /*
     * Callback for the process hook: same as test_process_cb, then remove
     * the hook "hook_process_test_unhook".
     */

    static int
    test_process_unhook_cb (const void *pointer, void *data,
                            const char *command, int return_code,
                            const char *out, const char *err)
    {
        int rc;

        rc = test_process_cb (pointer, data, command, return_code, out, err);

        if (return_code != WEECHAT_HOOK_PROCESS_CHILD)
            unhook (hook_process_test_unhook);

        return rc;
    }

    /*
     * Callback for the process hook: same as test_process_cb, then remove
     * the last process hook.
     */

    static int
    test_process_unhook_last_cb (const void *pointer, void *data,
                                 const char *command, int return_code,
                                 const char *out, const char *err)
    {
        int rc;

        rc = test_process_cb (pointer, data, command, return_code, out, err);

        if (return_code != WEECHAT_HOOK_PROCESS_CHILD)
            unhook (last_weechat_hook[HOOK_TYPE_PROCESS]);

        return rc;
    }

    /*
     * Wait for the end of the child process, without reaping it.
     */

    void
    test_wait_child (struct t_hook *hook)
    {
        siginfo_t info;
        int rc;

        do
        {
            memset (&info, 0, sizeof (info));
            rc = waitid (P_PID, HOOK_PROCESS(hook, child_pid), &info,
                         WEXITED | WNOWAIT);
        } while ((rc < 0) && (errno == EINTR));
        LONGS_EQUAL(0, rc);
    }

    int saved_hook_exec_recursion;

    void setup ()
    {
        saved_hook_exec_recursion = hook_exec_recursion;
        hook_process_test_cb_count = 0;
        hook_process_test_cb_rc = 0;
        hook_process_test_cb_out = NULL;
        hook_process_test_cb_err = NULL;
        hook_process_test_unhook = NULL;
    }

    void teardown ()
    {
        free (hook_process_test_cb_out);
        hook_process_test_cb_out = NULL;
        free (hook_process_test_cb_err);
        hook_process_test_cb_err = NULL;
        /* Restore state if a test failed in the middle. */
        while (hook_exec_recursion > saved_hook_exec_recursion)
        {
            hook_exec_end ();
        }
    }
};

/*
 * Test functions:
 *   hook_process_get_description
 */

TEST(HookProcess, GetDescription)
{
    struct t_hook *hook;
    char *str;

    /* Command "func:xxx": child not forked until hook_process_exec. */
    hook = hook_process (NULL, "func:test", 0, &test_process_cb, NULL, NULL);
    CHECK(hook);
    str = hook_process_get_description (hook);
    STRCMP_EQUAL("command: \"func:test\", child pid: 0", str);
    free (str);
    unhook (hook);
}

/*
 * Test functions:
 *   hook_process_hashtable
 */

TEST(HookProcess, Hashtable)
{
    struct t_hook *hook;
    struct t_hashtable *options;
    int old_debug;

    POINTERS_EQUAL(NULL, hook_process_hashtable (NULL, NULL, NULL, 0,
                                                 &test_process_cb,
                                                 NULL, NULL));
    POINTERS_EQUAL(NULL, hook_process_hashtable (NULL, "", NULL, 0,
                                                 &test_process_cb,
                                                 NULL, NULL));
    POINTERS_EQUAL(NULL, hook_process_hashtable (NULL, "func:test", NULL, 0,
                                                 NULL, NULL, NULL));

    options = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(options);

    /* Default options (the debug message is displayed). */
    old_debug = weechat_debug_core;
    weechat_debug_core = 1;
    hook_process_pending = 0;
    hook = hook_process_hashtable (NULL, "func:test", options, 1000,
                                   &test_process_cb, NULL, NULL);
    weechat_debug_core = old_debug;
    CHECK(hook);
    LONGS_EQUAL(1, hook_process_pending);
    STRCMP_EQUAL("func:test", HOOK_PROCESS(hook, command));
    CHECK(HOOK_PROCESS(hook, options));
    LONGS_EQUAL(0, HOOK_PROCESS(hook, detached));
    LONGS_EQUAL(1000, HOOK_PROCESS(hook, timeout));
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE, HOOK_PROCESS(hook, buffer_flush));
    LONGS_EQUAL(0, HOOK_PROCESS(hook, child_pid));
    LONGS_EQUAL(-1, HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDOUT]));
    POINTERS_EQUAL(NULL, HOOK_PROCESS(hook, hook_timer));
    unhook (hook);

    /* Options "buffer_flush" and "detached". */
    hashtable_set (options, "buffer_flush", "10");
    hashtable_set (options, "detached", "");
    hook = hook_process_hashtable (NULL, "func:test", options, 0,
                                   &test_process_cb, NULL, NULL);
    CHECK(hook);
    LONGS_EQUAL(10, HOOK_PROCESS(hook, buffer_flush));
    LONGS_EQUAL(1, HOOK_PROCESS(hook, detached));
    unhook (hook);

    /* Invalid values for option "buffer_flush". */
    hashtable_remove (options, "detached");
    hashtable_set (options, "buffer_flush", "0");
    hook = hook_process_hashtable (NULL, "func:test", options, 0,
                                   &test_process_cb, NULL, NULL);
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE, HOOK_PROCESS(hook, buffer_flush));
    unhook (hook);
    hashtable_set (options, "buffer_flush", "65537");
    hook = hook_process_hashtable (NULL, "func:test", options, 0,
                                   &test_process_cb, NULL, NULL);
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE, HOOK_PROCESS(hook, buffer_flush));
    unhook (hook);
    hashtable_set (options, "buffer_flush", "abc");
    hook = hook_process_hashtable (NULL, "func:test", options, 0,
                                   &test_process_cb, NULL, NULL);
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE, HOOK_PROCESS(hook, buffer_flush));
    unhook (hook);

    hashtable_free (options);
    hook_process_pending = 0;

    LONGS_EQUAL(0, hook_process_test_cb_count);
}

/*
 * Test functions:
 *   hook_process
 */

TEST(HookProcess, Process)
{
    /* Tested in Hashtable, Child and other tests. */
}

/*
 * Test functions:
 *   hook_process_child
 *   hook_process_run
 *   hook_process_exec
 *   hook_process_timer_cb (timeout reached)
 */

TEST(HookProcess, Child)
{
    struct t_hook *hook;
    struct t_hashtable *options;
    int old_debug;

    options = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(options);

    /*
     * Arguments in options: the command is the path to the binary, which
     * does not exist (error displayed on stderr by the child).
     */
    hashtable_set (options, "arg1", "test");
    hook = hook_process_hashtable (NULL, "/nonexistent/weechat_test",
                                   options, 0, &test_process_cb, NULL, NULL);
    CHECK(hook);
    CHECK(HOOK_PROCESS(hook, child_pid) > 0);
    test_wait_child (hook);
    LONGS_EQUAL(1, hook_process_check_end (hook));
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(EXIT_FAILURE, hook_process_test_cb_rc);
    POINTERS_EQUAL(NULL, hook_process_test_cb_out);
    /* Messages from gcov may be displayed before (coverage build). */
    CHECK(hook_process_test_cb_err);
    STRCMP_CONTAINS("Error with command '/nonexistent/weechat_test'\n",
                    hook_process_test_cb_err);

    /*
     * Command "func:xxx" with stdin: the function in child copies stdin
     * to stdout.
     */
    hashtable_remove_all (options);
    hashtable_set (options, "stdin", "1");
    hook = hook_process_hashtable (NULL, "func:stdin", options, 0,
                                   &test_process_cb, NULL, NULL);
    CHECK(hook);
    LONGS_EQUAL(0, HOOK_PROCESS(hook, child_pid));
    hook_process_exec ();
    LONGS_EQUAL(0, hook_process_pending);
    CHECK(HOOK_PROCESS(hook, child_pid) > 0);
    LONGS_EQUAL(-1, HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDIN]));
    CHECK(HOOK_PROCESS(hook, child_write[HOOK_PROCESS_STDIN]) >= 0);
    hook_set (hook, "stdin", "data on stdin");
    hook_set (hook, "stdin_close", "");
    LONGS_EQUAL(-1, HOOK_PROCESS(hook, child_write[HOOK_PROCESS_STDIN]));
    test_wait_child (hook);
    LONGS_EQUAL(1, hook_process_check_end (hook));
    LONGS_EQUAL(2, hook_process_test_cb_count);
    LONGS_EQUAL(0, hook_process_test_cb_rc);
    STRCMP_EQUAL("data on stdin", hook_process_test_cb_out);
    POINTERS_EQUAL(NULL, hook_process_test_cb_err);

    /* Detached mode: no pipes for output. */
    hashtable_remove_all (options);
    hashtable_set (options, "detached", "");
    hook = hook_process_hashtable (NULL, "func:out_err", options, 0,
                                   &test_process_cb, NULL, NULL);
    CHECK(hook);
    hook_process_exec ();
    CHECK(HOOK_PROCESS(hook, child_pid) > 0);
    LONGS_EQUAL(-1, HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDOUT]));
    LONGS_EQUAL(-1, HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDERR]));
    POINTERS_EQUAL(NULL, HOOK_PROCESS(hook, hook_fd[HOOK_PROCESS_STDOUT]));
    test_wait_child (hook);

    /*
     * Timeout reached (the child has ended, but its end was not detected
     * yet): callback is called with an error, child is killed (the debug
     * message is displayed).
     */
    old_debug = weechat_debug_core;
    weechat_debug_core = 1;
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 0));
    weechat_debug_core = old_debug;
    LONGS_EQUAL(3, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_ERROR, hook_process_test_cb_rc);
    POINTERS_EQUAL(NULL, hook_process_test_cb_out);
    POINTERS_EQUAL(NULL, hook_process_test_cb_err);
    CHECK(!hook_valid (hook));

    hashtable_free (options);
}

/*
 * Test functions:
 *   hook_process_send_buffers
 */

TEST(HookProcess, SendBuffers)
{
    struct t_hook *hook;

    hook = hook_process (NULL, "func:test", 0, &test_process_cb, NULL, NULL);
    CHECK(hook);

    /* Empty buffers. */
    hook_process_send_buffers (hook, WEECHAT_HOOK_PROCESS_RUNNING);
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_RUNNING, hook_process_test_cb_rc);
    POINTERS_EQUAL(NULL, hook_process_test_cb_out);
    POINTERS_EQUAL(NULL, hook_process_test_cb_err);

    /* Data in stdout and stderr: buffers are reset after the callback. */
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, "out", 3);
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDERR, "err", 3);
    hook_process_send_buffers (hook, 5);
    LONGS_EQUAL(2, hook_process_test_cb_count);
    LONGS_EQUAL(5, hook_process_test_cb_rc);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    STRCMP_EQUAL("err", hook_process_test_cb_err);
    LONGS_EQUAL(0, HOOK_PROCESS(hook, buffer_size[HOOK_PROCESS_STDOUT]));
    LONGS_EQUAL(0, HOOK_PROCESS(hook, buffer_size[HOOK_PROCESS_STDERR]));

    unhook (hook);
    hook_process_pending = 0;

    /* Hook removed in the callback. */
    hook_exec_start ();
    hook = hook_process (NULL, "func:test", 0, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, "out", 3);
    hook_process_send_buffers (hook, WEECHAT_HOOK_PROCESS_RUNNING);
    LONGS_EQUAL(3, hook_process_test_cb_count);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();
    hook_process_pending = 0;
}

/*
 * Test functions:
 *   hook_process_add_to_buffer
 */

TEST(HookProcess, AddToBuffer)
{
    struct t_hook *hook;
    char *data;

    hook = hook_process (NULL, "func:test", 0, &test_process_cb, NULL, NULL);
    CHECK(hook);

    data = (char *)malloc (HOOK_PROCESS_BUFFER_SIZE);
    CHECK(data);
    memset (data, 'a', HOOK_PROCESS_BUFFER_SIZE);

    /* Buffer full: not sent. */
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, data,
                                HOOK_PROCESS_BUFFER_SIZE);
    LONGS_EQUAL(0, hook_process_test_cb_count);
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE,
                HOOK_PROCESS(hook, buffer_size[HOOK_PROCESS_STDOUT]));

    /* Buffer overflow: buffer is sent before the data is added. */
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, "bc", 2);
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_RUNNING, hook_process_test_cb_rc);
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE, strlen (hook_process_test_cb_out));
    LONGS_EQUAL(2, HOOK_PROCESS(hook, buffer_size[HOOK_PROCESS_STDOUT]));
    MEMCMP_EQUAL("bc", HOOK_PROCESS(hook, buffer[HOOK_PROCESS_STDOUT]), 2);

    unhook (hook);
    hook_process_pending = 0;

    /* Buffer overflow and hook removed in the callback: data not added. */
    hook_exec_start ();
    hook = hook_process (NULL, "func:test", 0, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, data,
                                HOOK_PROCESS_BUFFER_SIZE);
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, "bc", 2);
    LONGS_EQUAL(2, hook_process_test_cb_count);
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE, strlen (hook_process_test_cb_out));
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();
    hook_process_pending = 0;

    free (data);
}

/*
 * Test functions:
 *   hook_process_child_read
 *   hook_process_child_read_stdout_cb
 *   hook_process_child_read_stderr_cb
 */

TEST(HookProcess, ChildRead)
{
    struct t_hook *hook;
    struct t_hashtable *options;
    char *data;
    int i;

    /* Hook deleted: nothing is read. */
    hook = hook_process (NULL, "func:test", 0, &test_process_cb, NULL, NULL);
    CHECK(hook);
    hook->deleted = 1;
    hook_process_child_read (hook, -1, HOOK_PROCESS_STDOUT,
                             &(HOOK_PROCESS(hook, hook_fd[HOOK_PROCESS_STDOUT])));
    hook->deleted = 0;
    unhook (hook);
    hook_process_pending = 0;

    /* Output sent as soon as 1 byte is read (option "buffer_flush"). */
    options = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(options);
    hashtable_set (options, "buffer_flush", "1");
    hook = hook_process_hashtable (NULL, "func:out_err", options, 0,
                                   &test_process_cb, NULL, NULL);
    CHECK(hook);
    hook_process_exec ();
    test_wait_child (hook);
    LONGS_EQUAL(WEECHAT_RC_OK,
                hook_process_child_read_stdout_cb (
                    hook, NULL,
                    HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDOUT])));
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_RUNNING, hook_process_test_cb_rc);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    POINTERS_EQUAL(NULL, hook_process_test_cb_err);
    LONGS_EQUAL(WEECHAT_RC_OK,
                hook_process_child_read_stderr_cb (
                    hook, NULL,
                    HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDERR])));
    LONGS_EQUAL(2, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_RUNNING, hook_process_test_cb_rc);
    POINTERS_EQUAL(NULL, hook_process_test_cb_out);
    STRCMP_EQUAL("err", hook_process_test_cb_err);

    /* EOF on stdout and stderr: end of process. */
    for (i = 0; (i < 10) && (hook_process_test_cb_count == 2); i++)
    {
        if (HOOK_PROCESS(hook, hook_fd[HOOK_PROCESS_STDOUT]))
        {
            hook_process_child_read_stdout_cb (
                hook, NULL,
                HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDOUT]));
        }
        if ((hook_process_test_cb_count == 2)
            && HOOK_PROCESS(hook, hook_fd[HOOK_PROCESS_STDERR]))
        {
            hook_process_child_read_stderr_cb (
                hook, NULL,
                HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDERR]));
        }
    }
    LONGS_EQUAL(3, hook_process_test_cb_count);
    LONGS_EQUAL(3, hook_process_test_cb_rc);
    POINTERS_EQUAL(NULL, hook_process_test_cb_out);
    POINTERS_EQUAL(NULL, hook_process_test_cb_err);

    hashtable_free (options);

    /*
     * Buffer overflow when output is read and hook removed in the callback:
     * data read is not added.
     */
    data = (char *)malloc (HOOK_PROCESS_BUFFER_SIZE);
    CHECK(data);
    memset (data, 'a', HOOK_PROCESS_BUFFER_SIZE);
    hook_exec_start ();
    hook = hook_process (NULL, "func:out_err", 0, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_exec ();
    test_wait_child (hook);
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, data,
                                HOOK_PROCESS_BUFFER_SIZE);
    LONGS_EQUAL(WEECHAT_RC_OK,
                hook_process_child_read_stdout_cb (
                    hook, NULL,
                    HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDOUT])));
    LONGS_EQUAL(4, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_RUNNING, hook_process_test_cb_rc);
    LONGS_EQUAL(HOOK_PROCESS_BUFFER_SIZE, strlen (hook_process_test_cb_out));
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();
    free (data);
}

/*
 * Test functions:
 *   hook_process_child_read_stdout_cb
 */

TEST(HookProcess, ChildReadStdoutCb)
{
    /* Tested in ChildRead. */
}

/*
 * Test functions:
 *   hook_process_child_read_stderr_cb
 */

TEST(HookProcess, ChildReadStderrCb)
{
    /* Tested in ChildRead. */
}

/*
 * Test functions:
 *   hook_process_child_read_until_eof
 */

TEST(HookProcess, ChildReadUntilEof)
{
    /* Tested in CheckEnd. */
}

/*
 * Test functions:
 *   hook_process_check_end
 *   hook_process_child_read_until_eof
 */

TEST(HookProcess, CheckEnd)
{
    struct t_hook *hook;
    struct t_hashtable *options;

    /* Child not yet forked. */
    hook = hook_process (NULL, "func:test", 0, &test_process_cb, NULL, NULL);
    CHECK(hook);
    LONGS_EQUAL(0, hook_process_check_end (hook));
    unhook (hook);
    hook_process_pending = 0;
    LONGS_EQUAL(0, hook_process_test_cb_count);

    /*
     * Child ended: remaining output on stdout and stderr is read and
     * callback is called.
     */
    hook = hook_process (NULL, "func:out_err", 0, &test_process_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_exec ();
    test_wait_child (hook);
    LONGS_EQUAL(1, hook_process_check_end (hook));
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(3, hook_process_test_cb_rc);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    STRCMP_EQUAL("err", hook_process_test_cb_err);

    /* Child ended and hook removed in the callback. */
    hook_exec_start ();
    hook = hook_process (NULL, "func:out_err", 0, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_exec ();
    test_wait_child (hook);
    LONGS_EQUAL(1, hook_process_check_end (hook));
    LONGS_EQUAL(2, hook_process_test_cb_count);
    LONGS_EQUAL(3, hook_process_test_cb_rc);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    STRCMP_EQUAL("err", hook_process_test_cb_err);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();

    /*
     * Child ended and hook removed in the callback while the remaining
     * output is read (option "buffer_flush"): stderr is not read.
     */
    options = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(options);
    hashtable_set (options, "buffer_flush", "1");
    hook_exec_start ();
    hook = hook_process_hashtable (NULL, "func:out_err", options, 0,
                                   &test_process_unhook_cb, NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_exec ();
    test_wait_child (hook);
    LONGS_EQUAL(1, hook_process_check_end (hook));
    LONGS_EQUAL(3, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_RUNNING, hook_process_test_cb_rc);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    POINTERS_EQUAL(NULL, hook_process_test_cb_err);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();
    hashtable_free (options);
}

/*
 * Test functions:
 *   hook_process_timer_cb
 */

TEST(HookProcess, TimerCb)
{
    struct t_hook *hook, *ptr_timer;
    pid_t pid;

    /* Hook deleted: nothing is done. */
    hook = hook_process (NULL, "func:test", 0, &test_process_cb, NULL, NULL);
    CHECK(hook);
    hook->deleted = 1;
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 0));
    hook->deleted = 0;
    LONGS_EQUAL(0, hook_process_test_cb_count);
    unhook (hook);

    /* Timeout <= 100 ms: timer called once, with the timeout as interval. */
    hook = hook_process (NULL, "func:pause", 50, &test_process_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_exec ();
    pid = HOOK_PROCESS(hook, child_pid);
    CHECK(pid > 0);
    ptr_timer = HOOK_PROCESS(hook, hook_timer);
    CHECK(ptr_timer);
    LONGS_EQUAL(50, HOOK_TIMER(ptr_timer, interval));
    LONGS_EQUAL(1, HOOK_TIMER(ptr_timer, remaining_calls));

    /* Child still running. */
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 1));
    LONGS_EQUAL(0, hook_process_test_cb_count);
    CHECK(hook_valid (hook));

    /* Child killed by a signal: end of process. */
    LONGS_EQUAL(0, kill (pid, SIGKILL));
    test_wait_child (hook);
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 1));
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_ERROR, hook_process_test_cb_rc);
    POINTERS_EQUAL(NULL, hook_process_test_cb_out);
    POINTERS_EQUAL(NULL, hook_process_test_cb_err);
    CHECK(!hook_valid (hook));

    /* Timeout reached and hook removed in the callback. */
    hook_exec_start ();
    hook = hook_process (NULL, "func:pause", 50, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_exec ();
    pid = HOOK_PROCESS(hook, child_pid);
    CHECK(pid > 0);
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 0));
    LONGS_EQUAL(2, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_ERROR, hook_process_test_cb_rc);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();

    /* Timeout reached: tested in Child. */
}

/*
 * Test functions:
 *   hook_process_get_timer
 */

TEST(HookProcess, GetTimer)
{
    long interval;
    int max_calls;

    /* No timeout. */
    hook_process_get_timer (0, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(0, max_calls);
    hook_process_get_timer (-1, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(0, max_calls);

    /* Timeout <= 100 ms: timer called once, with the timeout as interval. */
    hook_process_get_timer (1, &interval, &max_calls);
    LONGS_EQUAL(1, interval);
    LONGS_EQUAL(1, max_calls);
    hook_process_get_timer (50, &interval, &max_calls);
    LONGS_EQUAL(50, interval);
    LONGS_EQUAL(1, max_calls);
    hook_process_get_timer (100, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(1, max_calls);

    /*
     * Timeout > 100 ms: the child process is killed on the last call, after
     * the timeout rounded up to the next multiple of 100 ms.
     */
    hook_process_get_timer (101, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(2, max_calls);
    hook_process_get_timer (150, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(2, max_calls);
    hook_process_get_timer (199, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(2, max_calls);
    hook_process_get_timer (200, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(2, max_calls);
    hook_process_get_timer (201, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(3, max_calls);
    hook_process_get_timer (1000, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(10, max_calls);
    hook_process_get_timer (60000, &interval, &max_calls);
    LONGS_EQUAL(100, interval);
    LONGS_EQUAL(600, max_calls);
}

/*
 * Test functions:
 *   hook_process_run
 */

TEST(HookProcess, Run)
{
    struct t_hook *hook, *ptr_last_hook;
    struct rlimit old_limit, limit;
    char *data;

    /* Process started: tested in Child, CheckEnd and TimerCb. */

    /*
     * Pipe error (limit of open files reached): callback called with the
     * error, hook removed and NULL returned; the callback data is not freed
     * (skipped if there is no limit, which can not be restored on macOS).
     */
    LONGS_EQUAL(0, getrlimit (RLIMIT_NOFILE, &old_limit));
    if (old_limit.rlim_cur == RLIM_INFINITY)
        return;
    ptr_last_hook = last_weechat_hook[HOOK_TYPE_PROCESS];
    data = strdup ("data");
    CHECK(data);
    limit = old_limit;
    limit.rlim_cur = 3;
    LONGS_EQUAL(0, setrlimit (RLIMIT_NOFILE, &limit));
    hook = hook_process (NULL, "/bin/true", 0, &test_process_cb, NULL, data);
    LONGS_EQUAL(0, setrlimit (RLIMIT_NOFILE, &old_limit));
    POINTERS_EQUAL(NULL, hook);
    STRCMP_EQUAL("data", data);
    free (data);
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_ERROR, hook_process_test_cb_rc);
    POINTERS_EQUAL(ptr_last_hook, last_weechat_hook[HOOK_TYPE_PROCESS]);

    /* Same error, hook removed in the callback: callback data not freed. */
    hook_process_test_cb_count = 0;
    data = strdup ("data");
    CHECK(data);
    LONGS_EQUAL(0, setrlimit (RLIMIT_NOFILE, &limit));
    hook = hook_process (NULL, "/bin/true", 0, &test_process_unhook_last_cb,
                         NULL, data);
    LONGS_EQUAL(0, setrlimit (RLIMIT_NOFILE, &old_limit));
    POINTERS_EQUAL(NULL, hook);
    STRCMP_EQUAL("data", data);
    free (data);
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_ERROR, hook_process_test_cb_rc);
    POINTERS_EQUAL(ptr_last_hook, last_weechat_hook[HOOK_TYPE_PROCESS]);
}

/*
 * Test functions:
 *   hook_process_exec
 */

TEST(HookProcess, Exec)
{
    struct t_hook *hook;
    struct rlimit old_limit, limit;
    int i;

    /* Process started: tested in Child, ChildRead, CheckEnd and TimerCb. */

    /*
     * Pending "func:" process, pipe error (limit of open files reached):
     * callback called once with the error and hook removed, including if
     * the hook is removed in the callback (i == 1); skipped if there is no
     * limit, which can not be restored on macOS.
     */
    LONGS_EQUAL(0, getrlimit (RLIMIT_NOFILE, &old_limit));
    if (old_limit.rlim_cur == RLIM_INFINITY)
        return;
    limit = old_limit;
    limit.rlim_cur = 3;
    for (i = 0; i < 2; i++)
    {
        hook_process_test_cb_count = 0;
        hook_process_test_cb_rc = 0;
        hook = hook_process (NULL, "func:test", 0,
                             (i == 0) ?
                             &test_process_cb : &test_process_unhook_cb,
                             NULL, NULL);
        CHECK(hook);
        hook_process_test_unhook = hook;
        LONGS_EQUAL(0, setrlimit (RLIMIT_NOFILE, &limit));
        hook_process_exec ();
        LONGS_EQUAL(0, setrlimit (RLIMIT_NOFILE, &old_limit));
        LONGS_EQUAL(1, hook_process_test_cb_count);
        LONGS_EQUAL(WEECHAT_HOOK_PROCESS_ERROR, hook_process_test_cb_rc);
        CHECK(!hook_valid (hook));
    }
}

/*
 * Test functions:
 *   hook_process_free_data
 */

TEST(HookProcess, FreeData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process_add_to_infolist
 */

TEST(HookProcess, AddToInfolist)
{
    struct t_hook *hook;
    struct t_infolist *infolist;
    struct t_infolist_item *item;
    struct t_hashtable *options;

    options = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                             WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(options);
    hashtable_set (options, "detached", "");
    hook = hook_process_hashtable (NULL, "func:test", options, 1000,
                                   &test_process_cb, NULL, NULL);
    CHECK(hook);
    hashtable_free (options);

    infolist = infolist_new (NULL);
    CHECK(infolist);
    item = infolist_new_item (infolist);
    CHECK(item);
    LONGS_EQUAL(0, hook_process_add_to_infolist (NULL, hook));
    LONGS_EQUAL(0, hook_process_add_to_infolist (item, NULL));
    LONGS_EQUAL(1, hook_process_add_to_infolist (item, hook));
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL((void *)&test_process_cb,
                   infolist_pointer (infolist, "callback"));
    STRCMP_EQUAL("func:test", infolist_string (infolist, "command"));
    STRCMP_EQUAL("detached:", infolist_string (infolist, "options"));
    LONGS_EQUAL(1, infolist_integer (infolist, "detached"));
    LONGS_EQUAL(1000, infolist_long (infolist, "timeout"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_read_stdin"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_write_stdin"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_read_stdout"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_write_stdout"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_read_stderr"));
    LONGS_EQUAL(-1, infolist_integer (infolist, "child_write_stderr"));
    LONGS_EQUAL(0, infolist_integer (infolist, "child_pid"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "hook_fd_stdin"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "hook_fd_stdout"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "hook_fd_stderr"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "hook_timer"));
    infolist_free (infolist);

    unhook (hook);
    hook_process_pending = 0;
}

/*
 * Test functions:
 *   hook_process_print_log
 */

TEST(HookProcess, PrintLog)
{
    /* TODO: write tests */
}
