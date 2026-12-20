/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test fset option functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/hook/hook-hdata.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/plugin.h"
#include "src/plugins/plugin-config.h"
#include "src/plugins/fset/fset.h"
#include "src/plugins/fset/fset-buffer.h"
#include "src/plugins/fset/fset-config.h"
#include "src/plugins/fset/fset-option.h"

extern struct t_hashtable *fset_option_timer_options_changed;
extern struct t_hook *fset_option_timer_hook;

extern void fset_option_set_value_string (struct t_config_option *option,
                                          enum t_fset_option_type type,
                                          void *value,
                                          int default_value,
                                          char **value_string);
extern int fset_option_string_match (const char *string, const char *mask);
extern void fset_option_add_option_in_hashtable (struct t_hashtable *hashtable,
                                                 struct t_fset_option *fset_option);
extern int fset_option_match_filter (struct t_fset_option *fset_option,
                                     const char *filter);
extern void fset_option_set_values (struct t_fset_option *fset_option,
                                    struct t_config_option *option);
extern void fset_option_set_max_length_fields_option (struct t_fset_option *fset_option);
extern void fset_option_init_max_length (struct t_fset_option_max_length *max_length);
extern struct t_fset_option *fset_option_alloc (struct t_config_option *option);
extern struct t_fset_option *fset_option_add (struct t_config_option *option);
extern int fset_option_compare_options_cb (void *data,
                                           struct t_arraylist *arraylist,
                                           void *pointer1, void *pointer2);
extern void fset_option_config_changed (const char *option_name);
extern int fset_option_config_timer_cb (const void *pointer, void *data,
                                        int remaining_calls);
}

#define TEST_FSET_NUM_OPTIONS 7

#define WEE_CHECK_HASHTABLE(__value, __key)                             \
    STRCMP_EQUAL(__value,                                               \
                 (const char *)hashtable_get (hashtable, __key));

