/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test script command functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>
#include "src/core/core-config-file.h"
#include "src/core/core-dir.h"
#include "src/core/core-hook.h"
#include "src/core/core-input.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/script/script.h"
#include "src/plugins/script/script-action.h"
#include "src/plugins/script/script-buffer.h"
#include "src/plugins/script/script-config.h"
#include "src/plugins/script/script-repo.h"
#include "src/plugins/weechat-plugin.h"

extern void script_action_clear (void);

extern struct t_gui_buffer *ptr_core_buffer;
}

/*
 * Repository file: 3 scripts, without URL (so that nothing is downloaded).
 */
const char *test_script_command_repo_xml =
    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
    "<plugins>\n"
    "  <plugin id=\"1\">\n"
    "    <name>go</name>\n"
    "    <version>3.0</version>\n"
    "    <language>python</language>\n"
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

TEST_GROUP(ScriptCommand)
{
    char *xml_filename;

    void setup ()
    {
        gzFile file;

        xml_filename = script_config_get_xml_filename ();
        CHECK(xml_filename);
        dir_mkdir_parents (xml_filename, 0700);
        rmdir (xml_filename);
        file = gzopen (xml_filename, "w");
        CHECK(file);
        CHECK(gzputs (file, test_script_command_repo_xml) > 0);
        gzclose (file);

        record_start ();
    }

    void teardown ()
    {
        record_stop ();

        if (script_buffer)
            gui_buffer_close (script_buffer);
        script_buffer_detail_script = NULL;
        script_buffer_selected_line = 0;

        script_action_clear ();
        script_repo_remove_all ();
        script_repo_set_filter (NULL);

        unlink (xml_filename);
        free (xml_filename);

        config_file_option_reset (script_config_scripts_download_enabled, 1);
        config_file_option_reset (script_config_scripts_hold, 1);

        gui_buffer_set (ptr_core_buffer, "input", "");
    }

    /*
     * Run a command on script buffer.
     */

    void run_cmd_script_buffer (const char *command)
    {
        input_data (script_buffer, command, NULL, 0, 0);
    }
};

/*
 * Test functions:
 *   script_command_script (no argument, unknown argument)
 */

TEST(ScriptCommand, ScriptBuffer)
{
    /* Open script buffer (repository is up-to-date). */
    POINTERS_EQUAL(NULL, script_buffer);
    run_cmd ("/script");
    CHECK(script_buffer);
    CHECK(scripts_repo);
    LONGS_EQUAL(3, script_repo_count_displayed);

    /* Unknown argument. */
    run_cmd ("/script xxx");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "Error with command \"/script xxx\"");
}

/*
 * Test functions:
 *   script_command_script (search)
 */

TEST(ScriptCommand, Search)
{
    /* Search without repository: filter saved for later. */
    POINTERS_EQUAL(NULL, scripts_repo);
    run_cmd ("/script search sidebar");
    STRCMP_EQUAL("sidebar", script_repo_filter);
    CHECK(script_buffer);
    LONGS_EQUAL(1, script_repo_count_displayed);
    STRCMP_EQUAL(
        "buffers.pl",
        script_repo_search_displayed_by_number (0)->name_with_extension);

    /* Search with repository. */
    run_cmd ("/script search buffers");
    STRCMP_EQUAL("buffers", script_repo_filter);
    LONGS_EQUAL(3, script_repo_count_displayed);
    run_cmd ("/script search python");
    LONGS_EQUAL(2, script_repo_count_displayed);

    /* Reset filter. */
    run_cmd ("/script search");
    POINTERS_EQUAL(NULL, script_repo_filter);
    LONGS_EQUAL(3, script_repo_count_displayed);
}

/*
 * Test functions:
 *   script_command_script (enable)
 */

TEST(ScriptCommand, Enable)
{
    LONGS_EQUAL(0, CONFIG_BOOLEAN(script_config_scripts_download_enabled));

    run_cmd ("/script enable");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(script_config_scripts_download_enabled));
    RECORD_CHECK_MSG_REGEX("core.weechat", "download of scripts enabled");

    /* Already enabled: no message. */
    record_start ();
    run_cmd ("/script enable");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(script_config_scripts_download_enabled));
    RECORD_CHECK_NO_MSG();
}

