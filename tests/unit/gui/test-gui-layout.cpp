/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test layout functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/weechat.h"
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-layout.h"
#include "src/gui/gui-window.h"
#include "src/plugins/weechat-plugin.h"

extern void gui_buffer_visited_remove_all ();
extern void gui_layout_buffer_remove (struct t_gui_layout *layout,
                                      struct t_gui_layout_buffer *layout_buffer);
extern void gui_layout_window_remove (struct t_gui_layout_window *layout_window);
extern void gui_layout_window_assign_all_buffers (void);
}

TEST_GROUP(GuiLayout)
{
};

/*
 * Return the names of visited buffers, separated by commas.
 */

const char *
test_gui_layout_visited_buffers (void)
{
    static char names[1024];
    struct t_gui_buffer_visited *ptr_visited;

    names[0] = '\0';
    for (ptr_visited = gui_buffers_visited; ptr_visited;
         ptr_visited = ptr_visited->next_buffer)
    {
        if (names[0])
            strcat (names, ",");
        strcat (names, ptr_visited->buffer->name);
    }
    return names;
}

/*
 * Search a buffer layout by buffer name.
 */

struct t_gui_layout_buffer *
test_gui_layout_buffer_search (struct t_gui_layout *layout,
                               const char *buffer_name)
{
    struct t_gui_layout_buffer *ptr_layout_buffer;

    for (ptr_layout_buffer = layout->layout_buffers; ptr_layout_buffer;
         ptr_layout_buffer = ptr_layout_buffer->next_layout)
    {
        if (strcmp (ptr_layout_buffer->buffer_name, buffer_name) == 0)
            return ptr_layout_buffer;
    }
    return NULL;
}

/*
 * Test functions:
 *   gui_layout_window_add
 */

TEST(GuiLayout, WindowAdd)
{
    struct t_gui_layout_window *layout_windows, *root, *child1, *child2;

    layout_windows = NULL;

    POINTERS_EQUAL(NULL, gui_layout_window_add (NULL, 1, NULL, 0, 0,
                                                NULL, NULL));

    root = gui_layout_window_add (&layout_windows, 1, NULL, 0, 0, NULL, NULL);
    CHECK(root);
    POINTERS_EQUAL(root, layout_windows);

    /* Root already exists. */
    POINTERS_EQUAL(NULL, gui_layout_window_add (&layout_windows, 2, NULL,
                                                0, 0, NULL, NULL));
    POINTERS_EQUAL(root, layout_windows);

    child1 = gui_layout_window_add (&layout_windows, 2, root, 30, 1,
                                    "core", "weechat");
    CHECK(child1);
    POINTERS_EQUAL(root, child1->parent_node);
    LONGS_EQUAL(30, child1->split_pct);
    LONGS_EQUAL(1, child1->split_horiz);
    STRCMP_EQUAL("core", child1->plugin_name);
    STRCMP_EQUAL("weechat", child1->buffer_name);
    child2 = gui_layout_window_add (&layout_windows, 3, root, 70, 1,
                                    NULL, NULL);
    CHECK(child2);
    POINTERS_EQUAL(child1, root->child1);
    POINTERS_EQUAL(child2, root->child2);
    POINTERS_EQUAL(NULL, child2->plugin_name);
    POINTERS_EQUAL(NULL, child2->buffer_name);

    /* Parent has already two children. */
    POINTERS_EQUAL(NULL, gui_layout_window_add (&layout_windows, 4, root,
                                                50, 0, "core", "weechat"));
    POINTERS_EQUAL(child1, root->child1);
    POINTERS_EQUAL(child2, root->child2);

    gui_layout_window_remove (layout_windows);
}

/*
 * Test functions:
 *   gui_layout_window_apply
 */

