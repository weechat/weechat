/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test history functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <regex.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-history.h"
#include "src/plugins/plugin.h"

extern int num_gui_history;

extern void gui_history_buffer_remove_oldest (struct t_gui_buffer *buffer);
extern void gui_history_global_remove_oldest (void);
extern int gui_history_search_text (struct t_gui_buffer *buffer,
                                    struct t_gui_history *history);
extern int gui_history_hdata_history_update_cb (void *data,
                                                struct t_hdata *hdata,
                                                void *pointer,
                                                struct t_hashtable *hashtable);
}

struct t_gui_buffer *history_buffer = NULL;

/* Global history saved before each test, restored after. */
struct t_gui_history *history_saved_global = NULL;
struct t_gui_history *history_saved_last_global = NULL;
struct t_gui_history *history_saved_global_ptr = NULL;
int history_saved_num_global = 0;

/* Hook on signal "input_search" and number of signals received. */
struct t_hook *history_hook_signal_search = NULL;
int history_count_signal_search = 0;

TEST_GROUP(GuiHistory)
{
    void setup ()
    {
        /* Save global history, so that tests start with an empty history. */
        history_saved_global = gui_history;
        history_saved_last_global = last_gui_history;
        history_saved_global_ptr = gui_history_ptr;
        history_saved_num_global = num_gui_history;
        gui_history = NULL;
        last_gui_history = NULL;
        gui_history_ptr = NULL;
        num_gui_history = 0;

        history_buffer = gui_buffer_new (NULL, "test_history",
                                         NULL, NULL, NULL,
                                         NULL, NULL, NULL);
    }

    void teardown ()
    {
        /* Remove the hook here, so that it is removed if the test fails. */
        unhook (history_hook_signal_search);
        history_hook_signal_search = NULL;

        gui_buffer_close (history_buffer);
        history_buffer = NULL;

        config_file_option_reset (config_history_max_commands, 1);

        /* Restore global history. */
        gui_history_global_free ();
        gui_history = history_saved_global;
        last_gui_history = history_saved_last_global;
        gui_history_ptr = history_saved_global_ptr;
        num_gui_history = history_saved_num_global;
    }
};

/*
 * Check that a history list contains exactly the texts given (from newest to
 * oldest), with consistent links in both directions.
 */

void
test_history_check_list (struct t_gui_history *history,
                         struct t_gui_history *last_history,
                         int num_history,
                         const char **texts)
{
    struct t_gui_history *ptr_history, *ptr_prev;
    int i;

    ptr_prev = NULL;
    i = 0;
    for (ptr_history = history; ptr_history;
         ptr_history = ptr_history->next_history)
    {
        CHECK(texts[i]);
        STRCMP_EQUAL(texts[i], ptr_history->text);
        POINTERS_EQUAL(ptr_prev, ptr_history->prev_history);
        ptr_prev = ptr_history;
        i++;
    }
    POINTERS_EQUAL(NULL, texts[i]);
    POINTERS_EQUAL(ptr_prev, last_history);
    LONGS_EQUAL(i, num_history);
}

/*
 * Callback for modifier "history_add".
 */

char *
test_history_modifier_cb (const void *pointer, void *data,
                          const char *modifier, const char *modifier_data,
                          const char *string)
{
    char str_buffer[128];

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) modifier;

    snprintf (str_buffer, sizeof (str_buffer),
              "0x%lx", (unsigned long)history_buffer);
    if (strcmp (modifier_data, str_buffer) != 0)
        return NULL;

    /* Drop message. */
    if (strcmp (string, "drop") == 0)
        return strdup ("");

    /* Change message. */
    if (strcmp (string, "change") == 0)
        return strdup ("changed");

    /* Keep message unchanged. */
    return NULL;
}

/*
 * Callback for signal "input_search": count signals received.
 */

int
test_history_signal_search_cb (const void *pointer, void *data,
                               const char *signal, const char *type_data,
                               void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    if (signal_data == history_buffer)
        history_count_signal_search++;

    return WEECHAT_RC_OK;
}

/*
 * Test functions:
 *   gui_history_buffer_add
 *   gui_history_buffer_remove_oldest
 *   gui_history_buffer_free
 */

