/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test script action functions */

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
#include <zlib.h>
#include "src/core/core-config-file.h"
#include "src/core/core-dir.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/script/script.h"
#include "src/plugins/script/script-action.h"
#include "src/plugins/script/script-buffer.h"
#include "src/plugins/script/script-config.h"
#include "src/plugins/script/script-repo.h"
#include "src/plugins/weechat-plugin.h"

extern void script_action_run_list (void);
extern void script_action_run_list_input (struct t_gui_buffer *buffer,
                                          int send_to_buffer, int translated);
extern void script_action_run_load (const char *name, int quiet);
extern void script_action_run_unload (const char *name, int quiet);
extern void script_action_run_reload (const char *name, int quiet);
extern void script_action_run_autoload (const char *name, int quiet,
                                        int autoload);
extern int script_action_installnext_timer_cb (const void *pointer,
                                               void *data,
                                               int remaining_calls);
extern int script_action_install_url_cb (const void *pointer, void *data,
                                         const char *url,
                                         struct t_hashtable *options,
                                         struct t_hashtable *output);
extern void script_action_reset_install_order (void);
extern struct t_script_repo *script_action_get_next_script_to_install (void);
extern void script_action_run_install (int quiet);
extern void script_action_run_remove (const char *name, int quiet);
extern int script_action_run_hold (const char *name, int quiet);
extern int script_action_show_diff_process_cb (const void *pointer,
                                               void *data,
                                               const char *command,
                                               int return_code,
                                               const char *out,
                                               const char *err);
extern int script_action_show_source_url_cb (const void *pointer, void *data,
                                             const char *url,
                                             struct t_hashtable *options,
                                             struct t_hashtable *output);
extern void script_action_run_show (const char *name, int quiet);
extern void script_action_run_showdiff (void);
extern void script_action_add (struct t_gui_buffer *buffer,
                               const char *action);
extern void script_action_clear (void);
extern int script_buffer_detail_script_last_line;
extern int script_buffer_detail_script_line_diff;
}

#define TEST_SCRIPT_ACTION_LANG_PYTHON 3

/*
 * Repository file: 3 scripts, without URL (so that nothing is downloaded).
 */
const char *test_script_action_repo_xml =
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
    "<plugins>\n"
    "  <plugin id=\"1\">\n"
    "    <name>go</name>\n"
    "    <version>3.0</version>\n"
    "    <language>python</language>\n"
    "    <sha512sum>abcdef</sha512sum>\n"
    "    <tags>buffer,go</tags>\n"
    "    <desc_en>Quick jump to buffers</desc_en>\n"
    "    <author>alice</author>\n"
    "    <added>2009-04-05 18:22:11</added>\n"
    "    <updated>2026-01-02 03:04:05</updated>\n"
    "  </plugin>\n"
    "  <plugin id=\"2\">\n"
    "    <name>buffers</name>\n"
    "    <version>5.0</version>\n"
    "    <language>perl</language>\n"
    "    <desc_en>Sidebar with list of buffers</desc_en>\n"
    "    <author>bob</author>\n"
    "    <added>2015-06-07 08:09:10</added>\n"
    "    <updated>2020-02-03 04:05:06</updated>\n"
    "  </plugin>\n"
    "  <plugin id=\"3\">\n"
    "    <name>autosort</name>\n"
    "    <version>1.0</version>\n"
    "    <language>python</language>\n"
    "    <desc_en>Automatically keep buffers grouped</desc_en>\n"
    "    <author>carol</author>\n"
    "    <added>2016-06-07 08:09:10</added>\n"
    "    <updated>2021-02-03 04:05:06</updated>\n"
    "  </plugin>\n"
    "</plugins>\n";

/* Last signal "xxx_script_yyy" sent: "signal|data" (empty if none). */
char test_script_action_signal[4096];

/* Last command "/python ..." executed (empty if none). */
char test_script_action_command[4096];

/* Last input sent to the test buffer (empty if none). */
char test_script_action_input[4096];

/*
 * Callback for signals "xxx_script_install", "xxx_script_remove" and
 * "xxx_script_autoload": save signal and data, and eat the signal so that
 * scripting plugins do not receive it.
 */

int
test_script_action_signal_cb (const void *pointer, void *data,
                              const char *signal, const char *type_data,
                              void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) type_data;

    snprintf (test_script_action_signal, sizeof (test_script_action_signal),
              "%s|%s", signal, (const char *)signal_data);

    return WEECHAT_RC_OK_EAT;
}

/*
 * Callback for commands "/python ...": save command and eat it, so that the
 * python plugin does not execute it.
 */

int
test_script_action_command_run_cb (const void *pointer, void *data,
                                   struct t_gui_buffer *buffer,
                                   const char *command)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;

    snprintf (test_script_action_command, sizeof (test_script_action_command),
              "%s", command);

    return WEECHAT_RC_OK_EAT;
}

/*
 * Input callback of test buffer: save the input.
 */

int
test_script_action_input_cb (const void *pointer, void *data,
                             struct t_gui_buffer *buffer,
                             const char *input_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;

    snprintf (test_script_action_input, sizeof (test_script_action_input),
              "%s", input_data);

    return WEECHAT_RC_OK;
}

/*
 * Return the message of the line with a given "y" in script buffer, without
 * colors (NULL if line is not found).
 *
 * Note: result must be freed after use.
 */

