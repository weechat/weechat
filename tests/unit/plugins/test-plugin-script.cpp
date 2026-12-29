/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test plugin script functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "src/core/core-dir.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/plugins/plugin.h"
#include "src/plugins/plugin-script.h"
#include "src/plugins/weechat-plugin.h"

extern int plugin_script_remove_file (struct t_weechat_plugin *weechat_plugin,
                                      const char *name,
                                      int quiet,
                                      int display_error_if_no_script_removed);
}

/* Calls to the load/unload callbacks (comma-separated list). */
char test_plugin_script_calls[4096];

/* Last signal "python_script_installed" or "python_script_removed". */
char test_plugin_script_signal[4096];

/* List of scripts used by callback test_plugin_script_free_cb. */
struct t_plugin_script *test_plugin_script_list = NULL;

/*
 * Callback for script unload: save the call.
 */

void
test_plugin_script_unload_cb (struct t_plugin_script *script)
{
    if (test_plugin_script_calls[0])
    {
        strncat (test_plugin_script_calls, ",",
                 sizeof (test_plugin_script_calls)
                 - strlen (test_plugin_script_calls) - 1);
    }
    strncat (test_plugin_script_calls, "unload:",
             sizeof (test_plugin_script_calls)
             - strlen (test_plugin_script_calls) - 1);
    strncat (test_plugin_script_calls, script->name,
             sizeof (test_plugin_script_calls)
             - strlen (test_plugin_script_calls) - 1);
}

/*
 * Callback for script unload: save the call, remove the script from list
 * "test_plugin_script_list" and free it, like the scripting plugins do.
 */

void
test_plugin_script_free_cb (struct t_plugin_script *script)
{
    test_plugin_script_unload_cb (script);

    if (script->prev_script)
        (script->prev_script)->next_script = script->next_script;
    if (script->next_script)
        (script->next_script)->prev_script = script->prev_script;
    if (test_plugin_script_list == script)
        test_plugin_script_list = script->next_script;

    free (script->filename);
    free (script->name);
    free (script);
}

/*
 * Build list "test_plugin_script_list" with two fake scripts: "go.py" (first
 * script in list) and "new.py", considered as loaded.
 */

void
test_plugin_script_build_list (void)
{
    struct t_plugin_script *script1, *script2;

    script1 = (struct t_plugin_script *)calloc (1, sizeof (*script1));
    script1->filename = strdup ("/path/to/go.py");
    script1->name = strdup ("go");
    script2 = (struct t_plugin_script *)calloc (1, sizeof (*script2));
    script2->filename = strdup ("/path/to/new.py");
    script2->name = strdup ("new");
    script1->next_script = script2;
    script2->prev_script = script1;
    test_plugin_script_list = script1;
}

/*
 * Callback for script load: save the call (only the base name of file).
 */

struct t_plugin_script *
test_plugin_script_load_cb (const char *filename, const char *code)
{
    const char *pos;

    (void) code;

    pos = strrchr (filename, '/');
    if (test_plugin_script_calls[0])
    {
        strncat (test_plugin_script_calls, ",",
                 sizeof (test_plugin_script_calls)
                 - strlen (test_plugin_script_calls) - 1);
    }
    strncat (test_plugin_script_calls, "load:",
             sizeof (test_plugin_script_calls)
             - strlen (test_plugin_script_calls) - 1);
    strncat (test_plugin_script_calls, (pos) ? pos + 1 : filename,
             sizeof (test_plugin_script_calls)
             - strlen (test_plugin_script_calls) - 1);

    return NULL;
}

/*
 * Callback for signals "python_script_installed" and
 * "python_script_removed".
 */

int
test_plugin_script_signal_cb (const void *pointer, void *data,
                              const char *signal, const char *type_data,
                              void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) type_data;

    snprintf (test_plugin_script_signal, sizeof (test_plugin_script_signal),
              "%s|%s", signal, (const char *)signal_data);

    return WEECHAT_RC_OK;
}