TEST(GuiHistory, BufferAdd)
{
    const char *texts_empty[] = { NULL };
    const char *texts1[] = { "cmd1", NULL };
    const char *texts2[] = { "cmd2", "cmd1", NULL };
    const char *texts3[] = { "cmd1", "cmd2", "cmd1", NULL };
    const char *texts4[] = { "cmd5", "cmd4", "cmd3", NULL };
    const char *texts5[] = { "cmd5", "cmd4", NULL };
    const char *texts6[] = { "cmd6", "cmd5", NULL };
    const char *texts7[] = { "cmd9", "cmd8", NULL };

    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts_empty);

    gui_history_buffer_add (history_buffer, NULL);
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts_empty);

    gui_history_buffer_add (history_buffer, "cmd1");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts1);

    /* Same text as newest entry: ignored. */
    gui_history_buffer_add (history_buffer, "cmd1");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts1);

    gui_history_buffer_add (history_buffer, "cmd2");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts2);

    /* Same text as an older entry: added. */
    gui_history_buffer_add (history_buffer, "cmd1");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts3);

    /* Global history is not changed. */
    POINTERS_EQUAL(NULL, gui_history);

    gui_history_buffer_free (history_buffer);
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts_empty);
    POINTERS_EQUAL(NULL, history_buffer->ptr_history);

    /* Max 3 commands: oldest entries are removed. */
    config_file_option_set (config_history_max_commands, "3", 1);
    gui_history_buffer_add (history_buffer, "cmd1");
    gui_history_buffer_add (history_buffer, "cmd2");
    gui_history_buffer_add (history_buffer, "cmd3");
    gui_history_buffer_add (history_buffer, "cmd4");
    gui_history_buffer_add (history_buffer, "cmd5");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts4);

    /*
     * Pointers to the oldest entry (history navigation and search) are moved
     * when this entry is removed.
     */
    history_buffer->ptr_history = history_buffer->last_history;
    history_buffer->text_search_ptr_history = history_buffer->last_history;
    history_buffer->text_search_found = 1;
    gui_history_buffer_remove_oldest (history_buffer);
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts5);
    POINTERS_EQUAL(history_buffer->last_history, history_buffer->ptr_history);
    POINTERS_EQUAL(NULL, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(0, history_buffer->text_search_found);

    /* Max 2 commands. */
    config_file_option_set (config_history_max_commands, "2", 1);
    gui_history_buffer_add (history_buffer, "cmd6");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts6);

    /* Unlimited. */
    config_file_option_set (config_history_max_commands, "0", 1);
    gui_history_buffer_add (history_buffer, "cmd7");
    gui_history_buffer_add (history_buffer, "cmd8");
    LONGS_EQUAL(4, history_buffer->num_history);

    /* Max reduced to 2 commands: all extra entries are removed. */
    config_file_option_set (config_history_max_commands, "2", 1);
    gui_history_buffer_add (history_buffer, "cmd9");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts7);

    gui_history_buffer_free (history_buffer);
    LONGS_EQUAL(0, history_buffer->num_history);

    /* Free with NULL buffer: no crash. */
    gui_history_buffer_free (NULL);
}

/*
 * Test functions:
 *   gui_history_buffer_free (with an active search in history)
 */