TEST(GuiLayout, WindowApply)
{
    struct t_gui_layout *layout;
    struct t_gui_buffer *buffer1, *buffer2, *buffer3;

    gui_layout_window_apply (NULL, -1);

    buffer1 = gui_buffer_new (NULL, "test1", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, "test2", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);
    buffer3 = gui_buffer_new (NULL, "test3", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer3);

    gui_buffer_visited_remove_all ();

    /* Layout: test1 in top window (current), weechat in bottom window. */
    CHECK(gui_window_split_horizontal (gui_current_window, 50));
    gui_window_switch_to_buffer (gui_current_window, buffer1, 1);
    layout = gui_layout_alloc ("test");
    CHECK(layout);
    gui_layout_add (layout);
    gui_layout_window_store (layout);

    /* Single window, switch to test2 then test3. */
    gui_window_merge_all (gui_current_window);
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    gui_window_switch_to_buffer (gui_current_window, buffer3, 1);
    STRCMP_EQUAL("weechat,test1,test2,test3",
                 test_gui_layout_visited_buffers ());

    /*
     * Apply layout: the switches done to build the windows are not added to
     * visited buffers, only the switch from test3 to test1 in current window.
     */
    gui_layout_window_apply (layout, layout->internal_id_current_window);
    CHECK(gui_windows->next_window);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    STRCMP_EQUAL("weechat,test2,test3,test1",
                 test_gui_layout_visited_buffers ());

    /* Visited buffers frozen: list is not updated at all. */
    gui_window_merge_all (gui_current_window);
    gui_window_switch_to_buffer (gui_current_window, buffer2, 1);
    STRCMP_EQUAL("weechat,test3,test1,test2",
                 test_gui_layout_visited_buffers ());
    gui_buffers_visited_frozen = 1;
    gui_layout_window_apply (layout, layout->internal_id_current_window);
    gui_buffers_visited_frozen = 0;
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    STRCMP_EQUAL("weechat,test3,test1,test2",
                 test_gui_layout_visited_buffers ());

    gui_window_merge_all (gui_current_window);
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 1);
    gui_layout_remove (layout);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
    gui_buffer_close (buffer3);
    gui_buffer_visited_remove_all ();
}

/*
 * Test functions:
 *   gui_layout_window_store_on_exit
 */

TEST(GuiLayout, WindowStoreOnExit)
{
    struct t_gui_layout *layout, *ptr_layout_zoom;
    struct t_gui_window *window;

    gui_layout_window_store_on_exit (NULL);

    layout = gui_layout_alloc ("test");
    CHECK(layout);
    gui_layout_add (layout);

    /* No zoom: current windows are stored. */
    gui_layout_window_store_on_exit (layout);
    CHECK(layout->layout_windows);
    POINTERS_EQUAL(NULL, layout->layout_windows->child1);
    POINTERS_EQUAL(NULL, layout->layout_windows->child2);
    STRCMP_EQUAL("core", layout->layout_windows->plugin_name);
    STRCMP_EQUAL("weechat", layout->layout_windows->buffer_name);

    /* Zoom: windows stored before zoom are moved to the layout. */
    window = gui_window_split_horizontal (gui_current_window, 50);
    CHECK(window);
    gui_window_zoom (gui_current_window);
    POINTERS_EQUAL(NULL, gui_windows->next_window);
    ptr_layout_zoom = gui_layout_search (GUI_LAYOUT_ZOOM);
    CHECK(ptr_layout_zoom);
    gui_layout_window_store_on_exit (layout);
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_ZOOM));
    CHECK(layout->layout_windows);
    CHECK(layout->layout_windows->child1);
    CHECK(layout->layout_windows->child2);
    LONGS_EQUAL(50, layout->layout_windows->split_pct);
    LONGS_EQUAL(1, layout->layout_windows->split_horiz);

    /* Zoom while upgrading: current windows are stored, zoom is kept. */
    window = gui_window_split_horizontal (gui_current_window, 50);
    CHECK(window);
    gui_window_zoom (gui_current_window);
    ptr_layout_zoom = gui_layout_search (GUI_LAYOUT_ZOOM);
    CHECK(ptr_layout_zoom);
    weechat_upgrading = 1;
    gui_layout_window_store_on_exit (layout);
    weechat_upgrading = 0;
    POINTERS_EQUAL(ptr_layout_zoom, gui_layout_search (GUI_LAYOUT_ZOOM));
    CHECK(layout->layout_windows);
    POINTERS_EQUAL(NULL, layout->layout_windows->child1);
    POINTERS_EQUAL(NULL, layout->layout_windows->child2);

    /* Zoom layout used as layout: current windows are stored. */
    gui_layout_window_store_on_exit (ptr_layout_zoom);
    POINTERS_EQUAL(ptr_layout_zoom, gui_layout_search (GUI_LAYOUT_ZOOM));
    POINTERS_EQUAL(NULL, ptr_layout_zoom->layout_windows->child1);
    POINTERS_EQUAL(NULL, ptr_layout_zoom->layout_windows->child2);

    gui_layout_remove (ptr_layout_zoom);
    gui_layout_remove (layout);
    gui_window_merge_all (gui_current_window);
}

