/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test buffer functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-input.h"
#include "src/core/core-list.h"
#include "src/core/core-secure-buffer.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-completion.h"
#include "src/gui/gui-hotlist.h"
#include "src/gui/gui-key.h"
#include "src/gui/gui-layout.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-nicklist.h"
#include "src/gui/gui-window.h"
#include "src/plugins/plugin.h"

extern int gui_buffer_can_be_displayed (struct t_gui_buffer *buffer);
extern struct t_gui_buffer *gui_buffer_search_other (
    struct t_gui_buffer *buffer);
extern struct t_gui_buffer *gui_buffer_find_pos (struct t_gui_buffer *buffer);
extern void gui_buffer_local_var_remove_all (struct t_gui_buffer *buffer);
extern int gui_buffer_notify_get (struct t_gui_buffer *buffer);
extern int gui_buffer_user_input_cb (const void *pointer, void *data,
                                     struct t_gui_buffer *buffer,
                                     const char *input_data);
extern int gui_buffer_user_close_cb (const void *pointer, void *data,
                                     struct t_gui_buffer *buffer);
extern struct t_gui_hotlist *gui_hotlist_search (struct t_gui_hotlist *hotlist,
                                                 struct t_gui_buffer *buffer);
extern int gui_buffer_move_depth;
extern struct t_gui_buffer *gui_color_buffer;
}

#define TEST_BUFFER_NAME "test"
#define TEST_BUFFER_NAME2 "test2"

char signal_buffer_user_input[256];
int signal_buffer_user_closing = 0;
int signal_buffer_notify_changed_count = 0;
struct t_gui_buffer *signal_buffer_notify_changed_buffer = NULL;
char signal_buffer_notify_changed_value[32];
int signal_buffer_day_change_changed_count = 0;
struct t_gui_buffer *signal_buffer_day_change_changed_buffer = NULL;
int signal_buffer_moved_count = 0;
struct t_gui_buffer *signal_buffer_moved_buffers[64];
int signal_buffer_moved_numbers[64];
int signal_buffer_moved_action = 0;
struct t_gui_buffer *signal_buffer_moved_action_buffer1 = NULL;
struct t_gui_buffer *signal_buffer_moved_action_buffer2 = NULL;
struct t_gui_buffer *signal_buffer_moved_new_buffer = NULL;

#define SIGNAL_BUFFER_MOVED_ACTION_MOVE_NEW 1
#define SIGNAL_BUFFER_MOVED_ACTION_CLOSE    2
#define SIGNAL_BUFFER_MOVED_ACTION_UNMERGE  3
#define SIGNAL_BUFFER_MOVED_ACTION_SWAP     4

/*
 * Check signals "buffer_moved" received: for each valid buffer (except the
 * one with index "no_signal_index"), the last signal received has its
 * current number (if no signal was received, the number must be the initial
 * one); no signal is received for the buffer with index "no_signal_index"
 * (if >= 0) and for the new buffer created by the callback.
 *
 * Argument "context" is displayed if a check fails.
 */

void
test_gui_buffer_check_signal_moved (const char *context,
                                    struct t_gui_buffer **buffers,
                                    int *initial_numbers, int count,
                                    int no_signal_index)
{
    int i, j, number;

    CHECK_TEXT(signal_buffer_moved_count <= 64, context);
    LONGS_EQUAL_TEXT(0, gui_buffer_move_depth, context);

    for (i = 0; i < count; i++)
    {
        if (!gui_buffer_valid (buffers[i]))
            continue;
        number = initial_numbers[i];
        for (j = 0; j < signal_buffer_moved_count; j++)
        {
            if (signal_buffer_moved_buffers[j] == buffers[i])
            {
                CHECK_TEXT(i != no_signal_index, context);
                number = signal_buffer_moved_numbers[j];
            }
        }
        if (i != no_signal_index)
            LONGS_EQUAL_TEXT(buffers[i]->number, number, context);
    }

    if (signal_buffer_moved_new_buffer)
    {
        for (j = 0; j < signal_buffer_moved_count; j++)
        {
            CHECK_TEXT(signal_buffer_moved_buffers[j]
                       != signal_buffer_moved_new_buffer,
                       context);
        }
    }
}

TEST_GROUP(GuiBuffer)
{
    static int signal_buffer_user_input_cb (const void *pointer, void *data,
                                            const char *signal,
                                            const char *type_data,
                                            void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;

        if (signal_data)
        {
            snprintf (signal_buffer_user_input,
                      sizeof (signal_buffer_user_input),
                      "%s",
                      (const char *)signal_data);
        }
        return WEECHAT_RC_OK;
    }

    static int signal_buffer_user_input_eat_cb (const void *pointer, void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;

        if (signal_data)
        {
            snprintf (signal_buffer_user_input,
                      sizeof (signal_buffer_user_input),
                      "%s",
                      (const char *)signal_data);
        }
        return WEECHAT_RC_OK_EAT;
    }

    static int signal_buffer_user_closing_cb (const void *pointer, void *data,
                                              const char *signal,
                                              const char *type_data,
                                              void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;
        (void) signal_data;

        signal_buffer_user_closing = 1;
        return WEECHAT_RC_OK_EAT;
    }

    static int signal_buffer_notify_changed_cb (const void *pointer, void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;

        signal_buffer_notify_changed_count++;
        signal_buffer_notify_changed_buffer = (struct t_gui_buffer *)signal_data;
        snprintf (signal_buffer_notify_changed_value,
                  sizeof (signal_buffer_notify_changed_value),
                  "%s",
                  gui_buffer_get_string (signal_buffer_notify_changed_buffer,
                                         "notify"));
        return WEECHAT_RC_OK;
    }

    static int signal_buffer_unmerged_merge_cb (const void *pointer,
                                                void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) data;
        (void) signal;
        (void) type_data;

        gui_buffer_merge ((struct t_gui_buffer *)signal_data,
                          (struct t_gui_buffer *)pointer);
        return WEECHAT_RC_OK;
    }

    static int signal_buffer_unmerged_close_cb (const void *pointer,
                                                void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;

        gui_buffer_close ((struct t_gui_buffer *)signal_data);
        return WEECHAT_RC_OK;
    }

    static int signal_window_scrolled_merge_cb (const void *pointer,
                                                void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) data;
        (void) signal;
        (void) type_data;

        gui_buffer_merge (((struct t_gui_window *)signal_data)->buffer,
                          (struct t_gui_buffer *)pointer);
        return WEECHAT_RC_OK;
    }

    static int signal_window_scrolled_close_cb (const void *pointer,
                                                void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;

        gui_buffer_close (((struct t_gui_window *)signal_data)->buffer);
        return WEECHAT_RC_OK;
    }

    static int signal_buffer_moved_close_cb (const void *pointer,
                                             void *data,
                                             const char *signal,
                                             const char *type_data,
                                             void *signal_data)
    {
        int *refresh_needed;

        /* Make C++ compiler happy. */
        (void) signal;
        (void) type_data;
        (void) signal_data;

        /* Save refresh flag: set at the end of the unmerge operation. */
        refresh_needed = (int *)data;
        if (*refresh_needed < 0)
            *refresh_needed = gui_window_refresh_needed;

        if (gui_buffer_valid ((struct t_gui_buffer *)pointer))
            gui_buffer_close ((struct t_gui_buffer *)pointer);
        return WEECHAT_RC_OK;
    }

    static int signal_buffer_moved_record_cb (const void *pointer,
                                              void *data,
                                              const char *signal,
                                              const char *type_data,
                                              void *signal_data)
    {
        struct t_gui_buffer *ptr_buffer;

        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;

        ptr_buffer = (struct t_gui_buffer *)signal_data;
        if (signal_buffer_moved_count < 64)
        {
            signal_buffer_moved_buffers[signal_buffer_moved_count] = ptr_buffer;
            signal_buffer_moved_numbers[signal_buffer_moved_count] =
                ptr_buffer->number;
        }
        signal_buffer_moved_count++;

        /* Do the action on first signal. */
        if (signal_buffer_moved_count == 1)
        {
            switch (signal_buffer_moved_action)
            {
                case SIGNAL_BUFFER_MOVED_ACTION_MOVE_NEW:
                    gui_buffer_move_to_number (
                        signal_buffer_moved_action_buffer1, 1);
                    signal_buffer_moved_new_buffer = gui_buffer_new (
                        NULL, "test_new", NULL, NULL, NULL, NULL, NULL, NULL);
                    break;
                case SIGNAL_BUFFER_MOVED_ACTION_CLOSE:
                    gui_buffer_close (ptr_buffer);
                    break;
                case SIGNAL_BUFFER_MOVED_ACTION_UNMERGE:
                    gui_buffer_unmerge (signal_buffer_moved_action_buffer1, -1);
                    break;
                case SIGNAL_BUFFER_MOVED_ACTION_SWAP:
                    gui_buffer_swap (
                        signal_buffer_moved_action_buffer1->number,
                        signal_buffer_moved_action_buffer2->number);
                    break;
            }
        }
        return WEECHAT_RC_OK;
    }

    static int signal_buffer_unmerged_count_cb (const void *pointer,
                                                void *data,
                                                const char *signal,
                                                const char *type_data,
                                                void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) data;
        (void) signal;
        (void) type_data;
        (void) signal_data;

        (*((int *)pointer))++;
        return WEECHAT_RC_OK;
    }

    static int signal_buffer_day_change_changed_cb (const void *pointer,
                                                    void *data,
                                                    const char *signal,
                                                    const char *type_data,
                                                    void *signal_data)
    {
        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) signal;
        (void) type_data;

        signal_buffer_day_change_changed_count++;
        signal_buffer_day_change_changed_buffer =
            (struct t_gui_buffer *)signal_data;
        return WEECHAT_RC_OK;
    }
};

/*
 * Test functions:
 *   gui_buffer_search_type
 */

TEST(GuiBuffer, SearchType)
{
    LONGS_EQUAL(-1, gui_buffer_search_type (NULL));
    LONGS_EQUAL(-1, gui_buffer_search_type (""));
    LONGS_EQUAL(-1, gui_buffer_search_type ("invalid"));

    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, gui_buffer_search_type ("formatted"));
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, gui_buffer_search_type ("free"));
}

/*
 * Test functions:
 *   gui_buffer_search_notify
 */

TEST(GuiBuffer, SearchNotify)
{
    LONGS_EQUAL(-1, gui_buffer_search_notify (NULL));
    LONGS_EQUAL(-1, gui_buffer_search_notify (""));
    LONGS_EQUAL(-1, gui_buffer_search_notify ("invalid"));

    LONGS_EQUAL(GUI_BUFFER_NOTIFY_NONE, gui_buffer_search_notify ("none"));
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_HIGHLIGHT, gui_buffer_search_notify ("highlight"));
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_MESSAGE, gui_buffer_search_notify ("message"));
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_ALL, gui_buffer_search_notify ("all"));
}

/*
 * Test functions:
 *   gui_buffer_get_plugin_name
 */

TEST(GuiBuffer, GetPluginName)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    STRCMP_EQUAL(NULL, gui_buffer_get_plugin_name (NULL));

    STRCMP_EQUAL("core", gui_buffer_get_plugin_name (buffer));

    buffer->plugin_name_for_upgrade = strdup ("test");
    STRCMP_EQUAL("test", gui_buffer_get_plugin_name (buffer));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_build_full_name
 */

TEST(GuiBuffer, BuildFullName)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    gui_buffer_build_full_name (NULL);

    STRCMP_EQUAL("core." TEST_BUFFER_NAME, buffer->full_name);

    buffer->plugin_name_for_upgrade = strdup ("test");
    gui_buffer_build_full_name (buffer);
    STRCMP_EQUAL("test." TEST_BUFFER_NAME, buffer->full_name);

    free (buffer->plugin_name_for_upgrade);
    buffer->plugin_name_for_upgrade = NULL;
    gui_buffer_build_full_name (buffer);
    STRCMP_EQUAL("core." TEST_BUFFER_NAME, buffer->full_name);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_local_var_add
 *   gui_buffer_local_var_remove
 *   gui_buffer_local_var_remove_all
 */

TEST(GuiBuffer, LocalVarAddRemove)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    gui_buffer_local_var_add (NULL, NULL, NULL);

    STRCMP_EQUAL("plugin:core,name:" TEST_BUFFER_NAME,
                 hashtable_get_string (buffer->local_variables, "keys_values"));

    gui_buffer_local_var_add (buffer, NULL, NULL);
    STRCMP_EQUAL("plugin:core,name:" TEST_BUFFER_NAME,
                 hashtable_get_string (buffer->local_variables, "keys_values"));

    gui_buffer_local_var_add (buffer, "test_var", NULL);
    STRCMP_EQUAL("plugin:core,name:" TEST_BUFFER_NAME,
                 hashtable_get_string (buffer->local_variables, "keys_values"));

    gui_buffer_local_var_add (buffer, "test_var", "value");
    STRCMP_EQUAL("plugin:core,name:" TEST_BUFFER_NAME ",test_var:value",
                 hashtable_get_string (buffer->local_variables, "keys_values"));

    gui_buffer_local_var_remove (buffer, "no_such_var");
    STRCMP_EQUAL("plugin:core,name:" TEST_BUFFER_NAME ",test_var:value",
                 hashtable_get_string (buffer->local_variables, "keys_values"));

    gui_buffer_local_var_remove (buffer, "test_var");
    STRCMP_EQUAL("plugin:core,name:" TEST_BUFFER_NAME,
                 hashtable_get_string (buffer->local_variables, "keys_values"));

    gui_buffer_local_var_remove_all (NULL);

    gui_buffer_local_var_remove_all (buffer);
    STRCMP_EQUAL(NULL,
                 hashtable_get_string (buffer->local_variables, "keys_values"));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_notify_get
 */

