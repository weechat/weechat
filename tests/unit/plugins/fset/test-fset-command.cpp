/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fset commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-input.h"
#include "src/core/core-string.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fset/fset.h"
#include "src/plugins/fset/fset-buffer.h"
#include "src/plugins/fset/fset-command.h"
#include "src/plugins/fset/fset-config.h"
#include "src/plugins/fset/fset-option.h"

extern struct t_hashtable *fset_option_timer_options_changed;
extern struct t_hook *fset_option_timer_hook;

extern int fset_command_get_int_arg (int argc, char **argv, int arg_number,
                                     int default_value);
extern int fset_command_run_set_cb (const void *pointer, void *data,
                                    struct t_gui_buffer *buffer,
                                    const char *command);
extern int fset_command_run_key_cb (const void *pointer, void *data,
                                    struct t_gui_buffer *buffer,
                                    const char *command);
}

/* Options of the test config file, sorted by name. */
#define TEST_FSET_NUM_OPTIONS 5
#define TEST_FSET_LINE_BOOL 0
#define TEST_FSET_LINE_COL 1
#define TEST_FSET_LINE_ENUM 2
#define TEST_FSET_LINE_INT 3
#define TEST_FSET_LINE_STR 4

#define WEE_CHECK_CMD_ERROR(__command)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=",                             \
                     "Error with command \"" __command "\" "            \
                     "(help on command: /help fset)",                   \
                     NULL);

TEST_GROUP(FsetCommand)
{
    struct t_config_file *config = NULL;
    struct t_config_section *section = NULL;
    struct t_config_option *opt_bool = NULL, *opt_int = NULL;
    struct t_config_option *opt_str = NULL, *opt_col = NULL;
    struct t_config_option *opt_enum = NULL;

    /* Create an option in the test config file. */
    struct t_config_option *
    new_option (const char *name, const char *type, const char *string_values,
                int min, int max, const char *default_value)
    {
        struct t_config_option *ptr_option;

        ptr_option = config_file_new_option (
            config, section, name, type, "test option", string_values,
            min, max, default_value, NULL, 0,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        CHECK(ptr_option);
        return ptr_option;
    }

    /*
     * Remove the timer used to refresh the fset buffer and the options
     * changed.
     */
    void
    remove_timer ()
    {
        if (fset_option_timer_hook)
        {
            unhook (fset_option_timer_hook);
            fset_option_timer_hook = NULL;
        }
        hashtable_remove_all (fset_option_timer_options_changed);
    }

    /* Open the fset buffer with the options of the test config file. */
    void
    open_fset ()
    {
        run_cmd_quiet ("/fset f:test_fset");
        CHECK(fset_buffer);
        LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
    }

    /* Run a command on the fset buffer. */
    void
    cmd_fset (const char *command)
    {
        input_data (fset_buffer, command, NULL, 0, 0);
    }

    /* Return the name of the selected option. */
    const char *
    selected_name ()
    {
        struct t_fset_option *ptr_fset_option;

        ptr_fset_option = (struct t_fset_option *)arraylist_get (
            fset_options, fset_buffer_selected_line);
        return (ptr_fset_option) ? ptr_fset_option->name : NULL;
    }

    void setup ()
    {
        config = config_file_new (NULL, "test_fset", NULL, NULL, NULL);
        CHECK(config);
        section = config_file_new_section (
            config, "sect", 0, 0,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        CHECK(section);
        opt_bool = new_option ("bool", "boolean", NULL, 0, 0, "off");
        opt_int = new_option ("int", "integer", NULL, 0, 100, "10");
        opt_str = new_option ("str", "string", NULL, 0, 0, "value");
        opt_col = new_option ("col", "color", NULL, 0, 0, "blue");
        opt_enum = new_option ("enum", "enum", "v1|v2|v3", 0, 0, "v2");
    }

    void teardown ()
    {
        record_stop ();
        if (fset_buffer)
            gui_buffer_close (fset_buffer);
        remove_timer ();
        arraylist_clear (fset_options);
        fset_option_count_marked = 0;
        fset_option_set_filter (NULL);
        fset_option_set_max_length_fields_all ();
        fset_buffer_selected_line = 0;
        config_file_free (config);
        config = NULL;
        run_cmd_quiet ("/mute /unset -mask fset.*");
    }
};

/*
 * Test functions:
 *   fset_command_get_int_arg
 */

TEST(FsetCommand, GetIntArg)
{
    char *argv[] = { (char *)"/fset", (char *)"-up", (char *)"5",
                     (char *)"xxx", NULL };

    LONGS_EQUAL(1, fset_command_get_int_arg (2, argv, 2, 1));
    LONGS_EQUAL(5, fset_command_get_int_arg (3, argv, 2, 1));
    LONGS_EQUAL(-1, fset_command_get_int_arg (4, argv, 3, -1));
}

/*
 * Test functions:
 *   fset_command_fset (open, filter, bar, refresh, error)
 */

TEST(FsetCommand, Open)
{
    struct t_gui_bar *ptr_bar;
    int bar_exists;

    /* Actions without fset buffer: nothing done. */
    run_cmd_quiet ("/fset -up");
    run_cmd_quiet ("/fset -down");
    run_cmd_quiet ("/fset -left");
    run_cmd_quiet ("/fset -right");
    run_cmd_quiet ("/fset -go 1");
    POINTERS_EQUAL(NULL, fset_buffer);

    /* Open buffer with a filter. */
    open_fset ();
    STRCMP_EQUAL("f:test_fset", fset_option_filter);
    POINTERS_EQUAL(fset_buffer, gui_current_window->buffer);
    STRCMP_EQUAL("f:test_fset",
                 (const char *)hashtable_get (fset_buffer->local_variables,
                                              "filter"));
    STRCMP_EQUAL("test_fset.sect.bool", selected_name ());

    /* Display buffer again (options kept). */
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 0);
    run_cmd_quiet ("/fset");
    POINTERS_EQUAL(fset_buffer, gui_current_window->buffer);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));

    /* Refresh options. */
    run_cmd_quiet ("/fset -refresh");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));

    /* Add the help bar. */
    bar_exists = (gui_bar_search (FSET_BAR_NAME)) ? 1 : 0;
    run_cmd_quiet ("/fset -bar");
    ptr_bar = gui_bar_search (FSET_BAR_NAME);
    CHECK(ptr_bar);
    if (!bar_exists)
        gui_bar_free (ptr_bar);

    /* Invalid option. */
    record_start ();
    run_cmd_quiet ("/fset -xxx");
    WEE_CHECK_CMD_ERROR("/fset -xxx");
    record_stop ();

    /* Close the buffer and open it again (filter kept). */
    gui_buffer_close (fset_buffer);
    POINTERS_EQUAL(NULL, fset_buffer);
    LONGS_EQUAL(0, arraylist_size (fset_options));
    run_cmd_quiet ("/fset");
    CHECK(fset_buffer);
    STRCMP_EQUAL("f:test_fset", fset_option_filter);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
}