/*
 * Test functions:
 *   gui_layout_search
 *   gui_layout_alloc
 *   gui_layout_add
 *   gui_layout_rename
 *   gui_layout_free
 *   gui_layout_remove
 */

TEST(GuiLayout, SearchAddRenameRemove)
{
    struct t_gui_layout *layout1, *layout2, *layout3;
    struct t_gui_layout *old_layouts, *old_last_layout, *old_layout_current;

    /* Use an empty list of layouts (existing layouts are restored at end). */
    old_layouts = gui_layouts;
    old_last_layout = last_gui_layout;
    old_layout_current = gui_layout_current;
    gui_layouts = NULL;
    last_gui_layout = NULL;
    gui_layout_current = NULL;

    POINTERS_EQUAL(NULL, gui_layout_search (NULL));
    POINTERS_EQUAL(NULL, gui_layout_search (""));
    POINTERS_EQUAL(NULL, gui_layout_search ("test1"));

    POINTERS_EQUAL(NULL, gui_layout_alloc (NULL));
    POINTERS_EQUAL(NULL, gui_layout_alloc (""));
    LONGS_EQUAL(0, gui_layout_add (NULL));

    /* Allocated layout is not in the list until added. */
    layout1 = gui_layout_alloc ("test1");
    CHECK(layout1);
    STRCMP_EQUAL("test1", layout1->name);
    POINTERS_EQUAL(NULL, layout1->layout_buffers);
    POINTERS_EQUAL(NULL, layout1->layout_windows);
    POINTERS_EQUAL(NULL, gui_layout_search ("test1"));
    LONGS_EQUAL(1, gui_layout_add (layout1));
    POINTERS_EQUAL(layout1, gui_layout_search ("test1"));
    POINTERS_EQUAL(NULL, gui_layout_search ("TEST1"));

    /* Layout with same name: not added. */
    layout2 = gui_layout_alloc ("test1");
    CHECK(layout2);
    LONGS_EQUAL(0, gui_layout_add (layout2));
    gui_layout_free (layout2);

    layout2 = gui_layout_alloc ("test2");
    LONGS_EQUAL(1, gui_layout_add (layout2));
    layout3 = gui_layout_alloc ("test3");
    LONGS_EQUAL(1, gui_layout_add (layout3));
    POINTERS_EQUAL(layout1, gui_layouts);
    POINTERS_EQUAL(layout3, last_gui_layout);
    POINTERS_EQUAL(layout2, layout1->next_layout);
    POINTERS_EQUAL(layout1, layout2->prev_layout);

    /* Rename. */
    gui_layout_rename (NULL, "test");
    gui_layout_rename (layout2, NULL);
    gui_layout_rename (layout2, "");
    STRCMP_EQUAL("test2", layout2->name);
    gui_layout_rename (layout2, "test2b");
    STRCMP_EQUAL("test2b", layout2->name);
    POINTERS_EQUAL(NULL, gui_layout_search ("test2"));
    POINTERS_EQUAL(layout2, gui_layout_search ("test2b"));

    /* Remove layout in the middle, then first, then last (current). */
    gui_layout_remove (NULL);
    gui_layout_remove (layout2);
    POINTERS_EQUAL(layout3, layout1->next_layout);
    POINTERS_EQUAL(layout1, layout3->prev_layout);
    gui_layout_remove (layout1);
    POINTERS_EQUAL(layout3, gui_layouts);
    POINTERS_EQUAL(NULL, layout3->prev_layout);
    gui_layout_current = layout3;
    gui_layout_remove (layout3);
    POINTERS_EQUAL(NULL, gui_layouts);
    POINTERS_EQUAL(NULL, last_gui_layout);
    POINTERS_EQUAL(NULL, gui_layout_current);

    /* Free current layout (not in list). */
    gui_layout_free (NULL);
    layout1 = gui_layout_alloc ("test1");
    gui_layout_current = layout1;
    gui_layout_free (layout1);
    POINTERS_EQUAL(NULL, gui_layout_current);

    /* Remove all layouts. */
    gui_layout_add (gui_layout_alloc ("test1"));
    gui_layout_add (gui_layout_alloc ("test2"));
    gui_layout_remove_all ();
    POINTERS_EQUAL(NULL, gui_layouts);
    POINTERS_EQUAL(NULL, last_gui_layout);

    gui_layouts = old_layouts;
    last_gui_layout = old_last_layout;
    gui_layout_current = old_layout_current;
}

