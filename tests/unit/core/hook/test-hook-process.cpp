/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of WeeChat, the extensible chat client.
 *
 * WeeChat is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * WeeChat is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with WeeChat.  If not, see <https://www.gnu.org/licenses/>.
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
#include <sys/wait.h>
#include <sys/resource.h>
#include "src/core/weechat.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/plugins/weechat-plugin.h"

extern int hook_exec_recursion;
extern void hook_process_send_buffers (struct t_hook *hook_process,
                                       int callback_rc);
extern void hook_process_add_to_buffer (struct t_hook *hook_process,
                                        int index_buffer,
                                        const char *buffer, int size);
extern int hook_process_child_read_stdout_cb (const void *pointer,
                                              void *data, int fd);
extern int hook_process_timer_cb (const void *pointer, void *data,
                                  int remaining_calls);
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
        if (strcmp (command, "func:out_err") == 0)
        {
            fputs ("out", stdout);
            fputs ("err", stderr);
            return 3;
        }
        if (strcmp (command, "func:pause") == 0)
        {
            /* wait until the process is killed */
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
        /* make C++ compiler happy */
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
        /* restore state if a test failed in the middle */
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
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process_hashtable
 */

TEST(HookProcess, Hashtable)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process
 */

TEST(HookProcess, Process)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process_child
 */

TEST(HookProcess, Child)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process_send_buffers
 */

TEST(HookProcess, SendBuffers)
{
    struct t_hook *hook;

    /* hook removed in the callback */
    hook_exec_start ();
    hook = hook_process (NULL, "func:test", 0, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, "out", 3);
    hook_process_send_buffers (hook, WEECHAT_HOOK_PROCESS_RUNNING);
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_RUNNING, hook_process_test_cb_rc);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);

    /* hook removed: callback not called again */
    hook_process_send_buffers (hook, WEECHAT_HOOK_PROCESS_RUNNING);
    LONGS_EQUAL(1, hook_process_test_cb_count);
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

    /* buffer overflow and hook removed in the callback: data not added */
    data = (char *)malloc (HOOK_PROCESS_BUFFER_SIZE);
    CHECK(data);
    memset (data, 'a', HOOK_PROCESS_BUFFER_SIZE);
    hook_exec_start ();
    hook = hook_process (NULL, "func:test", 0, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, data,
                                HOOK_PROCESS_BUFFER_SIZE);
    LONGS_EQUAL(0, hook_process_test_cb_count);
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, "bc", 2);
    LONGS_EQUAL(1, hook_process_test_cb_count);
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
 */

TEST(HookProcess, ChildRead)
{
    struct t_hook *hook;
    char *data;

    /*
     * buffer overflow when output is read and hook removed in the callback:
     * data read is not added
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
    CHECK(HOOK_PROCESS(hook, child_pid) > 0);
    test_wait_child (hook);
    hook_process_add_to_buffer (hook, HOOK_PROCESS_STDOUT, data,
                                HOOK_PROCESS_BUFFER_SIZE);
    LONGS_EQUAL(WEECHAT_RC_OK,
                hook_process_child_read_stdout_cb (
                    hook, NULL,
                    HOOK_PROCESS(hook, child_read[HOOK_PROCESS_STDOUT])));
    LONGS_EQUAL(1, hook_process_test_cb_count);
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
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process_child_read_stderr_cb
 */

TEST(HookProcess, ChildReadStderrCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process_child_read_until_eof
 */

TEST(HookProcess, ChildReadUntilEof)
{
    struct t_hook *hook;
    struct t_hashtable *options;

    /*
     * child ended and hook removed in the callback while the remaining
     * output is read (option "buffer_flush"): stderr is not read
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
    CHECK(HOOK_PROCESS(hook, child_pid) > 0);
    test_wait_child (hook);
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 1));
    LONGS_EQUAL(1, hook_process_test_cb_count);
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
    struct t_hook *hook;

    /* child ended and hook removed in the callback */
    hook_exec_start ();
    hook = hook_process (NULL, "func:out_err", 0, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_exec ();
    CHECK(HOOK_PROCESS(hook, child_pid) > 0);
    test_wait_child (hook);
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 1));
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(3, hook_process_test_cb_rc);
    STRCMP_EQUAL("out", hook_process_test_cb_out);
    STRCMP_EQUAL("err", hook_process_test_cb_err);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();

    /* timeout reached and hook removed in the callback */
    hook_process_test_cb_count = 0;
    hook_exec_start ();
    hook = hook_process (NULL, "func:pause", 50, &test_process_unhook_cb,
                         NULL, NULL);
    CHECK(hook);
    hook_process_test_unhook = hook;
    hook_process_exec ();
    CHECK(HOOK_PROCESS(hook, child_pid) > 0);
    LONGS_EQUAL(WEECHAT_RC_OK, hook_process_timer_cb (hook, NULL, 0));
    LONGS_EQUAL(1, hook_process_test_cb_count);
    LONGS_EQUAL(WEECHAT_HOOK_PROCESS_ERROR, hook_process_test_cb_rc);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_end ();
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

    /*
     * pipe error (limit of open files reached): callback called with the
     * error, hook removed and NULL returned; the callback data is not freed
     * (skipped if there is no limit, which can not be restored on macOS)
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

    /* same error, hook removed in the callback: callback data not freed */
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

    /*
     * pending "func:" process, pipe error (limit of open files reached):
     * callback called once with the error and hook removed, including if
     * the hook is removed in the callback (i == 1); skipped if there is no
     * limit, which can not be restored on macOS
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
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_process_print_log
 */

TEST(HookProcess, PrintLog)
{
    /* TODO: write tests */
}
