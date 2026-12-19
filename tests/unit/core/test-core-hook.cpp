/*
 * SPDX-FileCopyrightText: 2018-2026 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test hook functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include "src/core/core-debug.h"
#include "src/core/core-hook.h"
#include "src/core/hook/hook-signal.h"
#include "src/plugins/weechat-plugin.h"

extern int hook_exec_recursion;
}

TEST_GROUP(CoreHook)
{
    /*
     * Signal callback used in tests.
     */

    static int
    test_hook_signal_cb (const void *pointer, void *data,
                         const char *signal, const char *type_data,
                         void *signal_data)
    {
        /* make C++ compiler happy */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;
        (void) signal_data;

        return WEECHAT_RC_OK;
    }

    /*
     * Check the order of test hooks in the list of signal hooks: the
     * expected hooks must be found in this order, and no other test hook
     * (found in "hooks") must be in the list.
     */

    static void
    test_hook_check_order (struct t_hook **hooks, int num_hooks,
                           struct t_hook **expected, int num_expected)
    {
        struct t_hook *ptr_hook;
        int i, index;

        index = 0;
        for (ptr_hook = weechat_hooks[HOOK_TYPE_SIGNAL]; ptr_hook;
             ptr_hook = ptr_hook->next_hook)
        {
            for (i = 0; i < num_hooks; i++)
            {
                if (ptr_hook == hooks[i])
                    break;
            }
            if (i == num_hooks)
                continue;
            CHECK(index < num_expected);
            POINTERS_EQUAL(expected[index], ptr_hook);
            index++;
        }
        LONGS_EQUAL(num_expected, index);
    }

    long long saved_debug_long_callbacks;
    int saved_hook_exec_recursion;

    void setup ()
    {
        saved_debug_long_callbacks = debug_long_callbacks;
        saved_hook_exec_recursion = hook_exec_recursion;
    }

    void teardown ()
    {
        /* restore state if a test failed in the middle */
        debug_long_callbacks = saved_debug_long_callbacks;
        while (hook_exec_recursion > saved_hook_exec_recursion)
        {
            hook_exec_end ();
        }
    }
};

/*
 * Test functions:
 *   hook_init
 */

TEST(CoreHook, Init)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_search_type
 */

TEST(CoreHook, SearchType)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_find_pos
 */

TEST(CoreHook, FindPos)
{
    struct t_hook *hooks[7], *remaining[5], *expected[7];

    /* hooks sorted by priority, in order of creation for same priority */
    hooks[0] = hook_signal (NULL, "test_find_pos", &test_hook_signal_cb,
                            NULL, NULL);
    hooks[1] = hook_signal (NULL, "2000|test_find_pos", &test_hook_signal_cb,
                            NULL, NULL);
    hooks[2] = hook_signal (NULL, "500|test_find_pos", &test_hook_signal_cb,
                            NULL, NULL);
    hooks[3] = hook_signal (NULL, "1000|test_find_pos", &test_hook_signal_cb,
                            NULL, NULL);
    hooks[4] = hook_signal (NULL, "3000|test_find_pos", &test_hook_signal_cb,
                            NULL, NULL);
    CHECK(hooks[0] && hooks[1] && hooks[2] && hooks[3] && hooks[4]);
    expected[0] = hooks[4];
    expected[1] = hooks[1];
    expected[2] = hooks[0];
    expected[3] = hooks[3];
    expected[4] = hooks[2];
    test_hook_check_order (hooks, 5, expected, 5);

    /* hooks added while deleted hooks are pending removal */
    hook_exec_start ();
    unhook (hooks[3]);
    unhook (hooks[2]);
    LONGS_EQUAL(1, hooks[3]->deleted);
    LONGS_EQUAL(1, hooks[2]->deleted);
    hooks[5] = hook_signal (NULL, "test_find_pos", &test_hook_signal_cb,
                            NULL, NULL);
    hooks[6] = hook_signal (NULL, "500|test_find_pos", &test_hook_signal_cb,
                            NULL, NULL);
    CHECK(hooks[5] && hooks[6]);
    expected[0] = hooks[4];
    expected[1] = hooks[1];
    expected[2] = hooks[0];
    expected[3] = hooks[3];
    expected[4] = hooks[5];
    expected[5] = hooks[2];
    expected[6] = hooks[6];
    test_hook_check_order (hooks, 7, expected, 7);

    /* deleted hooks are removed */
    hook_exec_end ();
    remaining[0] = hooks[0];
    remaining[1] = hooks[1];
    remaining[2] = hooks[4];
    remaining[3] = hooks[5];
    remaining[4] = hooks[6];
    expected[0] = hooks[4];
    expected[1] = hooks[1];
    expected[2] = hooks[0];
    expected[3] = hooks[5];
    expected[4] = hooks[6];
    test_hook_check_order (remaining, 5, expected, 5);

    unhook (hooks[0]);
    unhook (hooks[1]);
    unhook (hooks[4]);
    unhook (hooks[5]);
    unhook (hooks[6]);
}

