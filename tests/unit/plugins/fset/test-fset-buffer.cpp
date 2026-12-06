/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fset buffer functions */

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
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fset/fset.h"
#include "src/plugins/fset/fset-buffer.h"
#include "src/plugins/fset/fset-config.h"
#include "src/plugins/fset/fset-option.h"

extern struct t_hashtable *fset_option_timer_options_changed;
extern struct t_hook *fset_option_timer_hook;

extern void fset_buffer_fills_field (char *field, char *field_spaces,
                                     int size, int max_length,
                                     int fill_right, int skip_colors);
extern int fset_buffer_display_option_eval (struct t_fset_option *fset_option);
extern int fset_buffer_display_option_predefined_format (
    struct t_fset_option *fset_option);
extern int fset_buffer_get_last_y (struct t_gui_buffer *buffer);
extern void fset_buffer_check_line_outside_window (void);
extern int fset_buffer_window_scrolled_cb (const void *pointer, void *data,
                                           const char *signal,
                                           const char *type_data,
                                           void *signal_data);
}

/* Options of the test config file, sorted by name. */
#define TEST_FSET_NUM_OPTIONS 5
#define TEST_FSET_LINE_BOOL 0
#define TEST_FSET_LINE_COL 1
#define TEST_FSET_LINE_ENUM 2
#define TEST_FSET_LINE_INT 3
#define TEST_FSET_LINE_STR 4

/* Format used to display options, without colors and alignment. */
#define TEST_FSET_FORMAT                                                \
    "${__marked}|${__name}|${__type}|${__value2}|${__default_value}|"  \
    "${__parent_value}"

#define WEE_CHECK_LINE(__y, __text)                                     \
    str = line_text (__y);                                              \
    STRCMP_EQUAL(__text, str);                                          \
    free (str);