/*
 * Test functions:
 *   gui_layout_buffer_remove
 *   gui_layout_buffer_remove_all
 *   gui_layout_buffer_add
 *   gui_layout_buffer_get_number
 */

TEST(GuiLayout, BufferAddGetNumber)
{
    struct t_gui_layout *layout;
    struct t_gui_layout_buffer *layout_buffer1, *layout_buffer2;
    struct t_gui_layout_buffer *layout_buffer3;
    int number, merge_order;

    layout = gui_layout_alloc ("test");
    CHECK(layout);

    POINTERS_EQUAL(NULL, gui_layout_buffer_add (NULL, "core", "weechat", 1));
    POINTERS_EQUAL(NULL, gui_layout_buffer_add (layout, NULL, "weechat", 1));
    POINTERS_EQUAL(NULL, gui_layout_buffer_add (layout, "core", NULL, 1));

    layout_buffer1 = gui_layout_buffer_add (layout, "core", "weechat", 1);
    CHECK(layout_buffer1);
    STRCMP_EQUAL("core", layout_buffer1->plugin_name);
    STRCMP_EQUAL("weechat", layout_buffer1->buffer_name);
    LONGS_EQUAL(1, layout_buffer1->number);
    layout_buffer2 = gui_layout_buffer_add (layout, "irc", "server.libera", 2);
    layout_buffer3 = gui_layout_buffer_add (layout, "irc", "libera.#test", 2);
    POINTERS_EQUAL(layout_buffer1, layout->layout_buffers);
    POINTERS_EQUAL(layout_buffer3, layout->last_layout_buffer);
    POINTERS_EQUAL(layout_buffer2, layout_buffer1->next_layout);
    POINTERS_EQUAL(layout_buffer2, layout_buffer3->prev_layout);

    /* Get number and merge order. */
    gui_layout_buffer_get_number (NULL, "core", "weechat",
                                  &number, &merge_order);
    LONGS_EQUAL(0, number);
    LONGS_EQUAL(0, merge_order);
    gui_layout_buffer_get_number (layout, NULL, "weechat",
                                  &number, &merge_order);
    LONGS_EQUAL(0, number);
    gui_layout_buffer_get_number (layout, "core", NULL, &number, &merge_order);
    LONGS_EQUAL(0, number);
    gui_layout_buffer_get_number (layout, "core", "weechat",
                                  &number, &merge_order);
    LONGS_EQUAL(1, number);
    LONGS_EQUAL(0, merge_order);
    gui_layout_buffer_get_number (layout, "irc", "server.libera",
                                  &number, &merge_order);
    LONGS_EQUAL(2, number);
    LONGS_EQUAL(0, merge_order);
    gui_layout_buffer_get_number (layout, "irc", "libera.#test",
                                  &number, &merge_order);
    LONGS_EQUAL(2, number);
    LONGS_EQUAL(1, merge_order);
    gui_layout_buffer_get_number (layout, "core", "libera.#test",
                                  &number, &merge_order);
    LONGS_EQUAL(0, number);
    LONGS_EQUAL(0, merge_order);

    /* Remove buffer layout in the middle, then all. */
    gui_layout_buffer_remove (NULL, layout_buffer2);
    gui_layout_buffer_remove (layout, layout_buffer2);
    POINTERS_EQUAL(layout_buffer3, layout_buffer1->next_layout);
    POINTERS_EQUAL(layout_buffer1, layout_buffer3->prev_layout);
    gui_layout_buffer_get_number (layout, "irc", "libera.#test",
                                  &number, &merge_order);
    LONGS_EQUAL(2, number);
    LONGS_EQUAL(0, merge_order);
    gui_layout_buffer_remove_all (NULL);
    gui_layout_buffer_remove_all (layout);
    POINTERS_EQUAL(NULL, layout->layout_buffers);
    POINTERS_EQUAL(NULL, layout->last_layout_buffer);

    gui_layout_free (layout);
}

/*
 * Test functions:
 *   gui_layout_buffer_reset
 *   gui_layout_buffer_get_number_all
 *   gui_layout_buffer_store
 *   gui_layout_buffer_apply
 */