/*
 * Test functions:
 *   fset_command_fset (-up, -down, -go, -left, -right)
 */

TEST(FsetCommand, Move)
{
    open_fset ();

    run_cmd_quiet ("/fset -down");
    LONGS_EQUAL(1, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -down 2");
    LONGS_EQUAL(3, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -down 100");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS - 1, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -up");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS - 2, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -up xxx");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS - 3, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -up 100");
    LONGS_EQUAL(0, fset_buffer_selected_line);

    run_cmd_quiet ("/fset -go 3");
    LONGS_EQUAL(3, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -go xxx");
    LONGS_EQUAL(3, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -go 100");
    LONGS_EQUAL(3, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -go end");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS - 1, fset_buffer_selected_line);
    run_cmd_quiet ("/fset -go 0");
    LONGS_EQUAL(0, fset_buffer_selected_line);
    record_start ();
    run_cmd_quiet ("/fset -go");
    WEE_CHECK_CMD_ERROR("/fset -go");
    record_stop ();

    /* Horizontal scroll. */
    LONGS_EQUAL(0, gui_current_window->scroll->start_col);
    run_cmd_quiet ("/fset -right 1000");
    CHECK(gui_current_window->scroll->start_col > 0);
    run_cmd_quiet ("/fset -left 0");
    run_cmd_quiet ("/fset -left");
    run_cmd_quiet ("/fset -left 100");
    LONGS_EQUAL(0, gui_current_window->scroll->start_col);
    run_cmd_quiet ("/fset -right");
}

/*
 * Test functions:
 *   fset_command_get_option
 *   fset_command_fset (-toggle, -add, -reset, -unset, -mark)
 */

TEST(FsetCommand, ChangeValue)
{
    open_fset ();

    /* Toggle boolean. */
    run_cmd_quiet ("/fset -toggle");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(opt_bool));
    run_cmd_quiet ("/fset -toggle");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(opt_bool));

    /* Add to integer, color and enum. */
    run_cmd_quiet ("/fset -go 3");
    record_start ();
    run_cmd_quiet ("/fset -add");
    WEE_CHECK_CMD_ERROR("/fset -add");
    run_cmd_quiet ("/fset -add xxx");
    WEE_CHECK_CMD_ERROR("/fset -add xxx");
    record_stop ();
    run_cmd_quiet ("/fset -add 5");
    LONGS_EQUAL(15, CONFIG_INTEGER(opt_int));
    run_cmd_quiet ("/fset -add -2");
    LONGS_EQUAL(13, CONFIG_INTEGER(opt_int));
    run_cmd_quiet ("/fset -go 2");
    run_cmd_quiet ("/fset -add 1");
    LONGS_EQUAL(2, CONFIG_ENUM(opt_enum));

    /* Reset and unset. */
    run_cmd_quiet ("/fset -reset");
    LONGS_EQUAL(1, CONFIG_ENUM(opt_enum));
    run_cmd_quiet ("/fset -go 3");
    run_cmd_quiet ("/fset -unset");
    LONGS_EQUAL(10, CONFIG_INTEGER(opt_int));

    /* Mark options: actions are done on marked options only. */
    run_cmd_quiet ("/fset -go 0");
    run_cmd_quiet ("/fset -mark");
    run_cmd_quiet ("/fset -go 3");
    run_cmd_quiet ("/fset -mark");
    LONGS_EQUAL(2, fset_option_count_marked);
    run_cmd_quiet ("/fset -go 4");
    run_cmd_quiet ("/fset -toggle");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(opt_bool));
    run_cmd_quiet ("/fset -add 7");
    LONGS_EQUAL(17, CONFIG_INTEGER(opt_int));
    STRCMP_EQUAL("value", CONFIG_STRING(opt_str));
    run_cmd_quiet ("/fset -reset");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(opt_bool));
    LONGS_EQUAL(10, CONFIG_INTEGER(opt_int));
    run_cmd_quiet ("/fset -add 7");
    run_cmd_quiet ("/fset -unset");
    LONGS_EQUAL(10, CONFIG_INTEGER(opt_int));

    /* Unmark. */
    run_cmd_quiet ("/fset -go 0");
    run_cmd_quiet ("/fset -mark");
    run_cmd_quiet ("/fset -go 3");
    run_cmd_quiet ("/fset -mark");
    LONGS_EQUAL(0, fset_option_count_marked);
}