TEST_GROUP(FsetOption)
{
    struct t_config_file *config;
    struct t_config_section *section;
    struct t_config_option *opt_bool, *opt_int, *opt_str, *opt_col;
    struct t_config_option *opt_enum, *opt_str_child, *opt_theme;

    /*
     * Create an option in the test config file.
     */

    struct t_config_option *
    new_option (const char *name, const char *type, const char *description,
                const char *string_values, int min, int max,
                const char *default_value, int null_value_allowed)
    {
        return config_file_new_option (
            config, section, name, type, description, string_values,
            min, max, default_value, NULL, null_value_allowed,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
    }

    /*
     * Fill the list of fset options with options of the test config file
     * (faster than function fset_option_get_options, which reads all
     * options of all config files).
     *
     * If "only_str" is 1, only the string option and its child are added.
     */

    void
    fill_options (int only_str)
    {
        struct t_config_option *options[] = {
            opt_str, opt_str_child, opt_bool, opt_int, opt_col, opt_enum,
            opt_theme, NULL,
        };
        struct t_fset_option *ptr_fset_option;
        int i;

        arraylist_clear (fset_options);
        for (i = 0; options[i] && (!only_str || (i < 2)); i++)
        {
            arraylist_add (fset_options, fset_option_alloc (options[i]));
        }
        for (i = 0; i < arraylist_size (fset_options); i++)
        {
            ptr_fset_option = (struct t_fset_option *)arraylist_get (
                fset_options, i);
            ptr_fset_option->index = i;
        }
        fset_option_set_max_length_fields_all ();
    }

    /*
     * Read the content of a file (must be freed after use).
     */

    char *
    read_file (const char *filename)
    {
        FILE *file;
        char *content;
        long size;

        file = fopen (filename, "r");
        if (!file)
            return NULL;
        fseek (file, 0, SEEK_END);
        size = ftell (file);
        fseek (file, 0, SEEK_SET);
        content = (char *)malloc (size + 1);
        if (content)
        {
            if (fread (content, 1, size, file) != (size_t)size)
                size = 0;
            content[size] = '\0';
        }
        fclose (file);
        return content;
    }

    /*
     * Write a file.
     */

    void
    write_file (const char *filename, const char *content)
    {
        FILE *file;

        file = fopen (filename, "w");
        if (!file)
            return;
        fputs (content, file);
        fclose (file);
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
        opt_bool = new_option ("bool", "boolean", "boolean option",
                               NULL, 0, 0, "off", 0);
        opt_int = new_option ("int", "integer", "integer option",
                              NULL, 0, 100, "10", 0);
        opt_str = new_option ("str", "string", "string option",
                              NULL, 0, 0, "value", 0);
        opt_col = new_option ("col", "color", "color option",
                              NULL, 0, 0, "blue", 0);
        opt_enum = new_option ("enum", "enum", "enum option",
                               "v1|v2|v3", 0, 0, "v2", 0);
        opt_str_child = new_option ("str_child << test_fset.sect.str",
                                    "string", "", NULL, 0, 0, NULL, 1);
        opt_theme = new_option ("theme", "string|themable", "themable option",
                                NULL, 0, 0, "x", 0);
        CHECK(opt_bool);
        CHECK(opt_int);
        CHECK(opt_str);
        CHECK(opt_col);
        CHECK(opt_enum);
        CHECK(opt_str_child);
        CHECK(opt_theme);
    }

    void teardown ()
    {
        if (fset_buffer)
            gui_buffer_close (fset_buffer);
        remove_timer ();
        arraylist_clear (fset_options);
        fset_option_count_marked = 0;
        fset_option_set_filter (NULL);
        fset_option_set_max_length_fields_all ();
        fset_buffer_selected_line = 0;
        config_file_free (config);
    }
};

/*
 * Test functions:
 *   fset_option_set_value_string
 */

TEST(FsetOption, SetValueString)
{
    char *value;
    int int_value;

    fset_option_set_value_string (opt_bool, FSET_OPTION_TYPE_BOOLEAN, NULL,
                                  0, &value);
    POINTERS_EQUAL(NULL, value);

    int_value = 1;
    fset_option_set_value_string (opt_bool, FSET_OPTION_TYPE_BOOLEAN,
                                  &int_value, 0, &value);
    STRCMP_EQUAL("on", value);
    free (value);
    int_value = 0;
    fset_option_set_value_string (opt_bool, FSET_OPTION_TYPE_BOOLEAN,
                                  &int_value, 0, &value);
    STRCMP_EQUAL("off", value);
    free (value);

    int_value = -42;
    fset_option_set_value_string (opt_int, FSET_OPTION_TYPE_INTEGER,
                                  &int_value, 0, &value);
    STRCMP_EQUAL("-42", value);
    free (value);

    config_file_option_set (opt_str, "new", 1);
    fset_option_set_value_string (opt_str, FSET_OPTION_TYPE_STRING,
                                  opt_str->value, 0, &value);
    STRCMP_EQUAL("new", value);
    free (value);
    fset_option_set_value_string (opt_str, FSET_OPTION_TYPE_STRING,
                                  opt_str->default_value, 1, &value);
    STRCMP_EQUAL("value", value);
    free (value);

    config_file_option_set (opt_col, "red", 1);
    fset_option_set_value_string (opt_col, FSET_OPTION_TYPE_COLOR,
                                  opt_col->value, 0, &value);
    STRCMP_EQUAL("red", value);
    free (value);
    fset_option_set_value_string (opt_col, FSET_OPTION_TYPE_COLOR,
                                  opt_col->default_value, 1, &value);
    STRCMP_EQUAL("blue", value);
    free (value);

    config_file_option_set (opt_enum, "v3", 1);
    fset_option_set_value_string (opt_enum, FSET_OPTION_TYPE_ENUM,
                                  opt_enum->value, 0, &value);
    STRCMP_EQUAL("v3", value);
    free (value);
    fset_option_set_value_string (opt_enum, FSET_OPTION_TYPE_ENUM,
                                  opt_enum->default_value, 1, &value);
    STRCMP_EQUAL("v2", value);
    free (value);

    /* Enum without string values. */
    fset_option_set_value_string (opt_int, FSET_OPTION_TYPE_ENUM,
                                  opt_int->value, 0, &value);
    STRCMP_EQUAL("", value);
    free (value);

    value = (char *)0x1;
    fset_option_set_value_string (opt_int, FSET_OPTION_NUM_TYPES,
                                  opt_int->value, 0, &value);
    POINTERS_EQUAL(0x1, value);
}

/*
 * Test functions:
 *   fset_option_alloc
 *   fset_option_set_values
 *   fset_option_free
 */

TEST(FsetOption, Alloc)
{
    struct t_fset_option *ptr_fset_option;

    ptr_fset_option = fset_option_alloc (opt_str);
    CHECK(ptr_fset_option);
    LONGS_EQUAL(0, ptr_fset_option->index);
    STRCMP_EQUAL("test_fset", ptr_fset_option->file);
    STRCMP_EQUAL("sect", ptr_fset_option->section);
    STRCMP_EQUAL("str", ptr_fset_option->option);
    STRCMP_EQUAL("test_fset.sect.str", ptr_fset_option->name);
    POINTERS_EQUAL(NULL, ptr_fset_option->parent_name);
    LONGS_EQUAL(FSET_OPTION_TYPE_STRING, ptr_fset_option->type);
    LONGS_EQUAL(0, ptr_fset_option->themable);
    STRCMP_EQUAL("value", ptr_fset_option->default_value);
    STRCMP_EQUAL("value", ptr_fset_option->value);
    POINTERS_EQUAL(NULL, ptr_fset_option->parent_value);
    STRCMP_EQUAL("0", ptr_fset_option->min);
    STRCMP_EQUAL("0", ptr_fset_option->max);
    STRCMP_EQUAL("string option", ptr_fset_option->description);
    STRCMP_EQUAL("", ptr_fset_option->string_values);
    STRCMP_EQUAL("any string", ptr_fset_option->allowed_values);
    LONGS_EQUAL(0, ptr_fset_option->marked);

    /* Values set again after a change. */
    config_file_option_set (opt_str, "new", 1);
    fset_option_set_values (ptr_fset_option, opt_str);
    STRCMP_EQUAL("value", ptr_fset_option->default_value);
    STRCMP_EQUAL("new", ptr_fset_option->value);
    fset_option_free (ptr_fset_option);

    /* Option with parent, null value. */
    ptr_fset_option = fset_option_alloc (opt_str_child);
    CHECK(ptr_fset_option);
    STRCMP_EQUAL("test_fset.sect.str_child", ptr_fset_option->name);
    STRCMP_EQUAL("test_fset.sect.str", ptr_fset_option->parent_name);
    POINTERS_EQUAL(NULL, ptr_fset_option->default_value);
    POINTERS_EQUAL(NULL, ptr_fset_option->value);
    STRCMP_EQUAL("new", ptr_fset_option->parent_value);
    STRCMP_EQUAL("", ptr_fset_option->description);
    fset_option_free (ptr_fset_option);

    ptr_fset_option = fset_option_alloc (opt_bool);
    CHECK(ptr_fset_option);
    LONGS_EQUAL(FSET_OPTION_TYPE_BOOLEAN, ptr_fset_option->type);
    STRCMP_EQUAL("off", ptr_fset_option->value);
    STRCMP_EQUAL("on,off", ptr_fset_option->allowed_values);
    fset_option_free (ptr_fset_option);

    ptr_fset_option = fset_option_alloc (opt_int);
    CHECK(ptr_fset_option);
    LONGS_EQUAL(FSET_OPTION_TYPE_INTEGER, ptr_fset_option->type);
    STRCMP_EQUAL("10", ptr_fset_option->value);
    STRCMP_EQUAL("0", ptr_fset_option->min);
    STRCMP_EQUAL("100", ptr_fset_option->max);
    STRCMP_EQUAL("0..100", ptr_fset_option->allowed_values);
    fset_option_free (ptr_fset_option);

    ptr_fset_option = fset_option_alloc (opt_col);
    CHECK(ptr_fset_option);
    LONGS_EQUAL(FSET_OPTION_TYPE_COLOR, ptr_fset_option->type);
    LONGS_EQUAL(1, ptr_fset_option->themable);
    STRCMP_EQUAL("blue", ptr_fset_option->value);
    STRCMP_EQUAL("any color", ptr_fset_option->allowed_values);
    fset_option_free (ptr_fset_option);

    ptr_fset_option = fset_option_alloc (opt_enum);
    CHECK(ptr_fset_option);
    LONGS_EQUAL(FSET_OPTION_TYPE_ENUM, ptr_fset_option->type);
    STRCMP_EQUAL("v2", ptr_fset_option->value);
    STRCMP_EQUAL("0", ptr_fset_option->min);
    STRCMP_EQUAL("2", ptr_fset_option->max);
    STRCMP_EQUAL("v1,v2,v3", ptr_fset_option->string_values);
    STRCMP_EQUAL("v1,v2,v3", ptr_fset_option->allowed_values);
    fset_option_free (ptr_fset_option);

    ptr_fset_option = fset_option_alloc (opt_theme);
    CHECK(ptr_fset_option);
    LONGS_EQUAL(FSET_OPTION_TYPE_STRING, ptr_fset_option->type);
    LONGS_EQUAL(1, ptr_fset_option->themable);
    fset_option_free (ptr_fset_option);

    fset_option_free (NULL);
}

/*
 * Test functions:
 *   fset_option_value_is_changed
 */

TEST(FsetOption, ValueIsChanged)
{
    struct t_fset_option fset_option;
    char str_a[8] = "a", str_a2[8] = "a", str_b[8] = "b";

    memset (&fset_option, 0, sizeof (fset_option));
    LONGS_EQUAL(0, fset_option_value_is_changed (&fset_option));
    fset_option.value = str_a;
    LONGS_EQUAL(1, fset_option_value_is_changed (&fset_option));
    fset_option.value = NULL;
    fset_option.default_value = str_a;
    LONGS_EQUAL(1, fset_option_value_is_changed (&fset_option));
    fset_option.value = str_a2;
    LONGS_EQUAL(0, fset_option_value_is_changed (&fset_option));
    fset_option.value = str_b;
    LONGS_EQUAL(1, fset_option_value_is_changed (&fset_option));
}

/*
 * Test functions:
 *   fset_option_string_match
 */

TEST(FsetOption, StringMatch)
{
    LONGS_EQUAL(0, fset_option_string_match ("weechat.look.test", ""));
    LONGS_EQUAL(1, fset_option_string_match ("weechat.look.test", "look"));
    LONGS_EQUAL(1, fset_option_string_match ("weechat.look.test", "LOOK"));
    LONGS_EQUAL(0, fset_option_string_match ("weechat.look.test", "color"));
    LONGS_EQUAL(1, fset_option_string_match ("weechat.look.test", "*test"));
    LONGS_EQUAL(1, fset_option_string_match ("weechat.look.test", "*LOOK*"));
    LONGS_EQUAL(0, fset_option_string_match ("weechat.look.test", "*look"));
    LONGS_EQUAL(0, fset_option_string_match ("weechat.look.test", "look*"));
}

/*
 * Test functions:
 *   fset_option_add_option_in_hashtable
 */

TEST(FsetOption, AddOptionInHashtable)
{
    struct t_hashtable *hashtable;
    struct t_fset_option *ptr_fset_option;

    hashtable = hashtable_new (128, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(hashtable);

    ptr_fset_option = fset_option_alloc (opt_str);
    CHECK(ptr_fset_option);
    fset_option_add_option_in_hashtable (hashtable, ptr_fset_option);
    WEE_CHECK_HASHTABLE("test_fset", "file");
    WEE_CHECK_HASHTABLE("sect", "section");
    WEE_CHECK_HASHTABLE("str", "option");
    WEE_CHECK_HASHTABLE("test_fset.sect.str", "name");
    WEE_CHECK_HASHTABLE(NULL, "parent_name");
    WEE_CHECK_HASHTABLE("string", "type");
    WEE_CHECK_HASHTABLE("string", "type_en");
    WEE_CHECK_HASHTABLE("str", "type_short");
    WEE_CHECK_HASHTABLE("s", "type_tiny");
    WEE_CHECK_HASHTABLE("value", "default_value");
    WEE_CHECK_HASHTABLE("value", "value");
    WEE_CHECK_HASHTABLE("\"value\"", "quoted_value");
    WEE_CHECK_HASHTABLE(NULL, "parent_value");
    WEE_CHECK_HASHTABLE("0", "min");
    WEE_CHECK_HASHTABLE("0", "max");
    WEE_CHECK_HASHTABLE("string option", "description");
    WEE_CHECK_HASHTABLE("string option", "description2");
    WEE_CHECK_HASHTABLE("string option", "description_en");
    WEE_CHECK_HASHTABLE("string option", "description_en2");
    WEE_CHECK_HASHTABLE("", "string_values");
    WEE_CHECK_HASHTABLE("any string", "allowed_values");
    WEE_CHECK_HASHTABLE("0", "default_value_undef");
    WEE_CHECK_HASHTABLE("0", "value_undef");
    WEE_CHECK_HASHTABLE("0", "value_changed");
    fset_option_free (ptr_fset_option);

    /* Null value, no description. */
    ptr_fset_option = fset_option_alloc (opt_str_child);
    CHECK(ptr_fset_option);
    fset_option_add_option_in_hashtable (hashtable, ptr_fset_option);
    WEE_CHECK_HASHTABLE("test_fset.sect.str", "parent_name");
    WEE_CHECK_HASHTABLE(NULL, "value");
    WEE_CHECK_HASHTABLE(NULL, "quoted_value");
    WEE_CHECK_HASHTABLE("value", "parent_value");
    WEE_CHECK_HASHTABLE("", "description");
    WEE_CHECK_HASHTABLE("(no description)", "description2");
    WEE_CHECK_HASHTABLE("", "description_en");
    WEE_CHECK_HASHTABLE("(no description)", "description_en2");
    WEE_CHECK_HASHTABLE("1", "default_value_undef");
    WEE_CHECK_HASHTABLE("1", "value_undef");
    WEE_CHECK_HASHTABLE("0", "value_changed");
    fset_option_free (ptr_fset_option);

    /* Value not quoted for other types. */
    config_file_option_set (opt_int, "20", 1);
    ptr_fset_option = fset_option_alloc (opt_int);
    CHECK(ptr_fset_option);
    fset_option_add_option_in_hashtable (hashtable, ptr_fset_option);
    WEE_CHECK_HASHTABLE("integer", "type");
    WEE_CHECK_HASHTABLE("int", "type_short");
    WEE_CHECK_HASHTABLE("i", "type_tiny");
    WEE_CHECK_HASHTABLE("20", "value");
    WEE_CHECK_HASHTABLE("20", "quoted_value");
    WEE_CHECK_HASHTABLE("1", "value_changed");
    fset_option_free (ptr_fset_option);

    hashtable_free (hashtable);
}

/*
 * Test functions:
 *   fset_option_match_filter
 */

TEST(FsetOption, MatchFilter)
{
    struct t_fset_option *fopt_int, *fopt_str, *fopt_child, *fopt_col;

    config_file_option_set (opt_int, "42", 1);
    fopt_int = fset_option_alloc (opt_int);
    fopt_str = fset_option_alloc (opt_str);
    fopt_child = fset_option_alloc (opt_str_child);
    fopt_col = fset_option_alloc (opt_col);
    CHECK(fopt_int);
    CHECK(fopt_str);
    CHECK(fopt_child);
    CHECK(fopt_col);

    /* No filter. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, NULL));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, ""));

    /* Evaluated condition. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "c:${value} == 42"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_str, "c:${value} == 42"));
    LONGS_EQUAL(1, fset_option_match_filter (
                    fopt_str, "c:${fset_option.option} == str"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_str, "c:"));

    /* Config file name. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "f:test_fset"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "f:TEST_FSET"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "f:test"));

    /* Type, themable. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "t:int"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "t:integer"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "t:str"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_str, "t:STRING"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "t:themable"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_col, "t:themable"));

    /* Changed values. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "d"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_str, "d"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "d:int"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "d:str"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_str, "d:str"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "d=4"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "d=5"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_str, "d=val"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "d==42"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "d==4"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_str, "d==value"));

    /* Help text. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "h=integer"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "h=string"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_child, "h=string"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "he=*OPTION"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "he=string"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_child, "he=string"));

    /* Value. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "==42"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "==4"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_child, "==null"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_str, "=VAL"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_str, "=*ue"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_str, "=xyz"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_child, "=nul"));

    /* Option name. */
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "sect.int"));
    LONGS_EQUAL(1, fset_option_match_filter (fopt_int, "*.INT"));
    LONGS_EQUAL(0, fset_option_match_filter (fopt_int, "str"));

    fset_option_free (fopt_int);
    fset_option_free (fopt_str);
    fset_option_free (fopt_child);
    fset_option_free (fopt_col);
}

