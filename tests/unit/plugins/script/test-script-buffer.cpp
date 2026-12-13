/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test script buffer functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-list.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/plugins/script/script.h"
#include "src/plugins/script/script-buffer.h"
#include "src/plugins/script/script-config.h"
#include "src/plugins/script/script-repo.h"
#include "src/plugins/weechat-plugin.h"

extern struct t_script_repo *script_repo_alloc (void);
extern void script_repo_free (struct t_script_repo *script);
extern void script_repo_add (struct t_script_repo *script);
extern void script_repo_set_max_length_field (const char *field, int length);
extern void script_buffer_display_line_script (int line,
                                               struct t_script_repo *script);
extern const char *script_buffer_detail_label (const char *text,
                                               int max_length);
extern struct t_weelist *script_buffer_get_script_usage (struct t_script_repo *script);
extern void script_buffer_display_detail_script (struct t_script_repo *script);
extern int script_buffer_detail_script_last_line;
}

#define TEST_SCRIPT_BUFFER_LANG_PYTHON 3

struct t_script_repo *test_script_buffer_script = NULL;

/* Last command "/script ..." executed (empty if none). */
char test_script_buffer_command[256];

/*
 * Callback for commands "/script ...": save command and eat it.
 */

int
test_script_buffer_command_run_cb (const void *pointer, void *data,
                                   struct t_gui_buffer *buffer,
                                   const char *command)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;

    snprintf (test_script_buffer_command, sizeof (test_script_buffer_command),
              "%s", command);

    return WEECHAT_RC_OK_EAT;
}

/*
 * Return the message of the line with a given "y" in script buffer, without
 * colors (NULL if line is not found).
 *
 * Note: result must be freed after use.
 */

char *
test_script_buffer_line_no_color (int y)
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
 * Return the message of the line with a given "y" in script buffer, with
 * colors (NULL if line is not found).
 */

const char *
test_script_buffer_line_raw (int y)
{
    struct t_gui_line *ptr_line;

    for (ptr_line = script_buffer->own_lines->first_line; ptr_line;
         ptr_line = ptr_line->next_line)
    {
        if (ptr_line->data->y == y)
            return ptr_line->data->message;
    }
    return NULL;
}

/*
 * Format a date with a format (local time).
 *
 * Note: result must be freed after use.
 */

char *
test_script_buffer_format_date (time_t date, const char *format)
{
    char str_date[128];
    struct tm *tm;

    tm = localtime (&date);
    if (strftime (str_date, sizeof (str_date), format, tm) == 0)
        str_date[0] = '\0';
    return strdup (str_date);
}

/*
 * Allocate a script with all fields set.
 */

struct t_script_repo *
test_script_buffer_new_script (const char *name)
{
    struct t_script_repo *script;
    char str_name[256];

    script = script_repo_alloc ();
    script->name = strdup (name);
    snprintf (str_name, sizeof (str_name), "%s.py", name);
    script->name_with_extension = strdup (str_name);
    script->language = TEST_SCRIPT_BUFFER_LANG_PYTHON;
    script->author = strdup ("alice");
    script->mail = strdup ("alice@example.com");
    script->version = strdup ("1.2");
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
    return script;
}

TEST_GROUP(ScriptBuffer)
{
    void setup ()
    {
        script_buffer_open ();

        if (!script_repo_max_length_field)
        {
            script_repo_max_length_field = hashtable_new (
                32, WEECHAT_HASHTABLE_STRING, WEECHAT_HASHTABLE_INTEGER,
                NULL, NULL);
        }

        test_script_buffer_script = test_script_buffer_new_script ("test");
    }

    void teardown ()
    {
        script_repo_free (test_script_buffer_script);
        test_script_buffer_script = NULL;

        /* Remove scripts added and free the max length of fields. */
        script_repo_remove_all ();

        script_buffer_detail_script = NULL;
        script_buffer_selected_line = 0;

        gui_buffer_close (script_buffer);

        config_file_option_reset (script_config_look_columns, 1);
        config_file_option_reset (script_config_look_sort, 1);
        script_repo_set_filter (NULL);
    }
};

