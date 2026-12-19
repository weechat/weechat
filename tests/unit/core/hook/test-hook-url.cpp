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

/* Test hook url functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/resource.h>
#include "src/core/weechat.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/hook/hook-url.h"
#include "src/plugins/weechat-plugin.h"

extern int hook_exec_recursion;
extern int hook_url_timer_cb (const void *pointer, void *data,
                              int remaining_calls);
}

int hook_url_test_cb_count = 0;
struct t_hook *hook_url_test_unhook = NULL;
struct t_hook *hook_url_test_unhook_nested = NULL;
int hook_url_test_unhook_last = 0;
int hook_url_test_thread_running = 0;
int hook_url_test_cb_thread_running = -1;
int hook_url_test_cb_exec_recursion = -1;

TEST_GROUP(HookUrl)
{
    /*
     * Callback for the URL hook: count calls and remove hooks (if set).
     */

    static int
    test_url_cb (const void *pointer, void *data, const char *url,
                 struct t_hashtable *options, struct t_hashtable *output)
    {
        struct t_hook *ptr_hook;

        /* make C++ compiler happy */
        (void) pointer;
        (void) data;
        (void) url;
        (void) options;
        (void) output;

        hook_url_test_cb_count++;
        hook_url_test_cb_thread_running = hook_url_test_thread_running;
        hook_url_test_cb_exec_recursion = hook_exec_recursion;

        /* remove the hook "hook_url_test_unhook" (if set) */
        if (hook_url_test_unhook)
        {
            ptr_hook = hook_url_test_unhook;
            hook_url_test_unhook = NULL;
            unhook (ptr_hook);
        }

        /* remove the last URL hook (if "hook_url_test_unhook_last" is set) */
        if (hook_url_test_unhook_last)
        {
            hook_url_test_unhook_last = 0;
            unhook (last_weechat_hook[HOOK_TYPE_URL]);
        }

        /*
         * remove the hook "hook_url_test_unhook_nested" (if set) in a nested
         * hook execution
         */
        if (hook_url_test_unhook_nested)
        {
            ptr_hook = hook_url_test_unhook_nested;
            hook_url_test_unhook_nested = NULL;
            hook_exec_start ();
            unhook (ptr_hook);
            hook_exec_end ();
        }

        return WEECHAT_RC_OK;
    }

    /*
     * Callback for the timer hook (never called).
     */

    static int
    test_timer_cb (const void *pointer, void *data, int remaining_calls)
    {
        /* make C++ compiler happy */
        (void) pointer;
        (void) data;
        (void) remaining_calls;

        return WEECHAT_RC_OK;
    }

    /*
     * Cleanup of the thread waiting until it is cancelled.
     */

    static void
    test_url_thread_cleanup (void *arg)
    {
        /* make C++ compiler happy */
        (void) arg;

        hook_url_test_thread_running = 0;
    }

    /*
     * Thread waiting until it is cancelled.
     */

    static void *
    test_url_thread (void *arg)
    {
        pthread_cleanup_push (&test_url_thread_cleanup, arg);

        while (1)
        {
            pause ();
        }

        pthread_cleanup_pop (1);

        return NULL;
    }

    /*
     * Create a URL hook with a transfer in progress (if running is 1: the
     * thread waits until it is cancelled) or ended (if running is 0: no
     * thread).
     */

    static struct t_hook *
    test_url_new_hook (int running)
    {
        struct t_hook *hook;
        struct t_hook_url *ptr_hook_url;

        hook = (struct t_hook *)malloc (sizeof (*hook));
        CHECK(hook);
        ptr_hook_url = (struct t_hook_url *)calloc (1, sizeof (*ptr_hook_url));
        CHECK(ptr_hook_url);
        hook_init_data (hook, NULL, HOOK_TYPE_URL, HOOK_PRIORITY_DEFAULT,
                        NULL, NULL);
        hook->hook_data = ptr_hook_url;
        ptr_hook_url->callback = &test_url_cb;
        ptr_hook_url->url = strdup ("file:///test");
        ptr_hook_url->timeout = 1000;
        ptr_hook_url->output = hashtable_new (32,
                                              WEECHAT_HASHTABLE_STRING,
                                              WEECHAT_HASHTABLE_STRING,
                                              NULL, NULL);
        CHECK(ptr_hook_url->output);
        if (running)
        {
            hook_url_test_thread_running = 1;
            LONGS_EQUAL(0, pthread_create (&(ptr_hook_url->thread_id), NULL,
                                           &test_url_thread, NULL));
            ptr_hook_url->thread_created = 1;
            ptr_hook_url->thread_running = 1;
        }
        hook_add_to_list (hook);

        return hook;
    }

    int saved_hook_exec_recursion;

    void setup ()
    {
        hook_url_test_cb_count = 0;
        hook_url_test_unhook = NULL;
        hook_url_test_unhook_nested = NULL;
        hook_url_test_unhook_last = 0;
        hook_url_test_thread_running = 0;
        hook_url_test_cb_thread_running = -1;
        hook_url_test_cb_exec_recursion = -1;
        saved_hook_exec_recursion = hook_exec_recursion;
    }

    void teardown ()
    {
        /* restore state if a test failed in the middle */
        while (hook_exec_recursion > saved_hook_exec_recursion)
        {
            hook_exec_end ();
        }
    }
};