/*
 * Test functions:
 *   fset_option_init_max_length
 *   fset_option_set_max_length_fields_option
 *   fset_option_set_max_length_fields_all
 */

TEST(FsetOption, MaxLength)
{
    struct t_fset_option *fopt_str, *fopt_child;

    fopt_str = fset_option_alloc (opt_str);
    fopt_child = fset_option_alloc (opt_str_child);
    CHECK(fopt_str);
    CHECK(fopt_child);

    fset_option_init_max_length (fset_option_max_length);
    LONGS_EQUAL(0, fset_option_max_length->name);
    LONGS_EQUAL(0, fset_option_max_length->value);

    fset_option_set_max_length_fields_option (fopt_str);
    LONGS_EQUAL(9, fset_option_max_length->file);
    LONGS_EQUAL(4, fset_option_max_length->section);
    LONGS_EQUAL(3, fset_option_max_length->option);
    LONGS_EQUAL(18, fset_option_max_length->name);
    LONGS_EQUAL(0, fset_option_max_length->parent_name);
    LONGS_EQUAL(6, fset_option_max_length->type);
    LONGS_EQUAL(6, fset_option_max_length->type_en);
    LONGS_EQUAL(3, fset_option_max_length->type_short);
    LONGS_EQUAL(1, fset_option_max_length->type_tiny);
    /* String with quotes. */
    LONGS_EQUAL(7, fset_option_max_length->default_value);
    LONGS_EQUAL(7, fset_option_max_length->value);
    LONGS_EQUAL(4, fset_option_max_length->parent_value);
    LONGS_EQUAL(7, fset_option_max_length->value2);
    LONGS_EQUAL(1, fset_option_max_length->min);
    LONGS_EQUAL(1, fset_option_max_length->max);
    LONGS_EQUAL(13, fset_option_max_length->description);
    LONGS_EQUAL(13, fset_option_max_length->description2);
    LONGS_EQUAL(13, fset_option_max_length->description_en);
    LONGS_EQUAL(13, fset_option_max_length->description_en2);
    LONGS_EQUAL(0, fset_option_max_length->string_values);
    LONGS_EQUAL(10, fset_option_max_length->allowed_values);
    LONGS_EQUAL(1, fset_option_max_length->marked);

    /* Null value: "null -> parent value" for value2. */
    fset_option_set_max_length_fields_option (fopt_child);
    LONGS_EQUAL(24, fset_option_max_length->name);
    LONGS_EQUAL(18, fset_option_max_length->parent_name);
    LONGS_EQUAL(7, fset_option_max_length->value);
    LONGS_EQUAL(7, fset_option_max_length->parent_value);
    LONGS_EQUAL(15, fset_option_max_length->value2);
    LONGS_EQUAL(16, fset_option_max_length->description2);
    LONGS_EQUAL(16, fset_option_max_length->description_en2);

    /* No options: all lengths are reset. */
    fset_option_set_max_length_fields_all ();
    LONGS_EQUAL(0, fset_option_max_length->name);
    LONGS_EQUAL(0, fset_option_max_length->value2);

    fset_option_free (fopt_str);
    fset_option_free (fopt_child);
}