/*
 * Test functions:
 *   script_buffer_display_line_script
 */

TEST(ScriptBuffer, DisplayLineScript)
{
    char *line, *expected, *columns, *date_added, *date_updated;
    char str_expected[1024];
    const char *ptr_raw;
    int length;

    /* Columns with author and description. */
    config_file_option_set (script_config_look_columns, "%a|%d", 1);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL("alice|Test script", line);
    free (line);

    /* Author padded to the max length of the field. */
    script_repo_set_max_length_field ("a", 8);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL("alice   |Test script", line);
    free (line);

    /* Long padding (more than the size of an item). */
    script_repo_set_max_length_field ("a", 3000);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color (0);
    LONGS_EQUAL(3000 + 1 + 11, strlen (line));
    expected = (char *)malloc (3000 + 1);
    memset (expected, ' ', 3000);
    expected[3000] = '\0';
    memcpy (expected, "alice", 5);
    STRNCMP_EQUAL(expected, line, 3000);
    STRCMP_EQUAL("|Test script", line + 3000);
    free (expected);
    free (line);

    /*
     * Long columns format: the line is longer than 16384 bytes (with color
     * codes).
     */
    length = 4000;
    columns = (char *)malloc (length + 1);
    memset (columns, 'x', length);
    columns[length] = '\0';
    config_file_option_set (script_config_look_columns, columns, 1);
    script_buffer_display_line_script (0, test_script_buffer_script);
    CHECK(strlen (script_buffer->own_lines->first_line->data->message) > 16384);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL(columns, line);
    free (line);
    free (columns);

    /* All columns, "%%" and an unknown column ("%z", ignored). */
    test_script_buffer_script->version_loaded = strdup ("1.1");
    test_script_buffer_script->popularity = 1;
    test_script_buffer_script->status = SCRIPT_STATUS_INSTALLED
        | SCRIPT_STATUS_RUNNING;
    config_file_option_set (
        script_config_look_columns,
        "%N|%n|%e|%l|%L|%r|%t|%v|%V|%w|%W|%%|%z|%s|%D|%u", 1);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color (0);
    date_added = test_script_buffer_format_date (
        test_script_buffer_script->date_added, "%Y-%m-%d");
    date_updated = test_script_buffer_format_date (
        test_script_buffer_script->date_updated, "%Y-%m-%d");
    snprintf (str_expected, sizeof (str_expected),
              "test|test.py|py|python|GPL3|python3|tag1 tag2|1.2|1.1|1.0|5.0"
              "|%%||*i  r |%s|%s",
              date_added, date_updated);
    STRCMP_EQUAL(str_expected, line);
    free (date_added);
    free (date_updated);
    free (line);

    /* Fields not set: empty (or 10 spaces for dates). */
    script_repo_free (test_script_buffer_script);
    test_script_buffer_script = script_repo_alloc ();
    test_script_buffer_script->name = strdup ("empty");
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL("empty|||||||||||%||      |          |          ", line);
    free (line);

    /* Fields not set: padded to the max length of the field. */
    script_repo_set_max_length_field ("L", 4);
    script_repo_set_max_length_field ("v", 3);
    config_file_option_set (script_config_look_columns, "%L|%v|%N", 1);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL("    |   |empty", line);
    free (line);

    /* Selected line: same text, other colors. */
    script_repo_free (test_script_buffer_script);
    test_script_buffer_script = test_script_buffer_new_script ("test");
    config_file_option_set (script_config_look_columns, "%n %v", 1);
    script_buffer_selected_line = 0;
    script_buffer_display_line_script (0, test_script_buffer_script);
    script_buffer_display_line_script (1, test_script_buffer_script);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL("test.py 1.2", line);
    free (line);
    line = test_script_buffer_line_no_color (1);
    STRCMP_EQUAL("test.py 1.2", line);
    free (line);
    ptr_raw = test_script_buffer_line_raw (0);
    CHECK(ptr_raw);
    CHECK(strcmp (ptr_raw, test_script_buffer_line_raw (1)) != 0);
}

/*
 * Test functions:
 *   script_buffer_detail_label
 */