char *
test_script_action_line (int y)
{
    struct t_gui_line *ptr_line;

    for (ptr_line = script_buffer->own_lines->first_line; ptr_line;
         ptr_line = ptr_line->next_line)
    {
        if (ptr_line->data->y == y)
            return gui_color_decode (ptr_line->data->message, NULL);
    }
    return NULL;
}

/*
 * Unhook the timer used to install the next script.
 */

void
test_script_action_unhook_installnext_timer ()
{
    struct t_hook *ptr_hook, *ptr_next_hook;

    ptr_hook = weechat_hooks[HOOK_TYPE_TIMER];
    while (ptr_hook)
    {
        ptr_next_hook = ptr_hook->next_hook;
        if (!ptr_hook->deleted
            && (HOOK_TIMER(ptr_hook, callback) == &script_action_installnext_timer_cb))
        {
            unhook (ptr_hook);
        }
        ptr_hook = ptr_next_hook;
    }
}

/*
 * Write a file with a content.
 */

void
test_script_action_write_file (const char *filename, const char *content)
{
    FILE *file;

    file = fopen (filename, "w");
    CHECK(file);
    fputs (content, file);
    fclose (file);
}

TEST_GROUP(ScriptAction)
{
    char *xml_filename;
    char *data_dir;
    char *script_filename;
    char *autoload_filename;
    struct t_hook *hook_signal_script;
    struct t_hook *hook_command_python;

    void write_repo_file ()
    {
        gzFile file;

        file = gzopen (xml_filename, "w");
        CHECK(file);
        CHECK(gzputs (file, test_script_action_repo_xml) > 0);
        gzclose (file);
    }

    void setup ()
    {
        char *path;

        xml_filename = script_config_get_xml_filename ();
        CHECK(xml_filename);
        dir_mkdir_parents (xml_filename, 0700);
        rmdir (xml_filename);
        write_repo_file ();

        data_dir = hook_info_get (NULL, "weechat_data_dir", NULL);
        CHECK(data_dir);
        CHECK(string_asprintf (&script_filename,
                               "%s/python/go.py", data_dir) >= 0);
        CHECK(string_asprintf (&autoload_filename,
                               "%s/python/autoload/go.py", data_dir) >= 0);
        CHECK(string_asprintf (&path, "%s/python/autoload", data_dir) >= 0);
        dir_mkdir_parents (path, 0700);
        free (path);

        test_script_action_signal[0] = '\0';
        test_script_action_command[0] = '\0';
        test_script_action_input[0] = '\0';

        hook_signal_script = hook_signal (
            NULL,
            "2000|*_script_install;*_script_remove;*_script_autoload",
            &test_script_action_signal_cb, NULL, NULL);
        hook_command_python = NULL;

        record_start ();
    }

    void teardown ()
    {
        record_stop ();

        unhook (hook_signal_script);
        if (hook_command_python)
            unhook (hook_command_python);

        test_script_action_unhook_installnext_timer ();

        if (script_buffer)
            gui_buffer_close (script_buffer);
        script_buffer_detail_script = NULL;
        script_buffer_selected_line = 0;

        script_action_clear ();
        script_repo_remove_all ();
        script_repo_set_filter (NULL);

        unlink (xml_filename);
        free (xml_filename);
        unlink (autoload_filename);
        free (autoload_filename);
        unlink (script_filename);
        free (script_filename);
        free (data_dir);

        /* Restore the real list of loaded plugins. */
        script_get_loaded_plugins ();

        config_file_option_reset (script_config_look_display_source, 1);
        config_file_option_reset (script_config_look_quiet_actions, 1);
        config_file_option_reset (script_config_scripts_autoload, 1);
        config_file_option_reset (script_config_scripts_cache_expire, 1);
        config_file_option_reset (script_config_scripts_download_enabled, 1);
        config_file_option_reset (script_config_scripts_hold, 1);
    }

    /*
     * Hook the commands "/python ...", to save them without executing them.
     */

    void hook_python_commands ()
    {
        hook_command_python = hook_command_run (
            NULL, "2000|/python *",
            &test_script_action_command_run_cb, NULL, NULL);
    }

    /*
     * Read the repository file.
     */

    void read_repo ()
    {
        CHECK(script_repo_file_read (1));
        CHECK(scripts_repo);
    }
};

/*
 * Test functions:
 *   script_action_run_list
 *   script_action_run_list_input
 */