/*
 * Test functions:
 *   script_command_script (list)
 */

TEST(ScriptCommand, List)
{
    run_cmd ("/script list");
    RECORD_CHECK_MSG_REGEX("core.weechat", "^Scripts loaded:$");

    run_cmd ("/script list -i");
    STRCMP_EQUAL("No scripts loaded", ptr_core_buffer->input_buffer);
}

/*
 * Test functions:
 *   script_command_action
 *   script_command_script (load, unload, reload, autoload, noautoload,
 *                          toggleautoload)
 */

TEST(ScriptCommand, LoadUnload)
{
    run_cmd ("/script load go.xyz");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "unknown language for script \"go.xyz\"");

    record_start ();
    run_cmd ("/script unload go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is not loaded");

    record_start ();
    run_cmd ("/script reload go");
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go\" is not loaded");

    record_start ();
    run_cmd ("/script autoload go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" not found");

    record_start ();
    run_cmd ("/script noautoload go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" not found");

    record_start ();
    run_cmd ("/script toggleautoload go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" not found");

    /* Quiet. */
    record_start ();
    run_cmd ("/script unload -q   go.py");
    run_cmd ("/script reload -q go.py");
    run_cmd ("/script autoload -q go.py");
    RECORD_CHECK_NO_MSG();

    /* No argument (not on script buffer): nothing done. */
    run_cmd ("/script unload");
    RECORD_CHECK_NO_MSG();
}

/*
 * Test functions:
 *   script_command_action
 *   script_command_script (hold)
 */

TEST(ScriptCommand, Hold)
{
    struct t_script_repo *ptr_script;

    /* Hold by name. */
    run_cmd ("/script hold go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat", "script \"go.py\" is held");
    STRCMP_EQUAL("go.py", CONFIG_STRING(script_config_scripts_hold));

    /* Unhold by name (quiet). */
    record_start ();
    run_cmd ("/script hold -q go.py");
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("", CONFIG_STRING(script_config_scripts_hold));

    /* Hold by number. */
    ptr_script = script_repo_search_displayed_by_number (1);
    CHECK(ptr_script);
    run_cmd ("/script hold -q 1");
    STRCMP_EQUAL(ptr_script->name_with_extension,
                 CONFIG_STRING(script_config_scripts_hold));
    run_cmd ("/script hold -q 1");
    STRCMP_EQUAL("", CONFIG_STRING(script_config_scripts_hold));

    /* Invalid number: nothing done. */
    run_cmd ("/script hold 99");
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("", CONFIG_STRING(script_config_scripts_hold));

    /* Hold script on current line of script buffer. */
    run_cmd ("/script");
    CHECK(script_buffer);
    script_buffer_set_current_line (2);
    ptr_script = script_repo_search_displayed_by_number (2);
    record_start ();
    run_cmd_script_buffer ("/script hold");
    STRCMP_EQUAL(ptr_script->name_with_extension,
                 CONFIG_STRING(script_config_scripts_hold));
    POINTERS_EQUAL(NULL, record_search_msg_regex ("core.weechat", "."));

    /* Detail of script displayed: nothing done. */
    script_buffer_show_detail_script (ptr_script);
    run_cmd_script_buffer ("/script hold");
    STRCMP_EQUAL(ptr_script->name_with_extension,
                 CONFIG_STRING(script_config_scripts_hold));
}

/*
 * Test functions:
 *   script_command_action
 *   script_command_script (install, remove, installremove, upgrade, update)
 */

TEST(ScriptCommand, InstallRemove)
{
    run_cmd ("/script install go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");
    script_repo_search_by_name_ext ("go.py")->install_order = 0;

    record_start ();
    run_cmd ("/script remove go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"go.py\" is not installed");

    record_start ();
    run_cmd ("/script installremove unknown.py");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "script \"unknown.py\" not found");

    record_start ();
    run_cmd ("/script upgrade");
    RECORD_CHECK_MSG_REGEX("core.weechat", "all scripts are up-to-date");

    record_start ();
    run_cmd ("/script update");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");
}

/*
 * Test functions:
 *   script_command_action
 *   script_command_script (show, showdiff)
 */

TEST(ScriptCommand, Show)
{
    struct t_script_repo *ptr_script;

    /* Download disabled. */
    run_cmd ("/script show go.py");
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "download of scripts is disabled");

    config_file_option_set (script_config_scripts_download_enabled, "on", 1);

    /* Show detail of script. */
    run_cmd ("/script show go.py");
    CHECK(script_buffer);
    POINTERS_EQUAL(script_repo_search_by_name_ext ("go.py"),
                   script_buffer_detail_script);

    /* Show diff (no diff: nothing done). */
    run_cmd_script_buffer ("/script showdiff");
    POINTERS_EQUAL(script_repo_search_by_name_ext ("go.py"),
                   script_buffer_detail_script);

    /* Back to the list of scripts. */
    run_cmd_script_buffer ("/script show");
    POINTERS_EQUAL(NULL, script_buffer_detail_script);

    /* Show detail of script on current line. */
    script_buffer_set_current_line (1);
    ptr_script = script_repo_search_displayed_by_number (1);
    run_cmd_script_buffer ("/script show");
    POINTERS_EQUAL(ptr_script, script_buffer_detail_script);
}