TEST(ScriptBuffer, DetailLabel)
{
    STRCMP_EQUAL("abc", script_buffer_detail_label ("abc", -1));
    STRCMP_EQUAL("abc", script_buffer_detail_label ("abc", 0));
    STRCMP_EQUAL("abc", script_buffer_detail_label ("abc", 2));
    STRCMP_EQUAL("abc", script_buffer_detail_label ("abc", 3));
    STRCMP_EQUAL("   abc", script_buffer_detail_label ("abc", 6));
    STRCMP_EQUAL("  é", script_buffer_detail_label ("é", 3));
    LONGS_EQUAL(1023, strlen (script_buffer_detail_label ("abc", 5000)));
}

/*
 * Test functions:
 *   script_buffer_display_detail_script
 */

TEST(ScriptBuffer, DisplayDetailScript)
{
    char *line, *date_added, *date_updated, str_expected[1024];
    const char *expected[] = {
        "        Script: test.py",
        "       Version: 1.2",
        "Version loaded: -",
        "        Author: alice <alice@example.com>",
        "       License: GPL3",
        "   Description: Test script",
        "          Tags: tag1,tag2",
        "        Status: -",
        NULL,  /* Date added */
        NULL,  /* Date updated */
        "           URL: https://example.com/test.py",
        "       SHA-512: abcdef",
        "      Requires: python3",
        "   Min WeeChat: 1.0",
        "   Max WeeChat: 5.0",
    };
    int i;

    date_added = test_script_buffer_format_date (
        test_script_buffer_script->date_added, "%Y-%m-%d %H:%M:%S");
    date_updated = test_script_buffer_format_date (
        test_script_buffer_script->date_updated, "%Y-%m-%d %H:%M:%S");

    script_buffer_display_detail_script (test_script_buffer_script);
    for (i = 0; i < 15; i++)
    {
        line = test_script_buffer_line_no_color (i + 1);
        if (i == 8)
        {
            snprintf (str_expected, sizeof (str_expected),
                      "    Date added: %s", date_added);
            STRCMP_EQUAL(str_expected, line);
        }
        else if (i == 9)
        {
            snprintf (str_expected, sizeof (str_expected),
                      "  Date updated: %s", date_updated);
            STRCMP_EQUAL(str_expected, line);
        }
        else
        {
            STRCMP_EQUAL(expected[i], line);
        }
        free (line);
    }
    POINTERS_EQUAL(NULL, test_script_buffer_line_no_color (16));
    LONGS_EQUAL(17, script_buffer_detail_script_last_line);

    /* Status, version loaded, no SHA-512, requirements, min/max WeeChat. */
    gui_buffer_clear (script_buffer);
    test_script_buffer_script->version_loaded = strdup ("1.1");
    test_script_buffer_script->popularity = 1;
    test_script_buffer_script->status = SCRIPT_STATUS_INSTALLED
        | SCRIPT_STATUS_AUTOLOADED;
    free (test_script_buffer_script->sha512sum);
    test_script_buffer_script->sha512sum = NULL;
    free (test_script_buffer_script->requirements);
    test_script_buffer_script->requirements = NULL;
    free (test_script_buffer_script->min_weechat);
    test_script_buffer_script->min_weechat = NULL;
    free (test_script_buffer_script->max_weechat);
    test_script_buffer_script->max_weechat = NULL;
    script_buffer_display_detail_script (test_script_buffer_script);
    line = test_script_buffer_line_no_color (3);
    STRCMP_EQUAL("Version loaded: 1.1", line);
    free (line);
    line = test_script_buffer_line_no_color (8);
    STRCMP_EQUAL("        Status: *ia (popular installed autoloaded)", line);
    free (line);
    line = test_script_buffer_line_no_color (12);
    STRCMP_EQUAL("       SHA-512: -", line);
    free (line);
    line = test_script_buffer_line_no_color (13);
    STRCMP_EQUAL("      Requires: -", line);
    free (line);
    line = test_script_buffer_line_no_color (14);
    STRCMP_EQUAL("   Min WeeChat: -", line);
    free (line);
    line = test_script_buffer_line_no_color (15);
    STRCMP_EQUAL("   Max WeeChat: -", line);
    free (line);

    /* Script running but not loaded: no usage displayed. */
    gui_buffer_clear (script_buffer);
    test_script_buffer_script->status = SCRIPT_STATUS_RUNNING;
    script_buffer_display_detail_script (test_script_buffer_script);
    POINTERS_EQUAL(NULL, test_script_buffer_line_no_color (16));
    LONGS_EQUAL(17, script_buffer_detail_script_last_line);

    /* Script with only the fields required in repository: "-" for others. */
    gui_buffer_clear (script_buffer);
    script_repo_free (test_script_buffer_script);
    test_script_buffer_script = script_repo_alloc ();
    test_script_buffer_script->name = strdup ("minimal");
    test_script_buffer_script->name_with_extension = strdup ("minimal.py");
    test_script_buffer_script->language = TEST_SCRIPT_BUFFER_LANG_PYTHON;
    test_script_buffer_script->description = strdup ("Minimal script");
    script_buffer_display_detail_script (test_script_buffer_script);
    line = test_script_buffer_line_no_color (2);
    STRCMP_EQUAL("       Version: -", line);
    free (line);
    line = test_script_buffer_line_no_color (4);
    STRCMP_EQUAL("        Author: -", line);
    free (line);
    line = test_script_buffer_line_no_color (5);
    STRCMP_EQUAL("       License: -", line);
    free (line);
    line = test_script_buffer_line_no_color (6);
    STRCMP_EQUAL("   Description: Minimal script", line);
    free (line);
    line = test_script_buffer_line_no_color (7);
    STRCMP_EQUAL("          Tags: -", line);
    free (line);
    line = test_script_buffer_line_no_color (11);
    STRCMP_EQUAL("           URL: -", line);
    free (line);

    /* Author without mail. */
    gui_buffer_clear (script_buffer);
    test_script_buffer_script->author = strdup ("bob");
    script_buffer_display_detail_script (test_script_buffer_script);
    line = test_script_buffer_line_no_color (4);
    STRCMP_EQUAL("        Author: bob", line);
    free (line);

    free (date_added);
    free (date_updated);
}