TEST(ScriptAction, RunList)
{
    struct t_gui_buffer *buffer;

    /* No script loaded. */
    script_action_run_list ();
    RECORD_CHECK_MSG_REGEX("core.weechat", "^Scripts loaded:$");
    RECORD_CHECK_MSG_REGEX("core.weechat", "^  \\(none\\)$");

    buffer = gui_buffer_new (NULL, "test_script_action",
                             &test_script_action_input_cb, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    /* No buffer: nothing done. */
    script_action_run_list_input (NULL, 0, 0);

    /* List of scripts in input. */
    script_action_run_list_input (buffer, 0, 0);
    STRCMP_EQUAL("No scripts loaded", buffer->input_buffer);
    LONGS_EQUAL(17, buffer->input_buffer_pos);
    STRCMP_EQUAL("", test_script_action_input);

    gui_buffer_set (buffer, "input", "");
    script_action_run_list_input (buffer, 0, 1);
    STRCMP_EQUAL("No scripts loaded", buffer->input_buffer);

    /* List of scripts sent to the buffer. */
    gui_buffer_set (buffer, "input", "");
    script_action_run_list_input (buffer, 1, 0);
    STRCMP_EQUAL("No scripts loaded", test_script_action_input);
    STRCMP_EQUAL("", buffer->input_buffer);

    test_script_action_input[0] = '\0';
    script_action_run_list_input (buffer, 1, 1);
    STRCMP_EQUAL("No scripts loaded", test_script_action_input);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   script_action_run_load
 */

TEST(ScriptAction, RunLoad)
{
    hook_python_commands ();

    /* Unknown language. */
    script_action_run_load ("go", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "unknown language for script \"go\"");
    script_action_run_load ("go.xyz", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "unknown language for script \"go.xyz\"");
    record_start ();
    script_action_run_load ("go.xyz", 1);
    RECORD_CHECK_NO_MSG();

    /* Plugin not loaded. */
    script_plugin_loaded[TEST_SCRIPT_ACTION_LANG_PYTHON] = 0;
    script_action_run_load ("go.py", 1);
    RECORD_CHECK_MSG_REGEX("core.weechat", "plugin \"python\" is not loaded");
    STRCMP_EQUAL("", test_script_action_command);

    /* Script loaded with the python plugin. */
    script_plugin_loaded[TEST_SCRIPT_ACTION_LANG_PYTHON] = 1;
    script_action_run_load ("go.py", 0);
    STRCMP_EQUAL("/python load go.py", test_script_action_command);
    script_action_run_load ("go.py", 1);
    STRCMP_EQUAL("/python load -q go.py", test_script_action_command);
    config_file_option_set (script_config_look_quiet_actions, "off", 1);
    script_action_run_load ("go.py", 1);
    STRCMP_EQUAL("/python load go.py", test_script_action_command);
}

/*
 * Test functions:
 *   script_action_run_unload
 *   script_action_run_reload
 */

TEST(ScriptAction, RunUnloadReload)
{
    hook_python_commands ();

    /* Unknown language. */
    script_action_run_unload ("go.xyz", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "unknown language for script \"go.xyz\"");
    script_action_run_reload ("go.xyz", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "unknown language for script \"go.xyz\"");

    /* Script not loaded (with or without extension). */
    record_start ();
    script_action_run_unload ("go.py", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is not loaded");
    script_action_run_unload ("go", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go\" is not loaded");
    script_action_run_reload ("go.py", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is not loaded");
    script_action_run_reload ("go", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go\" is not loaded");

    /* Quiet: no message. */
    record_start ();
    script_action_run_unload ("go.xyz", 1);
    script_action_run_unload ("go.py", 1);
    script_action_run_unload ("go", 1);
    script_action_run_reload ("go.xyz", 1);
    script_action_run_reload ("go.py", 1);
    script_action_run_reload ("go", 1);
    RECORD_CHECK_NO_MSG();

    STRCMP_EQUAL("", test_script_action_command);
}

/*
 * Test functions:
 *   script_action_run_autoload
 */

TEST(ScriptAction, RunAutoload)
{
    /* Unknown language. */
    script_action_run_autoload ("go", 0, 1);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "unknown language for script \"go\"");

    /* Script not found. */
    script_action_run_autoload ("go.py", 0, 1);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" not found");

    /* Quiet: no message. */
    record_start ();
    script_action_run_autoload ("go", 1, 1);
    script_action_run_autoload ("go.py", 1, 1);
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("", test_script_action_signal);

    test_script_action_write_file (script_filename, "print('go')\n");
    read_repo ();

    /* Enable autoload. */
    script_action_run_autoload ("go.py", 0, 1);
    STRCMP_EQUAL("python_script_autoload|-a go.py", test_script_action_signal);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "autoload enabled for script \"go.py\"");

    /* Disable autoload. */
    script_action_run_autoload ("go.py", 0, 0);
    STRCMP_EQUAL("python_script_autoload|go.py", test_script_action_signal);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "autoload disabled for script \"go.py\"");

    /* Toggle autoload (not autoloaded => enable). */
    script_action_run_autoload ("go.py", 0, -1);
    STRCMP_EQUAL("python_script_autoload|-a go.py", test_script_action_signal);

    /* Toggle autoload (autoloaded => disable). */
    test_script_action_write_file (autoload_filename, "print('go')\n");
    script_action_run_autoload ("go.py", 0, -1);
    STRCMP_EQUAL("python_script_autoload|go.py", test_script_action_signal);

    /* Quiet. */
    record_start ();
    script_action_run_autoload ("go.py", 1, 1);
    STRCMP_EQUAL("python_script_autoload|-q -a go.py",
                 test_script_action_signal);
    RECORD_CHECK_NO_MSG();
    config_file_option_set (script_config_look_quiet_actions, "off", 1);
    script_action_run_autoload ("go.py", 1, 0);
    STRCMP_EQUAL("python_script_autoload|go.py", test_script_action_signal);
}

/*
 * Test functions:
 *   script_action_get_next_script_to_install
 */