TEST(GuiLayout, BufferStoreApply)
{
    struct t_gui_layout *layout;
    struct t_gui_layout_buffer *ptr_layout_buffer1, *ptr_layout_buffer2;
    struct t_gui_buffer *buffer1, *buffer2;
    int number1, number2;

    gui_layout_buffer_store (NULL);
    gui_layout_buffer_apply (NULL);

    buffer1 = gui_buffer_new (NULL, "test1", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, "test2", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);
    number1 = buffer1->number;
    number2 = buffer2->number;
    LONGS_EQUAL(number1 + 1, number2);

    /* Store buffers. */
    layout = gui_layout_alloc ("test");
    CHECK(layout);
    gui_layout_buffer_store (layout);
    CHECK(layout->layout_buffers);
    STRCMP_EQUAL("core", layout->layout_buffers->plugin_name);
    STRCMP_EQUAL("weechat", layout->layout_buffers->buffer_name);
    LONGS_EQUAL(1, layout->layout_buffers->number);
    ptr_layout_buffer1 = test_gui_layout_buffer_search (layout, "test1");
    CHECK(ptr_layout_buffer1);
    STRCMP_EQUAL("core", ptr_layout_buffer1->plugin_name);
    LONGS_EQUAL(number1, ptr_layout_buffer1->number);
    ptr_layout_buffer2 = test_gui_layout_buffer_search (layout, "test2");
    CHECK(ptr_layout_buffer2);
    LONGS_EQUAL(number2, ptr_layout_buffer2->number);
    POINTERS_EQUAL(ptr_layout_buffer2, layout->last_layout_buffer);
    LONGS_EQUAL(number1, buffer1->layout_number);
    LONGS_EQUAL(number2, buffer2->layout_number);

    /* Reset layout number in buffers. */
    gui_layout_buffer_reset ();
    LONGS_EQUAL(0, gui_buffers->layout_number);
    LONGS_EQUAL(0, buffer1->layout_number);
    LONGS_EQUAL(0, buffer2->layout_number);

    /* Apply layout with buffers swapped. */
    ptr_layout_buffer1->number = number2;
    ptr_layout_buffer2->number = number1;
    gui_layout_buffer_apply (layout);
    LONGS_EQUAL(1, gui_buffers->number);
    LONGS_EQUAL(number2, buffer1->number);
    LONGS_EQUAL(number1, buffer2->number);
    LONGS_EQUAL(number2, buffer1->layout_number);
    LONGS_EQUAL(number1, buffer2->layout_number);

    /* Apply layout with buffers merged: first one is active. */
    ptr_layout_buffer1->number = number1;
    ptr_layout_buffer2->number = number1;
    gui_buffer_merge (buffer2, gui_buffers);
    gui_layout_buffer_apply (layout);
    LONGS_EQUAL(1, gui_buffers->number);
    LONGS_EQUAL(number1, buffer1->number);
    LONGS_EQUAL(number1, buffer2->number);
    LONGS_EQUAL(0, buffer1->layout_number_merge_order);
    LONGS_EQUAL(1, buffer2->layout_number_merge_order);
    LONGS_EQUAL(1, buffer1->active);
    LONGS_EQUAL(0, buffer2->active);

    gui_layout_free (layout);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
    gui_layout_buffer_reset ();
}

/*
 * Test functions:
 *   gui_layout_window_remove
 *   gui_layout_window_remove_all
 *   gui_layout_window_reset
 *   gui_layout_window_search_by_id
 *   gui_layout_window_store_tree
 *   gui_layout_window_store
 */