TEST_GROUP(PluginScript)
{
    struct t_weechat_plugin *plugin;
    char *data_dir;
    struct t_hook *hook_signal_script;
    struct t_plugin_script *script;
    int quiet;

    void setup ()
    {
        plugin = plugin_search ("python");
        data_dir = hook_info_get (NULL, "weechat_data_dir", NULL);
        CHECK(data_dir);

        test_plugin_script_calls[0] = '\0';
        test_plugin_script_signal[0] = '\0';

        hook_signal_script = hook_signal (
            NULL,
            "python_script_installed;python_script_removed",
            &test_plugin_script_signal_cb, NULL, NULL);

        /* Fake script "go.py", considered as loaded. */
        script = (struct t_plugin_script *)calloc (1, sizeof (*script));
        script->filename = strdup ("/path/to/go.py");
        script->name = strdup ("go");

        quiet = 1;

        record_start ();
    }

    void teardown ()
    {
        record_stop ();

        unhook (hook_signal_script);

        free (script->filename);
        free (script->name);
        free (script);

        remove_file ("python/autoload/go.py");
        remove_file ("python/autoload/new.py");
        remove_file ("python/go.py");
        remove_file ("python/new.py");
        remove_file ("test_install/go.py");
        remove_file ("test_install/new.py");
        remove_file ("test_install");

        free (data_dir);
    }

    /*
     * Return path of a file in WeeChat data directory.
     *
     * Note: result must be freed after use.
     */

    char *get_path (const char *path)
    {
        char *filename;

        CHECK(string_asprintf (&filename, "%s/%s", data_dir, path) >= 0);
        return filename;
    }

    /*
     * Write a file in WeeChat data directory.
     */

    void write_file (const char *path, const char *content)
    {
        char *filename, *pos;
        FILE *file;

        filename = get_path (path);
        pos = strrchr (filename, '/');
        pos[0] = '\0';
        dir_mkdir_parents (filename, 0700);
        pos[0] = '/';
        file = fopen (filename, "w");
        CHECK(file);
        fputs (content, file);
        fclose (file);
        free (filename);
    }

    /*
     * Create a symbolic link in WeeChat data directory.
     */

    void make_symlink (const char *target, const char *path)
    {
        char *filename;

        filename = get_path (path);
        LONGS_EQUAL(0, symlink (target, filename));
        free (filename);
    }

    /*
     * Check if a file exists in WeeChat data directory (without following
     * symbolic links).
     */

    int file_exists (const char *path)
    {
        char *filename;
        struct stat st;
        int rc;

        filename = get_path (path);
        rc = (lstat (filename, &st) == 0);
        free (filename);
        return rc;
    }

    /*
     * Return target of a symbolic link in WeeChat data directory (empty
     * string if the file is not a symbolic link).
     */

    void read_symlink (const char *path, char *target, int size)
    {
        char *filename;
        ssize_t length;

        filename = get_path (path);
        length = readlink (filename, target, size - 1);
        target[(length >= 0) ? length : 0] = '\0';
        free (filename);
    }

    /*
     * Remove a file or an empty directory in WeeChat data directory.
     */

    void remove_file (const char *path)
    {
        char *filename;

        filename = get_path (path);
        remove (filename);
        free (filename);
    }
};

/*
 * Test functions:
 *   plugin_script_remove_file
 */