/*
 * Test functions:
 *   script_buffer_get_script_pointer
 *   script_buffer_get_script_usage
 */

TEST(ScriptBuffer, GetScriptUsage)
{
    /* Script not loaded. */
    POINTERS_EQUAL(NULL,
                   script_buffer_get_script_usage (test_script_buffer_script));
}

#if defined(HAVE_PYTHON)
TEST(ScriptBuffer, GetScriptUsageLoaded)
{
    struct t_weelist *list;
    struct t_script_repo *script;
    char *data_dir, *config_dir, *filename, str_command[4096], *line;
    const char *expected[] = {
        "configuration file \"testusage.conf\" (options testusage.*)",
        "command /testusage",
        "completion %(testusage_compl)",
        "info \"testusage_info\"",
        "info_hashtable \"testusage_info_hashtable\"",
        "infolist \"testusage_infolist\"",
        "bar item \"testusage_item\"",
        "options plugins.var.python.testusage.* (old options?)",
        NULL,
    };
    int i;
    FILE *file;

    data_dir = hook_info_get (NULL, "weechat_data_dir", NULL);
    CHECK(data_dir);
    CHECK(string_asprintf (&filename, "%s/testusage.py", data_dir) >= 0);
    file = fopen (filename, "w");
    CHECK(file);
    fputs ("import weechat\n"
           "weechat.register('testusage', 'alice', '1.0', 'GPL3', "
           "'Test usage', '', '')\n"
           "weechat.config_new('testusage', 'cb', '')\n"
           "weechat.hook_command('testusage', '', '', '', '', 'cb', '')\n"
           "weechat.hook_completion('testusage_compl', '', 'cb', '')\n"
           "weechat.hook_info('testusage_info', '', '', 'cb', '')\n"
           "weechat.hook_info_hashtable('testusage_info_hashtable', '', '', "
           "'', 'cb', '')\n"
           "weechat.hook_infolist('testusage_infolist', '', '', '', 'cb', "
           "'')\n"
           "weechat.bar_item_new('testusage_item', 'cb', '')\n"
           "weechat.config_set_plugin('opt', 'value')\n",
           file);
    fclose (file);
    snprintf (str_command, sizeof (str_command),
              "/script load %s", filename);
    run_cmd (str_command);

    script = test_script_buffer_new_script ("testusage");
    script->status = SCRIPT_STATUS_RUNNING;

    list = script_buffer_get_script_usage (script);
    CHECK(list);
    for (i = 0; expected[i]; i++)
    {
        STRCMP_EQUAL(expected[i], weelist_string (weelist_get (list, i)));
    }
    LONGS_EQUAL(i, weelist_size (list));
    weelist_free (list);

    /* Detail of script, with usage. */
    script_buffer_display_detail_script (script);
    line = test_script_buffer_line_no_color (17);
    STRCMP_EQUAL("Script has defined:", line);
    free (line);
    for (i = 0; expected[i]; i++)
    {
        line = test_script_buffer_line_no_color (18 + i);
        snprintf (str_command, sizeof (str_command), "  %s", expected[i]);
        STRCMP_EQUAL(str_command, line);
        free (line);
    }
    LONGS_EQUAL(18 + i + 1, script_buffer_detail_script_last_line);

    script_repo_free (script);

    run_cmd ("/script unload -q testusage.py");
    run_cmd ("/unset plugins.var.python.testusage.opt");
    unlink (filename);
    free (filename);
    free (data_dir);

    /* Remove the configuration file written when the script is unloaded. */
    config_dir = hook_info_get (NULL, "weechat_config_dir", NULL);
    CHECK(config_dir);
    CHECK(string_asprintf (&filename, "%s/testusage.conf", config_dir) >= 0);
    unlink (filename);
    free (filename);
    free (config_dir);
}
#endif /* defined(HAVE_PYTHON) */