/*
 * Test functions:
 *   fset_option_add
 */

TEST(FsetOption, Add)
{
    struct t_fset_option *ptr_fset_option;
    struct t_config_option *ptr_option_desc;

    ptr_fset_option = fset_option_add (opt_int);
    CHECK(ptr_fset_option);
    LONGS_EQUAL(18, fset_option_max_length->name);
    fset_option_free (ptr_fset_option);

    /* Option not matching filter. */
    fset_option_set_filter ("str");
    POINTERS_EQUAL(NULL, fset_option_add (opt_int));
    fset_option_set_filter (NULL);

    /* Plugin description: displayed only if option is enabled. */
    plugin_config_set_desc ("test_fset", "opt", "description");
    config_file_search_with_string ("plugins.desc.test_fset.opt", NULL, NULL,
                                    &ptr_option_desc, NULL);
    CHECK(ptr_option_desc);
    POINTERS_EQUAL(NULL, fset_option_add (ptr_option_desc));
    config_file_option_set (fset_config_look_show_plugins_desc, "on", 1);
    ptr_fset_option = fset_option_add (ptr_option_desc);
    CHECK(ptr_fset_option);
    fset_option_free (ptr_fset_option);
    config_file_option_reset (fset_config_look_show_plugins_desc, 1);
    config_file_option_free (ptr_option_desc, 1);
}