/*
 * Test functions:
 *   hook_add_to_list
 */

TEST(CoreHook, AddToList)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_remove_from_list
 */

TEST(CoreHook, RemoveFromList)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_remove_deleted
 */

TEST(CoreHook, RemoveDeleted)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_init_data
 */

TEST(CoreHook, InitData)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_valid
 */

TEST(CoreHook, Valid)
{
    struct t_hook *hook1, *hook2;
    int not_a_hook;

    LONGS_EQUAL(0, hook_valid (NULL));
    LONGS_EQUAL(0, hook_valid ((struct t_hook *)&not_a_hook));

    hook1 = hook_signal (NULL, "test_valid", &test_hook_signal_cb, NULL, NULL);
    CHECK(hook1);
    hook2 = hook_signal (NULL, "test_valid", &test_hook_signal_cb, NULL, NULL);
    CHECK(hook2);
    LONGS_EQUAL(1, hook_valid (hook1));
    LONGS_EQUAL(1, hook_valid (hook2));

    /* deleted hook (pending removal) is not valid */
    hook_exec_start ();
    unhook (hook2);
    LONGS_EQUAL(1, hook_valid (hook1));
    LONGS_EQUAL(0, hook_valid (hook2));
    hook_exec_end ();

    unhook (hook1);
    LONGS_EQUAL(0, hook_valid (hook1));
}

/*
 * Test functions:
 *   hook_exec_start
 */

TEST(CoreHook, ExecStart)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_exec_end
 */

TEST(CoreHook, ExecEnd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_callback_start
 */

TEST(CoreHook, CallbackStart)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_callback_end
 */

TEST(CoreHook, CallbackEnd)
{
    struct t_hook *hook;
    struct t_hook_exec_cb hook_exec_cb;

    debug_long_callbacks = 1;

    hook_exec_start ();

    /* long callback: hook description displayed in log file */
    hook = hook_signal (NULL, "test_callback_end", &test_hook_signal_cb,
                        NULL, NULL);
    CHECK(hook);
    hook_callback_start (hook, &hook_exec_cb);
    LONGS_EQUAL(1, hook->running);
    hook_exec_cb.start_time.tv_sec = 1;
    hook_exec_cb.start_time.tv_usec = 0;
    hook_callback_end (hook, &hook_exec_cb);
    LONGS_EQUAL(0, hook->running);

    /*
     * long callback and hook removed in the callback: the data of the hook
     * is freed, so the hook description is not displayed
     */
    hook_callback_start (hook, &hook_exec_cb);
    unhook (hook);
    LONGS_EQUAL(1, hook->deleted);
    POINTERS_EQUAL(NULL, hook->hook_data);
    hook_exec_cb.start_time.tv_sec = 1;
    hook_exec_cb.start_time.tv_usec = 0;
    hook_callback_end (hook, &hook_exec_cb);
    LONGS_EQUAL(0, hook->running);

    hook_exec_end ();
}

/*
 * Test functions:
 *   hook_get_description
 */

TEST(CoreHook, GetDescription)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_set
 */

TEST(CoreHook, Set)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_timer_clean_process_cb
 */

TEST(CoreHook, TimerCleanProcessCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_schedule_clean_process
 */

TEST(CoreHook, ScheduleCleanProcess)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   unhook
 */

TEST(CoreHook, Unhook)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   unhook_all_plugin
 */

TEST(CoreHook, UnhookAllPlugin)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   unhook_all
 */

TEST(CoreHook, UnhookAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_add_to_infolist_pointer
 */

TEST(CoreHook, AddToInfolistPointer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_add_to_infolist_type
 */

TEST(CoreHook, AddToInfolistType)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_add_to_infolist
 */

TEST(CoreHook, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_print_log
 */

TEST(CoreHook, PrintLog)
{
    /* TODO: write tests */
}