TEST_GROUP(FsetBuffer)
{
    struct t_config_file *config = NULL;
    struct t_config_section *section = NULL;

    /* Create an option in the test config file. */
    struct t_config_option *
    new_option (const char *name, const char *type, const char *string_values,
                int min, int max, const char *default_value,
                const char *value, int null_value_allowed)
    {
        struct t_config_option *ptr_option;

        ptr_option = config_file_new_option (
            config, section, name, type, "test option", string_values,
            min, max, default_value, value, null_value_allowed,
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
    open_fset (int num_options)
    {
        run_cmd_quiet ("/fset f:test_fset");
        CHECK(fset_buffer);
        LONGS_EQUAL(num_options, arraylist_size (fset_options));
    }

    /* Send text to the fset buffer (like if typed in input). */
    void
    input_fset (const char *text)
    {
        input_data (fset_buffer, text, NULL, 0, 0);
    }

    /* Set the format of options (number 1) used in the fset buffer. */
    void
    set_format (const char *format)
    {
        config_file_option_set (fset_config_format_option[0], format, 1);
        fset_buffer_refresh (0);
    }

    /*
     * Return the text of the line displayed at y in the fset buffer,
     * without colors, NULL if not found.
     *
     * Note: result must be freed after use.
     */
    char *
    line_text (int y)
    {
        struct t_gui_line *ptr_line;

        for (ptr_line = fset_buffer->own_lines->first_line; ptr_line;
             ptr_line = ptr_line->next_line)
        {
            if (ptr_line->data->y == y)
                return gui_color_decode (ptr_line->data->message, NULL);
        }
        return NULL;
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
        new_option ("bool", "boolean", NULL, 0, 0, "off", NULL, 0);
        new_option ("int", "integer", NULL, 0, 100, "10", NULL, 0);
        new_option ("str", "string", NULL, 0, 0, "value", NULL, 0);
        new_option ("col", "color", NULL, 0, 0, "blue", NULL, 0);
        new_option ("enum", "enum", "v1|v2|v3", 0, 0, "v2", NULL, 0);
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
 *   fset_buffer_fills_field
 */

TEST(FsetBuffer, FillsField)
{
    char field[16], field_spaces[16];

    /* Add spaces after the value. */
    strcpy (field, "abc");
    fset_buffer_fills_field (field, field_spaces, sizeof (field), 6, 1, 0);
    STRCMP_EQUAL("abc   ", field);
    STRCMP_EQUAL("      ", field_spaces);

    /* Insert spaces before the value. */
    strcpy (field, "abc");
    fset_buffer_fills_field (field, field_spaces, sizeof (field), 6, 0, 1);
    STRCMP_EQUAL("   abc", field);
    STRCMP_EQUAL("      ", field_spaces);

    /* No field with spaces. */
    strcpy (field, "abc");
    fset_buffer_fills_field (field, NULL, sizeof (field), 4, 1, 0);
    STRCMP_EQUAL("abc ", field);

    /* Value longer than max length: unchanged. */
    strcpy (field, "abcdef");
    fset_buffer_fills_field (field, field_spaces, sizeof (field), 3, 1, 0);
    STRCMP_EQUAL("abcdef", field);
    STRCMP_EQUAL("   ", field_spaces);

    /* Max length greater than the size of field. */
    strcpy (field, "abc");
    fset_buffer_fills_field (field, field_spaces, 8, 20, 1, 0);
    STRCMP_EQUAL("abc    ", field);
    STRCMP_EQUAL("       ", field_spaces);

    /* UTF-8 chars: spaces limited by the size of field. */
    strcpy (field, "ééé");
    fset_buffer_fills_field (field, field_spaces, 8, 7, 1, 0);
    STRCMP_EQUAL("ééé ", field);
    STRCMP_EQUAL("       ", field_spaces);
    strcpy (field, "ééé");
    fset_buffer_fills_field (field, field_spaces, 8, 7, 0, 0);
    STRCMP_EQUAL(" ééé", field);
}

/*
 * Test functions:
 *   fset_buffer_display_option_eval
 *   fset_buffer_display_option_predefined_format
 *   fset_buffer_display_option
 *   fset_buffer_get_last_y
 *   fset_buffer_refresh
 */

TEST(FsetBuffer, Display)
{
    char *str;

    LONGS_EQUAL(-1, fset_buffer_display_option_eval (NULL));
    LONGS_EQUAL(-1, fset_buffer_display_option_predefined_format (NULL));

    /* Option with a parent, value inherited. */
    new_option ("child << test_fset.sect.str", "string", NULL, 0, 0,
                NULL, NULL, 1);

    open_fset (TEST_FSET_NUM_OPTIONS + 1);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, fset_buffer_get_last_y (fset_buffer));

    /* Predefined format. */
    WEE_CHECK_LINE(0, "  test_fset.sect.bool   boolean  off");

    /* Evaluated format. */
    set_format (TEST_FSET_FORMAT);
    WEE_CHECK_LINE(0, " |test_fset.sect.bool|boolean|off|off|");
    WEE_CHECK_LINE(1, " |test_fset.sect.child|string|null -> value|null|"
                   "value");
    WEE_CHECK_LINE(2, " |test_fset.sect.col|color|blue|blue|");
    WEE_CHECK_LINE(3, " |test_fset.sect.enum|enum|v2|v2|");
    WEE_CHECK_LINE(4, " |test_fset.sect.int|integer|10|10|");
    WEE_CHECK_LINE(5, " |test_fset.sect.str|string|value|value|");

    /* Changed and marked options (selected line is 0). */
    run_cmd_quiet ("/set test_fset.sect.bool on");
    run_cmd_quiet ("/set test_fset.sect.int 50");
    run_cmd_quiet ("/fset -mark");
    input_fset ("$");
    WEE_CHECK_LINE(0, "*|test_fset.sect.bool|boolean|on|off|");
    WEE_CHECK_LINE(4, " |test_fset.sect.int|integer|50|10|");

    /* Evaluated format with the predefined format variables. */
    input_fset ("$$");
    set_format ("${marked} ${name} ${type} ${value2} ${parent_value}");
    WEE_CHECK_LINE(1, "  test_fset.sect.child string  null -> \"value\" "
                   "\"value\"");

    /* Back to predefined format. */
    set_format ("");
    WEE_CHECK_LINE(1, "  test_fset.sect.child  string   null -> \"value\"");

    /* Less options: lines after the last option are removed. */
    input_fset ("*.int");
    LONGS_EQUAL(1, arraylist_size (fset_options));
    WEE_CHECK_LINE(0, "  test_fset.sect.int  integer  50");
    WEE_CHECK_LINE(1, NULL);
    WEE_CHECK_LINE(5, NULL);
}

/*
 * Test functions:
 *   fset_buffer_input_cb
 */

TEST(FsetBuffer, InputCb)
{
    struct t_config_option *ptr_option;
    char *filename, str_command[4096];

    ptr_option = config_file_search_option (config, section, "bool");
    CHECK(ptr_option);

    open_fset (TEST_FSET_NUM_OPTIONS);

    /* Actions (single chars). */
    input_fset (">>");
    LONGS_EQUAL(TEST_FSET_LINE_STR, fset_buffer_selected_line);
    input_fset ("<<");
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);
    input_fset ("t");
    LONGS_EQUAL(1, CONFIG_BOOLEAN(ptr_option));
    input_fset ("r");
    LONGS_EQUAL(0, CONFIG_BOOLEAN(ptr_option));
    input_fset (",");
    LONGS_EQUAL(1, fset_option_count_marked);
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);

    /* Unmark all options and refresh. */
    input_fset ("$$");
    LONGS_EQUAL(0, fset_option_count_marked);
    input_fset ("$");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));

    /* Mark/unmark options matching a filter. */
    input_fset ("m:*n*");
    LONGS_EQUAL(2, fset_option_count_marked);
    input_fset ("u:*int");
    LONGS_EQUAL(1, fset_option_count_marked);
    input_fset ("$$");

    /* Sort. */
    input_fset ("s:-name");
    STRCMP_EQUAL("-name", CONFIG_STRING(fset_config_look_sort));
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);
    input_fset ("s:");
    STRCMP_EQUAL("~name", CONFIG_STRING(fset_config_look_sort));

    /* Export (without file name: nothing done). */
    input_fset ("w:");
    input_fset ("w-:");
    input_fset ("w+:");
    filename = string_eval_path_home ("${weechat_data_dir}/test_fset.txt",
                                      NULL, NULL, NULL);
    CHECK(filename);
    unlink (filename);
    snprintf (str_command, sizeof (str_command), "w:%s", filename);
    input_fset (str_command);
    LONGS_EQUAL(0, access (filename, F_OK));
    unlink (filename);
    snprintf (str_command, sizeof (str_command), "w-:%s", filename);
    input_fset (str_command);
    LONGS_EQUAL(0, access (filename, F_OK));
    unlink (filename);
    snprintf (str_command, sizeof (str_command), "w+:%s", filename);
    input_fset (str_command);
    LONGS_EQUAL(0, access (filename, F_OK));
    unlink (filename);
    free (filename);

    /* Filter (leading spaces are ignored). */
    input_fset ("   ");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
    input_fset ("  *.str");
    LONGS_EQUAL(1, arraylist_size (fset_options));
    STRCMP_EQUAL("*.str", fset_option_filter);

    /* Close buffer. */
    input_fset ("q");
    POINTERS_EQUAL(NULL, fset_buffer);
}