/*
 * Test functions:
 *   fset_command_fset (-set, -setnew, -append, -add on string, -format)
 */

TEST(FsetCommand, SetInput)
{
    open_fset ();
    run_cmd_quiet ("/fset -go 4");

    cmd_fset ("/fset -set");
    STRCMP_EQUAL("/set test_fset.sect.str \"value\"",
                 fset_buffer->input_buffer);
    LONGS_EQUAL(25, fset_buffer->input_buffer_pos);

    cmd_fset ("/fset -setnew");
    STRCMP_EQUAL("/set test_fset.sect.str \"\"", fset_buffer->input_buffer);
    LONGS_EQUAL(25, fset_buffer->input_buffer_pos);

    cmd_fset ("/fset -append");
    STRCMP_EQUAL("/set test_fset.sect.str \"value\"",
                 fset_buffer->input_buffer);
    LONGS_EQUAL(30, fset_buffer->input_buffer_pos);

    /* Add on a string: set for a negative value, append otherwise. */
    cmd_fset ("/fset -add -1");
    LONGS_EQUAL(25, fset_buffer->input_buffer_pos);
    cmd_fset ("/fset -add 1");
    LONGS_EQUAL(30, fset_buffer->input_buffer_pos);

    /* Switch format. */
    LONGS_EQUAL(1, CONFIG_INTEGER(fset_config_look_format_number));
    run_cmd_quiet ("/fset -format");
    LONGS_EQUAL(2, CONFIG_INTEGER(fset_config_look_format_number));
    run_cmd_quiet ("/fset -format");
    LONGS_EQUAL(1, CONFIG_INTEGER(fset_config_look_format_number));
}

/*
 * Test functions:
 *   fset_command_fset (-export, -import)
 */