TEST(GuiBuffer, NotifyGet)
{
    struct t_gui_buffer *buffer;
    struct t_config_option *ptr_option;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    LONGS_EQUAL(CONFIG_ENUM(config_look_buffer_notify_default),
                gui_buffer_notify_get (NULL));

    LONGS_EQUAL(CONFIG_ENUM(config_look_buffer_notify_default),
                gui_buffer_notify_get (buffer));

    config_file_option_set_with_string (
        "weechat.notify.core." TEST_BUFFER_NAME ".abc",
        "highlight");
    LONGS_EQUAL(CONFIG_ENUM(config_look_buffer_notify_default),
                gui_buffer_notify_get (buffer));
    config_file_search_with_string ("weechat.notify.core." TEST_BUFFER_NAME ".abc",
                                    NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    config_file_option_set_with_string (
        "weechat.notify.core." TEST_BUFFER_NAME,
        "highlight");
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_HIGHLIGHT,gui_buffer_notify_get (buffer));
    config_file_search_with_string ("weechat.notify.core." TEST_BUFFER_NAME,
                                    NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    config_file_option_set_with_string ("weechat.notify.core", "message");
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_MESSAGE, gui_buffer_notify_get (buffer));
    config_file_search_with_string ("weechat.notify.core",
                                    NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_find_pos
 */

TEST(GuiBuffer, FindPos)
{
    struct t_gui_layout *layout, *old_layout_current;
    struct t_gui_buffer buffer, *buffer1, *buffer3;

    POINTERS_EQUAL(NULL, gui_buffer_find_pos (NULL));

    memset (&buffer, 0, sizeof (buffer));

    /* Buffer not in layout: position is undefined. */
    POINTERS_EQUAL(NULL, gui_buffer_find_pos (&buffer));

    layout = gui_layout_alloc ("test_layout");
    gui_layout_add (layout);
    gui_layout_buffer_add (layout, "core", "weechat", 1);
    gui_layout_buffer_add (layout, "core", "test1", 2);
    gui_layout_buffer_add (layout, "core", "test2", 3);
    gui_layout_buffer_add (layout, "core", "test4", 4);
    old_layout_current = gui_layout_current;
    gui_layout_current = layout;
    gui_layout_buffer_get_number_all (layout);

    /* Buffers: 1 = core.weechat (layout: 1), 2 = test1 (layout: 2). */
    buffer1 = gui_buffer_new (NULL, "test1", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    LONGS_EQUAL(2, buffer1->number);

    buffer.layout_number = 1;
    buffer.layout_number_merge_order = 0;
    POINTERS_EQUAL(gui_buffers, gui_buffer_find_pos (&buffer));
    buffer.layout_number_merge_order = 1;
    POINTERS_EQUAL(buffer1, gui_buffer_find_pos (&buffer));
    buffer.layout_number = 3;
    buffer.layout_number_merge_order = 0;
    POINTERS_EQUAL(NULL, gui_buffer_find_pos (&buffer));

    /* Add buffer not in layout: 3 = test3 (layout: 0). */
    buffer3 = gui_buffer_new (NULL, "test3", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer3);
    LONGS_EQUAL(3, buffer3->number);
    LONGS_EQUAL(0, buffer3->layout_number);

    buffer.layout_number = 2;
    POINTERS_EQUAL(buffer1, gui_buffer_find_pos (&buffer));
    buffer.layout_number_merge_order = 1;
    POINTERS_EQUAL(buffer3, gui_buffer_find_pos (&buffer));
    buffer.layout_number_merge_order = 0;
    buffer.layout_number = 3;
    POINTERS_EQUAL(buffer3, gui_buffer_find_pos (&buffer));
    buffer.layout_number = 4;
    POINTERS_EQUAL(NULL, gui_buffer_find_pos (&buffer));

    gui_buffer_close (buffer3);
    gui_buffer_close (buffer1);

    gui_layout_current = old_layout_current;
    gui_layout_remove (layout);
    gui_layout_buffer_get_number_all (gui_layout_current);
}

/*
 * Test functions:
 *   gui_buffer_shift_numbers
 */

TEST(GuiBuffer, ShiftNumbers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_insert
 */

TEST(GuiBuffer, Insert)
{
    struct t_gui_layout *layout, *old_layout_current;
    struct t_gui_buffer *buffer1, *buffer2, *buffer3, *buffer4;

    layout = gui_layout_alloc ("test_layout");
    gui_layout_add (layout);
    gui_layout_buffer_add (layout, "core", "weechat", 1);
    gui_layout_buffer_add (layout, "core", "test1", 2);
    gui_layout_buffer_add (layout, "core", "test2", 3);
    gui_layout_buffer_add (layout, "core", "test4", 4);
    old_layout_current = gui_layout_current;
    gui_layout_current = layout;
    gui_layout_buffer_get_number_all (layout);

    /*
     * Buffer in layout opened after a buffer not in layout: the buffer not
     * in layout keeps its number (issue #232).
     */
    buffer1 = gui_buffer_new (NULL, "test1", NULL, NULL, NULL, NULL, NULL, NULL);
    buffer3 = gui_buffer_new (NULL, "test3", NULL, NULL, NULL, NULL, NULL, NULL);
    buffer4 = gui_buffer_new (NULL, "test4", NULL, NULL, NULL, NULL, NULL, NULL);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer3->number);
    LONGS_EQUAL(4, buffer4->number);
    POINTERS_EQUAL(buffer3, buffer1->next_buffer);
    POINTERS_EQUAL(buffer4, buffer3->next_buffer);
    POINTERS_EQUAL(buffer4, last_gui_buffer);

    /*
     * Buffer in layout with a layout number used by a buffer not in layout:
     * the buffer takes its layout number, next buffers are shifted.
     */
    buffer2 = gui_buffer_new (NULL, "test2", NULL, NULL, NULL, NULL, NULL, NULL);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);
    LONGS_EQUAL(4, buffer3->number);
    LONGS_EQUAL(5, buffer4->number);
    POINTERS_EQUAL(buffer2, buffer1->next_buffer);
    POINTERS_EQUAL(buffer3, buffer2->next_buffer);
    POINTERS_EQUAL(buffer4, buffer3->next_buffer);

    gui_buffer_close (buffer4);
    gui_buffer_close (buffer2);

    /* Same with buffer auto renumber disabled: number is the layout number. */
    config_file_option_set (config_look_buffer_auto_renumber, "off", 1);
    buffer4 = gui_buffer_new (NULL, "test4", NULL, NULL, NULL, NULL, NULL, NULL);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer3->number);
    LONGS_EQUAL(4, buffer4->number);
    POINTERS_EQUAL(buffer4, buffer3->next_buffer);
    gui_buffer_close (buffer4);
    config_file_option_reset (config_look_buffer_auto_renumber, 1);

    gui_buffer_close (buffer3);
    gui_buffer_close (buffer1);

    gui_layout_current = old_layout_current;
    gui_layout_remove (layout);
    gui_layout_buffer_get_number_all (gui_layout_current);
}

/*
 * Test functions:
 *   gui_buffer_generate_id
 */

TEST(GuiBuffer, GenerateId)
{
    long long id;

    id = gui_buffer_generate_id ();
    CHECK(id > gui_buffer_last_id_assigned);
    id = gui_buffer_generate_id ();
    CHECK(id > gui_buffer_last_id_assigned);
    id = gui_buffer_generate_id ();
    CHECK(id > gui_buffer_last_id_assigned);
}

/*
 * Test functions:
 *   gui_buffer_input_buffer_init
 */

TEST(GuiBuffer, InputBufferInit)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_is_reserved_name
 */

TEST(GuiBuffer, IsReservedName)
{
    LONGS_EQUAL(0, gui_buffer_is_reserved_name (NULL));
    LONGS_EQUAL(0, gui_buffer_is_reserved_name (""));
    LONGS_EQUAL(0, gui_buffer_is_reserved_name ("zzz"));

    LONGS_EQUAL(1, gui_buffer_is_reserved_name ("weechat"));
    LONGS_EQUAL(1, gui_buffer_is_reserved_name ("secured_data"));
    LONGS_EQUAL(1, gui_buffer_is_reserved_name ("color"));
}

/*
 * Test functions:
 *   gui_buffer_apply_properties_cb
 */

TEST(GuiBuffer, ApplyPropertiesCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_apply_config_properties
 */

TEST(GuiBuffer, ApplyConfigProperties)
{
    struct t_gui_buffer *buffer;
    struct t_config_option *ptr_option;

    config_file_option_set_with_string (
        "weechat.buffer.core." TEST_BUFFER_NAME ".short_name", "t1");

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    STRCMP_EQUAL("t1", buffer->short_name);

    gui_buffer_close (buffer);

    config_file_search_with_string (
        "weechat.buffer.core." TEST_BUFFER_NAME ".short_name",
        NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->short_name);

    gui_buffer_close (buffer);
}

/*
 * Test callback for buffer input.
 */

int
test_buffer_input_cb (const void *pointer, void *data,
                      struct t_gui_buffer *buffer, const char *input_data)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;
    (void) input_data;

    return WEECHAT_RC_OK;
}

/*
 * Test callback for buffer close.
 */

int
test_buffer_close_cb (const void *pointer, void *data,
                      struct t_gui_buffer *buffer)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_buffer_new_props_with_id
 *   gui_buffer_new_props
 */

TEST(GuiBuffer, NewProps)
{
    struct t_hashtable *properties;
    struct t_gui_buffer *buffer;

    properties = hashtable_new (32,
                                WEECHAT_HASHTABLE_STRING,
                                WEECHAT_HASHTABLE_STRING,
                                NULL,
                                NULL);
    hashtable_set (properties, "type", "free");
    buffer = gui_buffer_new_props (NULL, TEST_BUFFER_NAME, properties,
                                   &test_buffer_input_cb, NULL, NULL,
                                   &test_buffer_close_cb, NULL, NULL);
    CHECK(buffer);
    POINTERS_EQUAL(NULL, buffer->plugin);
    STRCMP_EQUAL(NULL, buffer->plugin_name_for_upgrade);
    LONGS_EQUAL(2, buffer->number);
    LONGS_EQUAL(0, buffer->layout_number);
    LONGS_EQUAL(0, buffer->layout_number_merge_order);
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->name);
    STRCMP_EQUAL("core." TEST_BUFFER_NAME, buffer->full_name);
    STRCMP_EQUAL(NULL, buffer->old_full_name);
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->short_name);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, buffer->type);
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_ALL, buffer->notify);
    LONGS_EQUAL(0, buffer->num_displayed);
    LONGS_EQUAL(1, buffer->active);
    LONGS_EQUAL(0, buffer->hidden);
    LONGS_EQUAL(0, buffer->zoomed);
    LONGS_EQUAL(1, buffer->print_hooks_enabled);
    LONGS_EQUAL(1, buffer->day_change);
    LONGS_EQUAL(0, buffer->clear);
    LONGS_EQUAL(1, buffer->filter);
    POINTERS_EQUAL(&test_buffer_close_cb, buffer->close_callback);
    POINTERS_EQUAL(NULL, buffer->close_callback_pointer);
    POINTERS_EQUAL(NULL, buffer->close_callback_data);
    LONGS_EQUAL(0, buffer->closing);
    STRCMP_EQUAL(NULL, buffer->title);
    STRCMP_EQUAL(NULL, buffer->modes);
    CHECK(buffer->own_lines);
    POINTERS_EQUAL(NULL, buffer->own_lines->first_line);
    POINTERS_EQUAL(NULL, buffer->own_lines->last_line);
    POINTERS_EQUAL(NULL, buffer->own_lines->last_read_line);
    CHECK(buffer->lines_last_id_assigned == -1LL);
    LONGS_EQUAL(0, buffer->time_for_each_line);
    LONGS_EQUAL(0, buffer->prefix_for_each_line);
    LONGS_EQUAL(2, buffer->chat_refresh_needed);
    LONGS_EQUAL(0, buffer->nicklist);
    LONGS_EQUAL(0, buffer->nicklist_case_sensitive);
    CHECK(buffer->nicklist_root);
    STRCMP_EQUAL("root", buffer->nicklist_root->name);
    LONGS_EQUAL(0, buffer->nicklist_max_length);
    LONGS_EQUAL(1, buffer->nicklist_display_groups);
    LONGS_EQUAL(0, buffer->nicklist_count);
    LONGS_EQUAL(0, buffer->nicklist_visible_count);
    LONGS_EQUAL(0, buffer->nicklist_groups_count);
    LONGS_EQUAL(0, buffer->nicklist_groups_visible_count);
    LONGS_EQUAL(0, buffer->nicklist_nicks_count);
    LONGS_EQUAL(0, buffer->nicklist_nicks_visible_count);
    POINTERS_EQUAL(NULL, buffer->nickcmp_callback);
    POINTERS_EQUAL(NULL, buffer->nickcmp_callback_pointer);
    POINTERS_EQUAL(NULL, buffer->nickcmp_callback_data);
    LONGS_EQUAL(1, buffer->input);
    POINTERS_EQUAL(&test_buffer_input_cb, buffer->input_callback);
    POINTERS_EQUAL(NULL, buffer->input_callback_pointer);
    POINTERS_EQUAL(NULL, buffer->input_callback_data);
    LONGS_EQUAL(0, buffer->input_get_unknown_commands);
    LONGS_EQUAL(0, buffer->input_get_empty);
    LONGS_EQUAL(0, buffer->input_multiline);
    STRCMP_EQUAL(NULL, buffer->input_prompt);
    STRCMP_EQUAL("", buffer->input_buffer);
    CHECK(buffer->input_buffer_alloc > 0);
    LONGS_EQUAL(0, buffer->input_buffer_size);
    LONGS_EQUAL(0, buffer->input_buffer_length);
    LONGS_EQUAL(0, buffer->input_buffer_pos);
    LONGS_EQUAL(0, buffer->input_buffer_1st_display);
    CHECK(buffer->input_undo_snap);
    STRCMP_EQUAL(NULL, buffer->input_undo_snap->data);
    LONGS_EQUAL(0, buffer->input_undo_snap->pos);
    POINTERS_EQUAL(NULL, buffer->input_undo_snap->prev_undo);
    POINTERS_EQUAL(NULL, buffer->input_undo_snap->next_undo);
    POINTERS_EQUAL(NULL, buffer->input_undo);
    POINTERS_EQUAL(NULL, buffer->last_input_undo);
    POINTERS_EQUAL(NULL, buffer->ptr_input_undo);
    LONGS_EQUAL(0, buffer->input_undo_count);
    CHECK(buffer->completion);
    POINTERS_EQUAL(NULL, buffer->history);
    POINTERS_EQUAL(NULL, buffer->last_history);
    POINTERS_EQUAL(NULL, buffer->ptr_history);
    LONGS_EQUAL(0, buffer->num_history);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DISABLED, buffer->text_search);
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DIR_BACKWARD, buffer->text_search_direction);
    LONGS_EQUAL(0, buffer->text_search_exact);
    LONGS_EQUAL(0, buffer->text_search_regex);
    POINTERS_EQUAL(NULL, buffer->text_search_regex_compiled);
    LONGS_EQUAL(0, buffer->text_search_where);
    LONGS_EQUAL(0, buffer->text_search_history);
    LONGS_EQUAL(0, buffer->text_search_found);
    POINTERS_EQUAL(NULL, buffer->text_search_ptr_history);
    STRCMP_EQUAL(NULL, buffer->text_search_input);
    STRCMP_EQUAL(NULL, buffer->highlight_words);
    STRCMP_EQUAL(NULL, buffer->highlight_regex);
    POINTERS_EQUAL(NULL, buffer->highlight_regex_compiled);
    STRCMP_EQUAL(NULL, buffer->highlight_tags_restrict);
    LONGS_EQUAL(0, buffer->highlight_tags_restrict_count);
    POINTERS_EQUAL(NULL, buffer->highlight_tags_restrict_array);
    STRCMP_EQUAL(NULL, buffer->highlight_tags);
    LONGS_EQUAL(0, buffer->highlight_tags_count);
    POINTERS_EQUAL(NULL, buffer->highlight_tags_array);
    POINTERS_EQUAL(NULL, buffer->hotlist);
    POINTERS_EQUAL(NULL, buffer->hotlist_removed);
    CHECK(buffer->hotlist_max_level_nicks);
    POINTERS_EQUAL(NULL, buffer->keys);
    POINTERS_EQUAL(NULL, buffer->last_key);
    LONGS_EQUAL(0, buffer->keys_count);
    CHECK(buffer->local_variables);
    LONGS_EQUAL(2, buffer->local_variables->items_count);
    STRCMP_EQUAL("core",
                 (const char *)hashtable_get (buffer->local_variables, "plugin"));
    STRCMP_EQUAL(TEST_BUFFER_NAME,
                 (const char *)hashtable_get (buffer->local_variables, "name"));
    POINTERS_EQUAL(gui_buffers, buffer->prev_buffer);
    POINTERS_EQUAL(NULL, buffer->next_buffer);
    LONGS_EQUAL(2, gui_buffers_count);
    gui_buffer_close (buffer);

    hashtable_set (properties, "title", "the buffer title");
    hashtable_set (properties, "modes", "+nt");
    hashtable_set (properties, "short_name", "the_short_name");
    hashtable_set (properties, "localvar_set_test", "value");
    hashtable_set (properties, "key_bind_meta-y", "/test_y arg1 arg2");
    hashtable_set (properties, "key_bind_meta-z", "/test_z arg1 arg2");
    buffer = gui_buffer_new_props (NULL, TEST_BUFFER_NAME, properties,
                                   &test_buffer_input_cb, NULL, NULL,
                                   &test_buffer_close_cb, NULL, NULL);
    STRCMP_EQUAL("the buffer title", buffer->title);
    STRCMP_EQUAL("+nt", buffer->modes);
    STRCMP_EQUAL("the_short_name", buffer->short_name);
    LONGS_EQUAL(3, buffer->local_variables->items_count);
    STRCMP_EQUAL("value",
                 (const char *)hashtable_get (buffer->local_variables, "test"));
    CHECK(buffer->keys);
    STRCMP_EQUAL("meta-y", buffer->keys->key);
    STRCMP_EQUAL("/test_y arg1 arg2", buffer->keys->command);
    POINTERS_EQUAL(NULL, buffer->keys->prev_key);
    CHECK(buffer->keys->next_key);
    STRCMP_EQUAL("meta-z", buffer->keys->next_key->key);
    STRCMP_EQUAL("/test_z arg1 arg2", buffer->keys->next_key->command);
    POINTERS_EQUAL(buffer->keys, buffer->keys->next_key->prev_key);
    POINTERS_EQUAL(NULL, buffer->keys->next_key->next_key);
    LONGS_EQUAL(2, buffer->keys_count);
    gui_buffer_close (buffer);

    hashtable_free (properties);
}

/*
 * Test functions:
 *   gui_buffer_new
 */

TEST(GuiBuffer, New)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             &test_buffer_input_cb, NULL, NULL,
                             &test_buffer_close_cb, NULL, NULL);
    CHECK(buffer);
    LONGS_EQUAL(1, hashtable_has_key (gui_buffer_pointers, gui_buffers));
    LONGS_EQUAL(1, hashtable_has_key (gui_buffer_pointers, buffer));
    POINTERS_EQUAL(NULL, buffer->plugin);
    STRCMP_EQUAL(NULL, buffer->plugin_name_for_upgrade);
    LONGS_EQUAL(2, buffer->number);
    LONGS_EQUAL(0, buffer->layout_number);
    LONGS_EQUAL(0, buffer->layout_number_merge_order);
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->name);
    STRCMP_EQUAL("core." TEST_BUFFER_NAME, buffer->full_name);
    STRCMP_EQUAL(NULL, buffer->old_full_name);
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->short_name);
    gui_buffer_close (buffer);
    LONGS_EQUAL(0, hashtable_has_key (gui_buffer_pointers, buffer));
    LONGS_EQUAL(1, hashtable_has_key (gui_buffer_pointers, gui_buffers));
}

/*
 * Test functions:
 *   gui_buffer_user_input_cb
 *   gui_buffer_user_close_cb
 *   gui_buffer_new_user
 */

TEST(GuiBuffer, NewUser)
{
    int type;
    struct t_gui_buffer *buffer;
    struct t_hook *signal_input, *signal_closing;

    for (type = 0; type < GUI_BUFFER_NUM_TYPES; type++)
    {
        signal_input = hook_signal (NULL,
                                    "buffer_user_input_" TEST_BUFFER_NAME,
                                    &signal_buffer_user_input_cb, NULL, NULL);
        signal_closing = hook_signal (NULL,
                                      "buffer_user_closing_" TEST_BUFFER_NAME,
                                      &signal_buffer_user_closing_cb, NULL, NULL);

        /* Test creation of user buffer. */
        buffer = gui_buffer_new_user (TEST_BUFFER_NAME,
                                      (enum t_gui_buffer_type)type);
        CHECK(buffer);
        STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->name);
        STRCMP_EQUAL("core." TEST_BUFFER_NAME, buffer->full_name);
        POINTERS_EQUAL(&gui_buffer_user_input_cb, buffer->input_callback);
        POINTERS_EQUAL(&gui_buffer_user_close_cb, buffer->close_callback);

        /* Test signal "buffer_user_input_test". */
        signal_buffer_user_input[0] = '\0';
        input_data (buffer, "something", NULL, 0, 0);
        STRCMP_EQUAL("something", signal_buffer_user_input);

        /* Test signal "buffer_user_closing_test". */
        signal_buffer_user_closing = 0;
        gui_buffer_close (buffer);
        LONGS_EQUAL(1, signal_buffer_user_closing);

        /* Create the buffer again. */
        buffer = gui_buffer_new_user (TEST_BUFFER_NAME,
                                      (enum t_gui_buffer_type)type);

        /* Close the buffer by sending "q". */
        signal_buffer_user_input[0] = '\0';
        signal_buffer_user_closing = 0;
        input_data (buffer, "q", NULL, 0, 0);
        STRCMP_EQUAL("q", signal_buffer_user_input);
        LONGS_EQUAL(1, signal_buffer_user_closing);

        /* Create the buffer again. */
        buffer = gui_buffer_new_user (TEST_BUFFER_NAME,
                                      (enum t_gui_buffer_type)type);

        /* Hook a signal that eats the input. */
        unhook (signal_input);
        signal_input = hook_signal (NULL,
                                    "buffer_user_input_" TEST_BUFFER_NAME,
                                    &signal_buffer_user_input_eat_cb, NULL, NULL);

        /*
         * Try to close the buffer by sending "q": it should not close it
         * because the input signal callback as returned WEECHAT_RC_OK_EAT.
         */
        signal_buffer_user_input[0] = '\0';
        signal_buffer_user_closing = 0;
        input_data (buffer, "q", NULL, 0, 0);
        STRCMP_EQUAL("q", signal_buffer_user_input);
        LONGS_EQUAL(0, signal_buffer_user_closing);

        gui_buffer_close (buffer);

        unhook (signal_input);
        unhook (signal_closing);
    }
}

/*
 * Signal callback: count calls and close the buffer.
 */

