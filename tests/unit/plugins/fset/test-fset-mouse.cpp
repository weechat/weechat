/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fset mouse functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/fset/fset.h"
#include "src/plugins/fset/fset-buffer.h"
#include "src/plugins/fset/fset-mouse.h"
#include "src/plugins/fset/fset-option.h"

extern struct t_hashtable *fset_option_timer_options_changed;
extern struct t_hook *fset_option_timer_hook;

extern struct t_hashtable *fset_mouse_focus_cb (const void *pointer,
                                                void *data,
                                                struct t_hashtable *info);
extern int fset_mouse_get_distance_x (int x, int x2);
extern int fset_mouse_get_hashtable_int (struct t_hashtable *hashtable,
                                         const char *variable,
                                         int default_value);
extern void fset_mouse_get_coords (struct t_hashtable *hashtable,
                                   int *chat_line_x, int *chat_line_x2,
                                   int *y, int *y2,
                                   int *chat_line_y, int *chat_line_y2,
                                   int *option_index, int *option_index2);
extern int fset_mouse_hsignal_cb (const void *pointer, void *data,
                                  const char *signal,
                                  struct t_hashtable *hashtable);
}

/* Options of the test config file, sorted by name. */
#define TEST_FSET_NUM_OPTIONS 5
#define TEST_FSET_LINE_BOOL 0
#define TEST_FSET_LINE_COL 1
#define TEST_FSET_LINE_ENUM 2
#define TEST_FSET_LINE_INT 3
#define TEST_FSET_LINE_STR 4