/*
 * Test functions:
 *   hook_url_get_description
 */

TEST(HookUrl, GetDescription)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_url_hashtable_map_cb
 */

TEST(HookUrl, HashtableMapCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_url_run_callback
 */

TEST(HookUrl, RunCallback)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_url_thread_cleanup
 */

TEST(HookUrl, ThreadCleanup)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_url_transfer_thread
 */

TEST(HookUrl, TransferThread)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_url_timer_cb
 */

TEST(HookUrl, TimerCb)
{
    struct t_hook *hook;

    /* transfer ended: callback called once, hook removed */
    hook = test_url_new_hook (0);
    hook_exec_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, hook_url_timer_cb (hook, NULL, 5));
    LONGS_EQUAL(1, hook_url_test_cb_count);
    CHECK(!hook_valid (hook));
    hook_exec_end ();

    /* transfer ended, hook removed in its callback */
    hook_url_test_cb_count = 0;
    hook = test_url_new_hook (0);
    hook_url_test_unhook = hook;
    hook_exec_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, hook_url_timer_cb (hook, NULL, 5));
    LONGS_EQUAL(1, hook_url_test_cb_count);
    CHECK(!hook_valid (hook));
    hook_exec_end ();

    /*
     * timeout reached: thread stopped before the callback, callback called
     * once, hook removed
     */
    hook_url_test_cb_count = 0;
    hook = test_url_new_hook (1);
    hook_exec_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, hook_url_timer_cb (hook, NULL, 0));
    LONGS_EQUAL(1, hook_url_test_cb_count);
    LONGS_EQUAL(0, hook_url_test_cb_thread_running);
    CHECK(!hook_valid (hook));
    hook_exec_end ();

    /* timeout reached, hook removed in its callback (called only once) */
    hook_url_test_cb_count = 0;
    hook = test_url_new_hook (1);
    hook_url_test_unhook = hook;
    hook_exec_start ();
    LONGS_EQUAL(WEECHAT_RC_OK, hook_url_timer_cb (hook, NULL, 0));
    LONGS_EQUAL(1, hook_url_test_cb_count);
    CHECK(!hook_valid (hook));
    hook_exec_end ();
}

/*
 * Test functions:
 *   hook_url_transfer
 */