/*
 * Test functions:
 *   fset_buffer_set_keys
 */

TEST(FsetBuffer, SetKeys)
{
    open_fset (TEST_FSET_NUM_OPTIONS);
    CHECK(fset_buffer->keys_count > 0);

    run_cmd_quiet ("/set fset.look.use_keys off");
    LONGS_EQUAL(0, fset_buffer->keys_count);

    run_cmd_quiet ("/set fset.look.use_keys on");
    CHECK(fset_buffer->keys_count > 0);
}

/*
 * Test functions:
 *   fset_buffer_get_window_info
 *   fset_buffer_check_line_outside_window
 *   fset_buffer_window_scrolled_cb
 */

TEST(FsetBuffer, Window)
{
    struct t_gui_buffer *ptr_old_buffer;
    int old_chat_height;

    /* No fset buffer displayed: nothing done. */
    fset_buffer_check_line_outside_window ();

    ptr_old_buffer = gui_current_window->buffer;
    open_fset (TEST_FSET_NUM_OPTIONS);
    POINTERS_EQUAL(fset_buffer, gui_current_window->buffer);

    old_chat_height = gui_current_window->win_chat_height;
    gui_current_window->win_chat_height = 0;

    /* Chat area not displayed. */
    fset_buffer_check_line_outside_window ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_buffer_window_scrolled_cb (NULL, NULL, NULL, NULL,
                                                gui_current_window));
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);

    /* Chat area with 2 lines, selected line not displayed. */
    gui_current_window->win_chat_height = 2;
    fset_buffer_selected_line = TEST_FSET_LINE_STR;
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_buffer_window_scrolled_cb (NULL, NULL, NULL, NULL,
                                                gui_current_window));
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);

    /* Scroll to display the selected line. */
    fset_buffer_selected_line = TEST_FSET_LINE_STR;
    fset_buffer_check_line_outside_window ();
    CHECK(gui_current_window->scroll->start_line);
    LONGS_EQUAL(TEST_FSET_LINE_STR - 1,
                gui_current_window->scroll->start_line->data->y);
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_buffer_window_scrolled_cb (NULL, NULL, NULL, NULL,
                                                gui_current_window));
    LONGS_EQUAL(TEST_FSET_LINE_STR, fset_buffer_selected_line);

    /* Scroll back to the first line. */
    fset_buffer_selected_line = TEST_FSET_LINE_BOOL;
    fset_buffer_check_line_outside_window ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_buffer_window_scrolled_cb (NULL, NULL, NULL, NULL,
                                                gui_current_window));
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);

    gui_current_window->win_chat_height = old_chat_height;

    /* Another buffer in window: ignored. */
    gui_window_switch_to_buffer (gui_current_window, ptr_old_buffer, 0);
    fset_buffer_selected_line = TEST_FSET_LINE_STR;
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_buffer_window_scrolled_cb (NULL, NULL, NULL, NULL,
                                                gui_current_window));
    LONGS_EQUAL(TEST_FSET_LINE_STR, fset_buffer_selected_line);
}