TEST_GROUP(FsetMouse)
{
    struct t_config_file *config = NULL;
    struct t_config_section *section = NULL;
    struct t_config_option *opt_bool = NULL, *opt_int = NULL;
    struct t_config_option *opt_str = NULL, *opt_col = NULL;
    struct t_config_option *opt_enum = NULL;
    struct t_hashtable *hashtable = NULL;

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

    /* Set a pointer in the hashtable. */
    void
    set_pointer (const char *key, void *pointer)
    {
        char str_pointer[64];

        snprintf (str_pointer, sizeof (str_pointer),
                  "0x%lx", (unsigned long)pointer);
        hashtable_set (hashtable, key, str_pointer);
    }

    /*
     * Send a mouse hsignal on an option, with the key, the coordinates of
     * the line in chat area (x/x2 and y/y2), and the coordinates on screen
     * (y/y2).
     */
    void
    mouse_hsignal (int line, const char *key,
                   int chat_line_x, int chat_line_x2,
                   int chat_line_y, int chat_line_y2,
                   int y, int y2)
    {
        char str_value[64];

        hashtable_remove_all (hashtable);
        hashtable_set (hashtable, "_key", key);
        set_pointer ("fset_option", arraylist_get (fset_options, line));
        snprintf (str_value, sizeof (str_value), "%d", chat_line_x);
        hashtable_set (hashtable, "_chat_line_x", str_value);
        snprintf (str_value, sizeof (str_value), "%d", chat_line_x2);
        hashtable_set (hashtable, "_chat_line_x2", str_value);
        snprintf (str_value, sizeof (str_value), "%d", chat_line_y);
        hashtable_set (hashtable, "_chat_line_y", str_value);
        snprintf (str_value, sizeof (str_value), "%d", chat_line_y2);
        hashtable_set (hashtable, "_chat_line_y2", str_value);
        snprintf (str_value, sizeof (str_value), "%d", y);
        hashtable_set (hashtable, "_y", str_value);
        snprintf (str_value, sizeof (str_value), "%d", y2);
        hashtable_set (hashtable, "_y2", str_value);
        LONGS_EQUAL(WEECHAT_RC_OK,
                    fset_mouse_hsignal_cb (NULL, NULL, FSET_MOUSE_HSIGNAL,
                                           hashtable));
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
        hashtable = hashtable_new (32,
                                   WEECHAT_HASHTABLE_STRING,
                                   WEECHAT_HASHTABLE_STRING,
                                   NULL, NULL);
        CHECK(hashtable);
    }

    void teardown ()
    {
        hashtable_free (hashtable);
        hashtable = NULL;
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
 *   fset_mouse_focus_cb
 */

TEST(FsetMouse, FocusCb)
{
    struct t_fset_option *ptr_fset_option;
    char str_pointer[64];

    /* No fset buffer. */
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(0, hashtable->items_count);

    open_fset ();

    /* Missing or invalid buffer. */
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(0, hashtable->items_count);
    hashtable_set (hashtable, "_buffer", "xyz");
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(1, hashtable->items_count);
    set_pointer ("_buffer", gui_buffers);
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(1, hashtable->items_count);

    /* Missing or invalid line. */
    set_pointer ("_buffer", fset_buffer);
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(1, hashtable->items_count);
    hashtable_set (hashtable, "_chat_line_y", "abc");
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(2, hashtable->items_count);
    hashtable_set (hashtable, "_chat_line_y", "-1");
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(2, hashtable->items_count);
    hashtable_set (hashtable, "_chat_line_y", "5");
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    LONGS_EQUAL(2, hashtable->items_count);

    /* Line with an option. */
    hashtable_set (hashtable, "_chat_line_y", "3");
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    ptr_fset_option = (struct t_fset_option *)arraylist_get (
        fset_options, TEST_FSET_LINE_INT);
    snprintf (str_pointer, sizeof (str_pointer),
              "0x%lx", (unsigned long)ptr_fset_option);
    STRCMP_EQUAL(str_pointer,
                 (const char *)hashtable_get (hashtable, "fset_option"));
    STRCMP_EQUAL("3", (const char *)hashtable_get (hashtable,
                                                   "fset_option_index"));
    STRCMP_EQUAL("test_fset.sect.int",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_name"));
    STRCMP_EQUAL(NULL,
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_parent_name"));
    STRCMP_EQUAL("integer",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_type"));
    STRCMP_EQUAL("10",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_default_value"));
    STRCMP_EQUAL("10",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_value"));
    STRCMP_EQUAL(NULL,
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_parent_value"));
    STRCMP_EQUAL("0",
                 (const char *)hashtable_get (hashtable, "fset_option_min"));
    STRCMP_EQUAL("100",
                 (const char *)hashtable_get (hashtable, "fset_option_max"));
    STRCMP_EQUAL("test option",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_description"));
    STRCMP_EQUAL("",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_string_values"));
    STRCMP_EQUAL("0..100",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_allowed_values"));
    STRCMP_EQUAL("0",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_marked"));

    /* Marked enum option. */
    run_cmd_quiet ("/fset -go 2");
    run_cmd_quiet ("/fset -mark");
    hashtable_set (hashtable, "_chat_line_y", "2");
    POINTERS_EQUAL(hashtable, fset_mouse_focus_cb (NULL, NULL, hashtable));
    STRCMP_EQUAL("test_fset.sect.enum",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_name"));
    STRCMP_EQUAL("v1,v2,v3",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_string_values"));
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable,
                                              "fset_option_marked"));
}

/*
 * Test functions:
 *   fset_mouse_get_distance_x
 */

TEST(FsetMouse, GetDistanceX)
{
    LONGS_EQUAL(0, fset_mouse_get_distance_x (-1, 5));
    LONGS_EQUAL(0, fset_mouse_get_distance_x (5, -1));
    LONGS_EQUAL(1, fset_mouse_get_distance_x (0, 0));
    LONGS_EQUAL(1, fset_mouse_get_distance_x (0, 2));
    LONGS_EQUAL(1, fset_mouse_get_distance_x (0, 3));
    LONGS_EQUAL(3, fset_mouse_get_distance_x (0, 9));
    LONGS_EQUAL(3, fset_mouse_get_distance_x (9, 0));
    LONGS_EQUAL(1, fset_mouse_get_distance_x (2, 0));
}

/*
 * Test functions:
 *   fset_mouse_get_hashtable_int
 *   fset_mouse_get_coords
 */

TEST(FsetMouse, GetCoords)
{
    int chat_line_x, chat_line_x2, y, y2, chat_line_y, chat_line_y2;
    int option_index, option_index2;

    LONGS_EQUAL(-1, fset_mouse_get_hashtable_int (hashtable, "xxx", -1));
    hashtable_set (hashtable, "xxx", "abc");
    LONGS_EQUAL(-1, fset_mouse_get_hashtable_int (hashtable, "xxx", -1));
    hashtable_set (hashtable, "xxx", "42");
    LONGS_EQUAL(42, fset_mouse_get_hashtable_int (hashtable, "xxx", -1));
    hashtable_remove_all (hashtable);

    /* No coordinates. */
    fset_mouse_get_coords (hashtable,
                           &chat_line_x, &chat_line_x2,
                           &y, &y2,
                           &chat_line_y, &chat_line_y2,
                           &option_index, &option_index2);
    LONGS_EQUAL(-1, chat_line_x);
    LONGS_EQUAL(-1, chat_line_x2);
    LONGS_EQUAL(-1, y);
    LONGS_EQUAL(-1, y2);
    LONGS_EQUAL(-1, chat_line_y);
    LONGS_EQUAL(-1, chat_line_y2);
    LONGS_EQUAL(-1, option_index);
    LONGS_EQUAL(-1, option_index2);

    /* All coordinates, with 1 line and then 3 lines per option. */
    hashtable_set (hashtable, "_chat_line_x", "1");
    hashtable_set (hashtable, "_chat_line_x2", "2");
    hashtable_set (hashtable, "_y", "3");
    hashtable_set (hashtable, "_y2", "4");
    hashtable_set (hashtable, "_chat_line_y", "5");
    hashtable_set (hashtable, "_chat_line_y2", "7");
    fset_mouse_get_coords (hashtable,
                           &chat_line_x, &chat_line_x2,
                           &y, &y2,
                           &chat_line_y, &chat_line_y2,
                           &option_index, &option_index2);
    LONGS_EQUAL(1, chat_line_x);
    LONGS_EQUAL(2, chat_line_x2);
    LONGS_EQUAL(3, y);
    LONGS_EQUAL(4, y2);
    LONGS_EQUAL(5, chat_line_y);
    LONGS_EQUAL(7, chat_line_y2);
    LONGS_EQUAL(5, option_index);
    LONGS_EQUAL(7, option_index2);
    run_cmd_quiet ("/set fset.look.format_number 2");
    fset_mouse_get_coords (hashtable,
                           &chat_line_x, &chat_line_x2,
                           &y, &y2,
                           &chat_line_y, &chat_line_y2,
                           &option_index, &option_index2);
    LONGS_EQUAL(1, option_index);
    LONGS_EQUAL(2, option_index2);
}

/*
 * Test functions:
 *   fset_mouse_hsignal_cb
 */

TEST(FsetMouse, HsignalCb)
{
    /* No fset buffer. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_mouse_hsignal_cb (NULL, NULL, FSET_MOUSE_HSIGNAL,
                                       hashtable));

    open_fset ();

    /* Missing key or option, invalid option, invalid line. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_mouse_hsignal_cb (NULL, NULL, FSET_MOUSE_HSIGNAL,
                                       hashtable));
    hashtable_set (hashtable, "_key", "button2");
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_mouse_hsignal_cb (NULL, NULL, FSET_MOUSE_HSIGNAL,
                                       hashtable));
    hashtable_set (hashtable, "fset_option", "xyz");
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_mouse_hsignal_cb (NULL, NULL, FSET_MOUSE_HSIGNAL,
                                       hashtable));
    hashtable_set (hashtable, "fset_option", "0x0");
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_mouse_hsignal_cb (NULL, NULL, FSET_MOUSE_HSIGNAL,
                                       hashtable));
    mouse_hsignal (TEST_FSET_LINE_INT, "button2", 0, 0, -1, -1, 3, 3);
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);

    /* Click: toggle boolean, set other options. */
    mouse_hsignal (TEST_FSET_LINE_BOOL, "button2", 0, 0, 0, 0, 0, 0);
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);
    LONGS_EQUAL(1, CONFIG_BOOLEAN(opt_bool));
    mouse_hsignal (TEST_FSET_LINE_STR, "button2", 0, 0, 4, 4, 4, 4);
    LONGS_EQUAL(TEST_FSET_LINE_STR, fset_buffer_selected_line);
    STRCMP_EQUAL("/set test_fset.sect.str \"value\"",
                 fset_buffer->input_buffer);
    gui_buffer_set (fset_buffer, "input", "");

    /* Gesture left/right: add value or set/append (string). */
    mouse_hsignal (TEST_FSET_LINE_INT, "button2-gesture-left", 9, 0, 3, 3,
                   3, 3);
    LONGS_EQUAL(TEST_FSET_LINE_INT, fset_buffer_selected_line);
    LONGS_EQUAL(7, CONFIG_INTEGER(opt_int));
    mouse_hsignal (TEST_FSET_LINE_INT, "button2-gesture-right-long", 0, 30,
                   3, 3, 3, 3);
    LONGS_EQUAL(17, CONFIG_INTEGER(opt_int));
    mouse_hsignal (TEST_FSET_LINE_ENUM, "button2-gesture-right", 0, 1,
                   2, 2, 2, 2);
    LONGS_EQUAL(2, CONFIG_ENUM(opt_enum));
    mouse_hsignal (TEST_FSET_LINE_STR, "button2-gesture-left", 9, 0, 4, 4,
                   4, 4);
    STRCMP_EQUAL("/set test_fset.sect.str \"value\"",
                 fset_buffer->input_buffer);
    mouse_hsignal (TEST_FSET_LINE_STR, "button2-gesture-right", 0, 9, 4, 4,
                   4, 4);
    STRCMP_EQUAL("/set test_fset.sect.str \"value\"",
                 fset_buffer->input_buffer);
    gui_buffer_set (fset_buffer, "input", "");

    /* Drag: mark options between the two lines. */
    mouse_hsignal (TEST_FSET_LINE_COL, "button2", 0, 0, 1, 3, 1, 3);
    LONGS_EQUAL(3, fset_option_count_marked);
    LONGS_EQUAL(TEST_FSET_LINE_INT, fset_buffer_selected_line);

    /* Drag outside the options: until first line (up) or last line (down). */
    mouse_hsignal (TEST_FSET_LINE_COL, "button2", 0, 0, 1, -1, 5, 0);
    LONGS_EQUAL(3, fset_option_count_marked);
    LONGS_EQUAL(TEST_FSET_LINE_BOOL, fset_buffer_selected_line);
    mouse_hsignal (TEST_FSET_LINE_ENUM, "button2", 0, 0, 2, -1, 0, 5);
    LONGS_EQUAL(2, fset_option_count_marked);
    LONGS_EQUAL(TEST_FSET_LINE_STR, fset_buffer_selected_line);
    mouse_hsignal (TEST_FSET_LINE_ENUM, "button2", 0, 0, 2, 50, 0, 50);
    LONGS_EQUAL(3, fset_option_count_marked);
}