int
signal_buffer_close_cb (const void *pointer, void *data,
                        const char *signal, const char *type_data,
                        void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    (*((int *)pointer))++;
    gui_buffer_close ((struct t_gui_buffer *)signal_data);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_buffer_new_user (buffer closed by a callback)
 *   gui_color_buffer_open (buffer closed by a callback)
 *   secure_buffer_open (buffer closed by a callback)
 *   command_print (new buffer closed by a callback)
 */

TEST(GuiBuffer, NewClosedByCallback)
{
    struct t_hook *hook;
    int count, buffers_count;

    count = 0;
    buffers_count = gui_buffers_count;
    hook = hook_signal (NULL, "buffer_opened",
                        &signal_buffer_close_cb, &count, NULL);
    CHECK(hook);

    POINTERS_EQUAL(NULL, gui_buffer_new_user (TEST_BUFFER_NAME,
                                              GUI_BUFFER_TYPE_DEFAULT));
    LONGS_EQUAL(1, count);

    gui_color_buffer_open ();
    LONGS_EQUAL(2, count);
    POINTERS_EQUAL(NULL, gui_color_buffer);

    secure_buffer_open ();
    LONGS_EQUAL(3, count);
    POINTERS_EQUAL(NULL, secure_buffer);

    /* The message must not be displayed on core buffer. */
    record_start ();
    input_data (gui_buffers, "/print -newbuffer " TEST_BUFFER_NAME " message",
                NULL, 0, 0);
    record_stop ();
    LONGS_EQUAL(4, count);
    LONGS_EQUAL(0, record_count_messages ());

    LONGS_EQUAL(buffers_count, gui_buffers_count);

    unhook (hook);
}

/*
 * Line callback: close the buffer with name TEST_BUFFER_NAME.
 */

struct t_hashtable *
line_buffer_close_cb (const void *pointer, void *data,
                      struct t_hashtable *line)
{
    struct t_gui_buffer *ptr_buffer;

    /* Make C++ compiler happy. */
    (void) data;
    (void) line;

    ptr_buffer = gui_buffer_search_by_full_name ("core." TEST_BUFFER_NAME);
    if (ptr_buffer)
    {
        (*((int *)pointer))++;
        gui_buffer_close (ptr_buffer);
    }

    return NULL;
}

/*
 * Test functions:
 *   command_print (buffer closed by a callback, with switch to the buffer)
 */

TEST(GuiBuffer, PrintSwitchClosedByCallback)
{
    struct t_hook *hook;
    struct t_gui_buffer *ptr_buffer;
    int count;

    count = 0;
    ptr_buffer = gui_current_window->buffer;

    hook = hook_line (NULL, NULL, NULL, NULL, &line_buffer_close_cb,
                      &count, NULL);
    CHECK(hook);
    input_data (gui_buffers,
                "/print -newbuffer " TEST_BUFFER_NAME " -switch message",
                NULL, 0, 0);
    unhook (hook);

    LONGS_EQUAL(1, count);
    POINTERS_EQUAL(NULL,
                   gui_buffer_search_by_full_name ("core." TEST_BUFFER_NAME));
    POINTERS_EQUAL(ptr_buffer, gui_current_window->buffer);
}

/*
 * Test functions:
 *   gui_buffer_new_props_with_id (buffer closed by a callback)
 *   gui_buffer_apply_config_properties (buffer closed by a callback)
 *   gui_layout_window_assign_buffer (buffer closed by a callback)
 *
 * The buffer is closed by a callback of signal "buffer_switch" while it is
 * created.
 */

TEST(GuiBuffer, NewClosedByCallbackSwitch)
{
    struct t_gui_window *window;
    struct t_hashtable *properties;
    struct t_config_option *ptr_option;
    struct t_hook *hook;
    int i, count, buffers_count;

    buffers_count = gui_buffers_count;

    for (i = 0; i < 3; i++)
    {
        window = NULL;
        properties = NULL;
        switch (i)
        {
            case 0:  /* buffer assigned to two windows by the layout */
                window = gui_window_split_horizontal (gui_current_window, 50);
                CHECK(window);
                gui_window_set_layout_plugin_name (gui_windows, "core");
                gui_window_set_layout_buffer_name (gui_windows,
                                                   TEST_BUFFER_NAME);
                gui_window_set_layout_plugin_name (gui_windows->next_window,
                                                   "core");
                gui_window_set_layout_buffer_name (gui_windows->next_window,
                                                   TEST_BUFFER_NAME);
                break;
            case 1:  /* property "display" */
                properties = hashtable_new (32,
                                            WEECHAT_HASHTABLE_STRING,
                                            WEECHAT_HASHTABLE_STRING,
                                            NULL, NULL);
                CHECK(properties);
                hashtable_set (properties, "display", "1");
                hashtable_set (properties, "title", "test");
                break;
            case 2:  /* property "display" in configuration */
                config_file_option_set_with_string (
                    "weechat.buffer.core." TEST_BUFFER_NAME ".display", "1");
                config_file_option_set_with_string (
                    "weechat.buffer.core." TEST_BUFFER_NAME ".title", "test");
                break;
        }

        count = 0;
        hook = hook_signal (NULL, "buffer_switch",
                            &signal_buffer_close_cb, &count, NULL);
        CHECK(hook);
        gui_buffer_new_props (NULL, TEST_BUFFER_NAME, properties,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
        unhook (hook);

        LONGS_EQUAL(1, count);
        LONGS_EQUAL(buffers_count, gui_buffers_count);
        POINTERS_EQUAL(NULL, gui_buffer_search ("core", TEST_BUFFER_NAME));
        POINTERS_EQUAL(gui_buffers, gui_current_window->buffer);

        if (window)
        {
            gui_layout_window_reset ();
            gui_window_merge_all (gui_current_window);
        }
        hashtable_free (properties);
    }

    config_file_search_with_string (
        "weechat.buffer.core." TEST_BUFFER_NAME ".display",
        NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string (
        "weechat.buffer.core." TEST_BUFFER_NAME ".title",
        NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);
}

/*
 * Test functions:
 *   gui_buffer_set_name (buffer closed by a callback)
 */

TEST(GuiBuffer, SetNameClosedByCallback)
{
    const char *signals[] = {
        "buffer_localvar_changed",
        "buffer_renamed",
        NULL
    };
    struct t_gui_buffer *buffer;
    struct t_hook *hook;
    int i, count, buffers_count;

    buffers_count = gui_buffers_count;

    for (i = 0; signals[i]; i++)
    {
        buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                                 NULL, NULL, NULL,
                                 NULL, NULL, NULL);
        CHECK(buffer);
        count = 0;
        hook = hook_signal (NULL, signals[i],
                            &signal_buffer_close_cb, &count, NULL);
        CHECK(hook);
        gui_buffer_set (buffer, "name", TEST_BUFFER_NAME2);
        unhook (hook);

        LONGS_EQUAL(1, count);
        LONGS_EQUAL(buffers_count, gui_buffers_count);
        LONGS_EQUAL(0, gui_buffer_valid (buffer));
    }
}

/*
 * Test functions:
 *   gui_buffer_user_set_callbacks
 */

TEST(GuiBuffer, UserSetCallbacks)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_valid
 */

TEST(GuiBuffer, Valid)
{
    struct t_gui_buffer *buffer;
    int dummy;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             &test_buffer_input_cb, NULL, NULL,
                             &test_buffer_close_cb, NULL, NULL);

    LONGS_EQUAL(0, gui_buffer_valid ((struct t_gui_buffer *)0x1));
    /* Stack address: it can never be a buffer (allocated on heap). */
    LONGS_EQUAL(0, gui_buffer_valid ((struct t_gui_buffer *)&dummy));

    /* NULL pointer is considered valid: to print on core buffer */
    LONGS_EQUAL(1, gui_buffer_valid (NULL));

    LONGS_EQUAL(1, gui_buffer_valid (gui_buffers));
    LONGS_EQUAL(1, gui_buffer_valid (buffer));

    gui_buffer_close (buffer);

    /* Closed buffer is not valid any more. */
    LONGS_EQUAL(0, gui_buffer_valid (buffer));
    LONGS_EQUAL(1, gui_buffer_valid (gui_buffers));
}

/*
 * Test callback for buffer close: close the buffer again.
 */

int
test_buffer_close_again_cb (const void *pointer, void *data,
                            struct t_gui_buffer *buffer)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;

    gui_buffer_close (buffer);

    return WEECHAT_RC_OK;
}

/*
 * Test functions with a closed buffer:
 *   gui_buffer_clear
 *   gui_buffer_clear_older
 *   gui_buffer_close
 *   gui_buffer_merge
 *   gui_buffer_unmerge
 *   gui_buffer_get_integer
 *   gui_buffer_get_longlong
 *   gui_buffer_get_string
 *   gui_buffer_get_pointer
 *   gui_buffer_set
 *   gui_buffer_set_pointer
 *   gui_buffer_string_replace_local_var
 *   gui_buffer_match_list
 *   gui_line_search_by_id
 *   gui_completion_new
 */

TEST(GuiBuffer, ClosedBuffer)
{
    struct t_gui_buffer *buffer;
    int count;

    /* Close buffer again in its close callback: must not crash. */
    count = gui_buffers_count;
    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             &test_buffer_input_cb, NULL, NULL,
                             &test_buffer_close_again_cb, NULL, NULL);
    CHECK(buffer);
    gui_buffer_close (buffer);
    LONGS_EQUAL(count, gui_buffers_count);

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             &test_buffer_input_cb, NULL, NULL,
                             &test_buffer_close_cb, NULL, NULL);
    CHECK(buffer);
    gui_buffer_close (buffer);
    LONGS_EQUAL(count, gui_buffers_count);

    /* The pointer is now invalid: functions must not use it. */
    gui_buffer_close (buffer);
    LONGS_EQUAL(count, gui_buffers_count);
    gui_buffer_clear (buffer);
    gui_buffer_clear_older (buffer, 0);
    gui_buffer_merge (buffer, gui_buffers);
    gui_buffer_merge (gui_buffers, buffer);
    gui_buffer_unmerge (buffer, -1);
    LONGS_EQUAL(0, gui_buffer_get_integer (buffer, "number"));
    LONGS_EQUAL(0, gui_buffer_get_longlong (buffer, "id"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (buffer, "name"));
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (buffer, "plugin"));
    gui_buffer_set (buffer, "title", "test");
    gui_buffer_set_pointer (buffer, "close_callback", NULL);
    STRCMP_EQUAL(NULL, gui_buffer_string_replace_local_var (buffer, "$name"));
    LONGS_EQUAL(0, gui_buffer_match_list (buffer, "*"));
    POINTERS_EQUAL(NULL, gui_line_search_by_id (buffer, 0));
    POINTERS_EQUAL(NULL, gui_completion_new (NULL, buffer));

    /* Properties without buffer still work. */
    gui_buffer_set (NULL, "hotlist", "-");
    LONGS_EQUAL(0, gui_add_hotlist);
    gui_buffer_set (NULL, "hotlist", "+");
    LONGS_EQUAL(1, gui_add_hotlist);
}

/*
 * Test functions:
 *   gui_buffer_string_replace_local_var
 */

TEST(GuiBuffer, StringReplaceLocalVar)
{
    char *str;

    STRCMP_EQUAL(NULL, gui_buffer_string_replace_local_var (NULL, NULL));
    STRCMP_EQUAL(NULL, gui_buffer_string_replace_local_var (NULL, "$name"));
    STRCMP_EQUAL(NULL, gui_buffer_string_replace_local_var (gui_buffers, NULL));

    gui_buffer_set (gui_buffers, "localvar_set_test_var", "value");

    WEE_TEST_STR("", gui_buffer_string_replace_local_var (gui_buffers, ""));
    WEE_TEST_STR("test", gui_buffer_string_replace_local_var (gui_buffers, "test"));
    WEE_TEST_STR("$", gui_buffer_string_replace_local_var (gui_buffers, "$"));
    WEE_TEST_STR("$$", gui_buffer_string_replace_local_var (gui_buffers, "$$"));
    WEE_TEST_STR("$xxx", gui_buffer_string_replace_local_var (gui_buffers, "$xxx"));
    WEE_TEST_STR("weechat",
                 gui_buffer_string_replace_local_var (gui_buffers, "$name"));
    WEE_TEST_STR("core.weechat!",
                 gui_buffer_string_replace_local_var (gui_buffers, "$plugin.$name!"));
    WEE_TEST_STR("$weechat",
                 gui_buffer_string_replace_local_var (gui_buffers, "$$name"));
    WEE_TEST_STR("value",
                 gui_buffer_string_replace_local_var (gui_buffers, "$test_var"));
    WEE_TEST_STR("value-weechat",
                 gui_buffer_string_replace_local_var (gui_buffers, "$test_var-$name"));
    WEE_TEST_STR("$test_xxx",
                 gui_buffer_string_replace_local_var (gui_buffers, "$test_xxx"));
    WEE_TEST_STR("\\$name",
                 gui_buffer_string_replace_local_var (gui_buffers, "\\$name"));

    gui_buffer_set (gui_buffers, "localvar_del_test_var", "");
}

/*
 * Test functions:
 *   gui_buffer_match_list
 */

TEST(GuiBuffer, MatchList)
{
    LONGS_EQUAL(0, gui_buffer_match_list (NULL, NULL));
    LONGS_EQUAL(0, gui_buffer_match_list (gui_buffers, NULL));
    LONGS_EQUAL(0, gui_buffer_match_list (gui_buffers, ""));
    LONGS_EQUAL(0, gui_buffer_match_list (NULL, "*"));

    LONGS_EQUAL(1, gui_buffer_match_list (gui_buffers, "*"));
    LONGS_EQUAL(1, gui_buffer_match_list (gui_buffers, "core.*"));
    LONGS_EQUAL(1, gui_buffer_match_list (gui_buffers, "*.wee*"));
    LONGS_EQUAL(1, gui_buffer_match_list (gui_buffers, "*,!*test*"));
    LONGS_EQUAL(1, gui_buffer_match_list (gui_buffers, "*,!*test*,!*abc*"));

    LONGS_EQUAL(0, gui_buffer_match_list (gui_buffers, "*,!*wee*"));
    LONGS_EQUAL(0, gui_buffer_match_list (gui_buffers, "*,!*abc*,!*wee*"));
}

/*
 * Test functions:
 *   gui_buffer_set_plugin_for_upgrade
 */

TEST(GuiBuffer, SetPluginForUpgrade)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_property_in_list
 */

TEST(GuiBuffer, PropertyInList)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_get_integer
 */

TEST(GuiBuffer, GetInteger)
{
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, NULL));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, ""));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "zzz"));

    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "opening"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "number"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "layout_number"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "layout_number_merge_order"));
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, gui_buffer_get_integer (gui_buffers, "type"));
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_ALL, gui_buffer_get_integer (gui_buffers, "notify"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "num_displayed"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "active"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "hidden"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "zoomed"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "print_hooks_enabled"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "day_change"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "clear"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "filter"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "closing"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "lines_hidden"));
    LONGS_EQUAL(12, gui_buffer_get_integer (gui_buffers, "prefix_max_length"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "time_for_each_line"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "prefix_for_each_line"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_case_sensitive"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_max_length"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "nicklist_display_groups"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_count"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_visible_count"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_groups_count"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_groups_visible_count"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_nicks_count"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "nicklist_nicks_visible_count"));
    LONGS_EQUAL(1, gui_buffer_get_integer (gui_buffers, "input"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "input_get_unknown_commands"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "input_get_empty"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "input_multiline"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "input_size"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "input_length"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "input_pos"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "input_1st_display"));
    CHECK(gui_buffer_get_integer (gui_buffers, "num_history") >= 0);
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "text_search"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "text_search_direction"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "text_search_exact"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "text_search_regex"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "text_search_where"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "text_search_history"));
    LONGS_EQUAL(0, gui_buffer_get_integer (gui_buffers, "text_search_found"));
}

/*
 * Test functions:
 *   gui_buffer_get_longlong
 */

TEST(GuiBuffer, GetLonglong)
{
    CHECK(gui_buffer_get_longlong (gui_buffers, NULL) == 0LL);
    CHECK(gui_buffer_get_longlong (gui_buffers, "") == 0LL);
    CHECK(gui_buffer_get_longlong (gui_buffers, "zzz") == 0LL);

    CHECK(gui_buffer_get_longlong (gui_buffers, "id") == gui_buffers->id);
    CHECK(gui_buffer_get_longlong (gui_buffers, "lines_last_id_assigned") ==
          gui_buffers->lines_last_id_assigned);
    CHECK(gui_buffer_get_longlong (gui_buffers, "nicklist_last_id_assigned") ==
          gui_buffers->nicklist_last_id_assigned);
}

/*
 * Test functions:
 *   gui_buffer_get_string
 */

TEST(GuiBuffer, GetString)
{
    char str_value[64];

    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, NULL));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, ""));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "zzz"));

    snprintf (str_value, sizeof (str_value), "%lld", gui_buffers->id);
    STRCMP_EQUAL(str_value, gui_buffer_get_string (gui_buffers, "id"));
    STRCMP_EQUAL("core", gui_buffer_get_string (gui_buffers, "plugin"));
    STRCMP_EQUAL("weechat", gui_buffer_get_string (gui_buffers, "name"));
    STRCMP_EQUAL("core.weechat", gui_buffer_get_string (gui_buffers, "full_name"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "old_full_name"));
    STRCMP_EQUAL("weechat", gui_buffer_get_string (gui_buffers, "short_name"));
    STRCMP_EQUAL("formatted", gui_buffer_get_string (gui_buffers, "type"));
    STRCMP_EQUAL("all", gui_buffer_get_string (gui_buffers, "notify"));
    STRNCMP_EQUAL("WeeChat ", gui_buffer_get_string (gui_buffers, "title"), 8);
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "modes"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "input_prompt"));
    STRCMP_EQUAL("", gui_buffer_get_string (gui_buffers, "input"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "text_search_input"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "highlight_words"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "highlight_disable_regex"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "highlight_regex"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "highlight_tags_restrict"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "highlight_tags"));
    STRCMP_EQUAL(NULL, gui_buffer_get_string (gui_buffers, "hotlist_max_level_nicks"));
}

/*
 * Test functions:
 *   gui_buffer_get_pointer
 */

TEST(GuiBuffer, GetPointer)
{
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, NULL));
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, ""));
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, "zzz"));

    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, "plugin"));
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, "text_search_regex_compiled"));
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, "text_search_ptr_history"));
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, "highlight_disable_regex_compiled"));
    POINTERS_EQUAL(NULL, gui_buffer_get_pointer (gui_buffers, "highlight_regex_compiled"));
}

/*
 * Test functions:
 *   gui_buffer_ask_chat_refresh
 */