TEST(ScriptAction, GetNextScriptToInstall)
{
    struct t_script_repo *ptr_go, *ptr_buffers, *ptr_autosort;

    POINTERS_EQUAL(NULL, script_action_get_next_script_to_install ());

    read_repo ();
    ptr_go = script_repo_search_by_name_ext ("go.py");
    ptr_buffers = script_repo_search_by_name_ext ("buffers.pl");
    ptr_autosort = script_repo_search_by_name_ext ("autosort.py");
    CHECK(ptr_go);
    CHECK(ptr_buffers);
    CHECK(ptr_autosort);

    POINTERS_EQUAL(NULL, script_action_get_next_script_to_install ());

    ptr_go->install_order = 2;
    ptr_autosort->install_order = 1;
    ptr_buffers->install_order = 3;

    POINTERS_EQUAL(ptr_autosort, script_action_get_next_script_to_install ());
    POINTERS_EQUAL(ptr_go, script_action_get_next_script_to_install ());
    POINTERS_EQUAL(ptr_buffers, script_action_get_next_script_to_install ());
    POINTERS_EQUAL(NULL, script_action_get_next_script_to_install ());

    LONGS_EQUAL(0, ptr_go->install_order);
    LONGS_EQUAL(0, ptr_buffers->install_order);
    LONGS_EQUAL(0, ptr_autosort->install_order);
}

/*
 * Test functions:
 *   script_action_reset_install_order
 */

TEST(ScriptAction, ResetInstallOrder)
{
    struct t_script_repo *ptr_script;

    /* No scripts: nothing done. */
    script_action_reset_install_order ();

    read_repo ();
    for (ptr_script = scripts_repo; ptr_script;
         ptr_script = ptr_script->next_script)
    {
        ptr_script->install_order = 2;
    }
    script_action_reset_install_order ();
    for (ptr_script = scripts_repo; ptr_script;
         ptr_script = ptr_script->next_script)
    {
        LONGS_EQUAL(0, ptr_script->install_order);
    }
}

/*
 * Test functions:
 *   script_action_run_install
 *   script_action_installnext_timer_cb
 */

TEST(ScriptAction, RunInstall)
{
    struct t_script_repo *ptr_go, *ptr_autosort;

    /* Download disabled. */
    script_action_run_install (0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_installnext_timer_cb ((void *)1, NULL, 0));
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");

    config_file_option_set (script_config_scripts_download_enabled, "on", 1);

    /* No script to install. */
    record_start ();
    script_action_run_install (0);
    RECORD_CHECK_NO_MSG();

    read_repo ();
    ptr_go = script_repo_search_by_name_ext ("go.py");
    ptr_autosort = script_repo_search_by_name_ext ("autosort.py");

    /* Plugin not loaded: script skipped, next script without URL. */
    script_plugin_loaded[TEST_SCRIPT_ACTION_LANG_PYTHON] = 0;
    ptr_go->install_order = 1;
    script_action_run_install (0);
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "script \"go.py\" cannot be installed because plugin \"python\" "
        "is not loaded");
    LONGS_EQUAL(0, ptr_go->install_order);

    /* Script without URL: nothing downloaded. */
    script_plugin_loaded[TEST_SCRIPT_ACTION_LANG_PYTHON] = 1;
    record_start ();
    ptr_autosort->install_order = 1;
    script_action_run_install (0);
    RECORD_CHECK_NO_MSG();
    LONGS_EQUAL(0, ptr_autosort->install_order);
}

/*
 * Test functions:
 *   script_action_install_url_cb
 */

TEST(ScriptAction, InstallUrlCb)
{
    struct t_hashtable *output;
    struct t_script_repo *ptr_go;
    char *filename, expected[4096];

    output = hashtable_new (32,
                            WEECHAT_HASHTABLE_STRING,
                            WEECHAT_HASHTABLE_STRING,
                            NULL, NULL);
    CHECK(output);

    /* Error. */
    hashtable_set (output, "error", "test error");
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "error downloading script \"go.py\": test error");
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    NULL, NULL, "go.py", NULL, output));
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "error downloading script \"\\?\": test error");
    hashtable_remove_all (output);

    /* Malformed URL / script not found: ignored. */
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    NULL, NULL, "go.py", NULL, output));
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("", test_script_action_signal);

    read_repo ();
    ptr_go = script_repo_search_by_name_ext ("go.py");
    filename = script_config_get_script_download_filename (ptr_go, NULL);
    CHECK(filename);

    /* Script not installed: autoload according to option. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    snprintf (expected, sizeof (expected),
              "python_script_install|-a %s", filename);
    STRCMP_EQUAL(expected, test_script_action_signal);

    config_file_option_set (script_config_scripts_autoload, "off", 1);
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    (void *)1, NULL, "https://example.com/go.py", NULL,
                    output));
    snprintf (expected, sizeof (expected),
              "python_script_install|-q %s", filename);
    STRCMP_EQUAL(expected, test_script_action_signal);

    /* Script installed: keep the autoload status. */
    test_script_action_write_file (script_filename, "print('go')\n");
    test_script_action_write_file (autoload_filename, "print('go')\n");
    script_repo_update_status (ptr_go);
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    snprintf (expected, sizeof (expected),
              "python_script_install|-a %s", filename);
    STRCMP_EQUAL(expected, test_script_action_signal);

    unlink (autoload_filename);
    script_repo_update_status (ptr_go);
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_install_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    snprintf (expected, sizeof (expected),
              "python_script_install|%s", filename);
    STRCMP_EQUAL(expected, test_script_action_signal);

    free (filename);
    hashtable_free (output);
}

