/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test script info functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/plugins/script/script.h"
#include "src/plugins/script/script-repo.h"
#include "src/plugins/weechat-plugin.h"

extern struct t_script_repo *script_repo_alloc (void);
extern void script_repo_add (struct t_script_repo *script);
}

#define TEST_SCRIPT_INFO_LANG_PYTHON 3

#define WEE_CHECK_INFO(__result, __name, __arguments)                   \
    str = hook_info_get (NULL, __name, __arguments);                    \
    STRCMP_EQUAL(__result, str);                                        \
    free (str);

/*
 * Allocate a script and add it in the repository.
 */

struct t_script_repo *
test_script_info_add_script (const char *name)
{
    struct t_script_repo *script;
    char str_name[256];

    script = script_repo_alloc ();
    script->name = strdup (name);
    snprintf (str_name, sizeof (str_name), "%s.py", name);
    script->name_with_extension = strdup (str_name);
    script->language = TEST_SCRIPT_INFO_LANG_PYTHON;
    script->author = strdup ("alice");
    script->version = strdup ("1.0");
    script->description = strdup ("Test script");
    script_repo_add (script);
    return script;
}

TEST_GROUP(ScriptInfo)
{
    void teardown ()
    {
        script_repo_remove_all ();
    }
};

/*
 * Test functions:
 *   script_info_info_script_info_cb
 *   script_info_info_script_loaded_cb
 *
 * (no script loaded)
 */

TEST(ScriptInfo, InfoNoScriptLoaded)
{
    char *str;

    WEE_CHECK_INFO(NULL, "script_info", NULL);
    WEE_CHECK_INFO(NULL, "script_info", "");
    WEE_CHECK_INFO(NULL, "script_info", "go.py");
    WEE_CHECK_INFO(NULL, "script_info", "go.py,version");

    WEE_CHECK_INFO(NULL, "script_loaded", NULL);
    WEE_CHECK_INFO(NULL, "script_loaded", "");
    WEE_CHECK_INFO(NULL, "script_loaded", "go.py");
}

#if defined(HAVE_PYTHON)
/*
 * Test functions:
 *   script_info_info_script_info_cb
 *   script_info_info_script_loaded_cb
 *
 * (with a python script loaded)
 */

TEST(ScriptInfo, InfoScriptLoaded)
{
    char *data_dir, *filename, str_command[4096], *str;
    FILE *file;

    data_dir = hook_info_get (NULL, "weechat_data_dir", NULL);
    CHECK(string_asprintf (&filename, "%s/testinfo.py", data_dir) >= 0);
    free (data_dir);
    file = fopen (filename, "w");
    CHECK(file);
    fputs ("import weechat\n"
           "weechat.register('testinfo', 'alice', '1.2', 'GPL3', "
           "'Test info', '', '')\n",
           file);
    fclose (file);
    snprintf (str_command, sizeof (str_command),
              "/python load -q %s", filename);
    run_cmd (str_command);

    /* Info "script_info". */
    WEE_CHECK_INFO(NULL, "script_info", "testinfo.py");
    WEE_CHECK_INFO("1.2", "script_info", "testinfo.py,version");
    WEE_CHECK_INFO("testinfo", "script_info", "testinfo.py,name");
    WEE_CHECK_INFO("alice", "script_info", "testinfo.py,author");
    WEE_CHECK_INFO("Test info", "script_info", "testinfo.py,description");
    WEE_CHECK_INFO("", "script_info", "testinfo.py,unknown");
    WEE_CHECK_INFO(NULL, "script_info", "testinfo,version");
    WEE_CHECK_INFO(NULL, "script_info", "testinfo.pl,version");
    WEE_CHECK_INFO(NULL, "script_info", "testinf.py,version");
    WEE_CHECK_INFO(NULL, "script_info", "testinfo.pyc,version");
    WEE_CHECK_INFO(NULL, "script_info", ",version");

    /* Info "script_loaded". */
    WEE_CHECK_INFO("1", "script_loaded", "testinfo.py");
    WEE_CHECK_INFO(NULL, "script_loaded", "testinfo");
    WEE_CHECK_INFO(NULL, "script_loaded", "testinfo.pl");
    WEE_CHECK_INFO(NULL, "script_loaded", "testinf.py");
    WEE_CHECK_INFO(NULL, "script_loaded", "testinfo.py2");

    run_cmd ("/python unload -q testinfo");
    WEE_CHECK_INFO(NULL, "script_loaded", "testinfo.py");

    unlink (filename);
    free (filename);
}
#endif /* defined(HAVE_PYTHON) */

/*
 * Test functions:
 *   script_info_info_languages_cb
 */

TEST(ScriptInfo, InfoLanguages)
{
    char *str;

    WEE_CHECK_INFO("guile:scm,lua:lua,perl:pl,python:py,ruby:rb,tcl:tcl,"
                   "javascript:js,php:php",
                   "script_languages", NULL);
}

/*
 * Test functions:
 *   script_info_infolist_script_script_cb
 */

TEST(ScriptInfo, InfolistScript)
{
    struct t_infolist *infolist;
    struct t_script_repo *script1;

    /* Empty repository. */
    infolist = hook_infolist_get (NULL, "script_script", NULL, NULL);
    CHECK(infolist);
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    script1 = test_script_info_add_script ("aaa");
    test_script_info_add_script ("abc");
    test_script_info_add_script ("bbb");

    /* Invalid script pointer. */
    POINTERS_EQUAL(NULL,
                   hook_infolist_get (NULL, "script_script",
                                      (void *)0x1, NULL));

    /* One script (pointer). */
    infolist = hook_infolist_get (NULL, "script_script", script1, NULL);
    CHECK(infolist);
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("aaa.py", infolist_string (infolist, "name_with_extension"));
    STRCMP_EQUAL("1.0", infolist_string (infolist, "version"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    /* All scripts. */
    infolist = hook_infolist_get (NULL, "script_script", NULL, "");
    CHECK(infolist);
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("aaa.py", infolist_string (infolist, "name_with_extension"));
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("abc.py", infolist_string (infolist, "name_with_extension"));
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("bbb.py", infolist_string (infolist, "name_with_extension"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    /* Scripts matching a mask (case-sensitive). */
    infolist = hook_infolist_get (NULL, "script_script", NULL, "a*");
    CHECK(infolist);
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("aaa.py", infolist_string (infolist, "name_with_extension"));
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("abc.py", infolist_string (infolist, "name_with_extension"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    infolist = hook_infolist_get (NULL, "script_script", NULL, "A*");
    CHECK(infolist);
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);
}