/*
 * Test functions:
 *   script_buffer_refresh
 *   script_buffer_set_current_line
 *   script_buffer_show_detail_script
 */

TEST(ScriptBuffer, Refresh)
{
    struct t_script_repo *script1, *script2;
    char *line;
    const char *ptr_raw0, *ptr_raw1;
    char *raw0, *raw1;

    config_file_option_set (script_config_look_columns, "%N", 1);

    /* No buffer: nothing displayed. */
    gui_buffer_close (script_buffer);
    POINTERS_EQUAL(NULL, script_buffer);
    script_buffer_refresh (1);
    script_buffer_open ();
    CHECK(script_buffer);

    script1 = test_script_buffer_new_script ("aaa");
    script2 = test_script_buffer_new_script ("bbb");
    script_repo_add (script1);
    script_repo_add (script2);
    LONGS_EQUAL(2, script_repo_count_displayed);

    /* List of scripts. */
    script_buffer_selected_line = -1;
    script_buffer_refresh (1);
    LONGS_EQUAL(0, script_buffer_selected_line);
    STRNCMP_EQUAL("Scripts: 2/2 | Filter: * | Sort: ",
                  script_buffer->title, 33);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL("aaa", line);
    free (line);
    line = test_script_buffer_line_no_color (1);
    STRCMP_EQUAL("bbb", line);
    free (line);
    raw0 = strdup (test_script_buffer_line_raw (0));
    raw1 = strdup (test_script_buffer_line_raw (1));

    /* Select the second line: colors of both lines are swapped. */
    script_buffer_set_current_line (1);
    LONGS_EQUAL(1, script_buffer_selected_line);
    ptr_raw0 = test_script_buffer_line_raw (0);
    ptr_raw1 = test_script_buffer_line_raw (1);
    CHECK(strcmp (raw0, ptr_raw0) != 0);
    CHECK(strcmp (raw1, ptr_raw1) != 0);
    free (raw0);
    free (raw1);

    /* Invalid lines: no change. */
    script_buffer_set_current_line (-1);
    LONGS_EQUAL(1, script_buffer_selected_line);
    script_buffer_set_current_line (2);
    LONGS_EQUAL(1, script_buffer_selected_line);

    /* Show detail of a script. */
    script_buffer_show_detail_script (script2);
    POINTERS_EQUAL(script2, script_buffer_detail_script);
    STRCMP_EQUAL("Alt+key/input: v=back to list d=jump to diff",
                 script_buffer->title);
    line = test_script_buffer_line_no_color (1);
    STRCMP_EQUAL("        Script: bbb.py", line);
    free (line);

    /* Show detail of same script: back to list of scripts. */
    script_buffer_show_detail_script (script2);
    POINTERS_EQUAL(NULL, script_buffer_detail_script);
    line = test_script_buffer_line_no_color (0);
    STRCMP_EQUAL("aaa", line);
    free (line);
    line = test_script_buffer_line_no_color (1);
    STRCMP_EQUAL("bbb", line);
    free (line);
    POINTERS_EQUAL(NULL, test_script_buffer_line_no_color (2));
}