/*
 * Test functions:
 *   script_action_run_remove
 */

TEST(ScriptAction, RunRemove)
{
    /* Script not found. */
    script_action_run_remove ("go.py", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" not found");

    read_repo ();

    /* Script not installed. */
    script_action_run_remove ("go.py", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"go.py\" is not installed");

    /* Script held. */
    test_script_action_write_file (script_filename, "print('go')\n");
    config_file_option_set (script_config_scripts_hold, "go.py", 1);
    script_repo_update_status (script_repo_search_by_name_ext ("go.py"));
    script_action_run_remove ("go.py", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is held");

    /* Quiet: no message. */
    record_start ();
    script_action_run_remove ("unknown.py", 1);
    script_action_run_remove ("autosort.py", 1);
    script_action_run_remove ("go.py", 1);
    RECORD_CHECK_NO_MSG();

    config_file_option_reset (script_config_scripts_hold, 1);
    script_repo_update_status (script_repo_search_by_name_ext ("go.py"));

    /* Plugin not loaded. */
    script_plugin_loaded[TEST_SCRIPT_ACTION_LANG_PYTHON] = 0;
    script_action_run_remove ("go.py", 1);
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "script \"go.py\" cannot be removed because plugin \"python\" "
        "is not loaded");
    STRCMP_EQUAL("", test_script_action_signal);

    /* Remove script. */
    script_plugin_loaded[TEST_SCRIPT_ACTION_LANG_PYTHON] = 1;
    script_action_run_remove ("go.py", 0);
    STRCMP_EQUAL("python_script_remove|go.py", test_script_action_signal);
    script_action_run_remove ("go.py", 1);
    STRCMP_EQUAL("python_script_remove|-q go.py", test_script_action_signal);
}

/*
 * Test functions:
 *   script_action_run_hold
 */

TEST(ScriptAction, RunHold)
{
    struct t_script_repo *ptr_go;

    /* Script not found. */
    LONGS_EQUAL(0, script_action_run_hold ("go.py", 0));
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" not found");
    record_start ();
    LONGS_EQUAL(0, script_action_run_hold ("go.py", 1));
    RECORD_CHECK_NO_MSG();

    read_repo ();
    ptr_go = script_repo_search_by_name_ext ("go.py");

    /* Hold script. */
    LONGS_EQUAL(1, script_action_run_hold ("go.py", 0));
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is held");
    STRCMP_EQUAL("go.py", CONFIG_STRING(script_config_scripts_hold));
    CHECK(ptr_go->status & SCRIPT_STATUS_HELD);

    /* Unhold script. */
    LONGS_EQUAL(1, script_action_run_hold ("go.py", 0));
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"go.py\" is not held anymore");
    STRCMP_EQUAL("", CONFIG_STRING(script_config_scripts_hold));
    CHECK(!(ptr_go->status & SCRIPT_STATUS_HELD));

    /* Quiet. */
    record_start ();
    LONGS_EQUAL(1, script_action_run_hold ("go.py", 1));
    LONGS_EQUAL(1, script_action_run_hold ("go.py", 1));
    RECORD_CHECK_NO_MSG();
}

/*
 * Test functions:
 *   script_action_show_diff_process_cb
 */

TEST(ScriptAction, ShowDiffProcessCb)
{
    char *filename, *line;
    struct stat st;

    read_repo ();
    script_buffer_open ();
    script_buffer_detail_script = script_repo_search_by_name_ext ("go.py");
    script_buffer_detail_script_last_line = 10;

    CHECK(string_asprintf (&filename, "%s/test_diff.tmp", data_dir) >= 0);
    test_script_action_write_file (filename, "diff\n");

    /* Output of diff (process still running). */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_diff_process_cb (
                    filename, NULL, "diff",
                    WEECHAT_HOOK_PROCESS_RUNNING,
                    "--- old\n+++ new\n@@ -1 +1 @@\n-old\n+new\n< a\n> b\n x",
                    NULL));
    LONGS_EQUAL(18, script_buffer_detail_script_last_line);
    line = test_script_action_line (10);
    STRCMP_EQUAL("--- old", line);
    free (line);
    line = test_script_action_line (17);
    STRCMP_EQUAL(" x", line);
    free (line);
    LONGS_EQUAL(GUI_COLOR_COLOR_CHAR,
                script_buffer->own_lines->last_line->prev_line->data->message[0]);
    LONGS_EQUAL(0, stat (filename, &st));

    /* Diff without colors. */
    config_file_option_set (script_config_look_diff_color, "off", 1);
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_diff_process_cb (
                    filename, NULL, "diff",
                    WEECHAT_HOOK_PROCESS_RUNNING, "-old", NULL));
    LONGS_EQUAL(19, script_buffer_detail_script_last_line);
    STRCMP_EQUAL("-old", script_buffer->own_lines->last_line->data->message);
    config_file_option_reset (script_config_look_diff_color, 1);

    /* Error and end of process: file is deleted. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_diff_process_cb (
                    strdup (filename), NULL, "diff", 2, NULL,
                    "diff: error\n"));
    LONGS_EQUAL(21, script_buffer_detail_script_last_line);
    line = test_script_action_line (19);
    STRCMP_EQUAL("diff: error", line);
    free (line);
    line = test_script_action_line (20);
    STRNCMP_EQUAL("------", line, 6);
    free (line);
    LONGS_EQUAL(-1, stat (filename, &st));

    /* Error running the process: file is deleted. */
    test_script_action_write_file (filename, "diff\n");
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_diff_process_cb (
                    strdup (filename), NULL, "diff",
                    WEECHAT_HOOK_PROCESS_ERROR, NULL, NULL));
    LONGS_EQUAL(21, script_buffer_detail_script_last_line);
    LONGS_EQUAL(-1, stat (filename, &st));

    /* No detail of script displayed: nothing displayed. */
    script_buffer_detail_script = NULL;
    test_script_action_write_file (filename, "diff\n");
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_diff_process_cb (
                    strdup (filename), NULL, "diff", 0, "-old", NULL));
    LONGS_EQUAL(21, script_buffer_detail_script_last_line);
    LONGS_EQUAL(-1, stat (filename, &st));

    free (filename);
}