TEST(GuiHistory, BufferFreeSearch)
{
    history_count_signal_search = 0;
    history_hook_signal_search = hook_signal (
        NULL, "input_search", &test_history_signal_search_cb, NULL, NULL);

    /* Entry found in buffer history: search is reset and signal is sent. */
    gui_history_buffer_add (history_buffer, "cmd1");
    gui_history_buffer_add (history_buffer, "cmd2");
    history_buffer->text_search_ptr_history = history_buffer->last_history;
    history_buffer->text_search_found = 1;
    gui_history_buffer_free (history_buffer);
    POINTERS_EQUAL(NULL, history_buffer->history);
    POINTERS_EQUAL(NULL, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(0, history_buffer->text_search_found);
    LONGS_EQUAL(1, history_count_signal_search);

    /* Buffer is closing: search is reset but signal is not sent. */
    gui_history_buffer_add (history_buffer, "cmd1");
    history_buffer->text_search_ptr_history = history_buffer->history;
    history_buffer->text_search_found = 1;
    history_buffer->closing = 1;
    gui_history_buffer_free (history_buffer);
    history_buffer->closing = 0;
    POINTERS_EQUAL(NULL, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(0, history_buffer->text_search_found);
    LONGS_EQUAL(1, history_count_signal_search);

    /* Entry found in global history: search is not changed. */
    gui_history_buffer_add (history_buffer, "cmd1");
    gui_history_global_add ("cmd1");
    history_buffer->text_search_ptr_history = gui_history;
    history_buffer->text_search_found = 1;
    gui_history_buffer_free (history_buffer);
    POINTERS_EQUAL(NULL, history_buffer->history);
    POINTERS_EQUAL(gui_history, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(1, history_buffer->text_search_found);
    LONGS_EQUAL(1, history_count_signal_search);
    history_buffer->text_search_ptr_history = NULL;
    history_buffer->text_search_found = 0;
}

/*
 * Test functions:
 *   gui_history_global_add
 *   gui_history_global_remove_oldest
 *   gui_history_global_free
 */

TEST(GuiHistory, GlobalAdd)
{
    const char *texts_empty[] = { NULL };
    const char *texts1[] = { "cmd1", NULL };
    const char *texts2[] = { "cmd2", "cmd1", NULL };
    const char *texts3[] = { "cmd4", "cmd3", "cmd2", NULL };
    const char *texts4[] = { "cmd4", "cmd3", NULL };
    const char *texts5[] = { "cmd7", "cmd6", NULL };

    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts_empty);

    gui_history_global_add (NULL);
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts_empty);

    gui_history_global_add ("cmd1");
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts1);

    /* Same text as newest entry: ignored. */
    gui_history_global_add ("cmd1");
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts1);

    gui_history_global_add ("cmd2");
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts2);

    /* Buffer history is not changed. */
    POINTERS_EQUAL(NULL, history_buffer->history);

    gui_history_global_free ();
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts_empty);
    POINTERS_EQUAL(NULL, gui_history_ptr);

    /* Max 3 commands: oldest entries are removed. */
    config_file_option_set (config_history_max_commands, "3", 1);
    gui_history_global_add ("cmd1");
    gui_history_global_add ("cmd2");
    gui_history_global_add ("cmd3");
    gui_history_global_add ("cmd4");
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts3);

    /*
     * Pointers to the oldest entry (history navigation and search in any
     * buffer) are moved when this entry is removed.
     */
    gui_history_ptr = last_gui_history;
    history_buffer->text_search_ptr_history = last_gui_history;
    history_buffer->text_search_found = 1;
    gui_history_global_remove_oldest ();
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts4);
    POINTERS_EQUAL(last_gui_history, gui_history_ptr);
    POINTERS_EQUAL(NULL, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(0, history_buffer->text_search_found);

    /* Unlimited. */
    config_file_option_set (config_history_max_commands, "0", 1);
    gui_history_global_add ("cmd5");
    gui_history_global_add ("cmd6");
    LONGS_EQUAL(4, num_gui_history);

    /* Max reduced to 2 commands: all extra entries are removed. */
    config_file_option_set (config_history_max_commands, "2", 1);
    gui_history_global_add ("cmd7");
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts5);

    gui_history_global_free ();
    LONGS_EQUAL(0, num_gui_history);
}

/*
 * Test functions:
 *   gui_history_add
 */

TEST(GuiHistory, Add)
{
    const char *texts1[] = { "cmd1", NULL };
    const char *texts2[] = { "changed", "cmd1", NULL };
    struct t_hook *ptr_hook;

    gui_history_add (history_buffer, "cmd1");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts1);
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts1);

    ptr_hook = hook_modifier (NULL, "history_add",
                              &test_history_modifier_cb, NULL, NULL);
    CHECK(ptr_hook);

    /* Message dropped by modifier. */
    gui_history_add (history_buffer, "drop");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts1);
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts1);

    /* Message changed by modifier. */
    gui_history_add (history_buffer, "change");
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts2);
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts2);

    unhook (ptr_hook);
}

/*
 * Test functions:
 *   gui_history_search_text
 *   gui_history_search
 */