TEST(GuiLayout, WindowStoreSearch)
{
    struct t_gui_layout *layout;
    struct t_gui_layout_window *root;
    struct t_gui_window *old_window, *new_window;
    struct t_gui_buffer *buffer1;

    gui_layout_window_store (NULL);
    gui_layout_window_remove_all (NULL);
    gui_layout_window_remove (NULL);
    POINTERS_EQUAL(NULL, gui_layout_window_search_by_id (NULL, 1));

    gui_window_merge_all (gui_current_window);
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 0);

    buffer1 = gui_buffer_new (NULL, "test1", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);

    /*
     * Two windows: new window at top (current, weechat), old window at
     * bottom (test1).
     */
    old_window = gui_current_window;
    new_window = gui_window_split_horizontal (gui_current_window, 40);
    CHECK(new_window);
    POINTERS_EQUAL(new_window, gui_current_window);
    gui_window_switch_to_buffer (old_window, buffer1, 0);

    layout = gui_layout_alloc ("test");
    CHECK(layout);
    gui_layout_window_store (layout);
    root = layout->layout_windows;
    CHECK(root);
    LONGS_EQUAL(1, root->internal_id);
    POINTERS_EQUAL(NULL, root->parent_node);
    LONGS_EQUAL(40, root->split_pct);
    LONGS_EQUAL(1, root->split_horiz);
    POINTERS_EQUAL(NULL, root->plugin_name);
    CHECK(root->child1);
    CHECK(root->child2);
    LONGS_EQUAL(4, layout->internal_id);
    LONGS_EQUAL(2, root->child1->internal_id);
    LONGS_EQUAL(3, root->child2->internal_id);
    LONGS_EQUAL(3, layout->internal_id_current_window);
    POINTERS_EQUAL(root, root->child1->parent_node);
    STRCMP_EQUAL("core", root->child1->plugin_name);
    STRCMP_EQUAL("test1", root->child1->buffer_name);
    STRCMP_EQUAL("core", root->child2->plugin_name);
    STRCMP_EQUAL("weechat", root->child2->buffer_name);

    /* Search by id. */
    POINTERS_EQUAL(root, gui_layout_window_search_by_id (root, 1));
    POINTERS_EQUAL(root->child1,
                   gui_layout_window_search_by_id (root,
                                                   root->child1->internal_id));
    POINTERS_EQUAL(root->child2,
                   gui_layout_window_search_by_id (root,
                                                   root->child2->internal_id));
    POINTERS_EQUAL(NULL, gui_layout_window_search_by_id (root, 4));

    /* Store again: old windows are replaced. */
    gui_window_merge_all (gui_current_window);
    gui_layout_window_store (layout);
    root = layout->layout_windows;
    CHECK(root);
    LONGS_EQUAL(1, root->internal_id);
    POINTERS_EQUAL(NULL, root->child1);
    POINTERS_EQUAL(NULL, root->child2);
    LONGS_EQUAL(1, layout->internal_id_current_window);
    LONGS_EQUAL(2, layout->internal_id);

    /* Remove all windows. */
    gui_layout_window_remove_all (layout);
    POINTERS_EQUAL(NULL, layout->layout_windows);

    /* Reset layout of windows. */
    gui_window_set_layout_plugin_name (gui_current_window, "core");
    gui_window_set_layout_buffer_name (gui_current_window, "weechat");
    gui_layout_window_reset ();
    POINTERS_EQUAL(NULL, gui_current_window->layout_plugin_name);
    POINTERS_EQUAL(NULL, gui_current_window->layout_buffer_name);

    gui_layout_free (layout);
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 0);
    gui_buffer_close (buffer1);
}

/*
 * Test functions:
 *   gui_layout_window_check_buffer
 *   gui_layout_window_assign_buffer
 *   gui_layout_window_assign_all_buffers
 */

TEST(GuiLayout, WindowCheckAssignBuffer)
{
    struct t_gui_buffer *buffer1, *buffer2;

    buffer1 = gui_buffer_new (NULL, "test1", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer1);
    buffer2 = gui_buffer_new (NULL, "test2", NULL, NULL, NULL, NULL, NULL, NULL);
    CHECK(buffer2);

    gui_window_merge_all (gui_current_window);
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 0);
    gui_layout_window_reset ();

    /* No layout in window. */
    LONGS_EQUAL(-1, gui_layout_window_check_buffer (gui_current_window));
    gui_window_set_layout_plugin_name (gui_current_window, "core");
    LONGS_EQUAL(-1, gui_layout_window_check_buffer (gui_current_window));

    /* Layout buffer not displayed. */
    gui_window_set_layout_buffer_name (gui_current_window, "test1");
    POINTERS_EQUAL(gui_buffers, gui_current_window->buffer);
    LONGS_EQUAL(0, gui_layout_window_check_buffer (gui_current_window));

    /* Assign another buffer: no change. */
    gui_layout_window_assign_buffer (buffer2);
    POINTERS_EQUAL(gui_buffers, gui_current_window->buffer);

    /* Assign the layout buffer. */
    gui_layout_window_assign_buffer (buffer1);
    POINTERS_EQUAL(buffer1, gui_current_window->buffer);
    LONGS_EQUAL(1, gui_layout_window_check_buffer (gui_current_window));

    /* Assign all buffers. */
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 0);
    gui_window_set_layout_buffer_name (gui_current_window, "test2");
    gui_layout_window_assign_all_buffers ();
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    LONGS_EQUAL(1, gui_layout_window_check_buffer (gui_current_window));

    /* Layout buffer not found: no change. */
    gui_window_set_layout_buffer_name (gui_current_window, "xxx");
    gui_layout_window_assign_all_buffers ();
    POINTERS_EQUAL(buffer2, gui_current_window->buffer);
    LONGS_EQUAL(0, gui_layout_window_check_buffer (gui_current_window));

    gui_layout_window_reset ();
    gui_window_switch_to_buffer (gui_current_window, gui_buffers, 0);
    gui_buffer_close (buffer1);
    gui_buffer_close (buffer2);
}