/*
 * Test functions:
 *   script_action_show_source_url_cb
 */

TEST(ScriptAction, ShowSourceUrlCb)
{
    struct t_hashtable *output;
    struct t_script_repo *ptr_go;
    char *filename, *line;
    struct stat st;

    output = hashtable_new (32,
                            WEECHAT_HASHTABLE_STRING,
                            WEECHAT_HASHTABLE_STRING,
                            NULL, NULL);
    CHECK(output);

    /* Error. */
    hashtable_set (output, "error", "test error");
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_source_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "error downloading script \"go.py\": test error");
    hashtable_remove_all (output);

    /* Malformed URL / script not found: ignored. */
    record_start ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_source_url_cb (
                    NULL, NULL, "go.py", NULL, output));
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_source_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    RECORD_CHECK_NO_MSG();

    read_repo ();
    ptr_go = script_repo_search_by_name_ext ("go.py");
    filename = script_config_get_script_download_filename (ptr_go,
                                                           ".repository");
    CHECK(filename);

    script_buffer_open ();
    script_buffer_detail_script = ptr_go;
    script_buffer_detail_script_last_line = 10;

    /* Source code displayed, file deleted. */
    test_script_action_write_file (filename, "line 1\r\nline 2\n\nline 4");
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_source_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    LONGS_EQUAL(15, script_buffer_detail_script_last_line);
    line = test_script_action_line (10);
    STRCMP_EQUAL("line 1", line);
    free (line);
    line = test_script_action_line (11);
    STRCMP_EQUAL("line 2", line);
    free (line);
    line = test_script_action_line (12);
    STRCMP_EQUAL("", line);
    free (line);
    line = test_script_action_line (13);
    STRCMP_EQUAL("line 4", line);
    free (line);
    line = test_script_action_line (14);
    STRNCMP_EQUAL("------", line, 6);
    free (line);
    LONGS_EQUAL(-1, stat (filename, &st));

    /* File not found. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_source_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    LONGS_EQUAL(17, script_buffer_detail_script_last_line);
    line = test_script_action_line (15);
    STRCMP_EQUAL("Error: file not found", line);
    free (line);

    /* Detail of another script displayed: nothing displayed. */
    script_buffer_detail_script = script_repo_search_by_name_ext ("buffers.pl");
    test_script_action_write_file (filename, "line 1\n");
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_action_show_source_url_cb (
                    NULL, NULL, "https://example.com/go.py", NULL, output));
    LONGS_EQUAL(17, script_buffer_detail_script_last_line);
    LONGS_EQUAL(-1, stat (filename, &st));

    free (filename);
    hashtable_free (output);
}

/*
 * Test functions:
 *   script_action_run_show
 *   script_action_run_showdiff
 */