TEST(GuiHistory, Search)
{
    struct t_gui_history *ptr_history;

    gui_history_buffer_add (history_buffer, "/print first ABC");
    gui_history_buffer_add (history_buffer, "/print second abc");
    gui_history_buffer_add (history_buffer, "/print third");

    /* No input: nothing found. */
    LONGS_EQUAL(0, gui_history_search_text (history_buffer, NULL));
    LONGS_EQUAL(0, gui_history_search_text (history_buffer,
                                            history_buffer->history));
    LONGS_EQUAL(0, gui_history_search (history_buffer,
                                       history_buffer->history));

    /* Case-insensitive search. */
    gui_buffer_set (history_buffer, "input", "abc");
    history_buffer->text_search_exact = 0;
    LONGS_EQUAL(0, gui_history_search_text (history_buffer,
                                            history_buffer->history));
    LONGS_EQUAL(1, gui_history_search_text (history_buffer,
                                            history_buffer->last_history));

    /* Case-sensitive search. */
    history_buffer->text_search_exact = 1;
    LONGS_EQUAL(0, gui_history_search_text (history_buffer,
                                            history_buffer->last_history));
    LONGS_EQUAL(1, gui_history_search_text (
                    history_buffer,
                    history_buffer->history->next_history));

    /* Regex search. */
    history_buffer->text_search_exact = 0;
    history_buffer->text_search_regex = 1;
    LONGS_EQUAL(0, gui_history_search_text (history_buffer,
                                            history_buffer->last_history));
    history_buffer->text_search_regex_compiled =
        (regex_t *)malloc (sizeof (regex_t));
    CHECK(history_buffer->text_search_regex_compiled);
    LONGS_EQUAL(0, string_regcomp (history_buffer->text_search_regex_compiled,
                                   "^/print (first|third)",
                                   REG_EXTENDED | REG_NOSUB));
    LONGS_EQUAL(1, gui_history_search_text (history_buffer,
                                            history_buffer->history));
    LONGS_EQUAL(0, gui_history_search_text (
                    history_buffer,
                    history_buffer->history->next_history));
    LONGS_EQUAL(1, gui_history_search_text (history_buffer,
                                            history_buffer->last_history));

    /* Search backward with regex: newest first, then older entries. */
    history_buffer->text_search_direction = GUI_BUFFER_SEARCH_DIR_BACKWARD;
    history_buffer->text_search_ptr_history = NULL;
    LONGS_EQUAL(1, gui_history_search (history_buffer,
                                       history_buffer->history));
    POINTERS_EQUAL(history_buffer->history,
                   history_buffer->text_search_ptr_history);
    LONGS_EQUAL(1, gui_history_search (history_buffer,
                                       history_buffer->history));
    POINTERS_EQUAL(history_buffer->last_history,
                   history_buffer->text_search_ptr_history);
    /* No more entry: pointer is unchanged. */
    LONGS_EQUAL(0, gui_history_search (history_buffer,
                                       history_buffer->history));
    POINTERS_EQUAL(history_buffer->last_history,
                   history_buffer->text_search_ptr_history);

    /* Search forward: back to the newest entry. */
    history_buffer->text_search_direction = GUI_BUFFER_SEARCH_DIR_FORWARD;
    LONGS_EQUAL(1, gui_history_search (history_buffer,
                                       history_buffer->history));
    POINTERS_EQUAL(history_buffer->history,
                   history_buffer->text_search_ptr_history);
    LONGS_EQUAL(0, gui_history_search (history_buffer,
                                       history_buffer->history));

    /* Case-insensitive search without regex, backward. */
    regfree (history_buffer->text_search_regex_compiled);
    free (history_buffer->text_search_regex_compiled);
    history_buffer->text_search_regex_compiled = NULL;
    history_buffer->text_search_regex = 0;
    history_buffer->text_search_direction = GUI_BUFFER_SEARCH_DIR_BACKWARD;
    history_buffer->text_search_ptr_history = NULL;
    LONGS_EQUAL(1, gui_history_search (history_buffer,
                                       history_buffer->history));
    ptr_history = history_buffer->history->next_history;
    POINTERS_EQUAL(ptr_history, history_buffer->text_search_ptr_history);
    LONGS_EQUAL(1, gui_history_search (history_buffer,
                                       history_buffer->history));
    POINTERS_EQUAL(history_buffer->last_history,
                   history_buffer->text_search_ptr_history);

    /* Text not found. */
    gui_buffer_set (history_buffer, "input", "xyz");
    history_buffer->text_search_ptr_history = NULL;
    LONGS_EQUAL(0, gui_history_search (history_buffer,
                                       history_buffer->history));
    POINTERS_EQUAL(NULL, history_buffer->text_search_ptr_history);

    /* Empty history. */
    LONGS_EQUAL(0, gui_history_search (history_buffer, NULL));

    history_buffer->text_search_ptr_history = NULL;
    gui_buffer_set (history_buffer, "input", "");
}