/*
 * Test functions:
 *   script_command_script (-go, -up, -down)
 */

TEST(ScriptCommand, Move)
{
    /* No script buffer: nothing done. */
    run_cmd ("/script -go 1");
    run_cmd ("/script -up");
    run_cmd ("/script -down");
    POINTERS_EQUAL(NULL, script_buffer);

    run_cmd ("/script");
    CHECK(script_buffer);
    LONGS_EQUAL(0, script_buffer_selected_line);

    /* Go to a line. */
    run_cmd ("/script -go");
    LONGS_EQUAL(0, script_buffer_selected_line);
    run_cmd ("/script -go 2");
    LONGS_EQUAL(2, script_buffer_selected_line);
    run_cmd ("/script -go abc");
    LONGS_EQUAL(2, script_buffer_selected_line);
    run_cmd ("/script -go 99");
    LONGS_EQUAL(2, script_buffer_selected_line);
    run_cmd ("/script -go 0");
    LONGS_EQUAL(0, script_buffer_selected_line);
    run_cmd ("/script -go end");
    LONGS_EQUAL(2, script_buffer_selected_line);

    /* Move up. */
    run_cmd ("/script -up");
    LONGS_EQUAL(1, script_buffer_selected_line);
    run_cmd ("/script -up abc");
    LONGS_EQUAL(0, script_buffer_selected_line);
    run_cmd ("/script -up 5");
    LONGS_EQUAL(0, script_buffer_selected_line);

    /* Move down. */
    run_cmd ("/script -down");
    LONGS_EQUAL(1, script_buffer_selected_line);
    run_cmd ("/script -down abc");
    LONGS_EQUAL(2, script_buffer_selected_line);
    run_cmd ("/script -down 5");
    LONGS_EQUAL(2, script_buffer_selected_line);
    run_cmd ("/script -up 5");
    LONGS_EQUAL(0, script_buffer_selected_line);
    run_cmd ("/script -down 5");
    LONGS_EQUAL(2, script_buffer_selected_line);

    /* Invalid or huge values. */
    run_cmd ("/script -up 0");
    LONGS_EQUAL(1, script_buffer_selected_line);
    run_cmd ("/script -up -1");
    LONGS_EQUAL(0, script_buffer_selected_line);
    run_cmd ("/script -down 0");
    LONGS_EQUAL(1, script_buffer_selected_line);
    run_cmd ("/script -down -1");
    LONGS_EQUAL(2, script_buffer_selected_line);
    run_cmd ("/script -up -2147483648");
    LONGS_EQUAL(1, script_buffer_selected_line);
    run_cmd ("/script -down 2147483647");
    LONGS_EQUAL(2, script_buffer_selected_line);
    run_cmd ("/script -up 2147483647");
    LONGS_EQUAL(0, script_buffer_selected_line);
    run_cmd ("/script -go end");
    LONGS_EQUAL(2, script_buffer_selected_line);

    /* Detail of script: scroll, current line unchanged. */
    script_buffer_show_detail_script (script_repo_search_displayed_by_number (2));
    run_cmd ("/script -go 0");
    run_cmd ("/script -up 2");
    run_cmd ("/script -down 3");
    LONGS_EQUAL(2, script_buffer_selected_line);
}