TEST(ScriptAction, RunShow)
{
    struct t_script_repo *ptr_go;

    /* Download disabled. */
    script_action_run_show ("go.py", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");

    config_file_option_set (script_config_scripts_download_enabled, "on", 1);

    read_repo ();
    ptr_go = script_repo_search_by_name_ext ("go.py");
    script_buffer_open ();

    /* Script not found. */
    record_start ();
    script_action_run_show ("unknown.py", 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"unknown.py\" not found");
    record_start ();
    script_action_run_show ("unknown.py", 1);
    RECORD_CHECK_NO_MSG();
    POINTERS_EQUAL(NULL, script_buffer_detail_script);

    /* Show detail of script (no URL: no source code). */
    script_action_run_show ("go.py", 0);
    POINTERS_EQUAL(ptr_go, script_buffer_detail_script);

    /* Show same script again: back to the list of scripts. */
    script_action_run_show ("go.py", 0);
    POINTERS_EQUAL(NULL, script_buffer_detail_script);

    /* Show detail of script without source code. */
    config_file_option_set (script_config_look_display_source, "off", 1);
    script_action_run_show ("go.py", 0);
    POINTERS_EQUAL(ptr_go, script_buffer_detail_script);

    /* No diff: nothing done. */
    script_buffer_detail_script_line_diff = -1;
    script_action_run_showdiff ();

    /* Back to the list of scripts. */
    script_action_run_show (NULL, 0);
    POINTERS_EQUAL(NULL, script_buffer_detail_script);
    script_action_run_showdiff ();
}

/*
 * Test functions:
 *   script_action_add
 *   script_action_clear
 *   script_action_end
 */

TEST(ScriptAction, AddClearEnd)
{
    script_action_end ();
    POINTERS_EQUAL(NULL, script_actions);
    LONGS_EQUAL(0, script_action_run_all ());

    script_action_add (gui_buffers, NULL);
    POINTERS_EQUAL(NULL, script_actions);

    script_action_add (gui_buffers, "list");
    CHECK(script_actions);
    STRCMP_EQUAL("core.weechat\rlist", *script_actions);

    script_action_add (gui_buffers, "-q load go.py");
    STRCMP_EQUAL("core.weechat\rlist\ncore.weechat\r-q load go.py",
                 *script_actions);

    script_action_clear ();
    STRCMP_EQUAL("", *script_actions);

    script_action_end ();
    POINTERS_EQUAL(NULL, script_actions);
    script_action_clear ();
    POINTERS_EQUAL(NULL, script_actions);
}

/*
 * Test functions:
 *   script_action_run_all
 */

TEST(ScriptAction, RunAll)
{
    struct t_gui_buffer *buffer;
    struct t_script_repo *ptr_go, *ptr_buffers, *ptr_autosort;

    hook_python_commands ();

    /* No action. */
    script_action_clear ();
    LONGS_EQUAL(0, script_action_run_all ());

    /* Invalid action (no buffer name): ignored. */
    script_action_add (gui_buffers, "list");
    string_dyn_copy (script_actions, "list");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("", *script_actions);

    /* Unknown action and unknown buffer: ignored. */
    string_dyn_copy (script_actions, "unknown.buffer\rxxx");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_NO_MSG();

    /* List of scripts. */
    script_action_add (gui_buffers, "list");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "^Scripts loaded:$");
    record_start ();
    script_action_add (gui_buffers, "list -x");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "^Scripts loaded:$");

    /* List of scripts in input or sent to buffer. */
    buffer = gui_buffer_new (NULL, "test_script_action",
                             &test_script_action_input_cb, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);
    script_action_add (buffer, "list -i");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("No scripts loaded", buffer->input_buffer);
    gui_buffer_set (buffer, "input", "");
    script_action_add (buffer, "list -il");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("No scripts loaded", buffer->input_buffer);
    gui_buffer_set (buffer, "input", "");
    script_action_add (buffer, "list -o");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("No scripts loaded", test_script_action_input);
    test_script_action_input[0] = '\0';
    script_action_add (buffer, "list -ol");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("No scripts loaded", test_script_action_input);
    gui_buffer_close (buffer);

    /* Load/unload/reload. */
    record_start ();
    script_action_add (gui_buffers, "-q unload go.py");
    script_action_add (gui_buffers, "-q reload go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_NO_MSG();
    script_action_add (gui_buffers, "unload go.py autosort.py");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is not loaded");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"autosort.py\" is not loaded");
    record_start ();
    script_action_add (gui_buffers, "reload go");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go\" is not loaded");
#if defined(HAVE_PYTHON)
    script_action_add (gui_buffers, "-q load go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("/python load -q go.py", test_script_action_command);
#endif /* defined(HAVE_PYTHON) */

    /* Autoload. */
    test_script_action_write_file (script_filename, "print('go')\n");
    script_action_add (gui_buffers, "-q autoload go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("python_script_autoload|-q -a go.py",
                 test_script_action_signal);
    script_action_add (gui_buffers, "-q noautoload go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("python_script_autoload|-q go.py",
                 test_script_action_signal);
    script_action_add (gui_buffers, "-q toggleautoload go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("python_script_autoload|-q -a go.py",
                 test_script_action_signal);
    unlink (script_filename);

    /* Hold. */
    read_repo ();
    ptr_go = script_repo_search_by_name_ext ("go.py");
    ptr_buffers = script_repo_search_by_name_ext ("buffers.pl");
    ptr_autosort = script_repo_search_by_name_ext ("autosort.py");
    script_buffer_open ();
    script_action_add (gui_buffers, "-q hold unknown.py");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("", CONFIG_STRING(script_config_scripts_hold));
    script_action_add (gui_buffers, "-q hold go.py unknown.py");
    LONGS_EQUAL(1, script_action_run_all ());
    STRCMP_EQUAL("go.py", CONFIG_STRING(script_config_scripts_hold));

    /* Install. */
    test_script_action_write_file (script_filename, "print('go')\n");
    script_repo_update_status (ptr_go);
    script_repo_update_status (ptr_autosort);
    ptr_autosort->status |= SCRIPT_STATUS_INSTALLED;
    record_start ();
    script_action_add (gui_buffers,
                       "install go.py autosort.py unknown.py buffers.pl");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is held");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "script \"autosort.py\" is already installed and up-to-date");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"unknown.py\" not found");
    /* Download disabled. */
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");
    LONGS_EQUAL(1, ptr_buffers->install_order);

    /* Install order of previous install is reset. */
    script_action_add (gui_buffers, "-q install go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    LONGS_EQUAL(0, ptr_buffers->install_order);

    /* Install/remove. */
    record_start ();
    script_action_add (gui_buffers,
                       "installremove go.py autosort.py unknown.py "
                       "buffers.pl");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is held");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"unknown.py\" not found");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");
#if defined(HAVE_PYTHON)
    STRCMP_EQUAL("python_script_remove|autosort.py",
                 test_script_action_signal);
