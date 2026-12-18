/*
 * SPDX-FileCopyrightText: 2024-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test hook command run functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include "src/core/weechat.h"
#include "src/core/core-hook.h"
#include "src/core/hook/hook-command-run.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
}

/* Number of calls to the callback, hooks removed and return code. */
int hook_command_run_test_cb_count = 0;
struct t_hook *hook_command_run_test_unhook1 = NULL;
struct t_hook *hook_command_run_test_unhook2 = NULL;
int hook_command_run_test_rc = WEECHAT_RC_OK;

TEST_GROUP(HookCommandRun)
{
    /*
     * Callback for the command_run hook: count calls, remove hooks
     * "hook_command_run_test_unhook1" and "hook_command_run_test_unhook2"
     * (if set) and return "hook_command_run_test_rc".
     */

    static int
    test_command_run_cb (const void *pointer, void *data,
                         struct t_gui_buffer *buffer, const char *command)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) buffer;
        (void) command;

        hook_command_run_test_cb_count++;

        if (hook_command_run_test_unhook1)
        {
            unhook (hook_command_run_test_unhook1);
            hook_command_run_test_unhook1 = NULL;
        }
        if (hook_command_run_test_unhook2)
        {
            unhook (hook_command_run_test_unhook2);
            hook_command_run_test_unhook2 = NULL;
        }

        return hook_command_run_test_rc;
    }

    void setup ()
    {
        hook_command_run_test_cb_count = 0;
        hook_command_run_test_unhook1 = NULL;
        hook_command_run_test_unhook2 = NULL;
        hook_command_run_test_rc = WEECHAT_RC_OK;
    }
};

/*
 * Test functions:
 *   hook_command_run_get_description
 */

TEST(HookCommandRun, GetDescription)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_run
 */

TEST(HookCommandRun, CommandRun)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_run_exec
 */

TEST(HookCommandRun, Exec)
{
    struct t_hook *hook1, *hook2;

    /* Hook removed in its callback. */
    hook1 = hook_command_run (NULL, "/test_command_run",
                              &test_command_run_cb, NULL, NULL);
    CHECK(hook1);
    hook_command_run_test_unhook1 = hook1;
    LONGS_EQUAL(WEECHAT_RC_OK,
                hook_command_run_exec (gui_buffers, "/test_command_run"));
    LONGS_EQUAL(1, hook_command_run_test_cb_count);
    CHECK(!hook_valid (hook1));

    /* Hook removed in its callback, which eats the command. */
    hook1 = hook_command_run (NULL, "/test_command_run",
                              &test_command_run_cb, NULL, NULL);
    CHECK(hook1);
    hook_command_run_test_cb_count = 0;
    hook_command_run_test_unhook1 = hook1;
    hook_command_run_test_rc = WEECHAT_RC_OK_EAT;
    LONGS_EQUAL(WEECHAT_RC_OK_EAT,
                hook_command_run_exec (gui_buffers, "/test_command_run"));
    LONGS_EQUAL(1, hook_command_run_test_cb_count);
    CHECK(!hook_valid (hook1));
    hook_command_run_test_rc = WEECHAT_RC_OK;

    /*
     * Hook and next hook removed in the callback of the first hook:
     * the callback of the next hook is not called.
     */
    hook1 = hook_command_run (NULL, "/test_command_run",
                              &test_command_run_cb, NULL, NULL);
    CHECK(hook1);
    hook2 = hook_command_run (NULL, "/test_command_run",
                              &test_command_run_cb, NULL, NULL);
    CHECK(hook2);
    hook_command_run_test_cb_count = 0;
    hook_command_run_test_unhook1 = hook1;
    hook_command_run_test_unhook2 = hook2;
    LONGS_EQUAL(WEECHAT_RC_OK,
                hook_command_run_exec (gui_buffers, "/test_command_run"));
    LONGS_EQUAL(1, hook_command_run_test_cb_count);
    CHECK(!hook_valid (hook1));
    CHECK(!hook_valid (hook2));
}

/*
 * Test functions:
 *   hook_command_run_free_data
 */

TEST(HookCommandRun, FreeData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_run_add_to_infolist
 */

TEST(HookCommandRun, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_command_run_print_log
 */

TEST(HookCommandRun, PrintLog)
{
    /* TODO: write tests */
}