TEST(HookUrl, Transfer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_url
 */

TEST(HookUrl, Url)
{
#ifdef __linux__
    struct t_hook *hook, *ptr_last_hook;
    struct rlimit old_limit, new_limit;
    char *data;
    int i;
#endif

    /* invalid arguments */
    POINTERS_EQUAL(NULL, hook_url (NULL, NULL, NULL, 1000, &test_url_cb,
                                   NULL, NULL));
    POINTERS_EQUAL(NULL, hook_url (NULL, "", NULL, 1000, &test_url_cb,
                                   NULL, NULL));
    POINTERS_EQUAL(NULL, hook_url (NULL, "file:///test", NULL, 1000, NULL,
                                   NULL, NULL));

#ifdef __linux__
    /*
     * thread can not be created (limit of processes reached, which applies
     * to threads on Linux only, and is ignored if running as root):
     * callback called with the error, NULL returned and callback data not
     * freed, including if the hook is removed in the callback (i == 1)
     */
    for (i = 0; (i < 2) && (geteuid () != 0); i++)
    {
        hook_url_test_cb_count = 0;
        hook_url_test_unhook_last = i;
        data = strdup ("data");
        CHECK(data);
        ptr_last_hook = last_weechat_hook[HOOK_TYPE_URL];
        LONGS_EQUAL(0, getrlimit (RLIMIT_NPROC, &old_limit));
        new_limit = old_limit;
        new_limit.rlim_cur = 1;
        LONGS_EQUAL(0, setrlimit (RLIMIT_NPROC, &new_limit));
        hook = hook_url (NULL, "file:///test", NULL, 1000, &test_url_cb,
                         NULL, data);
        LONGS_EQUAL(0, setrlimit (RLIMIT_NPROC, &old_limit));
        if (hook)
        {
            /*
             * limit not applied (for example with capability
             * CAP_SYS_RESOURCE): the thread has been created, so the
             * callback is not called yet; stop the transfer (callback data
             * is freed by the removal of the hook)
             */
            CHECK(hook_valid (hook));
            LONGS_EQUAL(0, hook_url_test_cb_count);
            hook_url_test_unhook_last = 0;
            unhook (hook);
            break;
        }
        else
        {
            LONGS_EQUAL(1, hook_url_test_cb_count);
            STRCMP_EQUAL("data", data);
            POINTERS_EQUAL(ptr_last_hook, last_weechat_hook[HOOK_TYPE_URL]);
            free (data);
        }
    }
#endif
}

/*
 * Test functions:
 *   hook_url_free_data
 */

TEST(HookUrl, FreeData)
{
    struct t_hook *hook, *hook2;

    /*
     * transfer stopped (thread stopped before the callback), hook removed
     * again in its callback (called only once), and another hook removed in
     * a nested hook execution in the callback (the URL hook must not be
     * freed by the end of this nested hook execution)
     */
    LONGS_EQUAL(0, hook_exec_recursion);
    hook = test_url_new_hook (1);
    hook2 = hook_timer (NULL, 1000 * 1000, 0, 0, &test_timer_cb,
                        NULL, NULL);
    CHECK(hook2);
    hook_url_test_unhook = hook;
    hook_url_test_unhook_nested = hook2;
    unhook (hook);
    LONGS_EQUAL(1, hook_url_test_cb_count);
    LONGS_EQUAL(0, hook_url_test_cb_thread_running);
    CHECK(!hook_valid (hook));
    CHECK(!hook_valid (hook2));
}

/*
 * Test functions:
 *   unhook_all_plugin (with URL hooks)
 */

TEST(HookUrl, UnhookAllPlugin)
{
    struct t_hook *hook1, *hook2;

    /*
     * callback of the first hook (transfer stopped) removing the next hook
     * in the list: this hook must not be freed during the loop on hooks, so
     * the callback must be called in a nested hook execution (the first one
     * by unhook_all_plugin, the second one by hook_url_free_data)
     */
    hook1 = test_url_new_hook (1);
    hook1->subplugin = strdup ("test_unhook_all_plugin");
    CHECK(hook1->subplugin);
    hook2 = test_url_new_hook (0);
    hook2->subplugin = strdup ("test_unhook_all_plugin");
    CHECK(hook2->subplugin);
    POINTERS_EQUAL(hook2, hook1->next_hook);
    hook_url_test_unhook = hook2;
    LONGS_EQUAL(0, hook_exec_recursion);
    unhook_all_plugin (NULL, "test_unhook_all_plugin");
    LONGS_EQUAL(1, hook_url_test_cb_count);
    LONGS_EQUAL(2, hook_url_test_cb_exec_recursion);
    CHECK(!hook_valid (hook1));
    CHECK(!hook_valid (hook2));
    LONGS_EQUAL(0, hook_exec_recursion);
}

/*
 * Test functions:
 *   hook_url_add_to_infolist
 */

TEST(HookUrl, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   hook_url_print_log
 */

TEST(HookUrl, PrintLog)
{
    /* TODO: write tests */
}
