/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test script mouse functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "src/core/core-hashtable.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/script/script.h"
#include "src/plugins/script/script-buffer.h"
#include "src/plugins/script/script-repo.h"
#include "src/plugins/weechat-plugin.h"

extern struct t_script_repo *script_repo_alloc (void);
extern void script_repo_add (struct t_script_repo *script);
extern struct t_hashtable *script_mouse_focus_chat_cb (const void *pointer,
                                                       void *data,
                                                       struct t_hashtable *info);

extern struct t_gui_buffer *ptr_core_buffer;
}

#define TEST_SCRIPT_MOUSE_LANG_PYTHON 3

/*
 * Allocate a script and add it in the repository.
 */

struct t_script_repo *
test_script_mouse_add_script (const char *name, const char *version)
{
    struct t_script_repo *script;
    char str_name[256];

    script = script_repo_alloc ();
    script->name = strdup (name);
    snprintf (str_name, sizeof (str_name), "%s.py", name);
    script->name_with_extension = strdup (str_name);
    script->language = TEST_SCRIPT_MOUSE_LANG_PYTHON;
    script->author = strdup ("alice");
    script->version = strdup (version);
    script->license = strdup ("GPL3");
    script->description = strdup ("Test script");
    script->tags = strdup ("tag1,tag2");
    script->requirements = strdup ("python3");
    script->min_weechat = strdup ("1.0");
    script->max_weechat = strdup ("5.0");
    script->sha512sum = strdup ("abcdef");
    script->url = strdup ("https://example.com/test.py");
    script->date_added = 1238955731;
    script->date_updated = 1767323045;
    script_repo_add (script);
    return script;
}

/*
 * Format a date (local time) like the mouse focus callback.
 */

void
test_script_mouse_format_date (time_t date, char *str_date, int size)
{
    struct tm *tm;

    tm = localtime (&date);
    if (strftime (str_date, size, "%Y-%m-%d %H:%M:%S", tm) == 0)
        str_date[0] = '\0';
}

TEST_GROUP(ScriptMouse)
{
    struct t_hashtable *info;

    void setup ()
    {
        info = hashtable_new (32,
                              WEECHAT_HASHTABLE_STRING,
                              WEECHAT_HASHTABLE_STRING,
                              NULL, NULL);
    }

    void teardown ()
    {
        hashtable_free (info);
        script_repo_remove_all ();
        script_buffer_detail_script = NULL;
        if (script_buffer)
            gui_buffer_close (script_buffer);
    }

    /*
     * Set the buffer pointer in info.
     */

    void set_buffer (struct t_gui_buffer *buffer)
    {
        char str_buffer[64];

        snprintf (str_buffer, sizeof (str_buffer), "%p", buffer);
        hashtable_set (info, "_buffer", str_buffer);
    }
};

/*
 * Test functions:
 *   script_mouse_focus_chat_cb
 */

TEST(ScriptMouse, FocusChat)
{
    struct t_script_repo *script1, *script2;
    char str_date[64];

    /* No script buffer: info unchanged. */
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(0, info->items_count);

    script_buffer_open ();
    CHECK(script_buffer);
    script1 = test_script_mouse_add_script ("aaa", "1.0");
    script2 = test_script_mouse_add_script ("bbb", "2.0");
    script2->mail = strdup ("bob@example.com");
    script2->version_loaded = strdup ("1.9");

    /* No buffer, invalid buffer, other buffer: info unchanged. */
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(0, info->items_count);
    hashtable_set (info, "_buffer", "zzz");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(1, info->items_count);
    hashtable_set (info, "_buffer", "");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(1, info->items_count);
    hashtable_set (info, "_buffer", "0x0");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(1, info->items_count);
    set_buffer (ptr_core_buffer);
    hashtable_set (info, "_chat_line_y", "0");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(2, info->items_count);

    /* Invalid line: info unchanged. */
    set_buffer (script_buffer);
    hashtable_remove (info, "_chat_line_y");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(1, info->items_count);
    hashtable_set (info, "_chat_line_y", "abc");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(2, info->items_count);
    hashtable_set (info, "_chat_line_y", "-1");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(2, info->items_count);
    hashtable_set (info, "_chat_line_y", "2");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(2, info->items_count);

    /* Script on first line. */
    hashtable_set (info, "_chat_line_y", "0");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    LONGS_EQUAL(2 + 17, info->items_count);
    STRCMP_EQUAL("aaa", (const char *)hashtable_get (info, "script_name"));
    STRCMP_EQUAL("aaa.py",
                 (const char *)hashtable_get (info,
                                              "script_name_with_extension"));
    STRCMP_EQUAL("python",
                 (const char *)hashtable_get (info, "script_language"));
    STRCMP_EQUAL("alice", (const char *)hashtable_get (info, "script_author"));
    POINTERS_EQUAL(NULL, hashtable_get (info, "script_mail"));
    STRCMP_EQUAL("1.0", (const char *)hashtable_get (info, "script_version"));
    STRCMP_EQUAL("GPL3", (const char *)hashtable_get (info, "script_license"));
    STRCMP_EQUAL("Test script",
                 (const char *)hashtable_get (info, "script_description"));
    STRCMP_EQUAL("tag1,tag2",
                 (const char *)hashtable_get (info, "script_tags"));
    STRCMP_EQUAL("python3",
                 (const char *)hashtable_get (info, "script_requirements"));
    STRCMP_EQUAL("1.0",
                 (const char *)hashtable_get (info, "script_min_weechat"));
    STRCMP_EQUAL("5.0",
                 (const char *)hashtable_get (info, "script_max_weechat"));
    STRCMP_EQUAL("abcdef",
                 (const char *)hashtable_get (info, "script_sha512sum"));
    STRCMP_EQUAL("https://example.com/test.py",
                 (const char *)hashtable_get (info, "script_url"));
    test_script_mouse_format_date (script1->date_added,
                                   str_date, sizeof (str_date));
    STRCMP_EQUAL(str_date,
                 (const char *)hashtable_get (info, "script_date_added"));
    test_script_mouse_format_date (script1->date_updated,
                                   str_date, sizeof (str_date));
    STRCMP_EQUAL(str_date,
                 (const char *)hashtable_get (info, "script_date_updated"));
    POINTERS_EQUAL(NULL, hashtable_get (info, "script_version_loaded"));

    /* Script on second line. */
    hashtable_set (info, "_chat_line_y", "1");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    STRCMP_EQUAL("bbb", (const char *)hashtable_get (info, "script_name"));
    STRCMP_EQUAL("bob@example.com",
                 (const char *)hashtable_get (info, "script_mail"));
    STRCMP_EQUAL("1.9",
                 (const char *)hashtable_get (info, "script_version_loaded"));

    /* Detail of script displayed: line is ignored. */
    script_buffer_detail_script = script1;
    hashtable_set (info, "_chat_line_y", "abc");
    POINTERS_EQUAL(info, script_mouse_focus_chat_cb (NULL, NULL, info));
    STRCMP_EQUAL("aaa", (const char *)hashtable_get (info, "script_name"));
}