/*
 * Test functions:
 *   fset_option_compare_options_cb
 */

TEST(FsetOption, CompareOptionsCb)
{
    struct t_fset_option *fopt_bool, *fopt_int;

    fopt_bool = fset_option_alloc (opt_bool);
    fopt_int = fset_option_alloc (opt_int);
    CHECK(fopt_bool);
    CHECK(fopt_int);

    /* Default sort: "~name". */
    CHECK(fset_option_compare_options_cb (NULL, NULL, fopt_bool, fopt_int) < 0);
    CHECK(fset_option_compare_options_cb (NULL, NULL, fopt_int, fopt_bool) > 0);
    LONGS_EQUAL(1,
                fset_option_compare_options_cb (NULL, NULL,
                                                fopt_int, fopt_int));

    config_file_option_set (fset_config_look_sort, "-name", 1);
    CHECK(fset_option_compare_options_cb (NULL, NULL, fopt_bool, fopt_int) > 0);

    config_file_option_set (fset_config_look_sort, "-~type,name", 1);
    CHECK(fset_option_compare_options_cb (NULL, NULL, fopt_bool, fopt_int) > 0);

    config_file_option_set (fset_config_look_sort, "file,name", 1);
    CHECK(fset_option_compare_options_cb (NULL, NULL, fopt_bool, fopt_int) < 0);

    config_file_option_reset (fset_config_look_sort, 1);

    fset_option_free (fopt_bool);
    fset_option_free (fopt_int);
}

/*
 * Test functions:
 *   fset_option_get_options
 *   fset_option_set_filter
 *   fset_option_filter_options
 *   fset_option_valid
 *   fset_option_search_by_name
 */

TEST(FsetOption, GetOptions)
{
    struct t_fset_option *ptr_fset_option;
    int line;

    fset_option_set_filter ("*");
    POINTERS_EQUAL(NULL, fset_option_filter);

    /*
     * Options of the test config file, sorted by name
     * (selected line reset, marked options kept).
     */
    fill_options (0);
    ptr_fset_option = (struct t_fset_option *)arraylist_get (fset_options, 6);
    ptr_fset_option->marked = 1;
    fset_option_count_marked = 1;
    fset_buffer_selected_line = 3;
    fset_option_filter_options ("f:test_fset");
    STRCMP_EQUAL("f:test_fset", fset_option_filter);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
    LONGS_EQUAL(0, fset_buffer_selected_line);
    LONGS_EQUAL(24, fset_option_max_length->name);
    LONGS_EQUAL(1, fset_option_count_marked);
    ptr_fset_option = (struct t_fset_option *)arraylist_get (fset_options, 0);
    STRCMP_EQUAL("test_fset.sect.bool", ptr_fset_option->name);
    LONGS_EQUAL(0, ptr_fset_option->index);
    LONGS_EQUAL(0, ptr_fset_option->marked);
    ptr_fset_option = (struct t_fset_option *)arraylist_get (fset_options, 6);
    STRCMP_EQUAL("test_fset.sect.theme", ptr_fset_option->name);
    LONGS_EQUAL(6, ptr_fset_option->index);
    LONGS_EQUAL(1, ptr_fset_option->marked);

    /* Valid / search by name. */
    LONGS_EQUAL(0, fset_option_valid (NULL));
    LONGS_EQUAL(1, fset_option_valid (ptr_fset_option));
    LONGS_EQUAL(0, fset_option_valid ((struct t_fset_option *)0x1));
    POINTERS_EQUAL(NULL, fset_option_search_by_name (NULL, NULL));
    line = 0;
    POINTERS_EQUAL(NULL, fset_option_search_by_name (NULL, &line));
    LONGS_EQUAL(-1, line);
    POINTERS_EQUAL(NULL, fset_option_search_by_name ("xxx", &line));
    LONGS_EQUAL(-1, line);
    POINTERS_EQUAL(ptr_fset_option,
                   fset_option_search_by_name ("test_fset.sect.theme", &line));
    LONGS_EQUAL(6, line);
    POINTERS_EQUAL(ptr_fset_option,
                   fset_option_search_by_name ("test_fset.sect.theme", NULL));

    /* Selected line after the end, marked options lost with auto unmark. */
    fset_buffer_selected_line = 100;
    config_file_option_set (fset_config_look_auto_unmark, "on", 1);
    fset_option_get_options ();
    config_file_option_reset (fset_config_look_auto_unmark, 1);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS - 1, fset_buffer_selected_line);
    LONGS_EQUAL(0, fset_option_count_marked);
    ptr_fset_option = (struct t_fset_option *)arraylist_get (fset_options, 6);
    LONGS_EQUAL(0, ptr_fset_option->marked);
}

/*
 * Test functions:
 *   fset_option_toggle_value
 *   fset_option_add_value
 *   fset_option_reset_value
 *   fset_option_unset_value
 */