/*
 * Test functions:
 *   gui_layout_store_on_exit
 */

TEST(GuiLayout, StoreOnExit)
{
    struct t_gui_layout *layout, *old_layout_current;

    old_layout_current = gui_layout_current;
    gui_layout_current = NULL;
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_DEFAULT_NAME));

    /* Nothing stored. */
    config_file_option_set (config_look_save_layout_on_exit, "none", 1);
    gui_layout_store_on_exit ();
    POINTERS_EQUAL(NULL, gui_layout_current);
    POINTERS_EQUAL(NULL, gui_layout_search (GUI_LAYOUT_DEFAULT_NAME));

    /* Buffers: "default" layout created and used. */
    config_file_option_set (config_look_save_layout_on_exit, "buffers", 1);
    gui_layout_store_on_exit ();
    layout = gui_layout_search (GUI_LAYOUT_DEFAULT_NAME);
    CHECK(layout);
    POINTERS_EQUAL(layout, gui_layout_current);
    CHECK(layout->layout_buffers);
    POINTERS_EQUAL(NULL, layout->layout_windows);

    /* Windows: current layout is used. */
    config_file_option_set (config_look_save_layout_on_exit, "windows", 1);
    gui_layout_store_on_exit ();
    POINTERS_EQUAL(layout, gui_layout_search (GUI_LAYOUT_DEFAULT_NAME));
    POINTERS_EQUAL(layout, gui_layout_current);
    CHECK(layout->layout_windows);

    /* All, with existing "default" layout (not current). */
    gui_layout_buffer_remove_all (layout);
    gui_layout_window_remove_all (layout);
    gui_layout_current = NULL;
    config_file_option_set (config_look_save_layout_on_exit, "all", 1);
    gui_layout_store_on_exit ();
    POINTERS_EQUAL(layout, gui_layout_search (GUI_LAYOUT_DEFAULT_NAME));
    POINTERS_EQUAL(layout, gui_layout_current);
    CHECK(layout->layout_buffers);
    CHECK(layout->layout_windows);

    gui_layout_remove (layout);
    config_file_option_reset (config_look_save_layout_on_exit, 1);
    gui_layout_current = old_layout_current;
}

/*
 * Test functions:
 *   gui_layout_hdata_layout_buffer_cb
 *   gui_layout_hdata_layout_window_cb
 *   gui_layout_hdata_layout_cb
 */

TEST(GuiLayout, Hdata)
{
    struct t_gui_layout *layout, *old_layout_current;
    struct t_hdata *hdata;

    layout = gui_layout_alloc ("test");
    CHECK(layout);
    gui_layout_add (layout);
    old_layout_current = gui_layout_current;
    gui_layout_current = layout;

    hdata = hook_hdata_get (NULL, "layout");
    CHECK(hdata);
    LONGS_EQUAL(WEECHAT_HDATA_STRING, hdata_get_var_type (hdata, "name"));
    LONGS_EQUAL(WEECHAT_HDATA_POINTER,
                hdata_get_var_type (hdata, "layout_windows"));
    LONGS_EQUAL(WEECHAT_HDATA_INTEGER,
                hdata_get_var_type (hdata, "internal_id_current_window"));
    POINTERS_EQUAL(gui_layouts, hdata_get_list (hdata, "gui_layouts"));
    POINTERS_EQUAL(layout, hdata_get_list (hdata, "last_gui_layout"));
    POINTERS_EQUAL(layout, hdata_get_list (hdata, "gui_layout_current"));
    STRCMP_EQUAL("test", hdata_string (hdata, layout, "name"));

    hdata = hook_hdata_get (NULL, "layout_buffer");
    CHECK(hdata);
    LONGS_EQUAL(WEECHAT_HDATA_STRING,
                hdata_get_var_type (hdata, "plugin_name"));
    LONGS_EQUAL(WEECHAT_HDATA_INTEGER, hdata_get_var_type (hdata, "number"));

    hdata = hook_hdata_get (NULL, "layout_window");
    CHECK(hdata);
    LONGS_EQUAL(WEECHAT_HDATA_POINTER, hdata_get_var_type (hdata, "child1"));
    LONGS_EQUAL(WEECHAT_HDATA_INTEGER,
                hdata_get_var_type (hdata, "split_pct"));

    gui_layout_remove (layout);
    gui_layout_current = old_layout_current;
}