TEST(PluginScript, RemoveFile)
{
    char *filename, str_regex[4096];

    CHECK(plugin);

    /* Script not found. */
    LONGS_EQUAL(0, plugin_script_remove_file (plugin, "go.py", 0, 0));
    RECORD_CHECK_NO_MSG();
    LONGS_EQUAL(0, plugin_script_remove_file (plugin, "go.py", 0, 1));
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^python: script \"go.py\" not found, nothing was removed$");

    /* Script removed. */
    record_start ();
    write_file ("python/go.py", "print('go')\n");
    LONGS_EQUAL(1, plugin_script_remove_file (plugin, "go.py", 0, 1));
    CHECK(!file_exists ("python/go.py"));
    filename = get_path ("python/go.py");
    snprintf (str_regex, sizeof (str_regex),
              "^python: script removed: %s$", filename);
    free (filename);
    RECORD_CHECK_MSG_REGEX("core.weechat", str_regex);

    /* Script and link in autoload directory removed (quiet). */
    record_start ();
    write_file ("python/go.py", "print('go')\n");
    write_file ("python/autoload/dummy", "");
    remove_file ("python/autoload/dummy");
    make_symlink ("../go.py", "python/autoload/go.py");
    LONGS_EQUAL(1, plugin_script_remove_file (plugin, "go.py", 1, 1));
    CHECK(!file_exists ("python/go.py"));
    CHECK(!file_exists ("python/autoload/go.py"));
    RECORD_CHECK_NO_MSG();

    /* Error: directory with the name of script. */
    record_start ();
    filename = get_path ("python/dir.py");
    dir_mkdir_parents (filename, 0700);
    LONGS_EQUAL(0, plugin_script_remove_file (plugin, "dir.py", 1, 1));
    snprintf (str_regex, sizeof (str_regex),
              "^python: failed to remove script: %s \\(", filename);
    RECORD_CHECK_MSG_REGEX("core.weechat", str_regex);
    rmdir (filename);
    free (filename);

    /* Empty file: ignored. */
    write_file ("python/go.py", "");
    LONGS_EQUAL(0, plugin_script_remove_file (plugin, "go.py", 1, 0));
    CHECK(file_exists ("python/go.py"));
}

/*
 * Test functions:
 *   plugin_script_action_install
 */