#endif /* defined(HAVE_PYTHON) */

    /* Remove. */
    record_start ();
    script_action_add (gui_buffers, "remove go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is held");

    /* Upgrade. */
    record_start ();
    ptr_buffers->install_order = 1;
    script_action_add (gui_buffers, "upgrade");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat", "all scripts are up-to-date");
    LONGS_EQUAL(0, ptr_buffers->install_order);
    record_start ();
    ptr_autosort->status |= SCRIPT_STATUS_NEW_VERSION;
    script_action_add (gui_buffers, "upgrade");
    LONGS_EQUAL(1, script_action_run_all ());
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");

    /* Show detail of script, show diff, back to the list. */
    config_file_option_set (script_config_scripts_download_enabled, "on", 1);
    gui_buffer_close (script_buffer);
    script_action_add (gui_buffers, "show go.py");
    LONGS_EQUAL(1, script_action_run_all ());
    CHECK(script_buffer);
    POINTERS_EQUAL(ptr_go, script_buffer_detail_script);
    script_action_add (gui_buffers, "showdiff");
    LONGS_EQUAL(1, script_action_run_all ());
    script_action_add (gui_buffers, "show");
    LONGS_EQUAL(1, script_action_run_all ());
    POINTERS_EQUAL(NULL, script_buffer_detail_script);

    /* Open buffer (with detail of script: back to the list). */
    gui_buffer_close (script_buffer);
    script_action_add (gui_buffers, "buffer");
    LONGS_EQUAL(1, script_action_run_all ());
    CHECK(script_buffer);
    script_buffer_show_detail_script (ptr_go);
    script_action_add (gui_buffers, "buffer");
    LONGS_EQUAL(1, script_action_run_all ());
    POINTERS_EQUAL(NULL, script_buffer_detail_script);
}

/*
 * Test functions:
 *   script_action_schedule
 */

TEST(ScriptAction, Schedule)
{
    hook_python_commands ();

    /* No repository needed. */
    script_action_schedule (gui_buffers, "list", 0, 0, 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "^Scripts loaded:$");
    STRCMP_EQUAL("", *script_actions);

    /* Repository needed and up-to-date: read and action executed. */
    record_start ();
    POINTERS_EQUAL(NULL, scripts_repo);
    script_action_schedule (gui_buffers, "hold go.py", 1, 1, 0);
    CHECK(scripts_repo);
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is held");
    STRCMP_EQUAL("", *script_actions);

    /* Repository not up-to-date, error ignored, download disabled. */
    script_repo_remove_all ();
    config_file_option_set (script_config_scripts_cache_expire, "0", 1);
    record_start ();
    script_action_schedule (gui_buffers, "list", 1, 0, 0);
    RECORD_CHECK_MSG_REGEX("core.weechat", "^Scripts loaded:$");
    STRCMP_EQUAL("", *script_actions);

    /* Repository not up-to-date, error: download disabled. */
    record_start ();
    script_action_schedule (gui_buffers, "hold go.py", 1, 1, 0);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");
    STRCMP_EQUAL("", *script_actions);
    POINTERS_EQUAL(NULL, scripts_repo);
}

#if defined(HAVE_PYTHON)
/*
 * Test functions:
 *   script_action_run_list
 *   script_action_run_list_input
 *   script_action_run_unload
 *   script_action_run_reload
 *
 * (with a python script loaded)
 */

TEST(ScriptAction, ScriptLoaded)
{
    struct t_gui_buffer *buffer;
    char *filename, str_command[4096];

    CHECK(string_asprintf (&filename, "%s/testaction.py", data_dir) >= 0);
    test_script_action_write_file (
        filename,
        "import weechat\n"
        "weechat.register('testaction', 'alice', '1.2', 'GPL3', "
        "'Test action', '', '')\n");
    snprintf (str_command, sizeof (str_command),
              "/script load -q %s", filename);
    run_cmd (str_command);

    /* List of scripts. */
    record_start ();
    script_action_run_list ();
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^ .* testaction\\.py 1\\.2 \\(Test action\\)$");

    buffer = gui_buffer_new (NULL, "test_script_action", NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);
    script_action_run_list_input (buffer, 0, 0);
    STRCMP_EQUAL("Scripts loaded: testaction.py 1.2", buffer->input_buffer);
    gui_buffer_close (buffer);

    /* Reload script (by name with extension, then by name). */
    hook_python_commands ();
    script_action_run_reload ("testaction.py", 0);
    STRCMP_EQUAL("/python reload testaction", test_script_action_command);
    script_action_run_reload ("testaction", 1);
    STRCMP_EQUAL("/python reload -q testaction", test_script_action_command);

    /* Unload script (by name with extension, then by name). */
    script_action_run_unload ("testaction.py", 1);
    STRCMP_EQUAL("/python unload -q testaction", test_script_action_command);
    script_action_run_unload ("testaction", 0);
    STRCMP_EQUAL("/python unload testaction", test_script_action_command);
    unhook (hook_command_python);
    hook_command_python = NULL;

    /* Really unload the script. */
    script_action_run_unload ("testaction", 1);
    record_start ();
    script_action_run_list ();
    RECORD_CHECK_MSG_REGEX("core.weechat", "^  \\(none\\)$");

    unlink (filename);
    free (filename);
}
#endif /* defined(HAVE_PYTHON) */