TEST(FsetCommand, ExportImport)
{
    char *filename[2], str_path[256], str_command[512], str_msg[512];
    FILE *file;
    int i;

    for (i = 0; i < 2; i++)
    {
        snprintf (str_path, sizeof (str_path),
                  "${weechat_data_dir}/test_fset_cmd%d.txt", i);
        filename[i] = string_eval_path_home (str_path, NULL, NULL, NULL);
        CHECK(filename[i]);
    }

    record_start ();

    /* No options displayed. */
    snprintf (str_command, sizeof (str_command),
              "/fset -export %s", filename[0]);
    run_cmd_quiet (str_command);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "fset: there are no options displayed, unable to "
                     "export.",
                     NULL);

    open_fset ();

    /* Missing arguments. */
    run_cmd_quiet ("/fset -export");
    WEE_CHECK_CMD_ERROR("/fset -export");
    run_cmd_quiet ("/fset -export -help");
    WEE_CHECK_CMD_ERROR("/fset -export -help");
    run_cmd_quiet ("/fset -export -nohelp");
    WEE_CHECK_CMD_ERROR("/fset -export -nohelp");
    run_cmd_quiet ("/fset -export /test_fset_xxx/file.txt");
    WEE_CHECK_CMD_ERROR("/fset -export /test_fset_xxx/file.txt");
    run_cmd_quiet ("/fset -import");
    WEE_CHECK_CMD_ERROR("/fset -import");

    /* Export with and without help. */
    snprintf (str_command, sizeof (str_command),
              "/fset -export -help %s", filename[0]);
    run_cmd_quiet (str_command);
    CHECK(access (filename[0], F_OK) == 0);
    unlink (filename[0]);
    snprintf (str_command, sizeof (str_command),
              "/fset -export -nohelp %s", filename[0]);
    run_cmd_quiet (str_command);
    CHECK(access (filename[0], F_OK) == 0);

    /* Import. */
    run_cmd_quiet ("/fset -import /test_fset_xxx/file.txt");
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "fset: file \"/test_fset_xxx/file.txt\" not found",
                     NULL);
    file = fopen (filename[1], "w");
    CHECK(file);
    fputs ("/mute /set test_fset.sect.int 42\n"
           "/mute /set test_fset.sect.str \"imported\"\n",
           file);
    fclose (file);
    snprintf (str_command, sizeof (str_command),
              "/fset -import %s", filename[1]);
    run_cmd_quiet (str_command);
    snprintf (str_msg, sizeof (str_msg),
              "2 commands executed in file \"%s\"", filename[1]);
    RECORD_CHECK_MSG("core.weechat", "", str_msg, NULL);
    LONGS_EQUAL(42, CONFIG_INTEGER(opt_int));
    STRCMP_EQUAL("imported", CONFIG_STRING(opt_str));

    record_stop ();

    for (i = 0; i < 2; i++)
    {
        unlink (filename[i]);
        free (filename[i]);
    }
}

/*
 * Test functions:
 *   fset_command_run_set_cb
 */

TEST(FsetCommand, RunSetCb)
{
    /* Commands not caught. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_set_cb (NULL, NULL, gui_buffers, "/xxx"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_set_cb (NULL, NULL, gui_buffers,
                                         "/set test_fset.sect.int 5"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_set_cb (NULL, NULL, gui_buffers,
                                         "/set diff"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_set_cb (NULL, NULL, gui_buffers,
                                         "/set env"));
    POINTERS_EQUAL(NULL, fset_buffer);

    /* No option matching: nothing done, options restored. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_set_cb (NULL, NULL, gui_buffers,
                                         "/set test_fset.xxx.*"));
    POINTERS_EQUAL(NULL, fset_buffer);
    LONGS_EQUAL(0, arraylist_size (fset_options));
    POINTERS_EQUAL(NULL, fset_option_filter);

    /* Condition disabled. */
    config_file_option_set (fset_config_look_condition_catch_set, "", 1);
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_set_cb (NULL, NULL, gui_buffers,
                                         "/set test_fset.*"));
    POINTERS_EQUAL(NULL, fset_buffer);
    config_file_option_reset (fset_config_look_condition_catch_set, 1);

    /* Options matching: fset buffer opened. */
    LONGS_EQUAL(WEECHAT_RC_OK_EAT,
                fset_command_run_set_cb (NULL, NULL, gui_buffers,
                                         "/set test_fset.*"));
    CHECK(fset_buffer);
    POINTERS_EQUAL(fset_buffer, gui_current_window->buffer);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
    STRCMP_EQUAL("test_fset.*", fset_option_filter);

    /* Command executed on fset buffer: ignored. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_set_cb (NULL, NULL, fset_buffer,
                                         "/set test_fset.sect.*"));
    STRCMP_EQUAL("test_fset.*", fset_option_filter);
}

/*
 * Test functions:
 *   fset_command_run_key_cb
 */

TEST(FsetCommand, RunKeyCb)
{
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_key_cb (NULL, NULL, gui_buffers, "/xxx"));
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_command_run_key_cb (NULL, NULL, gui_buffers,
                                         "/key list"));
    POINTERS_EQUAL(NULL, fset_buffer);

    LONGS_EQUAL(WEECHAT_RC_OK_EAT,
                fset_command_run_key_cb (NULL, NULL, gui_buffers, "/key  "));
    CHECK(fset_buffer);
    STRCMP_EQUAL("weechat.key*", fset_option_filter);
    CHECK(arraylist_size (fset_options) > 0);
}