TEST(GuiBuffer, AskChatRefresh)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_set
 *   gui_buffer_set_unread
 *   gui_buffer_set_day_change
 *   gui_buffer_set_filter
 *   gui_buffer_set_name
 *   gui_buffer_set_short_name
 *   gui_buffer_set_type
 *   gui_buffer_notify_set
 *   gui_buffer_set_notify
 *   gui_buffer_notify_set_all
 *   gui_buffer_set_title
 *   gui_buffer_set_modes
 *   gui_buffer_set_time_for_each_line
 *   gui_buffer_set_prefix_for_each_line
 *   gui_buffer_set_nicklist
 *   gui_buffer_set_nicklist_case_sensitive
 *   gui_buffer_set_nicklist_display_groups
 *   gui_buffer_set_highlight_words_list
 *   gui_buffer_add_highlight_words
 *   gui_buffer_remove_highlight_words
 *   gui_buffer_set_highlight_disable_regex
 *   gui_buffer_set_highlight_regex
 *   gui_buffer_set_highlight_tags_restrict
 *   gui_buffer_set_highlight_tags
 *   gui_buffer_set_hotlist_max_level_nicks
 *   gui_buffer_add_hotlist_max_level_nicks
 *   gui_buffer_remove_hotlist_max_level_nicks
 *   gui_buffer_set_input_prompt
 *   gui_buffer_set_input
 *   gui_buffer_set_input_get_any_user_data
 *   gui_buffer_set_input_get_unknown_commands
 *   gui_buffer_set_input_get_empty
 *   gui_buffer_set_input_multiline
 */

TEST(GuiBuffer, Set)
{
    struct t_gui_buffer *buffer, *buffer2, *old_buffer;
    struct t_hook *signal_notify, *signal_day_change, *signal_unmerged;
    struct t_hook *signal_scrolled;
    int notify, old_notify;
    char str_notify[32];

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    /* hotlist */
    LONGS_EQUAL(1, gui_add_hotlist);
    gui_buffer_set (NULL, "hotlist", "-");
    LONGS_EQUAL(0, gui_add_hotlist);
    gui_buffer_set (NULL, "hotlist", "+");
    LONGS_EQUAL(1, gui_add_hotlist);
    gui_buffer_set (buffer, "hotlist", "2");
    gui_buffer_set (buffer, "hotlist", "-1");

    /* completion_freeze */
    LONGS_EQUAL(0, gui_completion_freeze);
    gui_buffer_set (NULL, "completion_freeze", "1");
    LONGS_EQUAL(1, gui_completion_freeze);
    gui_buffer_set (NULL, "completion_freeze", "0");
    LONGS_EQUAL(0, gui_completion_freeze);

    /* hotlist_conditions */
    gui_buffer_set (buffer, "hotlist_conditions", "2");
    gui_buffer_set (buffer, "hotlist_conditions", "-1");

    /* unread */
    gui_buffer_set (buffer, "unread", "");
    gui_buffer_set (buffer, "unread", "-");
    gui_buffer_set (buffer, "unread", "-1");
    gui_buffer_set (buffer, "unread", "+");
    gui_buffer_set (buffer, "unread", "+1");
    gui_buffer_set (buffer, "unread", "1");
    gui_buffer_set (buffer, "unread", "0");

    /* display */
    gui_buffer_set (buffer, "display", "auto");
    gui_buffer_set (gui_buffers, "display", "1");

    /* hidden */
    LONGS_EQUAL(0, buffer->hidden);
    gui_buffer_set (buffer, "hidden", "1");
    LONGS_EQUAL(1, buffer->hidden);
    gui_buffer_set (buffer, "hidden", "0");
    LONGS_EQUAL(0, buffer->hidden);
    gui_buffer_set (buffer, "hidden", "2");
    LONGS_EQUAL(1, buffer->hidden);
    gui_buffer_set (buffer, "hidden", "0");
    LONGS_EQUAL(0, buffer->hidden);

    /* print_hooks_enabled */
    LONGS_EQUAL(1, buffer->print_hooks_enabled);
    gui_buffer_set (buffer, "print_hooks_enabled", "0");
    LONGS_EQUAL(0, buffer->print_hooks_enabled);
    gui_buffer_set (buffer, "print_hooks_enabled", "1");
    LONGS_EQUAL(1, buffer->print_hooks_enabled);
    gui_buffer_set (buffer, "print_hooks_enabled", "0");
    LONGS_EQUAL(0, buffer->print_hooks_enabled);
    gui_buffer_set (buffer, "print_hooks_enabled", "2");
    LONGS_EQUAL(1, buffer->print_hooks_enabled);

    /* day_change */
    signal_day_change = hook_signal (NULL, "buffer_day_change_changed",
                                     &signal_buffer_day_change_changed_cb,
                                     NULL, NULL);
    signal_buffer_day_change_changed_count = 0;
    signal_buffer_day_change_changed_buffer = NULL;
    LONGS_EQUAL(1, buffer->day_change);
    gui_buffer_set (buffer, "day_change", "0");
    LONGS_EQUAL(0, buffer->day_change);
    LONGS_EQUAL(1, signal_buffer_day_change_changed_count);
    POINTERS_EQUAL(buffer, signal_buffer_day_change_changed_buffer);
    gui_buffer_set (buffer, "day_change", "1");
    LONGS_EQUAL(1, buffer->day_change);
    LONGS_EQUAL(2, signal_buffer_day_change_changed_count);
    /* Signal is not sent when the value does not change. */
    gui_buffer_set (buffer, "day_change", "1");
    LONGS_EQUAL(2, signal_buffer_day_change_changed_count);
    gui_buffer_set (buffer, "day_change", "0");
    LONGS_EQUAL(0, buffer->day_change);
    LONGS_EQUAL(3, signal_buffer_day_change_changed_count);
    gui_buffer_set (buffer, "day_change", "2");
    LONGS_EQUAL(1, buffer->day_change);
    LONGS_EQUAL(4, signal_buffer_day_change_changed_count);
    unhook (signal_day_change);

    /* clear */
    LONGS_EQUAL(1, buffer->clear);
    gui_buffer_set (buffer, "clear", "0");
    LONGS_EQUAL(0, buffer->clear);
    gui_buffer_set (buffer, "clear", "1");
    LONGS_EQUAL(1, buffer->clear);
    gui_buffer_set (buffer, "clear", "0");
    LONGS_EQUAL(0, buffer->clear);
    gui_buffer_set (buffer, "clear", "2");
    LONGS_EQUAL(1, buffer->clear);

    /* filter */
    LONGS_EQUAL(1, buffer->filter);
    gui_buffer_set (buffer, "filter", "0");
    LONGS_EQUAL(0, buffer->filter);
    gui_buffer_set (buffer, "filter", "1");
    LONGS_EQUAL(1, buffer->filter);
    gui_buffer_set (buffer, "filter", "0");
    LONGS_EQUAL(0, buffer->filter);
    gui_buffer_set (buffer, "filter", "2");
    LONGS_EQUAL(1, buffer->filter);

    /* number */
    LONGS_EQUAL(2, buffer->number);
    gui_buffer_set (buffer, "number", "1");
    LONGS_EQUAL(1, buffer->number);
    gui_buffer_set (buffer, "number", "2");
    LONGS_EQUAL(2, buffer->number);

    /* name */
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->name);
    STRCMP_EQUAL("core." TEST_BUFFER_NAME, buffer->full_name);
    gui_buffer_set (buffer, "name", TEST_BUFFER_NAME2);
    STRCMP_EQUAL(TEST_BUFFER_NAME2, buffer->name);
    STRCMP_EQUAL("core." TEST_BUFFER_NAME2, buffer->full_name);
    gui_buffer_set (buffer, "name", TEST_BUFFER_NAME);
    STRCMP_EQUAL("core." TEST_BUFFER_NAME, buffer->full_name);

    /* short_name */
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->short_name);
    gui_buffer_set (buffer, "short_name", "");  /* Not allowed */
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->short_name);
    gui_buffer_set (buffer, "short_name", TEST_BUFFER_NAME2);
    STRCMP_EQUAL(TEST_BUFFER_NAME2, buffer->short_name);
    gui_buffer_set (buffer, "short_name", TEST_BUFFER_NAME);
    STRCMP_EQUAL(TEST_BUFFER_NAME, buffer->short_name);

    /* type */
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);
    gui_buffer_set (buffer, "type", "free");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, buffer->type);
    LONGS_EQUAL(0, buffer->time_for_each_line);
    LONGS_EQUAL(0, buffer->prefix_for_each_line);
    gui_buffer_set (buffer, "type", "formatted");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);
    LONGS_EQUAL(1, buffer->time_for_each_line);
    LONGS_EQUAL(1, buffer->prefix_for_each_line);
    gui_buffer_set (buffer, "type", "xxx");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);

    /* type: a merged buffer is unmerged when it becomes a free buffer */
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);
    gui_chat_printf_datetime_tags (buffer, 1000, 0, NULL, "line 1");
    gui_chat_printf_datetime_tags (buffer2, 2000, 0, NULL, "line 2");
    gui_buffer_merge (buffer, buffer2);
    LONGS_EQUAL(buffer2->number, buffer->number);
    POINTERS_EQUAL(buffer2->mixed_lines, buffer->mixed_lines);
    gui_buffer_set (buffer, "type", "free");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FREE, buffer->type);
    LONGS_EQUAL(buffer2->number + 1, buffer->number);
    LONGS_EQUAL(1, gui_buffer_count_merged_buffers (buffer->number));
    LONGS_EQUAL(1, gui_buffer_count_merged_buffers (buffer2->number));
    POINTERS_EQUAL(NULL, buffer->mixed_lines);
    POINTERS_EQUAL(buffer->own_lines, buffer->lines);
    POINTERS_EQUAL(NULL, buffer->lines->first_line);
    POINTERS_EQUAL(NULL, buffer2->mixed_lines);
    POINTERS_EQUAL(buffer2->own_lines, buffer2->lines);
    LONGS_EQUAL(1, buffer2->lines->lines_count);
    gui_buffer_close (buffer2);
    gui_buffer_set (buffer, "type", "formatted");
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);

    /* type: buffer merged again by a callback of signal "buffer_unmerged" */
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);
    gui_chat_printf_datetime_tags (buffer, 1000, 0, NULL, "line 1");
    gui_chat_printf_datetime_tags (buffer2, 2000, 0, NULL, "line 2");
    gui_buffer_merge (buffer, buffer2);
    LONGS_EQUAL(buffer2->number, buffer->number);
    signal_unmerged = hook_signal (NULL, "buffer_unmerged",
                                   &signal_buffer_unmerged_merge_cb,
                                   buffer2, NULL);
    gui_buffer_set (buffer, "type", "free");
    unhook (signal_unmerged);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);
    LONGS_EQUAL(buffer2->number, buffer->number);
    LONGS_EQUAL(2, gui_buffer_count_merged_buffers (buffer->number));
    CHECK(buffer->mixed_lines);
    POINTERS_EQUAL(buffer->mixed_lines, buffer->lines);
    POINTERS_EQUAL(buffer2->mixed_lines, buffer->mixed_lines);
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    LONGS_EQUAL(1, buffer2->own_lines->lines_count);
    gui_buffer_unmerge (buffer, -1);
    LONGS_EQUAL(1, gui_buffer_count_merged_buffers (buffer->number));
    gui_line_free_all (buffer);

    /* type: buffer closed by a callback of signal "buffer_unmerged" */
    gui_buffer_merge (buffer2, buffer);
    LONGS_EQUAL(buffer->number, buffer2->number);
    signal_unmerged = hook_signal (NULL, "buffer_unmerged",
                                   &signal_buffer_unmerged_close_cb,
                                   NULL, NULL);
    gui_buffer_set (buffer2, "type", "free");
    unhook (signal_unmerged);
    CHECK(!gui_buffer_valid (buffer2));
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);
    LONGS_EQUAL(1, gui_buffer_count_merged_buffers (buffer->number));
    POINTERS_EQUAL(NULL, buffer->mixed_lines);
    POINTERS_EQUAL(buffer->own_lines, buffer->lines);

    /*
     * type: buffer merged by a callback of signal "window_scrolled", sent
     * when the lines are freed
     */
    old_buffer = gui_current_window->buffer;
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);
    gui_chat_printf_datetime_tags (buffer, 1000, 0, NULL, "line 1");
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    gui_current_window->scroll->start_line = buffer->lines->first_line;
    signal_scrolled = hook_signal (NULL, "window_scrolled",
                                   &signal_window_scrolled_merge_cb,
                                   buffer2, NULL);
    gui_buffer_set (buffer, "type", "free");
    unhook (signal_scrolled);
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, buffer->type);
    LONGS_EQUAL(buffer2->number, buffer->number);
    LONGS_EQUAL(2, gui_buffer_count_merged_buffers (buffer->number));
    POINTERS_EQUAL(NULL, buffer->own_lines->first_line);
    gui_buffer_unmerge (buffer, -1);
    LONGS_EQUAL(1, gui_buffer_count_merged_buffers (buffer->number));
    gui_buffer_close (buffer2);

    /*
     * type: buffer closed by a callback of signal "window_scrolled", sent
     * when the lines are freed
     */
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);
    gui_chat_printf_datetime_tags (buffer2, 1000, 0, NULL, "line 1");
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    gui_current_window->scroll->start_line = buffer2->lines->first_line;
    signal_scrolled = hook_signal (NULL, "window_scrolled",
                                   &signal_window_scrolled_close_cb,
                                   NULL, NULL);
    gui_buffer_set (buffer2, "type", "free");
    unhook (signal_scrolled);
    CHECK(!gui_buffer_valid (buffer2));
    gui_window_switch_to_buffer (gui_current_window, old_buffer, 1);

    /* notify */
    signal_notify = hook_signal (NULL, "buffer_notify_changed",
                                 &signal_buffer_notify_changed_cb, NULL, NULL);
    signal_buffer_notify_changed_count = 0;
    signal_buffer_notify_changed_buffer = NULL;
    signal_buffer_notify_changed_value[0] = '\0';
    old_notify = buffer->notify;
    LONGS_EQUAL(GUI_BUFFER_NOTIFY_ALL, old_notify);
    for (notify = 0; notify < GUI_BUFFER_NUM_NOTIFY; notify++)
    {
        snprintf (str_notify, sizeof (str_notify), "%d", notify);
        gui_buffer_set (buffer, "notify", str_notify);
        LONGS_EQUAL(notify, buffer->notify);
        LONGS_EQUAL(notify + 1, signal_buffer_notify_changed_count);
        POINTERS_EQUAL(buffer, signal_buffer_notify_changed_buffer);
        STRCMP_EQUAL(gui_buffer_notify_string[notify],
                     signal_buffer_notify_changed_value);
    }
    for (notify = 0; notify < GUI_BUFFER_NUM_NOTIFY; notify++)
    {
        gui_buffer_set (buffer, "notify", gui_buffer_notify_string[notify]);
        LONGS_EQUAL(notify, buffer->notify);
        LONGS_EQUAL(GUI_BUFFER_NUM_NOTIFY + notify + 1,
                    signal_buffer_notify_changed_count);
        STRCMP_EQUAL(gui_buffer_notify_string[notify],
                     signal_buffer_notify_changed_value);
    }
    /* Signal is not sent when the notify level does not change. */
    gui_buffer_set (buffer, "notify", "all");
    LONGS_EQUAL(2 * GUI_BUFFER_NUM_NOTIFY, signal_buffer_notify_changed_count);
    gui_buffer_set (buffer, "notify", "-1");
    LONGS_EQUAL(CONFIG_ENUM(config_look_buffer_notify_default), buffer->notify);
    LONGS_EQUAL(2 * GUI_BUFFER_NUM_NOTIFY, signal_buffer_notify_changed_count);
    snprintf (str_notify, sizeof (str_notify), "%d", old_notify);
    gui_buffer_set (buffer, "notify", str_notify);
    LONGS_EQUAL(old_notify, buffer->notify);
    LONGS_EQUAL(2 * GUI_BUFFER_NUM_NOTIFY, signal_buffer_notify_changed_count);
    unhook (signal_notify);

    /* title */
    STRCMP_EQUAL(NULL, buffer->title);
    gui_buffer_set (buffer, "title", "the new title");
    STRCMP_EQUAL("the new title", buffer->title);
    gui_buffer_set (buffer, "title", "");
    STRCMP_EQUAL(NULL, buffer->title);

    /* modes */
    STRCMP_EQUAL(NULL, buffer->modes);
    gui_buffer_set (buffer, "modes", "+nt");
    STRCMP_EQUAL("+nt", buffer->modes);
    gui_buffer_set (buffer, "modes", "");
    STRCMP_EQUAL(NULL, buffer->modes);

    /* time_for_each_line */
    LONGS_EQUAL(1, buffer->time_for_each_line);
    gui_buffer_set (buffer, "time_for_each_line", "0");
    LONGS_EQUAL(0, buffer->time_for_each_line);
    gui_buffer_set (buffer, "time_for_each_line", "1");
    LONGS_EQUAL(1, buffer->time_for_each_line);
    gui_buffer_set (buffer, "time_for_each_line", "0");
    gui_buffer_set (buffer, "time_for_each_line", "2");
    LONGS_EQUAL(1, buffer->time_for_each_line);

    /* prefix_for_each_line */
    LONGS_EQUAL(1, buffer->prefix_for_each_line);
    gui_buffer_set (buffer, "prefix_for_each_line", "0");
    LONGS_EQUAL(0, buffer->prefix_for_each_line);
    gui_buffer_set (buffer, "prefix_for_each_line", "1");
    LONGS_EQUAL(1, buffer->prefix_for_each_line);
    gui_buffer_set (buffer, "prefix_for_each_line", "0");
    gui_buffer_set (buffer, "prefix_for_each_line", "2");
    LONGS_EQUAL(1, buffer->prefix_for_each_line);

    /* nicklist */
    LONGS_EQUAL(0, buffer->nicklist);
    gui_buffer_set (buffer, "nicklist", "1");
    LONGS_EQUAL(1, buffer->nicklist);
    gui_buffer_set (buffer, "nicklist", "0");
    LONGS_EQUAL(0, buffer->nicklist);
    gui_buffer_set (buffer, "nicklist", "2");
    LONGS_EQUAL(1, buffer->nicklist);
    gui_buffer_set (buffer, "nicklist", "0");
    LONGS_EQUAL(0, buffer->nicklist);

    /* nicklist_case_sensitive */
    LONGS_EQUAL(0, buffer->nicklist_case_sensitive);
    gui_buffer_set (buffer, "nicklist_case_sensitive", "1");
    LONGS_EQUAL(1, buffer->nicklist_case_sensitive);
    gui_buffer_set (buffer, "nicklist_case_sensitive", "0");
    LONGS_EQUAL(0, buffer->nicklist_case_sensitive);
    gui_buffer_set (buffer, "nicklist_case_sensitive", "2");
    LONGS_EQUAL(1, buffer->nicklist_case_sensitive);
    gui_buffer_set (buffer, "nicklist_case_sensitive", "0");
    LONGS_EQUAL(0, buffer->nicklist_case_sensitive);

    /* nicklist_display_groups */
    LONGS_EQUAL(1, buffer->nicklist_display_groups);
    gui_buffer_set (buffer, "nicklist_display_groups", "0");
    LONGS_EQUAL(0, buffer->nicklist_display_groups);
    gui_buffer_set (buffer, "nicklist_display_groups", "1");
    LONGS_EQUAL(1, buffer->nicklist_display_groups);
    gui_buffer_set (buffer, "nicklist_display_groups", "0");
    LONGS_EQUAL(0, buffer->nicklist_display_groups);
    gui_buffer_set (buffer, "nicklist_display_groups", "2");
    LONGS_EQUAL(1, buffer->nicklist_display_groups);

    /* highlight_words, highlight_words_add, highlight_words_del */
    STRCMP_EQUAL(NULL, buffer->highlight_words);
    gui_buffer_set (buffer, "highlight_words", "test1,test2");
    STRCMP_EQUAL("test1,test2", buffer->highlight_words);
    gui_buffer_set (buffer, "highlight_words", "");
    STRCMP_EQUAL(NULL, buffer->highlight_words);
    gui_buffer_set (buffer, "highlight_words_add", "test1");
    STRCMP_EQUAL("test1", buffer->highlight_words);
    gui_buffer_set (buffer, "highlight_words_add", "test2");
    STRCMP_EQUAL("test1,test2", buffer->highlight_words);
    gui_buffer_set (buffer, "highlight_words_del", "test1");
    STRCMP_EQUAL("test2", buffer->highlight_words);
    gui_buffer_set (buffer, "highlight_words_del", "test2");
    STRCMP_EQUAL(NULL, buffer->highlight_words);

    /* highlight_disable_regex */
    STRCMP_EQUAL(NULL, buffer->highlight_disable_regex);
    gui_buffer_set (buffer, "highlight_disable_regex", "*");  /* Invalid */
    STRCMP_EQUAL(NULL, buffer->highlight_disable_regex);
    gui_buffer_set (buffer, "highlight_disable_regex", "test");
    STRCMP_EQUAL("test", buffer->highlight_disable_regex);
    gui_buffer_set (buffer, "highlight_disable_regex", "");
    STRCMP_EQUAL(NULL, buffer->highlight_disable_regex);

    /* highlight_regex */
    STRCMP_EQUAL(NULL, buffer->highlight_regex);
    gui_buffer_set (buffer, "highlight_regex", "*");  /* Invalid */
    STRCMP_EQUAL(NULL, buffer->highlight_regex);
    gui_buffer_set (buffer, "highlight_regex", "test");
    STRCMP_EQUAL("test", buffer->highlight_regex);
    gui_buffer_set (buffer, "highlight_regex", "");
    STRCMP_EQUAL(NULL, buffer->highlight_regex);

    /* highlight_tags_restrict */
    POINTERS_EQUAL(NULL, buffer->highlight_tags_restrict);
    LONGS_EQUAL(0, buffer->highlight_tags_restrict_count);
    POINTERS_EQUAL(NULL, buffer->highlight_tags_restrict_array);
    gui_buffer_set (buffer, "highlight_tags_restrict", "irc_join+nick_test,irc_quit");
    STRCMP_EQUAL("irc_join+nick_test,irc_quit", buffer->highlight_tags_restrict);
    LONGS_EQUAL(2, buffer->highlight_tags_restrict_count);
    STRCMP_EQUAL("irc_join", buffer->highlight_tags_restrict_array[0][0]);
    STRCMP_EQUAL("nick_test", buffer->highlight_tags_restrict_array[0][1]);
    STRCMP_EQUAL(NULL, buffer->highlight_tags_restrict_array[0][2]);
    STRCMP_EQUAL("irc_quit", buffer->highlight_tags_restrict_array[1][0]);
    STRCMP_EQUAL(NULL, buffer->highlight_tags_restrict_array[1][1]);
    gui_buffer_set (buffer, "highlight_tags_restrict", "");
    POINTERS_EQUAL(NULL, buffer->highlight_tags_restrict);
    LONGS_EQUAL(0, buffer->highlight_tags_restrict_count);
    POINTERS_EQUAL(NULL, buffer->highlight_tags_restrict_array);

    /* highlight_tags */
    POINTERS_EQUAL(NULL, buffer->highlight_tags);
    LONGS_EQUAL(0, buffer->highlight_tags_count);
    POINTERS_EQUAL(NULL, buffer->highlight_tags_array);
    gui_buffer_set (buffer, "highlight_tags", "irc_join+nick_test,irc_quit");
    STRCMP_EQUAL("irc_join+nick_test,irc_quit", buffer->highlight_tags);
    LONGS_EQUAL(2, buffer->highlight_tags_count);
    STRCMP_EQUAL("irc_join", buffer->highlight_tags_array[0][0]);
    STRCMP_EQUAL("nick_test", buffer->highlight_tags_array[0][1]);
    STRCMP_EQUAL(NULL, buffer->highlight_tags_array[0][2]);
    STRCMP_EQUAL("irc_quit", buffer->highlight_tags_array[1][0]);
    STRCMP_EQUAL(NULL, buffer->highlight_tags_array[1][1]);
    gui_buffer_set (buffer, "highlight_tags", "");
    POINTERS_EQUAL(NULL, buffer->highlight_tags);
    LONGS_EQUAL(0, buffer->highlight_tags_count);
    POINTERS_EQUAL(NULL, buffer->highlight_tags_array);

    /* hotlist_max_level_nicks, hotlist_max_level_nicks_add, hotlist_max_level_nicks_del */
    LONGS_EQUAL(0, buffer->hotlist_max_level_nicks->items_count);
    gui_buffer_set (buffer, "hotlist_max_level_nicks", "carl:0,alice:1");
    LONGS_EQUAL(2, buffer->hotlist_max_level_nicks->items_count);
    STRCMP_EQUAL("alice:1,carl:0",
                 hashtable_get_string (buffer->hotlist_max_level_nicks,
                                       "keys_values_sorted"));
    gui_buffer_set (buffer, "hotlist_max_level_nicks_add", "");
    LONGS_EQUAL(2, buffer->hotlist_max_level_nicks->items_count);
    STRCMP_EQUAL("alice:1,carl:0",
                 hashtable_get_string (buffer->hotlist_max_level_nicks,
                                       "keys_values_sorted"));
    gui_buffer_set (buffer, "hotlist_max_level_nicks_add", "bob:2");
    LONGS_EQUAL(3, buffer->hotlist_max_level_nicks->items_count);
    STRCMP_EQUAL("alice:1,bob:2,carl:0",
                 hashtable_get_string (buffer->hotlist_max_level_nicks,
                                       "keys_values_sorted"));
    gui_buffer_set (buffer, "hotlist_max_level_nicks_del", "");
    LONGS_EQUAL(3, buffer->hotlist_max_level_nicks->items_count);
    STRCMP_EQUAL("alice:1,bob:2,carl:0",
                 hashtable_get_string (buffer->hotlist_max_level_nicks,
                                       "keys_values_sorted"));
    gui_buffer_set (buffer, "hotlist_max_level_nicks_del", "alice:999");
    LONGS_EQUAL(2, buffer->hotlist_max_level_nicks->items_count);
    STRCMP_EQUAL("bob:2,carl:0",
                 hashtable_get_string (buffer->hotlist_max_level_nicks,
                                       "keys_values_sorted"));
    gui_buffer_set (buffer, "hotlist_max_level_nicks", "");
    LONGS_EQUAL(0, buffer->hotlist_max_level_nicks->items_count);

    /* key_bind_xxx, key_unbind_xxx */
    POINTERS_EQUAL(NULL, buffer->keys);
    gui_buffer_set (buffer, "key_bind_ctrl-a", "/test_a");
    CHECK(buffer->keys);
    STRCMP_EQUAL(buffer->keys->key, "ctrl-a");
    STRCMP_EQUAL(buffer->keys->command, "/test_a");
    gui_buffer_set (buffer, "key_bind_ctrl-b", "/test_b");
    CHECK(buffer->keys->next_key);
    STRCMP_EQUAL(buffer->keys->next_key->key, "ctrl-b");
    STRCMP_EQUAL(buffer->keys->next_key->command, "/test_b");
    gui_buffer_set (buffer, "key_unbind_ctrl-a", "");
    STRCMP_EQUAL(buffer->keys->key, "ctrl-b");
    STRCMP_EQUAL(buffer->keys->command, "/test_b");
    gui_buffer_set (buffer, "key_unbind_*", "");
    POINTERS_EQUAL(NULL, buffer->keys);

    /* input_prompt */
    STRCMP_EQUAL(NULL, buffer->input_prompt);
    gui_buffer_set (buffer, "input_prompt", "test");
    STRCMP_EQUAL("test", buffer->input_prompt);
    gui_buffer_set (buffer, "input_prompt", "");
    STRCMP_EQUAL(NULL, buffer->input_prompt);

    /* input, input_pos */
    STRCMP_EQUAL("", buffer->input_buffer);
    gui_buffer_set (buffer, "input", "test");
    STRCMP_EQUAL("test", buffer->input_buffer);
    LONGS_EQUAL(0, buffer->input_buffer_pos);
    gui_buffer_set (buffer, "input_pos", "2");
    LONGS_EQUAL(2, buffer->input_buffer_pos);
    gui_buffer_set (buffer, "input_pos", "0");
    LONGS_EQUAL(0, buffer->input_buffer_pos);
    gui_buffer_set (buffer, "input", "");
    STRCMP_EQUAL("", buffer->input_buffer);

    /* input_get_any_user_data */
    LONGS_EQUAL(0, buffer->input_get_any_user_data);
    gui_buffer_set (buffer, "input_get_any_user_data", "1");
    LONGS_EQUAL(1, buffer->input_get_any_user_data);
    gui_buffer_set (buffer, "input_get_any_user_data", "0");
    LONGS_EQUAL(0, buffer->input_get_any_user_data);
    gui_buffer_set (buffer, "input_get_any_user_data", "2");
    LONGS_EQUAL(1, buffer->input_get_any_user_data);
    gui_buffer_set (buffer, "input_get_any_user_data", "0");
    LONGS_EQUAL(0, buffer->input_get_any_user_data);

    /* input_get_unknown_commands */
    LONGS_EQUAL(0, buffer->input_get_unknown_commands);
    gui_buffer_set (buffer, "input_get_unknown_commands", "1");
    LONGS_EQUAL(1, buffer->input_get_unknown_commands);
    gui_buffer_set (buffer, "input_get_unknown_commands", "0");
    LONGS_EQUAL(0, buffer->input_get_unknown_commands);
    gui_buffer_set (buffer, "input_get_unknown_commands", "2");
    LONGS_EQUAL(1, buffer->input_get_unknown_commands);
    gui_buffer_set (buffer, "input_get_unknown_commands", "0");
    LONGS_EQUAL(0, buffer->input_get_unknown_commands);

    /* input_get_empty */
    LONGS_EQUAL(0, buffer->input_get_empty);
    gui_buffer_set (buffer, "input_get_empty", "1");
    LONGS_EQUAL(1, buffer->input_get_empty);
    gui_buffer_set (buffer, "input_get_empty", "0");
    LONGS_EQUAL(0, buffer->input_get_empty);
    gui_buffer_set (buffer, "input_get_empty", "2");
    LONGS_EQUAL(1, buffer->input_get_empty);
    gui_buffer_set (buffer, "input_get_empty", "0");
    LONGS_EQUAL(0, buffer->input_get_empty);

    /* input_multiline */
    LONGS_EQUAL(0, buffer->input_multiline);
    gui_buffer_set (buffer, "input_multiline", "1");
    LONGS_EQUAL(1, buffer->input_multiline);
    gui_buffer_set (buffer, "input_multiline", "0");
    LONGS_EQUAL(0, buffer->input_multiline);
    gui_buffer_set (buffer, "input_multiline", "2");
    LONGS_EQUAL(1, buffer->input_multiline);
    gui_buffer_set (buffer, "input_multiline", "0");
    LONGS_EQUAL(0, buffer->input_multiline);

    /* localvar_set_xxx, localvar_del_xxx */
    gui_buffer_set (buffer, "localvar_set_test", "the value");
    STRCMP_EQUAL("the value",
                 (const char *)hashtable_get (buffer->local_variables, "test"));
    gui_buffer_set (buffer, "localvar_del_test", "");
    LONGS_EQUAL(0, hashtable_has_key (buffer->local_variables, "test"));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_set_pointer
 */