TEST(FsetOption, ChangeValue)
{
    struct t_fset_option *fopt_bool, *fopt_int, *fopt_str, *fopt_col;
    struct t_fset_option *fopt_enum;
    int color;

    fopt_bool = fset_option_alloc (opt_bool);
    fopt_int = fset_option_alloc (opt_int);
    fopt_str = fset_option_alloc (opt_str);
    fopt_col = fset_option_alloc (opt_col);
    fopt_enum = fset_option_alloc (opt_enum);

    /* Toggle: only for booleans. */
    fset_option_toggle_value (NULL, opt_bool);
    fset_option_toggle_value (fopt_bool, NULL);
    fset_option_toggle_value (fopt_int, opt_int);
    LONGS_EQUAL(10, CONFIG_INTEGER(opt_int));
    fset_option_toggle_value (fopt_bool, opt_bool);
    LONGS_EQUAL(1, CONFIG_BOOLEAN(opt_bool));
    fset_option_toggle_value (fopt_bool, opt_bool);
    LONGS_EQUAL(0, CONFIG_BOOLEAN(opt_bool));

    /* Add: only for integers, colors and enums. */
    fset_option_add_value (NULL, opt_int, 1);
    fset_option_add_value (fopt_int, NULL, 1);
    fset_option_add_value (fopt_bool, opt_bool, 1);
    LONGS_EQUAL(0, CONFIG_BOOLEAN(opt_bool));
    fset_option_add_value (fopt_str, opt_str, 1);
    STRCMP_EQUAL("value", CONFIG_STRING(opt_str));
    fset_option_add_value (fopt_int, opt_int, 5);
    LONGS_EQUAL(15, CONFIG_INTEGER(opt_int));
    fset_option_add_value (fopt_int, opt_int, -3);
    LONGS_EQUAL(12, CONFIG_INTEGER(opt_int));
    fset_option_add_value (fopt_int, opt_int, INT_MAX);
    LONGS_EQUAL(12, CONFIG_INTEGER(opt_int));
    fset_option_add_value (fopt_int, opt_int, INT_MIN);
    LONGS_EQUAL(12, CONFIG_INTEGER(opt_int));
    fset_option_add_value (fopt_enum, opt_enum, 1);
    LONGS_EQUAL(2, CONFIG_ENUM(opt_enum));
    color = CONFIG_COLOR(opt_col);
    fset_option_add_value (fopt_col, opt_col, 1);
    CHECK(CONFIG_COLOR(opt_col) != color);
    color = CONFIG_COLOR(opt_col);
    fset_option_add_value (fopt_col, opt_col, INT_MIN);
    LONGS_EQUAL(color, CONFIG_COLOR(opt_col));

    /* Reset. */
    fset_option_reset_value (fopt_int, NULL);
    LONGS_EQUAL(12, CONFIG_INTEGER(opt_int));
    fset_option_reset_value (fopt_int, opt_int);
    LONGS_EQUAL(10, CONFIG_INTEGER(opt_int));

    /* Unset (option reset: it can not be removed). */
    config_file_option_set (opt_int, "50", 1);
    fset_option_unset_value (fopt_int, NULL);
    LONGS_EQUAL(50, CONFIG_INTEGER(opt_int));
    fset_option_unset_value (fopt_int, opt_int);
    LONGS_EQUAL(10, CONFIG_INTEGER(opt_int));

    fset_option_free (fopt_bool);
    fset_option_free (fopt_int);
    fset_option_free (fopt_str);
    fset_option_free (fopt_col);
    fset_option_free (fopt_enum);
}

/*
 * Test functions:
 *   fset_option_set
 */

TEST(FsetOption, Set)
{
    struct t_fset_option *fopt_int, *fopt_str, *fopt_child;
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, "test_fset", NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);
    fopt_int = fset_option_alloc (opt_int);
    fopt_str = fset_option_alloc (opt_str);
    fopt_child = fset_option_alloc (opt_str_child);

    fset_option_set (NULL, opt_str, buffer, 0);
    STRCMP_EQUAL("", buffer->input_buffer);

    /* String: value with quotes. */
    fset_option_set (fopt_str, opt_str, buffer, 0);
    STRCMP_EQUAL("/set test_fset.sect.str \"value\"", buffer->input_buffer);
    LONGS_EQUAL(25, buffer->input_buffer_pos);
    fset_option_set (fopt_str, opt_str, buffer, 1);
    STRCMP_EQUAL("/set test_fset.sect.str \"value\"", buffer->input_buffer);
    LONGS_EQUAL(30, buffer->input_buffer_pos);
    fset_option_set (fopt_str, opt_str, buffer, -1);
    STRCMP_EQUAL("/set test_fset.sect.str \"\"", buffer->input_buffer);
    LONGS_EQUAL(25, buffer->input_buffer_pos);

    /* Null value. */
    fset_option_set (fopt_child, opt_str_child, buffer, 1);
    STRCMP_EQUAL("/set test_fset.sect.str_child \"\"", buffer->input_buffer);
    LONGS_EQUAL(31, buffer->input_buffer_pos);

    /* Integer, with /mute. */
    config_file_option_set (fset_config_look_use_mute, "on", 1);
    fset_option_set (fopt_int, opt_int, buffer, 0);
    STRCMP_EQUAL("/mute /set test_fset.sect.int 10", buffer->input_buffer);
    LONGS_EQUAL(30, buffer->input_buffer_pos);
    fset_option_set (fopt_int, opt_int, buffer, 1);
    LONGS_EQUAL(32, buffer->input_buffer_pos);
    config_file_option_reset (fset_config_look_use_mute, 1);

    fset_option_free (fopt_int);
    fset_option_free (fopt_str);
    fset_option_free (fopt_child);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   fset_option_toggle_mark
 *   fset_option_mark_options_matching_filter
 *   fset_option_unmark_all
 */

TEST(FsetOption, Mark)
{
    struct t_fset_option *fopt_int, *fopt_str, *fopt_child;

    fset_buffer_open ();
    CHECK(fset_buffer);
    fill_options (0);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
    fopt_int = fset_option_search_by_name ("test_fset.sect.int", NULL);
    fopt_str = fset_option_search_by_name ("test_fset.sect.str", NULL);
    fopt_child = fset_option_search_by_name ("test_fset.sect.str_child",
                                             NULL);
    CHECK(fopt_int);
    CHECK(fopt_str);
    CHECK(fopt_child);

    fset_option_toggle_mark (NULL, NULL);
    LONGS_EQUAL(0, fset_option_count_marked);
    fset_option_toggle_mark (fopt_int, NULL);
    LONGS_EQUAL(1, fopt_int->marked);
    LONGS_EQUAL(1, fset_option_count_marked);
    fset_option_toggle_mark (fopt_int, NULL);
    LONGS_EQUAL(0, fopt_int->marked);
    LONGS_EQUAL(0, fset_option_count_marked);

    fset_option_mark_options_matching_filter ("str", 1);
    LONGS_EQUAL(1, fopt_str->marked);
    LONGS_EQUAL(1, fopt_child->marked);
    LONGS_EQUAL(0, fopt_int->marked);
    LONGS_EQUAL(2, fset_option_count_marked);
    /* Already marked. */
    fset_option_mark_options_matching_filter ("str", 1);
    LONGS_EQUAL(2, fset_option_count_marked);

    fset_option_mark_options_matching_filter ("child", 0);
    LONGS_EQUAL(1, fopt_str->marked);
    LONGS_EQUAL(0, fopt_child->marked);
    LONGS_EQUAL(1, fset_option_count_marked);
    /* Already unmarked. */
    fset_option_mark_options_matching_filter ("child", 0);
    LONGS_EQUAL(1, fset_option_count_marked);

    fset_option_toggle_mark (fopt_int, NULL);
    LONGS_EQUAL(2, fset_option_count_marked);
    fset_option_unmark_all ();
    LONGS_EQUAL(0, fopt_str->marked);
    LONGS_EQUAL(0, fopt_int->marked);
    LONGS_EQUAL(0, fset_option_count_marked);
    fset_option_unmark_all ();
    LONGS_EQUAL(0, fset_option_count_marked);
}