/*
 * Test functions:
 *   gui_layout_buffer_add_to_infolist
 *   gui_layout_window_add_to_infolist
 *   gui_layout_add_to_infolist
 */

TEST(GuiLayout, AddToInfolist)
{
    struct t_gui_layout *layout, *old_layout_current;
    struct t_gui_layout_buffer *layout_buffer;
    struct t_gui_layout_window *root, *child1;
    struct t_infolist *infolist;

    layout = gui_layout_alloc ("test");
    CHECK(layout);
    layout_buffer = gui_layout_buffer_add (layout, "core", "weechat", 1);
    CHECK(layout_buffer);
    root = gui_layout_window_add (&layout->layout_windows, 1, NULL, 30, 1,
                                  NULL, NULL);
    CHECK(root);
    child1 = gui_layout_window_add (&layout->layout_windows, 2, root, 0, 0,
                                    "core", "weechat");
    CHECK(child1);
    layout->internal_id = 3;
    layout->internal_id_current_window = 2;

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, gui_layout_buffer_add_to_infolist (NULL, layout_buffer));
    LONGS_EQUAL(0, gui_layout_buffer_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, gui_layout_window_add_to_infolist (NULL, root));
    LONGS_EQUAL(0, gui_layout_window_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, gui_layout_add_to_infolist (NULL, layout));
    LONGS_EQUAL(0, gui_layout_add_to_infolist (infolist, NULL));

    /* Layout. */
    old_layout_current = gui_layout_current;
    gui_layout_current = layout;
    LONGS_EQUAL(1, gui_layout_add_to_infolist (infolist, layout));
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(1, infolist_integer (infolist, "current_layout"));
    STRCMP_EQUAL("test", infolist_string (infolist, "name"));
    LONGS_EQUAL(3, infolist_integer (infolist, "internal_id"));
    LONGS_EQUAL(2, infolist_integer (infolist, "internal_id_current_window"));
    gui_layout_current = old_layout_current;

    /* Buffer layout. */
    LONGS_EQUAL(1, gui_layout_buffer_add_to_infolist (infolist, layout_buffer));
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("core", infolist_string (infolist, "plugin_name"));
    STRCMP_EQUAL("weechat", infolist_string (infolist, "buffer_name"));
    LONGS_EQUAL(1, infolist_integer (infolist, "number"));

    /* Window layouts: root (node) and child (leaf). */
    LONGS_EQUAL(1, gui_layout_window_add_to_infolist (infolist, root));
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(1, infolist_integer (infolist, "internal_id"));
    LONGS_EQUAL(0, infolist_integer (infolist, "parent_id"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "parent_node"));
    LONGS_EQUAL(30, infolist_integer (infolist, "split_pct"));
    LONGS_EQUAL(1, infolist_integer (infolist, "split_horiz"));
    POINTERS_EQUAL(child1, infolist_pointer (infolist, "child1"));
    POINTERS_EQUAL(NULL, infolist_pointer (infolist, "child2"));
    POINTERS_EQUAL(NULL, infolist_string (infolist, "plugin_name"));
    LONGS_EQUAL(1, gui_layout_window_add_to_infolist (infolist, child1));
    CHECK(infolist_next (infolist));
    LONGS_EQUAL(2, infolist_integer (infolist, "internal_id"));
    LONGS_EQUAL(1, infolist_integer (infolist, "parent_id"));
    POINTERS_EQUAL(root, infolist_pointer (infolist, "parent_node"));
    STRCMP_EQUAL("core", infolist_string (infolist, "plugin_name"));
    STRCMP_EQUAL("weechat", infolist_string (infolist, "buffer_name"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));

    infolist_free (infolist);
    gui_layout_free (layout);
}