TEST(GuiBuffer, SetPointer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_compute_num_displayed
 */

TEST(GuiBuffer, ComputeNumDisplayed)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_add_value_num_displayed
 */

TEST(GuiBuffer, AddValueNumDisplayed)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_is_main
 */

TEST(GuiBuffer, IsMain)
{
    LONGS_EQUAL(0, gui_buffer_is_main ("", ""));
    LONGS_EQUAL(0, gui_buffer_is_main (NULL, NULL));
    LONGS_EQUAL(0, gui_buffer_is_main ("core", NULL));
    LONGS_EQUAL(0, gui_buffer_is_main ("core", ""));
    LONGS_EQUAL(0, gui_buffer_is_main (NULL, "weechat"));
    LONGS_EQUAL(0, gui_buffer_is_main ("", "weechat"));
    LONGS_EQUAL(0, gui_buffer_is_main ("test", "weechat"));
    LONGS_EQUAL(0, gui_buffer_is_main ("core", "test"));

    LONGS_EQUAL(1, gui_buffer_is_main ("core", "weechat"));
}

/*
 * Test functions:
 *   gui_buffer_search_main
 */

TEST(GuiBuffer, SearchMain)
{
    struct t_gui_buffer *buffer;

    POINTERS_EQUAL(gui_buffers, gui_buffer_search_main ());

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    POINTERS_EQUAL(gui_buffers, gui_buffer_search_main ());

    gui_buffer_move_to_number (gui_buffers, 2);
    POINTERS_EQUAL(gui_buffers->next_buffer, gui_buffer_search_main ());

    gui_buffer_move_to_number (gui_buffers, 2);
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_main ());

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_search_by_id
 */

TEST(GuiBuffer, SearchById)
{
    struct t_gui_buffer *buffer;
    long long id;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    POINTERS_EQUAL(NULL, gui_buffer_search_by_id (-1));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id (0));

    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_id (gui_buffers->id));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_id (buffer->id));

    id = buffer->id;
    gui_buffer_close (buffer);
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id (id));
}

/*
 * Test functions:
 *   gui_buffer_search_by_full_name
 */

TEST(GuiBuffer, SearchByFullName)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name (NULL));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name (""));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name ("xxx"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name ("weechat"));

    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_full_name ("core.weechat"));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_full_name ("core." TEST_BUFFER_NAME));

    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name ("CORE.weechat"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_full_name ("(?i)CORE.weechat"));

    POINTERS_EQUAL(NULL, gui_buffer_search_by_full_name ("CORE." TEST_BUFFER_NAME));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_full_name ("(?i)CORE." TEST_BUFFER_NAME));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_search
 */