/*
 * Test functions:
 *   fset_option_export
 *   fset_option_import
 */

TEST(FsetOption, ExportImport)
{
    char *filename[4], *content, str_path[256], *long_value, *long_line;
    char *data_dir;
    int i;

    /*
     * A different file is used for each write: rewriting a file (truncated)
     * then removing it is slow on some filesystems.
     */
    for (i = 0; i < 4; i++)
    {
        snprintf (str_path, sizeof (str_path),
                  "${weechat_data_dir}/test_fset%d.txt", i);
        filename[i] = string_eval_path_home (str_path, NULL, NULL, NULL);
        CHECK(filename[i]);
    }

    fill_options (0);

    /* Export with an invalid filename. */
    LONGS_EQUAL(0, fset_option_export ("/test_fset_xxx/file.txt", 0));

    /* Export without help. */
    LONGS_EQUAL(1, fset_option_export (filename[0], 0));
    content = read_file (filename[0]);
    STRCMP_EQUAL("/set test_fset.sect.bool off\n"
                 "/set test_fset.sect.col blue\n"
                 "/set test_fset.sect.enum v2\n"
                 "/set test_fset.sect.int 10\n"
                 "/set test_fset.sect.str \"value\"\n"
                 "/unset test_fset.sect.str_child\n"
                 "/set test_fset.sect.theme \"x\"\n",
                 content);
    free (content);

    /* Export with help. */
    fill_options (1);
    LONGS_EQUAL(1, fset_option_export (filename[1], 1));
    content = read_file (filename[1]);
    STRCMP_EQUAL("# string option\n"
                 "/set test_fset.sect.str \"value\"\n"
                 "\n"
                 "# (no description)\n"
                 "/unset test_fset.sect.str_child\n",
                 content);
    free (content);

    /* Import. */
    LONGS_EQUAL(-1, fset_option_import ("/test_fset_xxx/file.txt"));
    write_file (filename[2],
                "# comment\n"
                "/mute /set test_fset.sect.int 42\n"
                "text\n"
                "\n"
                "/mute /set test_fset.sect.str \"imported\"\r\n");
    LONGS_EQUAL(2, fset_option_import (filename[2]));
    LONGS_EQUAL(42, CONFIG_INTEGER(opt_int));
    STRCMP_EQUAL("imported", CONFIG_STRING(opt_str));

    /*
     * Import of a line longer than 4 KB: it is read entirely, so only one
     * command is executed (when the line was cut, the end of the value was
     * executed as another command: "/mute /set test_fset.sect.int 99aaa...",
     * which fails because the integer is invalid, so only the count of
     * commands and the string value detect the problem).
     */
    long_value = (char *)malloc (5000 + 1);
    CHECK(long_value);
    memset (long_value, 'a', 5000);
    long_value[5000] = '\0';
    memcpy (long_value + 4094 - strlen ("/mute /set test_fset.sect.str \""),
            "/mute /set test_fset.sect.int 99",
            strlen ("/mute /set test_fset.sect.int 99"));
    long_line = (char *)malloc (5000 + 64);
    CHECK(long_line);
    snprintf (long_line, 5000 + 64,
              "/mute /set test_fset.sect.str \"%s\"\n", long_value);
    write_file (filename[3], long_line);
    LONGS_EQUAL(1, fset_option_import (filename[3]));
    LONGS_EQUAL(42, CONFIG_INTEGER(opt_int));
    STRCMP_EQUAL(long_value, CONFIG_STRING(opt_str));
    free (long_line);
    free (long_value);

    /* Import of a directory: read error. */
    data_dir = string_eval_path_home ("${weechat_data_dir}", NULL, NULL, NULL);
    CHECK(data_dir);
    LONGS_EQUAL(-1, fset_option_import (data_dir));
    free (data_dir);

    for (i = 0; i < 4; i++)
    {
        unlink (filename[i]);
        free (filename[i]);
    }
}

/*
 * Test functions:
 *   fset_option_config_changed
 */

TEST(FsetOption, ConfigChanged)
{
    struct t_fset_option *ptr_fset_option;
    struct t_config_option *ptr_option;

    /* No fset buffer: nothing is done. */
    fset_option_config_changed ("test_fset.sect.int");
    LONGS_EQUAL(0, arraylist_size (fset_options));

    fset_buffer_open ();
    CHECK(fset_buffer);
    fset_option_set_filter ("f:test_fset");
    fill_options (0);

    /* Value changed. */
    config_file_option_set (opt_int, "50", 1);
    remove_timer ();
    fset_option_config_changed ("test_fset.sect.int");
    ptr_fset_option = fset_option_search_by_name ("test_fset.sect.int", NULL);
    CHECK(ptr_fset_option);
    STRCMP_EQUAL("50", ptr_fset_option->value);

    /* Parent value changed: child option updated. */
    config_file_option_set (opt_str, "parent", 1);
    remove_timer ();
    fset_option_config_changed ("test_fset.sect.str");
    ptr_fset_option = fset_option_search_by_name ("test_fset.sect.str_child",
                                                  NULL);
    CHECK(ptr_fset_option);
    STRCMP_EQUAL("parent", ptr_fset_option->parent_value);

    /* Unknown option, no option. */
    fset_option_config_changed ("test_fset.sect.xxx");
    fset_option_config_changed (NULL);
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));

    /* Option added after the selected one. */
    fset_buffer_selected_line = 0;
    ptr_option = new_option ("a", "integer", "", NULL, 0, 10, "1", 0);
    CHECK(ptr_option);
    remove_timer ();
    fset_option_config_changed ("test_fset.sect.a");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS + 1, arraylist_size (fset_options));
    LONGS_EQUAL(1, fset_buffer_selected_line);

    /* Option removed before the selected one. */
    config_file_option_free (ptr_option, 1);
    remove_timer ();
    fset_option_config_changed ("test_fset.sect.a");
    LONGS_EQUAL(TEST_FSET_NUM_OPTIONS, arraylist_size (fset_options));
    LONGS_EQUAL(0, fset_buffer_selected_line);

    /* Option added, not matching filter. */
    fset_option_set_filter ("test_fset.sect.str");
    fill_options (1);
    ptr_option = new_option ("a", "integer", "", NULL, 0, 10, "1", 0);
    CHECK(ptr_option);
    remove_timer ();
    fset_option_config_changed ("test_fset.sect.a");
    LONGS_EQUAL(2, arraylist_size (fset_options));
    config_file_option_free (ptr_option, 1);
}