TEST(PluginScript, ActionInstall)
{
    char *list, *filename, *filename2, str_expected[4096], target[1024];
    struct t_plugin_script *no_script;

    CHECK(plugin);

    no_script = NULL;

    /* No list: nothing done. */
    list = NULL;
    plugin_script_action_install (plugin, &script,
                                  &test_plugin_script_unload_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    LONGS_EQUAL(1, quiet);
    STRCMP_EQUAL("", test_plugin_script_signal);

    /* Empty names: ignored. */
    list = strdup ("-,-q,-q -,-a -q -");
    plugin_script_action_install (plugin, &script,
                                  &test_plugin_script_unload_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    POINTERS_EQUAL(NULL, list);
    LONGS_EQUAL(0, quiet);
    STRCMP_EQUAL("", test_plugin_script_calls);
    STRCMP_EQUAL("", test_plugin_script_signal);
    RECORD_CHECK_NO_MSG();

    /* New script, no autoload: not loaded. */
    write_file ("test_install/new.py", "print('new')\n");
    filename = get_path ("test_install/new.py");
    list = strdup (filename);
    plugin_script_action_install (plugin, &no_script,
                                  &test_plugin_script_unload_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    POINTERS_EQUAL(NULL, list);
    LONGS_EQUAL(0, quiet);
    CHECK(file_exists ("python/new.py"));
    CHECK(!file_exists ("python/autoload/new.py"));
    CHECK(!file_exists ("test_install/new.py"));
    STRCMP_EQUAL("", test_plugin_script_calls);
    snprintf (str_expected, sizeof (str_expected),
              "python_script_installed|%s", filename);
    STRCMP_EQUAL(str_expected, test_plugin_script_signal);
    RECORD_CHECK_NO_MSG();
    remove_file ("python/new.py");

    /* New script with autoload: loaded. */
    write_file ("test_install/new.py", "print('new')\n");
    snprintf (str_expected, sizeof (str_expected), "-q -a %s", filename);
    list = strdup (str_expected);
    plugin_script_action_install (plugin, &no_script,
                                  &test_plugin_script_unload_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    LONGS_EQUAL(0, quiet);
    CHECK(file_exists ("python/new.py"));
    read_symlink ("python/autoload/new.py", target, sizeof (target));
    STRCMP_EQUAL("../new.py", target);
    STRCMP_EQUAL("load:new.py", test_plugin_script_calls);
    RECORD_CHECK_NO_MSG();

    /* Existing script, not loaded, with autoload: not loaded. */
    test_plugin_script_calls[0] = '\0';
    remove_file ("python/autoload/new.py");
    write_file ("test_install/new.py", "print('new2')\n");
    snprintf (str_expected, sizeof (str_expected), "-a %s", filename);
    list = strdup (str_expected);
    plugin_script_action_install (plugin, &script,
                                  &test_plugin_script_unload_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    CHECK(file_exists ("python/autoload/new.py"));
    STRCMP_EQUAL("", test_plugin_script_calls);
    filename2 = get_path ("python/new.py");
    snprintf (str_expected, sizeof (str_expected),
              "^python: script removed: %s$", filename2);
    free (filename2);
    RECORD_CHECK_MSG_REGEX("core.weechat", str_expected);
    free (filename);

    /* Existing script loaded: unloaded, then loaded again. */
    record_start ();
    write_file ("python/go.py", "print('go')\n");
    write_file ("test_install/go.py", "print('go2')\n");
    filename = get_path ("test_install/go.py");
    snprintf (str_expected, sizeof (str_expected), "-q %s", filename);
    list = strdup (str_expected);
    plugin_script_action_install (plugin, &script,
                                  &test_plugin_script_unload_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    STRCMP_EQUAL("unload:go,load:go.py", test_plugin_script_calls);
    CHECK(file_exists ("python/go.py"));
    CHECK(!file_exists ("python/autoload/go.py"));
    RECORD_CHECK_NO_MSG();
    free (filename);

    /* Several scripts, one of them not found. */
    test_plugin_script_calls[0] = '\0';
    write_file ("test_install/go.py", "print('go3')\n");
    filename = get_path ("test_install/go.py");
    filename2 = get_path ("test_install/unknown.py");
    snprintf (str_expected, sizeof (str_expected),
              "-q %s,-q %s", filename2, filename);
    list = strdup (str_expected);
    plugin_script_action_install (plugin, &no_script,
                                  &test_plugin_script_unload_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    STRCMP_EQUAL("", test_plugin_script_calls);
    CHECK(!file_exists ("test_install/go.py"));
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^python: failed to move script .*unknown\\.py");
    snprintf (str_expected, sizeof (str_expected),
              "python_script_installed|%s", filename);
    STRCMP_EQUAL(str_expected, test_plugin_script_signal);
    free (filename);
    free (filename2);

    /* Several scripts loaded: the first one in list is freed on unload. */
    record_start ();
    test_plugin_script_calls[0] = '\0';
    test_plugin_script_build_list ();
    write_file ("test_install/go.py", "print('go4')\n");
    write_file ("test_install/new.py", "print('new4')\n");
    filename = get_path ("test_install/go.py");
    filename2 = get_path ("test_install/new.py");
    snprintf (str_expected, sizeof (str_expected),
              "-q %s,-q %s", filename, filename2);
    list = strdup (str_expected);
    plugin_script_action_install (plugin, &test_plugin_script_list,
                                  &test_plugin_script_free_cb,
                                  &test_plugin_script_load_cb,
                                  &quiet, &list);
    STRCMP_EQUAL("unload:go,load:go.py,unload:new,load:new.py",
                 test_plugin_script_calls);
    POINTERS_EQUAL(NULL, test_plugin_script_list);
    CHECK(file_exists ("python/go.py"));
    CHECK(file_exists ("python/new.py"));
    RECORD_CHECK_NO_MSG();
    free (filename);
    free (filename2);
}

/*
 * Test functions:
 *   plugin_script_action_remove
 */

TEST(PluginScript, ActionRemove)
{
    char *list;

    CHECK(plugin);

    /* No list: nothing done. */
    list = NULL;
    plugin_script_action_remove (plugin, &script,
                                 &test_plugin_script_unload_cb,
                                 &quiet, &list);
    LONGS_EQUAL(1, quiet);

    /* Script not found. */
    list = strdup ("unknown.py");
    plugin_script_action_remove (plugin, &script,
                                 &test_plugin_script_unload_cb,
                                 &quiet, &list);
    POINTERS_EQUAL(NULL, list);
    LONGS_EQUAL(0, quiet);
    STRCMP_EQUAL("", test_plugin_script_calls);
    STRCMP_EQUAL("python_script_removed|unknown.py",
                 test_plugin_script_signal);
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^python: script \"unknown.py\" not found, nothing was removed$");

    /* Scripts loaded and not loaded (quiet). */
    record_start ();
    write_file ("python/go.py", "print('go')\n");
    write_file ("python/new.py", "print('new')\n");
    write_file ("python/autoload/dummy", "");
    remove_file ("python/autoload/dummy");
    make_symlink ("../go.py", "python/autoload/go.py");
    list = strdup ("-q go.py,-q new.py");
    plugin_script_action_remove (plugin, &script,
                                 &test_plugin_script_unload_cb,
                                 &quiet, &list);
    STRCMP_EQUAL("unload:go", test_plugin_script_calls);
    CHECK(!file_exists ("python/go.py"));
    CHECK(!file_exists ("python/autoload/go.py"));
    CHECK(!file_exists ("python/new.py"));
    STRCMP_EQUAL("python_script_removed|new.py", test_plugin_script_signal);
    RECORD_CHECK_NO_MSG();

    /* Several scripts loaded: the first one in list is freed on unload. */
    test_plugin_script_calls[0] = '\0';
    test_plugin_script_build_list ();
    write_file ("python/go.py", "print('go')\n");
    write_file ("python/new.py", "print('new')\n");
    list = strdup ("-q go.py,-q new.py");
    plugin_script_action_remove (plugin, &test_plugin_script_list,
                                 &test_plugin_script_free_cb,
                                 &quiet, &list);
    STRCMP_EQUAL("unload:go,unload:new", test_plugin_script_calls);
    POINTERS_EQUAL(NULL, test_plugin_script_list);
    CHECK(!file_exists ("python/go.py"));
    CHECK(!file_exists ("python/new.py"));
    RECORD_CHECK_NO_MSG();
}

/*
 * Test functions:
 *   plugin_script_action_autoload
 */

TEST(PluginScript, ActionAutoload)
{
    char *list, target[1024];

    CHECK(plugin);

    /* No list: nothing done. */
    list = NULL;
    plugin_script_action_autoload (plugin, &quiet, &list);
    LONGS_EQUAL(1, quiet);

    /* Empty names: ignored. */
    list = strdup ("-,-q,-q -,-a -q -");
    plugin_script_action_autoload (plugin, &quiet, &list);
    POINTERS_EQUAL(NULL, list);
    LONGS_EQUAL(0, quiet);

    /* Enable autoload. */
    list = strdup ("-q -a go.py,-a new.py");
    plugin_script_action_autoload (plugin, &quiet, &list);
    POINTERS_EQUAL(NULL, list);
    LONGS_EQUAL(0, quiet);
    read_symlink ("python/autoload/go.py", target, sizeof (target));
    STRCMP_EQUAL("../go.py", target);
    read_symlink ("python/autoload/new.py", target, sizeof (target));
    STRCMP_EQUAL("../new.py", target);

    /* Enable autoload again: link unchanged. */
    list = strdup ("-a /path/to/go.py");
    plugin_script_action_autoload (plugin, &quiet, &list);
    read_symlink ("python/autoload/go.py", target, sizeof (target));
    STRCMP_EQUAL("../go.py", target);

    /* Disable autoload. */
    list = strdup ("-q go.py,  new.py");
    plugin_script_action_autoload (plugin, &quiet, &list);
    CHECK(!file_exists ("python/autoload/go.py"));
    CHECK(!file_exists ("python/autoload/new.py"));

    /* Disable autoload of a script without link: nothing done. */
    list = strdup ("go.py");
    plugin_script_action_autoload (plugin, &quiet, &list);
    CHECK(!file_exists ("python/autoload/go.py"));

    RECORD_CHECK_NO_MSG();
}