/*
 * Test functions:
 *   script_buffer_input_cb
 */

TEST(ScriptBuffer, InputCb)
{
    struct t_script_repo *script1, *script2;
    struct t_hook *hook;
    const char *actions[][2] = { { "A", "toggleautoload" },
                                 { "l", "load"           },
                                 { "u", "unload"         },
                                 { "L", "reload"         },
                                 { "i", "install"        },
                                 { "r", "remove"         },
                                 { "h", "hold"           },
                                 { "v", "show"           },
                                 { "d", "showdiff"       },
                                 { NULL, NULL            } };
    char str_command[256];
    int i;

    hook = hook_command_run (NULL, "2000|/script *",
                             &test_script_buffer_command_run_cb, NULL, NULL);

    script1 = test_script_buffer_new_script ("aaa");
    script2 = test_script_buffer_new_script ("bbb");
    free (script2->description);
    script2->description = strdup ("Other script");
    script_repo_add (script1);
    script_repo_add (script2);
    script_buffer_refresh (1);
    LONGS_EQUAL(2, script_repo_count_displayed);

    /* Actions on scripts. */
    for (i = 0; actions[i][0]; i++)
    {
        test_script_buffer_command[0] = '\0';
        LONGS_EQUAL(WEECHAT_RC_OK,
                    script_buffer_input_cb (NULL, NULL, script_buffer,
                                            actions[i][0]));
        snprintf (str_command, sizeof (str_command),
                  "/script %s", actions[i][1]);
        STRCMP_EQUAL(str_command, test_script_buffer_command);
    }

    /* Filter scripts. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "other"));
    STRCMP_EQUAL("other", script_repo_filter);
    LONGS_EQUAL(1, script_repo_count_displayed);
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "*"));
    LONGS_EQUAL(2, script_repo_count_displayed);

    /* Detail of script: no sort, no filter. */
    script_buffer_show_detail_script (script1);
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "s:-n"));
    STRCMP_EQUAL(CONFIG_STRING_DEFAULT(script_config_look_sort),
                 CONFIG_STRING(script_config_look_sort));
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "other"));
    STRCMP_EQUAL("*", script_repo_filter);
    test_script_buffer_command[0] = '\0';
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "v"));
    STRCMP_EQUAL("/script show", test_script_buffer_command);
    script_buffer_show_detail_script (NULL);

    /*
     * Change sort keys (repository read again: no file, so the scripts
     * are removed).
     */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "s:-n"));
    STRCMP_EQUAL("-n", CONFIG_STRING(script_config_look_sort));
    POINTERS_EQUAL(NULL, scripts_repo);
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "s:"));
    STRCMP_EQUAL(CONFIG_STRING_DEFAULT(script_config_look_sort),
                 CONFIG_STRING(script_config_look_sort));

    /* Refresh: repository read again (no file: no scripts). */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "$"));
    POINTERS_EQUAL(NULL, scripts_repo);
    LONGS_EQUAL(0, script_repo_count_displayed);

    unhook (hook);

    /* Close buffer. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                script_buffer_input_cb (NULL, NULL, script_buffer, "q"));
    POINTERS_EQUAL(NULL, script_buffer);
    script_buffer_open ();
}