/*
 * Test functions:
 *   fset_option_config_cb
 *   fset_option_config_timer_cb
 *   fset_option_timer_option_changed_cb
 */

TEST(FsetOption, ConfigCb)
{
    struct t_fset_option *ptr_fset_option;
    char str_option[64];
    int i;

    /* No fset buffer: nothing is done. */
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_option_config_cb (NULL, NULL, "test_fset.sect.int",
                                       "20"));
    POINTERS_EQUAL(NULL, fset_option_timer_hook);

    fset_buffer_open ();
    CHECK(fset_buffer);
    fset_option_set_filter ("f:test_fset");
    fill_options (0);

    /* Option not refreshed automatically. */
    config_file_option_set (fset_config_look_auto_refresh, "*,!test_fset.*", 1);
    remove_timer ();
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_option_config_cb (NULL, NULL, "test_fset.sect.int",
                                       "20"));
    POINTERS_EQUAL(NULL, fset_option_timer_hook);
    config_file_option_reset (fset_config_look_auto_refresh, 1);
    remove_timer ();

    /* Option changed: timer added, then options refreshed by the timer. */
    CONFIG_INTEGER(opt_int) = 20;
    LONGS_EQUAL(WEECHAT_RC_OK,
                fset_option_config_cb (NULL, NULL, "test_fset.sect.int",
                                       "20"));
    CHECK(fset_option_timer_hook);
    LONGS_EQUAL(1, hashtable_get_integer (fset_option_timer_options_changed,
                                          "items_count"));
    unhook (fset_option_timer_hook);
    LONGS_EQUAL(WEECHAT_RC_OK, fset_option_config_timer_cb (NULL, NULL, 0));
    POINTERS_EQUAL(NULL, fset_option_timer_hook);
    LONGS_EQUAL(0, hashtable_get_integer (fset_option_timer_options_changed,
                                          "items_count"));
    ptr_fset_option = fset_option_search_by_name ("test_fset.sect.int", NULL);
    CHECK(ptr_fset_option);
    STRCMP_EQUAL("20", ptr_fset_option->value);

    /* Too many options changed: all options are reloaded. */
    for (i = 0; i < FSET_OPTION_TIMER_MAX_OPTIONS_CHANGED + 1; i++)
    {
        snprintf (str_option, sizeof (str_option), "test_fset.sect.x%d", i);
        LONGS_EQUAL(WEECHAT_RC_OK,
                    fset_option_config_cb (NULL, NULL, str_option, "1"));
    }
    LONGS_EQUAL(FSET_OPTION_TIMER_MAX_OPTIONS_CHANGED,
                hashtable_get_integer (fset_option_timer_options_changed,
                                       "items_count"));
    CONFIG_INTEGER(opt_int) = 30;
    unhook (fset_option_timer_hook);
    LONGS_EQUAL(WEECHAT_RC_OK, fset_option_config_timer_cb (NULL, NULL, 0));
    POINTERS_EQUAL(NULL, fset_option_timer_hook);
    ptr_fset_option = fset_option_search_by_name ("test_fset.sect.int", NULL);
    CHECK(ptr_fset_option);
    STRCMP_EQUAL("30", ptr_fset_option->value);
}

/*
 * Test functions:
 *   fset_option_hdata_option_cb
 *   fset_option_add_to_infolist
 *   fset_option_print_log
 */

TEST(FsetOption, HdataInfolistPrintLog)
{
    struct t_fset_option *ptr_fset_option;
    struct t_hdata *ptr_hdata;
    struct t_infolist *infolist;

    fill_options (0);
    ptr_fset_option = fset_option_search_by_name ("test_fset.sect.enum", NULL);
    CHECK(ptr_fset_option);

    /* Hdata. */
    ptr_hdata = hook_hdata_get (NULL, "fset_option");
    CHECK(ptr_hdata);
    POINTERS_EQUAL(fset_hdata_fset_option, ptr_hdata);
    STRCMP_EQUAL("test_fset.sect.enum",
                 hdata_string (ptr_hdata, ptr_fset_option, "name"));
    LONGS_EQUAL(FSET_OPTION_TYPE_ENUM,
                hdata_integer (ptr_hdata, ptr_fset_option, "type"));
    STRCMP_EQUAL("v1,v2,v3",
                 hdata_string (ptr_hdata, ptr_fset_option, "string_values"));

    /* Infolist. */
    LONGS_EQUAL(0, fset_option_add_to_infolist (NULL, ptr_fset_option));
    infolist = infolist_new (NULL);
    CHECK(infolist);
    LONGS_EQUAL(0, fset_option_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(1, fset_option_add_to_infolist (infolist, ptr_fset_option));
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(ptr_fset_option->index,
                infolist_integer (infolist, "index"));
    STRCMP_EQUAL("test_fset", infolist_string (infolist, "file"));
    STRCMP_EQUAL("sect", infolist_string (infolist, "section"));
    STRCMP_EQUAL("enum", infolist_string (infolist, "option"));
    STRCMP_EQUAL("test_fset.sect.enum", infolist_string (infolist, "name"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "parent_name"));
    STRCMP_EQUAL("enum", infolist_string (infolist, "type"));
    STRCMP_EQUAL("enum", infolist_string (infolist, "type_en"));
    LONGS_EQUAL(0, infolist_integer (infolist, "themable"));
    STRCMP_EQUAL("v2", infolist_string (infolist, "default_value"));
    STRCMP_EQUAL("v2", infolist_string (infolist, "value"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "parent_value"));
    STRCMP_EQUAL("0", infolist_string (infolist, "min"));
    STRCMP_EQUAL("2", infolist_string (infolist, "max"));
    STRCMP_EQUAL("enum option", infolist_string (infolist, "description"));
    STRCMP_EQUAL("enum option", infolist_string (infolist, "description_en"));
    STRCMP_EQUAL("v1,v2,v3", infolist_string (infolist, "string_values"));
    STRCMP_EQUAL("v1,v2,v3", infolist_string (infolist, "allowed_values"));
    LONGS_EQUAL(0, infolist_integer (infolist, "marked"));
    infolist_free (infolist);

    /* Print log. */
    fset_option_print_log ();
}