TEST(GuiBuffer, Search)
{
    struct t_gui_buffer *buffer;
    char str_id[128];

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    POINTERS_EQUAL(gui_buffers, gui_buffer_search (NULL, NULL));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search (NULL, ""));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("", NULL));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("", ""));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("==", NULL));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("==", ""));
    POINTERS_EQUAL(NULL, gui_buffer_search ("==", "(?i)"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("==id", NULL));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("==id", ""));

    POINTERS_EQUAL(NULL, gui_buffer_search ("==", "xxx"));
    POINTERS_EQUAL(NULL, gui_buffer_search ("==", "weechat"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("==", "core.weechat"));
    POINTERS_EQUAL(buffer, gui_buffer_search ("==", "core." TEST_BUFFER_NAME));

    POINTERS_EQUAL(NULL, gui_buffer_search ("==id", "xxx"));
    POINTERS_EQUAL(NULL, gui_buffer_search ("==id", "-1"));
    POINTERS_EQUAL(NULL, gui_buffer_search ("==id", "0"));
    snprintf (str_id, sizeof (str_id), "%lld", gui_buffers->id);
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("==id", str_id));

    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("", ""));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("", "(?i)"));

    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("core", "weechat"));
    POINTERS_EQUAL(buffer, gui_buffer_search ("core", TEST_BUFFER_NAME));

    POINTERS_EQUAL(NULL, gui_buffer_search ("CORE", "WEECHAT"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("(?i)CORE", "weechat"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("core", "(?i)WEECHAT"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search ("(?i)CORE", "(?i)WEECHAT"));

    POINTERS_EQUAL(NULL, gui_buffer_search ("CORE", TEST_BUFFER_NAME));
    POINTERS_EQUAL(buffer, gui_buffer_search ("(?i)CORE", TEST_BUFFER_NAME));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_search_by_partial_name
 */

TEST(GuiBuffer, SearchByPartialName)
{
    struct t_gui_buffer *buffer, *buffer1, *buffer2;
    struct t_gui_buffer *name_exact, *name_end, *name_begin, *name_middle;
    struct t_gui_buffer *short_exact, *short_end, *short_begin, *short_middle;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    /* No name: the current buffer is returned. */
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name (NULL, NULL));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name (NULL, ""));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("", NULL));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("", ""));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("", "(?i)"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("core", "(?i)"));

    /* No buffer found */
    POINTERS_EQUAL(NULL, gui_buffer_search_by_partial_name (NULL, "zzz"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_partial_name ("zzz", "weechat"));

    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("core", "weechat"));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_partial_name ("core", TEST_BUFFER_NAME));

    POINTERS_EQUAL(NULL, gui_buffer_search_by_partial_name ("CORE", "WEECHAT"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("(?i)CORE", "weechat"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("core", "(?i)WEECHAT"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("(?i)CORE", "(?i)WEECHAT"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("(?i)CORE", "(?i)WEE"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("(?i)CORE", "(?i)CH"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("(?i)CORE", "(?i)CHAT"));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_partial_name ("(?i)CORE", "(?i)S"));

    POINTERS_EQUAL(NULL, gui_buffer_search_by_partial_name ("CORE", TEST_BUFFER_NAME));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_partial_name ("(?i)CORE", TEST_BUFFER_NAME));

    /*
     * Create one buffer for each possible match type on "abc", from the
     * lowest priority to the highest one: the expected buffer is always the
     * last one added in the list of buffers.
     */
    short_middle = gui_buffer_new (NULL, "buffer_short_middle",
                                   NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(short_middle);
    gui_buffer_set (short_middle, "short_name", "xxabcxx");
    name_middle = gui_buffer_new (NULL, "xxabcxx",
                                  NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(name_middle);
    short_begin = gui_buffer_new (NULL, "buffer_short_begin",
                                  NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(short_begin);
    gui_buffer_set (short_begin, "short_name", "abcxx");
    name_begin = gui_buffer_new (NULL, "abcxx",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(name_begin);
    short_end = gui_buffer_new (NULL, "buffer_short_end",
                                NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(short_end);
    gui_buffer_set (short_end, "short_name", "xxabc");
    name_end = gui_buffer_new (NULL, "xxabc",
                               NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(name_end);
    short_exact = gui_buffer_new (NULL, "buffer_short_exact",
                                  NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(short_exact);
    gui_buffer_set (short_exact, "short_name", "abc");
    name_exact = gui_buffer_new (NULL, "abc",
                                 NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(name_exact);

    /* Exact match on name */
    POINTERS_EQUAL(name_exact, gui_buffer_search_by_partial_name (NULL, "abc"));
    POINTERS_EQUAL(name_exact, gui_buffer_search_by_partial_name (NULL, "(?i)ABC"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_partial_name (NULL, "ABC"));
    gui_buffer_close (name_exact);

    /* Exact match on short name */
    POINTERS_EQUAL(short_exact, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (short_exact);

    /* Match at the end of name */
    POINTERS_EQUAL(name_end, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (name_end);

    /* Match at the end of short name */
    POINTERS_EQUAL(short_end, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (short_end);

    /* Match at the beginning of name */
    POINTERS_EQUAL(name_begin, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (name_begin);

    /* Match at the beginning of short name */
    POINTERS_EQUAL(short_begin, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (short_begin);

    /* Match in the middle of name */
    POINTERS_EQUAL(name_middle, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (name_middle);

    /* Match in the middle of short name */
    POINTERS_EQUAL(short_middle, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (short_middle);

    POINTERS_EQUAL(NULL, gui_buffer_search_by_partial_name (NULL, "abc"));

    /*
     * With a private buffer "abcbot" and a channel "#abc": the match at the
     * end of the channel name has priority over the match at the beginning
     * of the private buffer short name.
     */
    buffer1 = gui_buffer_new (NULL, "libera.abcbot",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    gui_buffer_set (buffer1, "short_name", "abcbot");
    buffer2 = gui_buffer_new (NULL, "libera.#abc",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);
    gui_buffer_set (buffer2, "short_name", "#abc");
    POINTERS_EQUAL(buffer2, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);

    /*
     * With two channels "##abc" and "#abc": the exact match on the short name
     * "#abc" has priority over the match at the end of the short name "##abc".
     */
    buffer1 = gui_buffer_new (NULL, "libera.##abc",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    gui_buffer_set (buffer1, "short_name", "##abc");
    buffer2 = gui_buffer_new (NULL, "libera.#abc",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);
    gui_buffer_set (buffer2, "short_name", "#abc");
    POINTERS_EQUAL(buffer2, gui_buffer_search_by_partial_name (NULL, "#abc"));
    POINTERS_EQUAL(buffer1, gui_buffer_search_by_partial_name (NULL, "##abc"));
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);

    /*
     * With two buffers matching with the same type, the search starts at the
     * buffer following the current one and wraps to the beginning of list.
     */
    buffer1 = gui_buffer_new (NULL, "abc1",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, "abc2",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);
    POINTERS_EQUAL(buffer1, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    POINTERS_EQUAL(buffer2, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    POINTERS_EQUAL(buffer1, gui_buffer_search_by_partial_name (NULL, "abc"));
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);

    /*
     * Upper and lower case chars with a different size in bytes: the match
     * at the end of name has priority over the match at the beginning.
     */
    buffer1 = gui_buffer_new (NULL, "\u1e9ez",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, "x\u1e9e",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);
    POINTERS_EQUAL(buffer2, gui_buffer_search_by_partial_name (NULL, "(?i)\u00df"));
    POINTERS_EQUAL(buffer2, gui_buffer_search_by_partial_name (NULL, "(?i)\u1e9e"));
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
    buffer1 = gui_buffer_new (NULL, "\u00df",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    POINTERS_EQUAL(buffer1, gui_buffer_search_by_partial_name (NULL, "(?i)\u1e9e"));
    gui_buffer_close (buffer1);
    buffer1 = gui_buffer_new (NULL, "buffer1",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    gui_buffer_set (buffer1, "short_name", "\u1e9ez");
    buffer2 = gui_buffer_new (NULL, "buffer2",
                              NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);
    gui_buffer_set (buffer2, "short_name", "x\u1e9e");
    POINTERS_EQUAL(buffer2, gui_buffer_search_by_partial_name (NULL, "(?i)\u00df"));
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);

    gui_buffer_close (buffer);

    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_partial_name ("core", "weechat"));
}

/*
 * Test functions:
 *   gui_buffer_search_by_number
 */

TEST(GuiBuffer, SearchByNumber)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    POINTERS_EQUAL(NULL, gui_buffer_search_by_number (-1));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_number (0));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_number (3));

    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_number (1));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_number (2));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_search_by_id_number_name
 */

TEST(GuiBuffer, SearchByIdNumberName)
{
    struct t_gui_buffer *buffer;
    char str_id[64];

    buffer = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                             NULL, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);

    /* Buffer not found */
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name (NULL));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name (""));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name ("xxx"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name ("-1"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name ("0"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name ("3"));

    /* Search by id. */
    snprintf (str_id, sizeof (str_id), "%lld", gui_buffers->id);
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_id_number_name (str_id));
    snprintf (str_id, sizeof (str_id), "%lld", buffer->id);
    POINTERS_EQUAL(buffer, gui_buffer_search_by_id_number_name (str_id));

    /* Search by number. */
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_id_number_name ("1"));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_id_number_name ("2"));

    /* Search by name. */
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_id_number_name ("weechat"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_id_number_name ("core.weechat"));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name ("CORE.WEECHAT"));
    POINTERS_EQUAL(gui_buffers, gui_buffer_search_by_id_number_name ("(?i)CORE.WEECHAT"));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_id_number_name (TEST_BUFFER_NAME));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_id_number_name ("core." TEST_BUFFER_NAME));
    POINTERS_EQUAL(NULL, gui_buffer_search_by_id_number_name ("CORE." TEST_BUFFER_NAME));
    POINTERS_EQUAL(buffer, gui_buffer_search_by_id_number_name ("(?i)CORE." TEST_BUFFER_NAME));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_search_range
 */

TEST(GuiBuffer, SearchRange)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_count_merged_buffers
 */

TEST(GuiBuffer, CountMergedBuffers)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_clear
 */

TEST(GuiBuffer, Clear)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_clear_older
 */

TEST(GuiBuffer, ClearOlder)
{
    struct t_gui_buffer *buffer;

    gui_buffer_clear_older (NULL, 0);

    buffer = gui_buffer_new_user ("test", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);

    gui_chat_printf_datetime_tags (buffer, 1000, 0, NULL, "line 1");
    gui_chat_printf_datetime_tags (buffer, 3000, 0, NULL, "line 2");
    gui_chat_printf_datetime_tags (buffer, 2000, 0, NULL, "line 3");
    gui_hotlist_add (buffer, GUI_HOTLIST_MESSAGE, NULL, 0);
    CHECK(buffer->hotlist);

    /* No line deleted. */
    gui_buffer_clear_older (buffer, 1000000000LL);
    LONGS_EQUAL(3, buffer->own_lines->lines_count);
    CHECK(buffer->hotlist);

    /* Some lines deleted: buffer is kept in hotlist. */
    gui_buffer_clear_older (buffer, 2500000000LL);
    LONGS_EQUAL(1, buffer->own_lines->lines_count);
    STRCMP_EQUAL("line 2", buffer->own_lines->first_line->data->message);
    CHECK(buffer->hotlist);

    /* All lines deleted: buffer is fully cleared. */
    gui_buffer_clear_older (buffer, 5000000000LL);
    LONGS_EQUAL(0, buffer->own_lines->lines_count);
    POINTERS_EQUAL(NULL, buffer->hotlist);

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_clear_all
 */

TEST(GuiBuffer, ClearAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_get_next_active_buffer
 */

TEST(GuiBuffer, GetNextActiveBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_get_previous_active_buffer
 */

TEST(GuiBuffer, GetPreviousActiveBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_get_index_previous
 */

TEST(GuiBuffer, VisitedGetIndexPrevious)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_get_index_next
 */

TEST(GuiBuffer, VisitedGetIndexNext)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_search
 */

TEST(GuiBuffer, VisitedSearch)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_search_by_number
 */

TEST(GuiBuffer, VisitedSearchByNumber)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_remove
 */

TEST(GuiBuffer, VisitedRemove)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_remove_by_buffer
 */

TEST(GuiBuffer, VisitedRemoveByBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_remove_all
 */

TEST(GuiBuffer, VisitedRemoveAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_visited_add
 */

TEST(GuiBuffer, VisitedAdd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_close
 */

TEST(GuiBuffer, Close)
{
    /* TODO: write tests */
}

/*
 * Signal callback: display the buffer received in signal data.
 */

int
signal_buffer_display_cb (const void *pointer, void *data,
                          const char *signal, const char *type_data,
                          void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    gui_buffer_set ((struct t_gui_buffer *)signal_data, "display", "1");

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_window_switch_to_buffer (buffer being closed)
 *
 * A callback displays a buffer which is being closed: nothing is done.
 */

TEST(GuiBuffer, DisplayBufferBeingClosed)
{
    struct t_gui_buffer *buffer;
    struct t_hook *hook;

    buffer = gui_buffer_new_user (TEST_BUFFER_NAME, GUI_BUFFER_TYPE_DEFAULT);
    CHECK(buffer);
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    hook = hook_signal (NULL, "buffer_localvar_removed",
                        &signal_buffer_display_cb, NULL, NULL);
    CHECK(hook);
    gui_buffer_close (buffer);
    unhook (hook);
    LONGS_EQUAL(0, gui_buffer_valid (buffer));
    POINTERS_EQUAL(gui_buffers, gui_current_window->buffer);
}

/*
 * Signal callback: close the buffer in "pointer".
 */

int
signal_buffer_close_pointer_cb (const void *pointer, void *data,
                                const char *signal, const char *type_data,
                                void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;
    (void) signal_data;

    gui_buffer_close ((struct t_gui_buffer *)pointer);

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_buffer_clear (buffer closed by a callback)
 *   gui_buffer_clear_all (buffer closed by a callback)
 */

TEST(GuiBuffer, ClearClosedByCallback)
{
    const char *signals[] = { "hotlist_changed", "buffer_cleared", NULL };
    struct t_gui_buffer *buffer, *buffer2;
    struct t_hook *hook;
    int i, all;

    for (i = 0; signals[i]; i++)
    {
        for (all = 0; all < 2; all++)
        {
            buffer = gui_buffer_new_user (TEST_BUFFER_NAME,
                                          GUI_BUFFER_TYPE_DEFAULT);
            CHECK(buffer);
            buffer2 = gui_buffer_new_user (TEST_BUFFER_NAME2,
                                           GUI_BUFFER_TYPE_DEFAULT);
            CHECK(buffer2);
            gui_chat_printf (buffer2, "test");
            gui_hotlist_clear (GUI_HOTLIST_MASK_MAX);
            CHECK(gui_hotlist_add (buffer, GUI_HOTLIST_MESSAGE, NULL, 0));
            hook = hook_signal (NULL, signals[i],
                                &signal_buffer_close_pointer_cb, buffer, NULL);
            CHECK(hook);
            if (all)
                gui_buffer_clear_all ();
            else
                gui_buffer_clear (buffer);
            unhook (hook);
            LONGS_EQUAL(0, gui_buffer_valid (buffer));
            LONGS_EQUAL((all) ? 0 : 1, buffer2->own_lines->lines_count);
            gui_buffer_close (buffer2);
        }
    }
}

/*
 * Test functions:
 *   gui_color_buffer_display (buffer closed by a callback)
 *   secure_buffer_display (buffer closed by a callback)
 *
 * Nothing is displayed on core buffer if the buffer is closed by a callback
 * when it is cleared.
 */

TEST(GuiBuffer, DisplayClosedOnClear)
{
    struct t_hook *hook;
    int i, lines_count;

    for (i = 0; i < 2; i++)
    {
        if (i == 0)
            gui_color_buffer_open ();
        else
            secure_buffer_open ();
        CHECK((i == 0) ? gui_color_buffer : secure_buffer);
        hook = hook_signal (NULL, "buffer_cleared",
                            &signal_buffer_close_pointer_cb,
                            (i == 0) ? gui_color_buffer : secure_buffer,
                            NULL);
        CHECK(hook);
        lines_count = gui_buffers->own_lines->lines_count;
        if (i == 0)
            gui_color_buffer_display ();
        else
            secure_buffer_display ();
        unhook (hook);
        POINTERS_EQUAL(NULL, (i == 0) ? gui_color_buffer : secure_buffer);
        LONGS_EQUAL(lines_count, gui_buffers->own_lines->lines_count);
    }
}

/* Actions done by the callback of signal "buffer_switch". */
enum t_test_gui_buffer_close_action
{
    TEST_CLOSE_ACTION_CLOSE_DISPLAYED = 0,
    TEST_CLOSE_ACTION_SWITCH_BACK,
    TEST_CLOSE_ACTION_CLOSE_WINDOW,
    TEST_CLOSE_NUM_ACTIONS,
};

int test_gui_buffer_close_action = 0;
int test_gui_buffer_close_count = 0;

/*
 * Signal callback: do an action when a buffer is displayed after another
 * buffer is closed (pointer is the buffer being closed).
 */

int
signal_buffer_switch_action_cb (const void *pointer, void *data,
                                const char *signal, const char *type_data,
                                void *signal_data)
{
    /* Make C++ compiler happy. */
    (void) data;
    (void) signal;
    (void) type_data;

    test_gui_buffer_close_count++;

    switch (test_gui_buffer_close_action)
    {
        case TEST_CLOSE_ACTION_CLOSE_DISPLAYED:
            /* Never close the core buffer. */
            if ((struct t_gui_buffer *)signal_data != gui_buffers)
                gui_buffer_close ((struct t_gui_buffer *)signal_data);
            break;
        case TEST_CLOSE_ACTION_SWITCH_BACK:
            gui_window_switch_to_buffer (gui_current_window,
                                         (struct t_gui_buffer *)pointer, 1);
            break;
        case TEST_CLOSE_ACTION_CLOSE_WINDOW:
            gui_window_close (gui_current_window);
            break;
    }

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_buffer_can_be_displayed
 *   gui_buffer_search_other
 *   gui_buffer_remove_from_windows
 *   gui_buffer_close (action in callback)
 *
 * When a buffer is closed, a callback of signal "buffer_switch" closes the
 * other buffer displayed, switches back to the buffer or closes the window.
 */

TEST(GuiBuffer, CloseActionInCallback)
{
    struct t_gui_buffer *buffer1, *buffer2;
    struct t_gui_window *ptr_window;
    struct t_gui_window_scroll *ptr_scroll;
    struct t_hook *hook;
    int action, merged, buffers_count;

    LONGS_EQUAL(0, gui_buffer_can_be_displayed (NULL));
    LONGS_EQUAL(1, gui_buffer_can_be_displayed (gui_buffers));

    buffers_count = gui_buffers_count;

    for (action = 0; action < TEST_CLOSE_NUM_ACTIONS; action++)
    {
        for (merged = 0; merged < 2; merged++)
        {
            buffer1 = gui_buffer_new_user (TEST_BUFFER_NAME,
                                           GUI_BUFFER_TYPE_DEFAULT);
            CHECK(buffer1);
            buffer2 = gui_buffer_new_user (TEST_BUFFER_NAME2,
                                           GUI_BUFFER_TYPE_DEFAULT);
            CHECK(buffer2);
            buffer1->closing = 1;
            LONGS_EQUAL(0, gui_buffer_can_be_displayed (buffer1));
            CHECK(gui_buffer_search_other (buffer2) != buffer1);
            buffer1->closing = 0;
            POINTERS_EQUAL(buffer1, gui_buffer_search_other (buffer2));

            if (merged)
                gui_buffer_merge (buffer2, buffer1);
            /* The two windows display the buffer closed. */
            CHECK(gui_window_split_horizontal (gui_current_window, 50));
            for (ptr_window = gui_windows; ptr_window;
                 ptr_window = ptr_window->next_window)
            {
                gui_window_switch_to_buffer (ptr_window, buffer1, 1);
                gui_window_switch_to_buffer (ptr_window, buffer2, 1);
                POINTERS_EQUAL(buffer2, ptr_window->buffer);
            }

            /* The first window is the first one switched to another buffer. */
            gui_window_switch (gui_windows);

            test_gui_buffer_close_action = action;
            test_gui_buffer_close_count = 0;
            hook = hook_signal (NULL, "buffer_switch",
                                &signal_buffer_switch_action_cb,
                                buffer2, NULL);
            CHECK(hook);
            gui_buffer_close (buffer2);
            unhook (hook);

            CHECK(test_gui_buffer_close_count > 0);
            LONGS_EQUAL(0, gui_buffer_valid (buffer2));
            LONGS_EQUAL((action == TEST_CLOSE_ACTION_CLOSE_DISPLAYED) ? 0 : 1,
                        gui_buffer_valid (buffer1));
            CHECK(gui_current_window);
            for (ptr_window = gui_windows; ptr_window;
                 ptr_window = ptr_window->next_window)
            {
                CHECK(ptr_window->buffer);
                LONGS_EQUAL(1, gui_buffer_valid (ptr_window->buffer));
                CHECK(ptr_window->scroll);
                POINTERS_EQUAL(ptr_window->buffer, ptr_window->scroll->buffer);
                for (ptr_scroll = ptr_window->scroll; ptr_scroll;
                     ptr_scroll = ptr_scroll->next_scroll)
                {
                    LONGS_EQUAL(1, gui_buffer_valid (ptr_scroll->buffer));
                }
                gui_window_switch_to_buffer (ptr_window, gui_buffers, 1);
            }

            gui_window_merge_all (gui_current_window);
            if (gui_buffer_valid (buffer1))
                gui_buffer_close (buffer1);
            LONGS_EQUAL(buffers_count, gui_buffers_count);
        }
    }
}

/*
 * Test functions:
 *   gui_buffer_switch_by_number
 */

TEST(GuiBuffer, SwitchByNumber)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_set_active_buffer
 */

TEST(GuiBuffer, SetActiveBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_switch_active_buffer
 */

TEST(GuiBuffer, SwitchActiveBuffer)
{
    struct t_gui_buffer *buffer1, *buffer2;
    struct t_gui_line *ptr_line;

    buffer1 = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);

    gui_chat_printf_datetime_tags (buffer1, 1000, 0, NULL, "line 1");
    gui_chat_printf_datetime_tags (buffer2, 2000, 0, NULL, "line 2");

    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);

    /* Not zoomed: scroll is kept (mixed lines are shared). */
    ptr_line = buffer1->mixed_lines->first_line;
    gui_current_window->scroll->start_line = ptr_line;
    gui_buffer_switch_active_buffer (buffer1);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    LONGS_EQUAL(0, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    POINTERS_EQUAL(buffer2->mixed_lines, buffer2->lines);
    POINTERS_EQUAL(ptr_line, gui_current_window->scroll->start_line);
    gui_buffer_switch_active_buffer (buffer2);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    POINTERS_EQUAL(ptr_line, gui_current_window->scroll->start_line);
    gui_window_scroll_bottom (gui_current_window);

    /* Zoomed: scroll is reset (own lines of buffer1 are not displayed). */
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(2, buffer1->active);
    gui_current_window->scroll->start_line = buffer1->own_lines->first_line;
    gui_current_window->scroll->start_line_pos = 1;
    gui_current_window->scroll->text_search_start_line =
        buffer1->own_lines->first_line;
    gui_buffer_switch_active_buffer (buffer1);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    LONGS_EQUAL(0, buffer1->active);
    LONGS_EQUAL(2, buffer2->active);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer1->lines);
    POINTERS_EQUAL(buffer2->own_lines, buffer2->lines);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    LONGS_EQUAL(0, gui_current_window->scroll->start_line_pos);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->text_search_start_line);

    gui_buffer_zoom (buffer2);
    gui_buffer_unmerge (buffer2, -1);

    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
}

/*
 * Test functions:
 *   gui_buffer_switch_active_buffer_previous
 */

TEST(GuiBuffer, SwitchActiveBufferPrevious)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_zoom
 */

TEST(GuiBuffer, Zoom)
{
    struct t_gui_buffer *buffer1, *buffer2;

    buffer1 = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);

    /* Buffer not merged: nothing is zoomed. */
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer1->zoomed);

    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);

    /* Zoom on active buffer. */
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(2, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    LONGS_EQUAL(1, buffer1->zoomed);
    LONGS_EQUAL(1, buffer2->zoomed);
    POINTERS_EQUAL(buffer1->own_lines, buffer1->lines);
    LONGS_EQUAL(1, buffer1->num_displayed);
    LONGS_EQUAL(0, buffer2->num_displayed);

    /* Unzoom. */
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    LONGS_EQUAL(0, buffer1->zoomed);
    LONGS_EQUAL(0, buffer2->zoomed);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer1->lines);
    LONGS_EQUAL(1, buffer1->num_displayed);
    LONGS_EQUAL(1, buffer2->num_displayed);

    gui_buffer_unmerge (buffer2, -1);

    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
}

/*
 * Test functions:
 *   gui_buffer_renumber
 */

TEST(GuiBuffer, Renumber)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_move_to_number
 */

TEST(GuiBuffer, MoveToNumber)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_swap
 */

TEST(GuiBuffer, Swap)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_merge
 */

TEST(GuiBuffer, Merge)
{
    struct t_gui_buffer *buffer1, *buffer2, *buffer3, *buffer4;

    buffer1 = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);

    /* Invalid arguments: nothing is merged. */
    gui_buffer_merge (NULL, NULL);
    gui_buffer_merge (buffer2, NULL);
    gui_buffer_merge (NULL, buffer1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);

    /*
     * No window is displaying the target buffer: the merged buffer becomes
     * the active one in the group.
     */
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(2, buffer2->number);
    LONGS_EQUAL(0, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    gui_buffer_unmerge (buffer2, -1);

    /*
     * A window is displaying the buffer that is merged: it stays the active
     * one in the group.
     */
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(0, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    gui_buffer_unmerge (buffer2, -1);

    /*
     * A window is displaying the target buffer: it must stay the active one
     * in the group, otherwise the window would display a buffer that is not
     * the active one.
     */
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    gui_buffer_unmerge (buffer2, -1);

    buffer3 = gui_buffer_new (NULL, "test3",
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer3);
    gui_chat_printf_datetime_tags (buffer1, 1000, 0, NULL, "line 1");
    gui_chat_printf_datetime_tags (buffer2, 2000, 0, NULL, "line 2");
    gui_chat_printf_datetime_tags (buffer3, 3000, 0, NULL, "line 3");

    /*
     * Merge a buffer into a zoomed group of merged buffers: the merged
     * buffer is zoomed too (hidden) and the mixed lines contain the lines
     * of all buffers.
     */
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_merge (buffer2, buffer1);
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(2, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    gui_buffer_merge (buffer3, buffer1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(2, buffer2->number);
    LONGS_EQUAL(2, buffer3->number);
    LONGS_EQUAL(2, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    LONGS_EQUAL(0, buffer3->active);
    LONGS_EQUAL(1, buffer1->zoomed);
    LONGS_EQUAL(1, buffer2->zoomed);
    LONGS_EQUAL(1, buffer3->zoomed);
    POINTERS_EQUAL(buffer1->own_lines, buffer1->lines);
    LONGS_EQUAL(1, buffer1->num_displayed);
    LONGS_EQUAL(0, buffer2->num_displayed);
    LONGS_EQUAL(0, buffer3->num_displayed);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer2->mixed_lines);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer3->mixed_lines);
    LONGS_EQUAL(3, buffer1->mixed_lines->lines_count);
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(0, buffer1->zoomed);
    LONGS_EQUAL(0, buffer2->zoomed);
    LONGS_EQUAL(0, buffer3->zoomed);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer1->lines);
    LONGS_EQUAL(3, buffer1->lines->lines_count);
    gui_buffer_unmerge (buffer3, -1);
    gui_buffer_unmerge (buffer2, -1);

    /*
     * Merge a zoomed group of merged buffers into a buffer which is not
     * zoomed: the group is not zoomed any more and the mixed lines contain
     * the lines of all buffers.
     */
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    gui_buffer_merge (buffer3, buffer2);
    gui_buffer_zoom (buffer2);
    LONGS_EQUAL(2, buffer2->active);
    LONGS_EQUAL(0, buffer3->active);
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(2, buffer2->number);
    LONGS_EQUAL(2, buffer3->number);
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    LONGS_EQUAL(0, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    LONGS_EQUAL(0, buffer3->active);
    LONGS_EQUAL(0, buffer1->zoomed);
    LONGS_EQUAL(0, buffer2->zoomed);
    LONGS_EQUAL(0, buffer3->zoomed);
    POINTERS_EQUAL(buffer2->mixed_lines, buffer2->lines);
    LONGS_EQUAL(1, buffer1->num_displayed);
    LONGS_EQUAL(1, buffer2->num_displayed);
    LONGS_EQUAL(1, buffer3->num_displayed);
    LONGS_EQUAL(3, buffer2->mixed_lines->lines_count);
    gui_buffer_unmerge (buffer3, -1);
    gui_buffer_unmerge (buffer2, -1);

    /*
     * Merge a group of merged buffers into a buffer: the old mixed lines of
     * the group are freed and a window scrolled in the group does not point
     * to these lines any more.
     */
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    gui_buffer_merge (buffer3, buffer2);
    POINTERS_EQUAL(buffer2, gui_current_window->scroll->buffer);
    LONGS_EQUAL(2, buffer2->mixed_lines->lines_count);
    gui_current_window->scroll->start_line = buffer2->mixed_lines->first_line;
    gui_current_window->scroll->scrolling = 1;
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(2, buffer2->number);
    LONGS_EQUAL(2, buffer3->number);
    POINTERS_EQUAL(buffer2, gui_current_window->scroll->buffer);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    LONGS_EQUAL(0, gui_current_window->scroll->scrolling);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer2->mixed_lines);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer3->mixed_lines);
    LONGS_EQUAL(3, buffer1->mixed_lines->lines_count);
    gui_buffer_unmerge (buffer3, -1);
    gui_buffer_unmerge (buffer2, -1);

    buffer4 = gui_buffer_new (NULL, "test4",
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer4);
    gui_chat_printf_datetime_tags (buffer4, 4000, 0, NULL, "line 4");

    /*
     * Merge a group of two merged buffers into another group of two merged
     * buffers: the old mixed lines of both groups are freed and a window
     * scrolled in the group does not point to these lines any more.
     */
    gui_buffer_merge (buffer2, buffer1);
    gui_window_switch_to_buffer (gui_current_window, buffer3, 1);
    gui_buffer_merge (buffer4, buffer3);
    POINTERS_EQUAL(buffer3, gui_current_window->scroll->buffer);
    LONGS_EQUAL(2, buffer1->mixed_lines->lines_count);
    LONGS_EQUAL(2, buffer3->mixed_lines->lines_count);
    gui_current_window->scroll->start_line = buffer3->mixed_lines->first_line;
    gui_current_window->scroll->scrolling = 1;
    gui_buffer_merge (buffer3, buffer1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(2, buffer2->number);
    LONGS_EQUAL(2, buffer3->number);
    LONGS_EQUAL(2, buffer4->number);
    POINTERS_EQUAL(buffer3, gui_current_window->scroll->buffer);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    LONGS_EQUAL(0, gui_current_window->scroll->scrolling);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer2->mixed_lines);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer3->mixed_lines);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer4->mixed_lines);
    LONGS_EQUAL(4, buffer1->mixed_lines->lines_count);
    gui_buffer_unmerge_all ();

    /*
     * Merge a group of three merged buffers into a buffer: the old mixed
     * lines of the group are freed and a window scrolled in the group does
     * not point to these lines any more.
     */
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    gui_buffer_merge (buffer3, buffer2);
    gui_buffer_merge (buffer4, buffer2);
    POINTERS_EQUAL(buffer2, gui_current_window->scroll->buffer);
    LONGS_EQUAL(3, buffer2->mixed_lines->lines_count);
    gui_current_window->scroll->start_line =
        buffer2->mixed_lines->last_line;
    gui_current_window->scroll->scrolling = 1;
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(2, buffer2->number);
    LONGS_EQUAL(2, buffer3->number);
    LONGS_EQUAL(2, buffer4->number);
    POINTERS_EQUAL(buffer2, gui_current_window->scroll->buffer);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    LONGS_EQUAL(0, gui_current_window->scroll->scrolling);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer2->mixed_lines);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer3->mixed_lines);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer4->mixed_lines);
    LONGS_EQUAL(4, buffer1->mixed_lines->lines_count);
    gui_buffer_unmerge_all ();

    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
    gui_buffer_close (buffer3);
    gui_buffer_close (buffer4);
}

/*
 * Test functions:
 *   gui_buffer_unmerge
 */

TEST(GuiBuffer, Unmerge)
{
    struct t_gui_buffer *buffer1, *buffer2, *buffer3;

    buffer1 = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);
    buffer3 = gui_buffer_new (NULL, "test3",
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer3);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);
    LONGS_EQUAL(4, buffer3->number);

    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);

    /* Invalid arguments or buffer not merged: nothing is unmerged. */
    gui_buffer_unmerge (NULL, -1);
    gui_buffer_unmerge (buffer1, -1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);
    LONGS_EQUAL(4, buffer3->number);

    /* Two merged buffers. */
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(2, buffer2->number);
    LONGS_EQUAL(3, buffer3->number);
    gui_buffer_unmerge (buffer2, -1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);
    LONGS_EQUAL(4, buffer3->number);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    POINTERS_EQUAL(NULL, buffer1->mixed_lines);
    POINTERS_EQUAL(NULL, buffer2->mixed_lines);
    POINTERS_EQUAL(buffer1->own_lines, buffer1->lines);
    POINTERS_EQUAL(buffer2->own_lines, buffer2->lines);

    /*
     * Two merged buffers, zoomed, with activity on the hidden buffer: once
     * unmerged, buffers are not zoomed any more and the hidden buffer is
     * removed from hotlist when it is displayed (issue #215).
     */
    gui_buffer_merge (buffer2, buffer1);
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(2, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    LONGS_EQUAL(1, buffer1->zoomed);
    LONGS_EQUAL(1, buffer2->zoomed);
    gui_hotlist_add (buffer2, GUI_HOTLIST_MESSAGE, NULL, 0);
    CHECK(gui_hotlist_search (gui_hotlist, buffer2));
    gui_buffer_unmerge (buffer2, -1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    LONGS_EQUAL(0, buffer1->zoomed);
    LONGS_EQUAL(0, buffer2->zoomed);
    LONGS_EQUAL(0, buffer2->num_displayed);
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    LONGS_EQUAL(1, buffer2->num_displayed);
    gui_hotlist_remove_buffer (buffer2, 0);
    POINTERS_EQUAL(NULL, gui_hotlist_search (gui_hotlist, buffer2));
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);

    /*
     * Three merged buffers, unmerge a buffer which is not the active one:
     * the active buffer is unchanged.
     */
    gui_buffer_merge (buffer2, buffer1);
    gui_buffer_merge (buffer3, buffer1);
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    LONGS_EQUAL(0, buffer3->active);
    gui_buffer_unmerge (buffer2, -1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    LONGS_EQUAL(0, buffer3->active);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer1->lines);
    POINTERS_EQUAL(buffer1->mixed_lines, buffer3->mixed_lines);
    gui_buffer_unmerge (buffer3, -1);

    /*
     * Three merged buffers, unmerge the active buffer: another merged buffer
     * becomes active.
     */
    gui_buffer_merge (buffer2, buffer1);
    gui_buffer_merge (buffer3, buffer1);
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_unmerge (buffer1, -1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(1, buffer2->active + buffer3->active);
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_unmerge (buffer3, -1);

    /*
     * Three merged buffers, zoomed, unmerge a hidden buffer: the unmerged
     * buffer is not zoomed any more, the other ones stay zoomed.
     */
    gui_buffer_merge (buffer2, buffer1);
    gui_buffer_merge (buffer3, buffer1);
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(2, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);
    LONGS_EQUAL(0, buffer3->active);
    gui_buffer_unmerge (buffer2, -1);
    LONGS_EQUAL(2, buffer1->number);
    LONGS_EQUAL(3, buffer2->number);
    LONGS_EQUAL(2, buffer3->number);
    LONGS_EQUAL(2, buffer1->active);
    LONGS_EQUAL(1, buffer2->active);
    LONGS_EQUAL(0, buffer3->active);
    POINTERS_EQUAL(buffer1->own_lines, buffer1->lines);
    LONGS_EQUAL(1, buffer1->zoomed);
    LONGS_EQUAL(0, buffer2->zoomed);
    LONGS_EQUAL(1, buffer3->zoomed);
    gui_buffer_unmerge (buffer3, -1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(1, buffer3->active);
    LONGS_EQUAL(0, buffer1->zoomed);
    LONGS_EQUAL(0, buffer3->zoomed);

    /*
     * Three merged buffers, zoomed, unmerge the zoomed buffer: the unmerged
     * buffer is not zoomed any more, the zoom goes to another buffer.
     */
    gui_buffer_merge (buffer2, buffer1);
    gui_buffer_merge (buffer3, buffer1);
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_zoom (buffer1);
    LONGS_EQUAL(2, buffer1->active);
    gui_buffer_unmerge (buffer1, -1);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer1->zoomed);
    POINTERS_EQUAL(buffer1->own_lines, buffer1->lines);
    LONGS_EQUAL(2, buffer2->active + buffer3->active);
    CHECK((buffer2->active == 2) || (buffer3->active == 2));
    LONGS_EQUAL(1, buffer2->zoomed);
    LONGS_EQUAL(1, buffer3->zoomed);
    gui_buffer_unmerge_all ();

    /*
     * Three merged buffers, window scrolled on a line of another buffer
     * (also saved by text search), unmerge the displayed buffer: the scroll
     * and the line saved by text search are reset.
     */
    gui_chat_printf_datetime_tags (buffer1, 1000, 0, NULL, "line 1");
    gui_chat_printf_datetime_tags (buffer2, 2000, 0, NULL, "line 2");
    gui_chat_printf_datetime_tags (buffer3, 3000, 0, NULL, "line 3");
    gui_buffer_merge (buffer2, buffer1);
    gui_buffer_merge (buffer3, buffer1);
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    gui_buffer_set_active_buffer (buffer1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    POINTERS_EQUAL(buffer2,
                   buffer1->mixed_lines->first_line->next_line->data->buffer);
    gui_current_window->scroll->start_line =
        buffer1->mixed_lines->first_line->next_line;
    gui_current_window->scroll->first_line_displayed = 0;
    gui_current_window->scroll->scrolling = 1;
    gui_current_window->scroll->text_search_start_line =
        buffer1->mixed_lines->first_line->next_line;
    gui_buffer_unmerge (buffer1, -1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    POINTERS_EQUAL(buffer1->own_lines, buffer1->lines);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->start_line);
    LONGS_EQUAL(1, gui_current_window->scroll->first_line_displayed);
    LONGS_EQUAL(0, gui_current_window->scroll->scrolling);
    POINTERS_EQUAL(NULL, gui_current_window->scroll->text_search_start_line);

    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
    gui_buffer_close (buffer3);
}

/*
 * Test functions:
 *   gui_buffer_unmerge (buffer closed by a callback of signal "buffer_moved")
 */

TEST(GuiBuffer, UnmergeBufferClosedOnMove)
{
    struct t_gui_buffer *buffer1, *buffer2, *buffer3;
    struct t_hook *signal_moved, *signal_unmerged;
    int count_unmerged, *refresh_needed;

    buffer1 = gui_buffer_new (NULL, TEST_BUFFER_NAME,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, TEST_BUFFER_NAME2,
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer2);
    buffer3 = gui_buffer_new (NULL, "test3",
                              NULL, NULL, NULL,
                              NULL, NULL, NULL);
    CHECK(buffer3);

    /* Buffer 3 is moved when buffer 1 is unmerged. */
    gui_buffer_merge (buffer2, buffer1);
    LONGS_EQUAL(buffer1->number, buffer2->number);
    LONGS_EQUAL(buffer1->number + 1, buffer3->number);

    /*
     * The data of the hook is freed by unhook: it receives the value of
     * "gui_window_refresh_needed" when the first signal "buffer_moved" is
     * sent (-1 if not sent).
     */
    refresh_needed = (int *)malloc (sizeof (*refresh_needed));
    CHECK(refresh_needed);
    *refresh_needed = -1;
    gui_window_refresh_needed = 0;
    count_unmerged = 0;
    signal_moved = hook_signal (NULL, "buffer_moved",
                                &signal_buffer_moved_close_cb,
                                buffer1, refresh_needed);
    signal_unmerged = hook_signal (NULL, "buffer_unmerged",
                                   &signal_buffer_unmerged_count_cb,
                                   &count_unmerged, NULL);
    gui_buffer_unmerge (buffer1, -1);

    /* Signal "buffer_moved" sent at the end of the unmerge operation. */
    LONGS_EQUAL(1, *refresh_needed);
    unhook (signal_moved);
    unhook (signal_unmerged);

    /*
     * Buffer 1 closed: signal "buffer_unmerged" is not sent (if it was sent
     * with the closed buffer, the read of the buffer would be detected only
     * with valgrind or a sanitizer).
     */
    CHECK(!gui_buffer_valid (buffer1));
    LONGS_EQUAL(0, count_unmerged);
    LONGS_EQUAL(0, gui_buffer_move_depth);
    CHECK(gui_buffer_valid (buffer2));
    CHECK(gui_buffer_valid (buffer3));
    LONGS_EQUAL(1, gui_buffer_count_merged_buffers (buffer2->number));
    LONGS_EQUAL(buffer2->number + 1, buffer3->number);

    gui_buffer_close (buffer2);
    gui_buffer_close (buffer3);
}

/*
 * Test functions:
 *   gui_buffer_unmerge (buffers moved by a callback of signal "buffer_moved")
 *   gui_buffer_save_old_numbers
 *   gui_buffer_send_signal_buffer_moved
 */

TEST(GuiBuffer, UnmergeBufferMovedOnMove)
{
    struct t_gui_buffer *buffers[5], *ptr_buffer;
    struct t_hook *signal_moved;
    int i, initial_numbers[5];
    char name[32];

    for (i = 0; i < 5; i++)
    {
        snprintf (name, sizeof (name), "test%d", i + 1);
        buffers[i] = gui_buffer_new (NULL, name,
                                     NULL, NULL, NULL,
                                     NULL, NULL, NULL);
        CHECK(buffers[i]);
    }
    gui_buffer_merge (buffers[1], buffers[0]);
    for (i = 0; i < 5; i++)
    {
        initial_numbers[i] = buffers[i]->number;
    }

    /*
     * Unmerge buffer 2: buffers 3 to 5 are moved; on first signal, the
     * callback moves buffer 1 to number 1 and creates a new buffer
     * (buffer 2 is unmerged: it receives signal "buffer_unmerged" but not
     * "buffer_moved").
     */
    signal_buffer_moved_count = 0;
    signal_buffer_moved_action = SIGNAL_BUFFER_MOVED_ACTION_MOVE_NEW;
    signal_buffer_moved_action_buffer1 = buffers[0];
    signal_buffer_moved_new_buffer = NULL;
    signal_moved = hook_signal (NULL, "buffer_moved",
                                &signal_buffer_moved_record_cb,
                                NULL, NULL);
    gui_buffer_unmerge (buffers[1], -1);
    unhook (signal_moved);
    CHECK(signal_buffer_moved_new_buffer);
    LONGS_EQUAL(1, buffers[0]->number);
    test_gui_buffer_check_signal_moved ("unmerge", buffers, initial_numbers,
                                        5, 1);

    gui_buffer_close (signal_buffer_moved_new_buffer);
    for (i = 0; i < 5; i++)
    {
        gui_buffer_close (buffers[i]);
    }
    signal_buffer_moved_action = 0;
    signal_buffer_moved_action_buffer1 = NULL;
    signal_buffer_moved_new_buffer = NULL;
    ptr_buffer = gui_buffer_search_main ();
    POINTERS_EQUAL(gui_buffers, ptr_buffer);
    LONGS_EQUAL(1, ptr_buffer->number);
}

/*
 * Test functions:
 *   gui_buffer_move_to_number (buffers closed, unmerged or swapped by a
 *                              callback of signal "buffer_moved")
 *   gui_buffer_save_old_numbers
 *   gui_buffer_send_signal_buffer_moved
 */

TEST(GuiBuffer, MoveToNumberSignalBufferMoved)
{
    struct t_gui_buffer *buffers[4], *ptr_buffer;
    struct t_hook *signal_moved;
    int action, i, initial_numbers[4];
    char name[32];

    for (action = SIGNAL_BUFFER_MOVED_ACTION_CLOSE;
         action <= SIGNAL_BUFFER_MOVED_ACTION_SWAP; action++)
    {
        for (i = 0; i < 4; i++)
        {
            snprintf (name, sizeof (name), "test%d", i + 1);
            buffers[i] = gui_buffer_new (NULL, name,
                                         NULL, NULL, NULL,
                                         NULL, NULL, NULL);
            CHECK(buffers[i]);
        }
        gui_buffer_merge (buffers[1], buffers[0]);
        for (i = 0; i < 4; i++)
        {
            initial_numbers[i] = buffers[i]->number;
        }

        /*
         * Move buffer 4 to number 1: the first signal is sent for buffer 4,
         * the callback closes it, unmerges buffer 2 or swaps buffers 1 and 3.
         *
         * With "close", a read of the closed buffer is detected only with
         * valgrind or a sanitizer.
         *
         * With "unmerge" and "swap", the signals of the move done by the
         * callback must be sent at the end of the first move: the signals
         * sent by the swap itself do not reach the running callback (hooks
         * are not called recursively).
         */
        signal_buffer_moved_count = 0;
        signal_buffer_moved_action = action;
        signal_buffer_moved_action_buffer1 =
            (action == SIGNAL_BUFFER_MOVED_ACTION_UNMERGE) ?
            buffers[1] : buffers[0];
        signal_buffer_moved_action_buffer2 = buffers[2];
        signal_buffer_moved_new_buffer = NULL;
        signal_moved = hook_signal (NULL, "buffer_moved",
                                    &signal_buffer_moved_record_cb,
                                    NULL, NULL);
        gui_buffer_move_to_number (buffers[3], 1);
        unhook (signal_moved);
        CHECK(signal_buffer_moved_count >= 1);
        POINTERS_EQUAL(buffers[3], signal_buffer_moved_buffers[0]);
        switch (action)
        {
            case SIGNAL_BUFFER_MOVED_ACTION_CLOSE:
                CHECK(!gui_buffer_valid (buffers[3]));
                break;
            case SIGNAL_BUFFER_MOVED_ACTION_UNMERGE:
                LONGS_EQUAL(buffers[0]->number + 1, buffers[1]->number);
                break;
            case SIGNAL_BUFFER_MOVED_ACTION_SWAP:
                LONGS_EQUAL(buffers[2]->number + 1, buffers[0]->number);
                break;
        }
        test_gui_buffer_check_signal_moved (
            (action == SIGNAL_BUFFER_MOVED_ACTION_CLOSE) ? "close" :
            ((action == SIGNAL_BUFFER_MOVED_ACTION_UNMERGE) ? "unmerge" : "swap"),
            buffers, initial_numbers, 4, -1);

        for (i = 0; i < 4; i++)
        {
            if (gui_buffer_valid (buffers[i]))
                gui_buffer_close (buffers[i]);
        }
    }

    signal_buffer_moved_action = 0;
    signal_buffer_moved_action_buffer1 = NULL;
    signal_buffer_moved_action_buffer2 = NULL;
    ptr_buffer = gui_buffer_search_main ();
    POINTERS_EQUAL(gui_buffers, ptr_buffer);
    LONGS_EQUAL(1, ptr_buffer->number);
}

/*
 * Test functions:
 *   gui_buffer_unmerge_all
 */

TEST(GuiBuffer, UnmergeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_hide
 */

TEST(GuiBuffer, Hide)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_hide_all
 */

TEST(GuiBuffer, HideAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_unhide
 */

TEST(GuiBuffer, Unhide)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_unhide_all
 */

TEST(GuiBuffer, UnhideAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_sort_by_layout_number
 */

TEST(GuiBuffer, SortByLayoutNumber)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_undo_snap
 */

TEST(GuiBuffer, UndoSnap)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_undo_snap_free
 */

TEST(GuiBuffer, UndoSnapFree)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_undo_add
 */

TEST(GuiBuffer, UndoAdd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_undo_free
 */

TEST(GuiBuffer, UndoFree)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_undo_free_all
 */

TEST(GuiBuffer, UndoFreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_input_move_to_buffer
 */

TEST(GuiBuffer, InputMoveToBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_jump_smart
 */

TEST(GuiBuffer, JumpSmart)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_jump_last_visible_number
 */

TEST(GuiBuffer, JumpLastVisibleNumber)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_jump_last_buffer_displayed
 */

TEST(GuiBuffer, JumpLastBufferDisplayed)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_jump_visited_by_index
 */

TEST(GuiBuffer, JumpVisitedByIndex)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_jump_previously_visited_buffer
 */

TEST(GuiBuffer, JumpPreviouslyVisitedBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_jump_next_visited_buffer
 */

TEST(GuiBuffer, JumpNextVisitedBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_hdata_buffer_cb
 */

TEST(GuiBuffer, HdataBufferCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_hdata_input_undo_cb
 */

TEST(GuiBuffer, HdataInputUndoCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_hdata_buffer_visited_cb
 */

TEST(GuiBuffer, HdataBufferVisitedCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_add_to_infolist
 */

TEST(GuiBuffer, AddToInfolist)
{
    struct t_gui_buffer *buffer;
    struct t_infolist *infolist;
    struct t_gui_nick_group *group;
    int i, found_test;
    char name[64];
    const char *ptr_name;

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, gui_buffer_add_to_infolist (NULL, NULL));
    LONGS_EQUAL(0, gui_buffer_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, gui_buffer_add_to_infolist (NULL, gui_buffers));
    POINTERS_EQUAL(NULL, infolist->items);

    buffer = gui_buffer_new_user (TEST_BUFFER_NAME, GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_buffer_set (buffer, "short_name", "short");
    gui_buffer_set (buffer, "title", "the title");
    gui_buffer_set (buffer, "modes", "+nt");
    gui_buffer_set (buffer, "input_prompt", "prompt");
    gui_buffer_set (buffer, "input", "some input");
    gui_buffer_set (buffer, "input_pos", "4");
    gui_buffer_set (buffer, "input_multiline", "1");
    gui_buffer_set (buffer, "highlight_words", "word1,word2");
    gui_buffer_set (buffer, "highlight_regex", "^test");
    gui_buffer_set (buffer, "highlight_disable_regex", "^nohl");
    gui_buffer_set (buffer, "highlight_tags_restrict", "irc_privmsg");
    gui_buffer_set (buffer, "highlight_tags", "nick_alice");
    gui_buffer_set (buffer, "hotlist_max_level_nicks_add", "bob:2");
    gui_buffer_set (buffer, "key_bind_meta-a", "/test a");
    gui_buffer_set (buffer, "key_bind_meta-b", "/test b");
    gui_buffer_set (buffer, "localvar_set_test", "value");
    gui_buffer_set (buffer, "nicklist", "1");
    group = gui_nicklist_add_group (buffer, NULL, "group", "blue", 1);
    CHECK(group);
    CHECK(gui_nicklist_add_nick (buffer, group, "alice", NULL, NULL, NULL, 1));
    CHECK(gui_nicklist_add_nick (buffer, group, "bob", NULL, NULL, NULL, 0));
    gui_chat_printf (buffer, "line 1");

    LONGS_EQUAL(1, gui_buffer_add_to_infolist (infolist, buffer));
    CHECK(infolist->items);
    POINTERS_EQUAL(NULL, infolist->items->next_item);

    infolist_reset_item_cursor (infolist);
    CHECK(infolist_next (infolist));
    POINTERS_EQUAL(buffer, infolist_pointer (infolist, "pointer"));
    LONGS_EQUAL(0, infolist_integer (infolist, "current_buffer"));
    CHECK(infolist_longlong (infolist, "id") == buffer->id);
    LONGS_EQUAL(0, infolist_integer (infolist, "opening"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "plugin"));
    STRCMP_EQUAL("core", infolist_string (infolist, "plugin_name"));
    LONGS_EQUAL(buffer->number, infolist_integer (infolist, "number"));
    LONGS_EQUAL(buffer->layout_number,
                infolist_integer (infolist, "layout_number"));
    STRCMP_EQUAL(TEST_BUFFER_NAME, infolist_string (infolist, "name"));
    STRCMP_EQUAL("core." TEST_BUFFER_NAME,
                 infolist_string (infolist, "full_name"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "old_full_name"));
    STRCMP_EQUAL("short", infolist_string (infolist, "short_name"));
    LONGS_EQUAL(GUI_BUFFER_TYPE_FORMATTED, infolist_integer (infolist, "type"));
    LONGS_EQUAL(buffer->notify, infolist_integer (infolist, "notify"));
    LONGS_EQUAL(0, infolist_integer (infolist, "num_displayed"));
    LONGS_EQUAL(1, infolist_integer (infolist, "active"));
    LONGS_EQUAL(0, infolist_integer (infolist, "hidden"));
    LONGS_EQUAL(0, infolist_integer (infolist, "zoomed"));
    LONGS_EQUAL(1, infolist_integer (infolist, "print_hooks_enabled"));
    LONGS_EQUAL(1, infolist_integer (infolist, "day_change"));
    LONGS_EQUAL(1, infolist_integer (infolist, "clear"));
    LONGS_EQUAL(1, infolist_integer (infolist, "filter"));
    LONGS_EQUAL(0, infolist_integer (infolist, "closing"));
    LONGS_EQUAL(0, infolist_integer (infolist, "lines_hidden"));
    CHECK(infolist_longlong (infolist, "lines_last_id_assigned")
          == buffer->lines_last_id_assigned);
    LONGS_EQUAL(1, infolist_integer (infolist, "time_for_each_line"));
    LONGS_EQUAL(1, infolist_integer (infolist, "prefix_for_each_line"));
    LONGS_EQUAL(1, infolist_integer (infolist, "nicklist_display_groups"));
    LONGS_EQUAL(buffer->nicklist_count,
                infolist_integer (infolist, "nicklist_count"));
    LONGS_EQUAL(buffer->nicklist_visible_count,
                infolist_integer (infolist, "nicklist_visible_count"));
    LONGS_EQUAL(buffer->nicklist_groups_count,
                infolist_integer (infolist, "nicklist_groups_count"));
    LONGS_EQUAL(2, infolist_integer (infolist, "nicklist_nicks_count"));
    LONGS_EQUAL(1, infolist_integer (infolist, "nicklist_nicks_visible_count"));
    CHECK(infolist_longlong (infolist, "nicklist_last_id_assigned")
          == buffer->nicklist_last_id_assigned);
    STRCMP_EQUAL("the title", infolist_string (infolist, "title"));
    STRCMP_EQUAL("+nt", infolist_string (infolist, "modes"));
    LONGS_EQUAL(1, infolist_integer (infolist, "input"));
    LONGS_EQUAL(1, infolist_integer (infolist, "input_multiline"));
    STRCMP_EQUAL("prompt", infolist_string (infolist, "input_prompt"));
    STRCMP_EQUAL("some input", infolist_string (infolist, "input_buffer"));
    LONGS_EQUAL(buffer->input_buffer_alloc,
                infolist_integer (infolist, "input_buffer_alloc"));
    LONGS_EQUAL(10, infolist_integer (infolist, "input_buffer_size"));
    LONGS_EQUAL(10, infolist_integer (infolist, "input_buffer_length"));
    LONGS_EQUAL(4, infolist_integer (infolist, "input_buffer_pos"));
    LONGS_EQUAL(0, infolist_integer (infolist, "num_history"));
    LONGS_EQUAL(GUI_BUFFER_SEARCH_DISABLED,
                infolist_integer (infolist, "text_search"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "text_search_regex_compiled"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "text_search_input"));
    STRCMP_EQUAL("word1,word2", infolist_string (infolist, "highlight_words"));
    STRCMP_EQUAL("^nohl", infolist_string (infolist, "highlight_disable_regex"));
    CHECK(infolist_pointer (infolist, "highlight_disable_regex_compiled"));
    STRCMP_EQUAL("^test", infolist_string (infolist, "highlight_regex"));
    CHECK(infolist_pointer (infolist, "highlight_regex_compiled"));
    STRCMP_EQUAL("irc_privmsg",
                 infolist_string (infolist, "highlight_tags_restrict"));
    STRCMP_EQUAL("nick_alice", infolist_string (infolist, "highlight_tags"));
    STRCMP_EQUAL("bob:2", infolist_string (infolist, "hotlist_max_level_nicks"));
    LONGS_EQUAL(2, infolist_integer (infolist, "keys_count"));
    STRCMP_EQUAL("meta-a", infolist_string (infolist, "key_00000"));
    STRCMP_EQUAL("/test a", infolist_string (infolist, "key_command_00000"));
    STRCMP_EQUAL("meta-b", infolist_string (infolist, "key_00001"));
    STRCMP_EQUAL("/test b", infolist_string (infolist, "key_command_00001"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "key_00002"));

    /* Local variables. */
    found_test = 0;
    for (i = 0; i < buffer->local_variables->items_count; i++)
    {
        snprintf (name, sizeof (name), "localvar_name_%05d", i);
        ptr_name = infolist_string (infolist, name);
        CHECK(ptr_name);
        snprintf (name, sizeof (name), "localvar_value_%05d", i);
        STRCMP_EQUAL(
            (const char *)hashtable_get (buffer->local_variables, ptr_name),
            infolist_string (infolist, name));
        if (strcmp (ptr_name, "test") == 0)
            found_test = 1;
    }
    LONGS_EQUAL(1, found_test);
    snprintf (name, sizeof (name), "localvar_name_%05d",
              buffer->local_variables->items_count);
    POINTERS_EQUAL(NULL, infolist_string (infolist, name));

    CHECK(!infolist_next (infolist));

    /* Current buffer. */
    LONGS_EQUAL(1, gui_buffer_add_to_infolist (infolist,
                                               gui_current_window->buffer));
    CHECK(infolist_prev (infolist));
    POINTERS_EQUAL(gui_current_window->buffer,
                   infolist_pointer (infolist, "pointer"));
    LONGS_EQUAL(1, infolist_integer (infolist, "current_buffer"));
    LONGS_EQUAL(1, infolist_integer (infolist, "num_displayed"));

    infolist_free (infolist);
    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_buffer_dump_hexa
 */

TEST(GuiBuffer, DumpHexa)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_buffer_print_log
 */

TEST(GuiBuffer, PrintLog)
{
    /* TODO: write tests */
}
