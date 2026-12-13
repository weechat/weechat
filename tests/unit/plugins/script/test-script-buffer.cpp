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
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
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
extern void script_repo_set_max_length_field (const char *field, int length);
extern void script_buffer_display_line_script (int line,
                                               struct t_script_repo *script);
}

struct t_script_repo *test_script_buffer_script = NULL;
struct t_hashtable *test_script_buffer_max_length = NULL;

/*
 * Return the message of the first line in script buffer, without colors.
 *
 * Note: result must be freed after use.
 */

char *
test_script_buffer_line_no_color ()
{
    struct t_gui_line *ptr_line;

    ptr_line = script_buffer->own_lines->first_line;
    if (!ptr_line)
        return NULL;
    return gui_color_decode (ptr_line->data->message, NULL);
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
            test_script_buffer_max_length = script_repo_max_length_field;
        }

        test_script_buffer_script = script_repo_alloc ();
        test_script_buffer_script->name = strdup ("test");
        test_script_buffer_script->author = strdup ("alice");
        test_script_buffer_script->description = strdup ("Test script");
    }

    void teardown ()
    {
        script_repo_free (test_script_buffer_script);
        test_script_buffer_script = NULL;

        if (test_script_buffer_max_length)
        {
            hashtable_free (test_script_buffer_max_length);
            script_repo_max_length_field = NULL;
            test_script_buffer_max_length = NULL;
        }
        else
        {
            hashtable_remove (script_repo_max_length_field, "a");
        }

        gui_buffer_close (script_buffer);

        config_file_option_reset (script_config_look_columns, 1);
    }
};

/*
 * Test functions:
 *   script_buffer_display_line_script
 */

TEST(ScriptBuffer, DisplayLineScript)
{
    char *line, *expected, *columns;
    int length;

    /* Columns with author and description. */
    config_file_option_set (script_config_look_columns, "%a|%d", 1);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color ();
    STRCMP_EQUAL("alice|Test script", line);
    free (line);

    /* Author padded to the max length of the field. */
    script_repo_set_max_length_field ("a", 8);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color ();
    STRCMP_EQUAL("alice   |Test script", line);
    free (line);

    /* Long padding (more than the size of an item). */
    script_repo_set_max_length_field ("a", 3000);
    script_buffer_display_line_script (0, test_script_buffer_script);
    line = test_script_buffer_line_no_color ();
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
    line = test_script_buffer_line_no_color ();
    STRCMP_EQUAL(columns, line);
    free (line);
    free (columns);
}