/*
 * Test functions:
 *   gui_history_hdata_history_cb
 *   gui_history_hdata_history_update_cb
 */

TEST(GuiHistory, Hdata)
{
    const char *texts1[] = { "global1", NULL };
    const char *texts2[] = { "buffer1", "global1", NULL };
    const char *texts3[] = { "buffer1", NULL };
    const char *texts4[] = { "updated", NULL };
    struct t_hdata *hdata;
    struct t_hashtable *hashtable;
    char str_buffer[128];

    hdata = hook_hdata_get (NULL, "history");
    CHECK(hdata);
    POINTERS_EQUAL(NULL, hdata_get_list (hdata, "gui_history"));

    hashtable = hashtable_new (32,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    CHECK(hashtable);

    /* No text: nothing is done. */
    LONGS_EQUAL(0, hdata_update (hdata, NULL, hashtable));
    POINTERS_EQUAL(NULL, gui_history);

    /* Create entry in global history. */
    hashtable_set (hashtable, "text", "global1");
    LONGS_EQUAL(1, hdata_update (hdata, NULL, hashtable));
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts1);
    POINTERS_EQUAL(NULL, history_buffer->history);
    POINTERS_EQUAL(gui_history, hdata_get_list (hdata, "gui_history"));
    POINTERS_EQUAL(last_gui_history,
                   hdata_get_list (hdata, "last_gui_history"));
    STRCMP_EQUAL("global1", hdata_string (hdata, gui_history, "text"));

    /* Create entry in buffer history (and global history). */
    snprintf (str_buffer, sizeof (str_buffer),
              "0x%lx", (unsigned long)history_buffer);
    hashtable_set (hashtable, "buffer", str_buffer);
    hashtable_set (hashtable, "text", "buffer1");
    LONGS_EQUAL(1, hdata_update (hdata, NULL, hashtable));
    test_history_check_list (gui_history, last_gui_history, num_gui_history,
                             texts2);
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts3);

    /* Update entry. */
    hashtable_remove (hashtable, "buffer");
    hashtable_set (hashtable, "text", "updated");
    LONGS_EQUAL(1, hdata_update (hdata, history_buffer->history, hashtable));
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts4);

    /* Update entry: no text, nothing is done. */
    hashtable_remove (hashtable, "text");
    LONGS_EQUAL(0, gui_history_hdata_history_update_cb (
                    NULL, hdata, history_buffer->history, hashtable));
    test_history_check_list (history_buffer->history,
                             history_buffer->last_history,
                             history_buffer->num_history,
                             texts4);

    hashtable_free (hashtable);
}

/*
 * Test functions:
 *   gui_history_add_to_infolist
 */

TEST(GuiHistory, AddToInfolist)
{
    struct t_infolist *infolist;
    struct t_infolist_item *ptr_item;

    gui_history_buffer_add (history_buffer, "cmd1");

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, gui_history_add_to_infolist (NULL, NULL));
    LONGS_EQUAL(0, gui_history_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, gui_history_add_to_infolist (NULL,
                                                history_buffer->history));
    POINTERS_EQUAL(NULL, infolist->items);

    LONGS_EQUAL(1, gui_history_add_to_infolist (infolist,
                                                history_buffer->history));
    ptr_item = infolist->items;
    CHECK(ptr_item);
    POINTERS_EQUAL(NULL, ptr_item->next_item);

    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("cmd1", infolist_string (infolist, "text"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));

    infolist_free (infolist);
}
