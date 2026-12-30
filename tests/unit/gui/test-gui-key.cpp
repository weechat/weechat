/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test key functions */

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
#include "src/core/core-input.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-cursor.h"
#include "src/gui/gui-key.h"
#include "src/gui/gui-mouse.h"
#include "src/gui/gui-window.h"
#include "src/plugins/plugin.h"

extern int gui_key_grab_command;
extern int gui_key_grab_delay;
extern int gui_key_buffer_alloc;
extern int gui_key_paste_lines;
extern struct t_hook *gui_key_paste_bracketed_timer;

extern int gui_key_get_current_context ();
extern int gui_key_grab_end_timer_cb (const void *pointer, void *data,
                                      int remaining_calls);
extern void gui_key_buffer_optimize (void);
extern int gui_key_paste_bracketed_timer_cb (const void *pointer, void *data,
                                             int remaining_calls);
extern char *gui_key_legacy_internal_code (const char *key);
extern char *gui_key_fix (const char *key);
extern int gui_key_is_safe (int context, const char *key);
extern int gui_key_seems_valid (int context, const char *key);
extern struct t_config_option *gui_key_new_option (int context,
                                                   const char *name,
                                                   const char *value);
extern int gui_key_compare_chunks (const char **chunks, int chunks_count,
                                   const char **key_chunks, int key_chunks_count);
extern struct t_gui_key *gui_key_search_part (struct t_gui_buffer *buffer, int context,
                                              const char **chunks1, int chunks1_count,
                                              const char **chunks2, int chunks2_count,
                                              int *exact_match);
extern int gui_key_focus_command (const char *key, const char *key_name,
                                  int context,
                                  struct t_hashtable **hashtable_focus);
}

#define WEE_CHECK_EXP_KEY(__rc, __key_name, __key_name_alias, __key)    \
    key_name = NULL;                                                    \
    key_name_alias = NULL;                                              \
    LONGS_EQUAL(__rc,                                                   \
                gui_key_expand (__key, &key_name, &key_name_alias));    \
    STRCMP_EQUAL(__key_name, key_name);                                 \
    STRCMP_EQUAL(__key_name_alias, key_name_alias);                     \
    free (key_name);                                                    \
    free (key_name_alias);

int test_gui_key_signal_rc = WEECHAT_RC_OK;
int test_gui_key_signal_count = 0;
char test_gui_key_signal_data[128];

/*
 * Callback for signals "key_combo_*": count calls, save the combo and return
 * the code set in the test.
 */

int
test_gui_key_signal_cb (const void *pointer, void *data,
                        const char *signal, const char *type_data,
                        void *signal_data)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) signal;
    (void) type_data;

    test_gui_key_signal_count++;
    snprintf (test_gui_key_signal_data, sizeof (test_gui_key_signal_data),
              "%s", (const char *)signal_data);

    return test_gui_key_signal_rc;
}

char test_gui_key_input[256];

/*
 * Input callback of a buffer: save the data received.
 */

int
test_gui_key_input_cb (const void *pointer, void *data,
                       struct t_gui_buffer *buffer, const char *input_data)
{
    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) buffer;

    snprintf (test_gui_key_input, sizeof (test_gui_key_input),
              "%s", input_data);
    return WEECHAT_RC_OK;
}

TEST_GROUP(GuiKey)
{
    void buffer_add_string (const char *string)
    {
        const char *ptr_string;

        for (ptr_string = string; ptr_string[0]; ptr_string++)
        {
            gui_key_buffer_add ((unsigned char)ptr_string[0]);
        }
    }
};

/*
 * Test functions:
 *   gui_key_init
 */

TEST(GuiKey, Init)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_search_context
 */

TEST(GuiKey, SearchContext)
{
    LONGS_EQUAL(-1, gui_key_search_context (NULL));
    LONGS_EQUAL(-1, gui_key_search_context (""));
    LONGS_EQUAL(-1, gui_key_search_context ("invalid"));

    LONGS_EQUAL(0, gui_key_search_context ("default"));
    LONGS_EQUAL(1, gui_key_search_context ("search"));
    LONGS_EQUAL(2, gui_key_search_context ("histsearch"));
    LONGS_EQUAL(3, gui_key_search_context ("cursor"));
    LONGS_EQUAL(4, gui_key_search_context ("mouse"));
}

/*
 * Test functions:
 *   gui_key_get_current_context
 */

TEST(GuiKey, GetCurrentContext)
{
    LONGS_EQUAL(GUI_KEY_CONTEXT_DEFAULT, gui_key_get_current_context ());

    input_data (gui_buffers, "/cursor", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_CURSOR, gui_key_get_current_context ());

    input_data (gui_buffers, "/cursor stop", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_DEFAULT, gui_key_get_current_context ());

    input_data (gui_buffers, "/input search_text_here", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_SEARCH, gui_key_get_current_context ());

    input_data (gui_buffers, "/input search_stop", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_DEFAULT, gui_key_get_current_context ());

    input_data (gui_buffers, "/input search_history", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_HISTSEARCH, gui_key_get_current_context ());

    input_data (gui_buffers, "/input search_stop", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_DEFAULT, gui_key_get_current_context ());

    gui_buffers->text_search_where = 0;
    gui_buffers->text_search_history = GUI_BUFFER_SEARCH_HISTORY_NONE;
}

/*
 * Test functions:
 *   gui_key_grab_init
 */

TEST(GuiKey, GrabInit)
{
    int default_delay;

    default_delay = CONFIG_INTEGER(config_look_key_grab_delay);

    gui_key_grab_init (0, NULL);
    LONGS_EQUAL(1, gui_key_grab);
    LONGS_EQUAL(0, gui_key_grab_count);
    LONGS_EQUAL(0, gui_key_grab_command);
    LONGS_EQUAL(default_delay, gui_key_grab_delay);

    gui_key_grab_count = 2;
    gui_key_grab_init (1, "250");
    LONGS_EQUAL(1, gui_key_grab);
    LONGS_EQUAL(0, gui_key_grab_count);
    LONGS_EQUAL(1, gui_key_grab_command);
    LONGS_EQUAL(250, gui_key_grab_delay);

    /* Delay 0 is replaced by 1 millisecond. */
    gui_key_grab_init (0, "0");
    LONGS_EQUAL(1, gui_key_grab_delay);

    /* Invalid delay: default delay is used. */
    gui_key_grab_init (0, "-5");
    LONGS_EQUAL(default_delay, gui_key_grab_delay);
    gui_key_grab_init (0, "abc");
    LONGS_EQUAL(default_delay, gui_key_grab_delay);
    gui_key_grab_init (0, "");
    LONGS_EQUAL(default_delay, gui_key_grab_delay);

    gui_key_grab = 0;
    gui_key_grab_command = 0;
}

/*
 * Test functions:
 *   gui_key_grab_end_timer_cb
 */

TEST(GuiKey, GrabEndTimerCb)
{
    struct t_gui_key *ptr_key;

    ptr_key = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT, "meta-y",
                           "/print test", 1);
    CHECK(ptr_key);

    /* Key not bound, command requested: only the key is inserted. */
    gui_key_grab_init (1, NULL);
    strcpy (gui_key_combo, "\x01[q");
    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_grab_end_timer_cb (NULL, NULL, 0));
    STRCMP_EQUAL("meta-q", gui_buffers->input_buffer);
    LONGS_EQUAL(0, gui_key_grab);
    LONGS_EQUAL(0, gui_key_grab_count);
    LONGS_EQUAL(0, gui_key_grab_command);
    STRCMP_EQUAL("", gui_key_combo);
    input_data (gui_buffers, "/input delete_line", NULL, 0, 0);

    /* Key bound, command not requested. */
    gui_key_grab_init (0, NULL);
    strcpy (gui_key_combo, "\x01[y");
    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_grab_end_timer_cb (NULL, NULL, 0));
    STRCMP_EQUAL("meta-y", gui_buffers->input_buffer);
    input_data (gui_buffers, "/input delete_line", NULL, 0, 0);

    /* Key bound with its raw name, command requested. */
    gui_key_grab_init (1, NULL);
    strcpy (gui_key_combo, "\x01[y");
    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_grab_end_timer_cb (NULL, NULL, 0));
    STRCMP_EQUAL("meta-y /print test", gui_buffers->input_buffer);
    input_data (gui_buffers, "/input delete_line", NULL, 0, 0);

    /* Key bound with its alias ("meta-[A" is "up"), command requested. */
    gui_key_grab_init (1, NULL);
    strcpy (gui_key_combo, "\x01[[A");
    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_grab_end_timer_cb (NULL, NULL, 0));
    STRCMP_EQUAL("up /input history_previous", gui_buffers->input_buffer);
    input_data (gui_buffers, "/input delete_line", NULL, 0, 0);

    /* Key with ISO chars (mouse coordinates): converted to UTF-8. */
    gui_key_grab_init (0, NULL);
    strcpy (gui_key_combo, "\x01[\xe9");
    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_grab_end_timer_cb (NULL, NULL, 0));
    STRCMP_EQUAL("meta-é", gui_buffers->input_buffer);
    input_data (gui_buffers, "/input delete_line", NULL, 0, 0);

    /* Empty combo: nothing inserted. */
    gui_key_grab_init (0, NULL);
    gui_key_combo[0] = '\0';
    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_grab_end_timer_cb (NULL, NULL, 0));
    STRCMP_EQUAL("", gui_buffers->input_buffer);
    LONGS_EQUAL(0, gui_key_grab);

    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                  &last_gui_key[GUI_KEY_CONTEXT_DEFAULT],
                  &gui_keys_count[GUI_KEY_CONTEXT_DEFAULT],
                  ptr_key,
                  1);
}

/*
 * Test functions:
 *   gui_key_legacy_internal_code
 */

TEST(GuiKey, LegacyInternalCode)
{
    char *str;

    WEE_TEST_STR(NULL, gui_key_legacy_internal_code (NULL));
    WEE_TEST_STR("", gui_key_legacy_internal_code (""));
    WEE_TEST_STR("A", gui_key_legacy_internal_code ("A"));
    WEE_TEST_STR("a", gui_key_legacy_internal_code ("a"));

    WEE_TEST_STR("@chat:t", gui_key_legacy_internal_code ("@chat:t"));

    WEE_TEST_STR("\001[A", gui_key_legacy_internal_code ("meta-A"));
    WEE_TEST_STR("\001[a", gui_key_legacy_internal_code ("meta-a"));

    WEE_TEST_STR("\001[[A", gui_key_legacy_internal_code ("meta2-A"));
    WEE_TEST_STR("\001[[a", gui_key_legacy_internal_code ("meta2-a"));

    /* Ctrl-letter keys are forced to lower case */
    WEE_TEST_STR("\001a", gui_key_legacy_internal_code ("ctrl-A"));
    WEE_TEST_STR("\001a", gui_key_legacy_internal_code ("ctrl-a"));

    WEE_TEST_STR(" ", gui_key_legacy_internal_code ("space"));
}

/*
 * Test functions:
 *   gui_key_expand
 */

TEST(GuiKey, Expand)
{
    char *key_name, *key_name_alias;

    /* NULL key */
    WEE_CHECK_EXP_KEY(0, NULL, NULL, NULL);

    /* Empty key */
    WEE_CHECK_EXP_KEY(1, "", "", "");

    /* NULL key names */
    LONGS_EQUAL(1, gui_key_expand ("a", NULL, NULL));

    /* Invalid keys: incomplete */
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[O");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[1");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[12");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[123");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[1;");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[1;2");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[2;3");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[15;");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[15;1");
    WEE_CHECK_EXP_KEY(0, NULL, NULL, "\001[[[");

    /* Focus/unfocus terminal (xterm) */
    WEE_CHECK_EXP_KEY(1, "meta-[I", "meta-[I", "\001[[I");
    WEE_CHECK_EXP_KEY(1, "meta-[O", "meta-[O", "\001[[O");

    /* Unknown sequence: kept as-is */
    WEE_CHECK_EXP_KEY(1, "meta-[x", "meta-[x", "\001[[x");
    WEE_CHECK_EXP_KEY(1, "meta-[é", "meta-[é", "\001[[é");

    WEE_CHECK_EXP_KEY(1, "A", "A", "A");
    WEE_CHECK_EXP_KEY(1, "a", "a", "a");
    WEE_CHECK_EXP_KEY(1, "space", "space", " ");
    WEE_CHECK_EXP_KEY(1, "comma", "comma", ",");

    /* Ctrl + key */
    WEE_CHECK_EXP_KEY(1, "ctrl-a", "ctrl-a", "\001a");
    WEE_CHECK_EXP_KEY(1, "ctrl-h", "backspace", "\001h");
    WEE_CHECK_EXP_KEY(1, "ctrl-?", "backspace", "\001?");
    WEE_CHECK_EXP_KEY(1, "ctrl-i", "tab", "\001i");
    WEE_CHECK_EXP_KEY(1, "ctrl-j", "return", "\001j");
    WEE_CHECK_EXP_KEY(1, "ctrl-m", "return", "\001m");
    WEE_CHECK_EXP_KEY(1, "ctrl-z", "ctrl-z", "\001z");
    WEE_CHECK_EXP_KEY(1, "ctrl-_", "ctrl-_", "\001_");

    /* Ctrl + key with upper case letter (auto-converted to lower case) */
    WEE_CHECK_EXP_KEY(1, "ctrl-a", "ctrl-a", "\001A");
    WEE_CHECK_EXP_KEY(1, "ctrl-h", "backspace", "\001H");
    WEE_CHECK_EXP_KEY(1, "ctrl-i", "tab", "\001I");
    WEE_CHECK_EXP_KEY(1, "ctrl-j", "return", "\001J");
    WEE_CHECK_EXP_KEY(1, "ctrl-m", "return", "\001M");
    WEE_CHECK_EXP_KEY(1, "ctrl-z", "ctrl-z", "\001Z");

    /* Ctrl + key then other letter */
    WEE_CHECK_EXP_KEY(1, "ctrl-c,b", "ctrl-c,b", "\001cb");
    WEE_CHECK_EXP_KEY(1, "ctrl-c,_", "ctrl-c,_", "\001c_");

    /* Alt + ctrl + key */
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-a", "meta-ctrl-a", "\001[\001a");
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-h", "meta-backspace", "\001[\001h");
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-?", "meta-backspace", "\001[\001?");
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-i", "meta-tab", "\001[\001i");
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-j", "meta-return", "\001[\001j");
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-m", "meta-return", "\001[\001m");
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-z", "meta-ctrl-z", "\001[\001z");
    WEE_CHECK_EXP_KEY(1, "meta-ctrl-_", "meta-ctrl-_", "\001[\001_");

    /* Alt + key */
    WEE_CHECK_EXP_KEY(1, "meta-A", "meta-A", "\001[A");
    WEE_CHECK_EXP_KEY(1, "meta-a", "meta-a", "\001[a");
    WEE_CHECK_EXP_KEY(1, "meta-É", "meta-É", "\001[É");
    WEE_CHECK_EXP_KEY(1, "meta-é", "meta-é", "\001[é");
    WEE_CHECK_EXP_KEY(1, "meta-Z", "meta-Z", "\001[Z");
    WEE_CHECK_EXP_KEY(1, "meta-z", "meta-z", "\001[z");
    WEE_CHECK_EXP_KEY(1, "meta-_", "meta-_", "\001[_");

    /* 2 * alt + key */
    WEE_CHECK_EXP_KEY(1, "meta-meta-A", "meta-meta-A", "\001[\001[A");
    WEE_CHECK_EXP_KEY(1, "meta-meta-a", "meta-meta-a", "\001[\001[a");
    WEE_CHECK_EXP_KEY(1, "meta-meta-É", "meta-meta-É", "\001[\001[É");
    WEE_CHECK_EXP_KEY(1, "meta-meta-é", "meta-meta-é", "\001[\001[é");
    WEE_CHECK_EXP_KEY(1, "meta-meta-Z", "meta-meta-Z", "\001[\001[Z");
    WEE_CHECK_EXP_KEY(1, "meta-meta-z", "meta-meta-z", "\001[\001[z");
    WEE_CHECK_EXP_KEY(1, "meta-meta-_", "meta-meta-_", "\001[\001[_");

    /* 3 * alt + key */
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-A", "meta-meta-meta-A", "\001[\001[\001[A");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-a", "meta-meta-meta-a", "\001[\001[\001[a");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-É", "meta-meta-meta-É", "\001[\001[\001[É");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-é", "meta-meta-meta-é", "\001[\001[\001[é");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-Z", "meta-meta-meta-Z", "\001[\001[\001[Z");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-z", "meta-meta-meta-z", "\001[\001[\001[z");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-_", "meta-meta-meta-_", "\001[\001[\001[_");

    /* Shift-tab */
    WEE_CHECK_EXP_KEY(1, "meta-[Z", "shift-tab", "\001[[Z");

    /* Arrows */
    WEE_CHECK_EXP_KEY(1, "meta-[A", "up", "\001[[A");
    WEE_CHECK_EXP_KEY(1, "meta-[B", "down", "\001[[B");
    WEE_CHECK_EXP_KEY(1, "meta-[C", "right", "\001[[C");
    WEE_CHECK_EXP_KEY(1, "meta-[D", "left", "\001[[D");

    /* Shift + arrows, modifier = 2: 1 + 1=shift */
    WEE_CHECK_EXP_KEY(1, "meta-[1;2A", "shift-up", "\001[[1;2A");
    WEE_CHECK_EXP_KEY(1, "meta-[1;2B", "shift-down", "\001[[1;2B");
    WEE_CHECK_EXP_KEY(1, "meta-[1;2C", "shift-right", "\001[[1;2C");
    WEE_CHECK_EXP_KEY(1, "meta-[1;2D", "shift-left", "\001[[1;2D");

    /* Alt + arrows, modifier = 3: 1 + 2=alt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;3A", "meta-up", "\001[[1;3A");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[A", "meta-up", "\001[\001[[A");
    WEE_CHECK_EXP_KEY(1, "meta-[1;3B", "meta-down", "\001[[1;3B");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[B", "meta-down", "\001[\001[[B");
    WEE_CHECK_EXP_KEY(1, "meta-[1;3C", "meta-right", "\001[[1;3C");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[C", "meta-right", "\001[\001[[C");
    WEE_CHECK_EXP_KEY(1, "meta-[1;3D", "meta-left", "\001[[1;3D");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[D", "meta-left", "\001[\001[[D");

    /* 2 * alt + arrows, modifier = 3: 1 + 2=alt */
    WEE_CHECK_EXP_KEY(1, "meta-meta-[1;3A", "meta-meta-up", "\001[\001[[1;3A");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[A", "meta-meta-up", "\001[\001[\001[[A");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[1;3B", "meta-meta-down", "\001[\001[[1;3B");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[B", "meta-meta-down", "\001[\001[\001[[B");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[1;3C", "meta-meta-right", "\001[\001[[1;3C");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[C", "meta-meta-right", "\001[\001[\001[[C");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[1;3D", "meta-meta-left", "\001[\001[[1;3D");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[D", "meta-meta-left", "\001[\001[\001[[D");

    /* 3 * alt + arrows, modifier = 3: 1 + 2=alt */
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[1;3A", "meta-meta-meta-up", "\001[\001[\001[[1;3A");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-meta-[A", "meta-meta-meta-up", "\001[\001[\001[\001[[A");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[1;3B", "meta-meta-meta-down", "\001[\001[\001[[1;3B");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-meta-[B", "meta-meta-meta-down", "\001[\001[\001[\001[[B");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[1;3C", "meta-meta-meta-right", "\001[\001[\001[[1;3C");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-meta-[C", "meta-meta-meta-right", "\001[\001[\001[\001[[C");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-[1;3D", "meta-meta-meta-left", "\001[\001[\001[[1;3D");
    WEE_CHECK_EXP_KEY(1, "meta-meta-meta-meta-[D", "meta-meta-meta-left", "\001[\001[\001[\001[[D");

    /* Alt + shift + arrows, modifier = 4: 1 + 1=shift + 2=alt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;4A", "meta-shift-up", "\001[[1;4A");
    WEE_CHECK_EXP_KEY(1, "meta-[1;4B", "meta-shift-down", "\001[[1;4B");
    WEE_CHECK_EXP_KEY(1, "meta-[1;4C", "meta-shift-right", "\001[[1;4C");
    WEE_CHECK_EXP_KEY(1, "meta-[1;4D", "meta-shift-left", "\001[[1;4D");

    /* Ctrl + arrows, modifier = 5: 1 + 4=ctrl */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5A", "ctrl-up", "\001[[1;5A");
    WEE_CHECK_EXP_KEY(1, "meta-Oa", "ctrl-up", "\001[Oa");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5B", "ctrl-down", "\001[[1;5B");
    WEE_CHECK_EXP_KEY(1, "meta-Ob", "ctrl-down", "\001[Ob");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5C", "ctrl-right", "\001[[1;5C");
    WEE_CHECK_EXP_KEY(1, "meta-Oc", "ctrl-right", "\001[Oc");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5D", "ctrl-left", "\001[[1;5D");
    WEE_CHECK_EXP_KEY(1, "meta-Od", "ctrl-left", "\001[Od");  /* urxvt */

    /* Ctrl + shift + arrows, modifier = 6: 1 + 1=shift + 4=ctrl */
    WEE_CHECK_EXP_KEY(1, "meta-[1;6A", "ctrl-shift-up", "\001[[1;6A");
    WEE_CHECK_EXP_KEY(1, "meta-[1;6B", "ctrl-shift-down", "\001[[1;6B");
    WEE_CHECK_EXP_KEY(1, "meta-[1;6C", "ctrl-shift-right", "\001[[1;6C");
    WEE_CHECK_EXP_KEY(1, "meta-[1;6D", "ctrl-shift-left", "\001[[1;6D");

    /* Ctrl + alt + arrows, modifier = 7: 1 + 2=alt + 4=ctrl */
    WEE_CHECK_EXP_KEY(1, "meta-[1;7A", "meta-ctrl-up", "\001[[1;7A");
    WEE_CHECK_EXP_KEY(1, "meta-[1;7B", "meta-ctrl-down", "\001[[1;7B");
    WEE_CHECK_EXP_KEY(1, "meta-[1;7C", "meta-ctrl-right", "\001[[1;7C");
    WEE_CHECK_EXP_KEY(1, "meta-[1;7D", "meta-ctrl-left", "\001[[1;7D");

    /* Ctrl + alt + arrows, modifier = 8: 1 + 1=shift + 2=alt + 4=ctrl */
    WEE_CHECK_EXP_KEY(1, "meta-[1;8A", "meta-ctrl-shift-up", "\001[[1;8A");
    WEE_CHECK_EXP_KEY(1, "meta-[1;8B", "meta-ctrl-shift-down", "\001[[1;8B");
    WEE_CHECK_EXP_KEY(1, "meta-[1;8C", "meta-ctrl-shift-right", "\001[[1;8C");
    WEE_CHECK_EXP_KEY(1, "meta-[1;8D", "meta-ctrl-shift-left", "\001[[1;8D");

    /* home */
    WEE_CHECK_EXP_KEY(1, "meta-[H", "home", "\001[[H");
    WEE_CHECK_EXP_KEY(1, "meta-[1~", "home", "\001[[1~");
    WEE_CHECK_EXP_KEY(1, "meta-[7~", "home", "\001[[7~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;2H", "shift-home", "\001[[1;2H");
    WEE_CHECK_EXP_KEY(1, "meta-[7$", "shift-home", "\001[[7$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;3H", "meta-home", "\001[[1;3H");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[7~", "meta-home", "\001[\001[[7~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;4H", "meta-shift-home", "\001[[1;4H");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[7$", "meta-shift-home", "\001[\001[[7$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5H", "ctrl-home", "\001[[1;5H");
    WEE_CHECK_EXP_KEY(1, "meta-[7^", "ctrl-home", "\001[[7^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;6H", "ctrl-shift-home", "\001[[1;6H");
    WEE_CHECK_EXP_KEY(1, "meta-[7@", "ctrl-shift-home", "\001[[7@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;7H", "meta-ctrl-home", "\001[[1;7H");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[7^", "meta-ctrl-home", "\001[\001[[7^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;8H", "meta-ctrl-shift-home", "\001[[1;8H");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[7@", "meta-ctrl-shift-home", "\001[\001[[7@");  /* urxvt */

    /* end */
    WEE_CHECK_EXP_KEY(1, "meta-[F", "end", "\001[[F");
    WEE_CHECK_EXP_KEY(1, "meta-[4~", "end", "\001[[4~");
    WEE_CHECK_EXP_KEY(1, "meta-[8~", "end", "\001[[8~");
    WEE_CHECK_EXP_KEY(1, "meta-[1;2F", "shift-end", "\001[[1;2F");
    WEE_CHECK_EXP_KEY(1, "meta-[4;2~", "shift-end", "\001[[4;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[8;2~", "shift-end", "\001[[8;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[1;3F", "meta-end", "\001[[1;3F");
    WEE_CHECK_EXP_KEY(1, "meta-[4;3~", "meta-end", "\001[[4;3~");
    WEE_CHECK_EXP_KEY(1, "meta-[8;3~", "meta-end", "\001[[8;3~");
    WEE_CHECK_EXP_KEY(1, "meta-[1;4F", "meta-shift-end", "\001[[1;4F");
    WEE_CHECK_EXP_KEY(1, "meta-[4;4~", "meta-shift-end", "\001[[4;4~");
    WEE_CHECK_EXP_KEY(1, "meta-[8;4~", "meta-shift-end", "\001[[8;4~");
    WEE_CHECK_EXP_KEY(1, "meta-[1;5F", "ctrl-end", "\001[[1;5F");
    WEE_CHECK_EXP_KEY(1, "meta-[4;5~", "ctrl-end", "\001[[4;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[8;5~", "ctrl-end", "\001[[8;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[1;6F", "ctrl-shift-end", "\001[[1;6F");
    WEE_CHECK_EXP_KEY(1, "meta-[4;6~", "ctrl-shift-end", "\001[[4;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[8;6~", "ctrl-shift-end", "\001[[8;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[1;7F", "meta-ctrl-end", "\001[[1;7F");
    WEE_CHECK_EXP_KEY(1, "meta-[4;7~", "meta-ctrl-end", "\001[[4;7~");
    WEE_CHECK_EXP_KEY(1, "meta-[8;7~", "meta-ctrl-end", "\001[[8;7~");
    WEE_CHECK_EXP_KEY(1, "meta-[1;8F", "meta-ctrl-shift-end", "\001[[1;8F");
    WEE_CHECK_EXP_KEY(1, "meta-[4;8~", "meta-ctrl-shift-end", "\001[[4;8~");
    WEE_CHECK_EXP_KEY(1, "meta-[8;8~", "meta-ctrl-shift-end", "\001[[8;8~");

    /* insert */
    WEE_CHECK_EXP_KEY(1, "meta-[2~", "insert", "\001[[2~");
    WEE_CHECK_EXP_KEY(1, "meta-[2;2~", "shift-insert", "\001[[2;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[2$", "shift-insert", "\001[[2$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[2;3~", "meta-insert", "\001[[2;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[2~", "meta-insert", "\001[\001[[2~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[2;4~", "meta-shift-insert", "\001[[2;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[2$", "meta-shift-insert", "\001[\001[[2$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[2;5~", "ctrl-insert", "\001[[2;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[2^", "ctrl-insert", "\001[[2^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[2;6~", "ctrl-shift-insert", "\001[[2;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[2@", "ctrl-shift-insert", "\001[[2@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[2;7~", "meta-ctrl-insert", "\001[[2;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[2^", "meta-ctrl-insert", "\001[\001[[2^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[2;8~", "meta-ctrl-shift-insert", "\001[[2;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[2@", "meta-ctrl-shift-insert", "\001[\001[[2@");  /* urxvt */

    /* delete */
    WEE_CHECK_EXP_KEY(1, "meta-[3~", "delete", "\001[[3~");
    WEE_CHECK_EXP_KEY(1, "meta-[3;2~", "shift-delete", "\001[[3;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[3$", "shift-delete", "\001[[3$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[3;3~", "meta-delete", "\001[[3;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[3~", "meta-delete", "\001[\001[[3~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[3;4~", "meta-shift-delete", "\001[[3;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[3$", "meta-shift-delete", "\001[\001[[3$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[3;5~", "ctrl-delete", "\001[[3;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[3^", "ctrl-delete", "\001[[3^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[3;6~", "ctrl-shift-delete", "\001[[3;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[3@", "ctrl-shift-delete", "\001[[3@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[3;7~", "meta-ctrl-delete", "\001[[3;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[3^", "meta-ctrl-delete", "\001[\001[[3^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[3;8~", "meta-ctrl-shift-delete", "\001[[3;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[3@", "meta-ctrl-shift-delete", "\001[\001[[3@");  /* urxvt */

    /* pgup */
    WEE_CHECK_EXP_KEY(1, "meta-[5~", "pgup", "\001[[5~");
    WEE_CHECK_EXP_KEY(1, "meta-[5;2~", "shift-pgup", "\001[[5;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[5;3~", "meta-pgup", "\001[[5;3~");
    WEE_CHECK_EXP_KEY(1, "meta-[5;4~", "meta-shift-pgup", "\001[[5;4~");
    WEE_CHECK_EXP_KEY(1, "meta-[5;5~", "ctrl-pgup", "\001[[5;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[5;6~", "ctrl-shift-pgup", "\001[[5;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[5;7~", "meta-ctrl-pgup", "\001[[5;7~");
    WEE_CHECK_EXP_KEY(1, "meta-[5;8~", "meta-ctrl-shift-pgup", "\001[[5;8~");

    /* pgdn */
    WEE_CHECK_EXP_KEY(1, "meta-[6~", "pgdn", "\001[[6~");
    WEE_CHECK_EXP_KEY(1, "meta-[6;2~", "shift-pgdn", "\001[[6;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[6;3~", "meta-pgdn", "\001[[6;3~");
    WEE_CHECK_EXP_KEY(1, "meta-[6;4~", "meta-shift-pgdn", "\001[[6;4~");
    WEE_CHECK_EXP_KEY(1, "meta-[6;5~", "ctrl-pgdn", "\001[[6;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[6;6~", "ctrl-shift-pgdn", "\001[[6;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[6;7~", "meta-ctrl-pgdn", "\001[[6;7~");
    WEE_CHECK_EXP_KEY(1, "meta-[6;8~", "meta-ctrl-shift-pgdn", "\001[[6;8~");

    /* f0 */
    WEE_CHECK_EXP_KEY(1, "meta-[10~", "f0", "\001[[10~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[10$", "shift-f0", "\001[[10$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-meta-[10~", "meta-f0", "\001[\001[[10~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-meta-[10$", "meta-shift-f0", "\001[\001[[10$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[10^", "ctrl-f0", "\001[[10^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[10@", "ctrl-shift-f0", "\001[[10@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-meta-[10^", "meta-ctrl-f0", "\001[\001[[10^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-meta-[10@", "meta-ctrl-shift-f0", "\001[\001[[10@");  /* urxvt */

    /* f1 */
    WEE_CHECK_EXP_KEY(1, "meta-OP", "f1", "\001[OP");
    WEE_CHECK_EXP_KEY(1, "meta-[11~", "f1", "\001[[11~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[[A", "f1", "\001[[[A");  /* Linux console */
    WEE_CHECK_EXP_KEY(1, "meta-[1;2P", "shift-f1", "\001[[1;2P");
    WEE_CHECK_EXP_KEY(1, "meta-[11$", "shift-f1", "\001[[11$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;3P", "meta-f1", "\001[[1;3P");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[11~", "meta-f1", "\001[\001[[11~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;4P", "meta-shift-f1", "\001[[1;4P");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[11$", "meta-shift-f1", "\001[\001[[11$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5P", "ctrl-f1", "\001[[1;5P");
    WEE_CHECK_EXP_KEY(1, "meta-[11^", "ctrl-f1", "\001[[11^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;6P", "ctrl-shift-f1", "\001[[1;6P");
    WEE_CHECK_EXP_KEY(1, "meta-[11@", "ctrl-shift-f1", "\001[[11@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;7P", "meta-ctrl-f1", "\001[[1;7P");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[11^", "meta-ctrl-f1", "\001[\001[[11^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;8P", "meta-ctrl-shift-f1", "\001[[1;8P");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[11@", "meta-ctrl-shift-f1", "\001[\001[[11@");  /* urxvt */

    /* f2 */
    WEE_CHECK_EXP_KEY(1, "meta-OQ", "f2", "\001[OQ");
    WEE_CHECK_EXP_KEY(1, "meta-[12~", "f2", "\001[[12~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[[B", "f2", "\001[[[B");  /* Linux console */
    WEE_CHECK_EXP_KEY(1, "meta-[1;2Q", "shift-f2", "\001[[1;2Q");
    WEE_CHECK_EXP_KEY(1, "meta-[12$", "shift-f2", "\001[[12$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;3Q", "meta-f2", "\001[[1;3Q");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[12~", "meta-f2", "\001[\001[[12~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;4Q", "meta-shift-f2", "\001[[1;4Q");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[12$", "meta-shift-f2", "\001[\001[[12$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5Q", "ctrl-f2", "\001[[1;5Q");
    WEE_CHECK_EXP_KEY(1, "meta-[12^", "ctrl-f2", "\001[[12^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;6Q", "ctrl-shift-f2", "\001[[1;6Q");
    WEE_CHECK_EXP_KEY(1, "meta-[12@", "ctrl-shift-f2", "\001[[12@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;7Q", "meta-ctrl-f2", "\001[[1;7Q");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[12^", "meta-ctrl-f2", "\001[\001[[12^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;8Q", "meta-ctrl-shift-f2", "\001[[1;8Q");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[12@", "meta-ctrl-shift-f2", "\001[\001[[12@");  /* urxvt */

    /* f3 */
    WEE_CHECK_EXP_KEY(1, "meta-OR", "f3", "\001[OR");
    WEE_CHECK_EXP_KEY(1, "meta-[13~", "f3", "\001[[13~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[[C", "f3", "\001[[[C");  /* Linux console */
    WEE_CHECK_EXP_KEY(1, "meta-[1;2R", "shift-f3", "\001[[1;2R");
    WEE_CHECK_EXP_KEY(1, "meta-[13$", "shift-f3", "\001[[13$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;3R", "meta-f3", "\001[[1;3R");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[13~", "meta-f3", "\001[\001[[13~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;4R", "meta-shift-f3", "\001[[1;4R");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[13$", "meta-shift-f3", "\001[\001[[13$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5R", "ctrl-f3", "\001[[1;5R");
    WEE_CHECK_EXP_KEY(1, "meta-[13^", "ctrl-f3", "\001[[13^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;6R", "ctrl-shift-f3", "\001[[1;6R");
    WEE_CHECK_EXP_KEY(1, "meta-[13@", "ctrl-shift-f3", "\001[[13@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;7R", "meta-ctrl-f3", "\001[[1;7R");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[13^", "meta-ctrl-f3", "\001[\001[[13^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;8R", "meta-ctrl-shift-f3", "\001[[1;8R");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[13@", "meta-ctrl-shift-f3", "\001[\001[[13@");  /* urxvt */

    /* f4 */
    WEE_CHECK_EXP_KEY(1, "meta-OS", "f4", "\001[OS");
    WEE_CHECK_EXP_KEY(1, "meta-[14~", "f4", "\001[[14~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[[D", "f4", "\001[[[D");  /* Linux console */
    WEE_CHECK_EXP_KEY(1, "meta-[1;2S", "shift-f4", "\001[[1;2S");
    WEE_CHECK_EXP_KEY(1, "meta-[14$", "shift-f4", "\001[[14$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;3S", "meta-f4", "\001[[1;3S");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[14~", "meta-f4", "\001[\001[[14~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;4S", "meta-shift-f4", "\001[[1;4S");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[14$", "meta-shift-f4", "\001[\001[[14$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;5S", "ctrl-f4", "\001[[1;5S");
    WEE_CHECK_EXP_KEY(1, "meta-[14^", "ctrl-f4", "\001[[14^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;6S", "ctrl-shift-f4", "\001[[1;6S");
    WEE_CHECK_EXP_KEY(1, "meta-[14@", "ctrl-shift-f4", "\001[[14@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;7S", "meta-ctrl-f4", "\001[[1;7S");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[14^", "meta-ctrl-f4", "\001[\001[[14^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[1;8S", "meta-ctrl-shift-f4", "\001[[1;8S");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[14@", "meta-ctrl-shift-f4", "\001[\001[[14@");  /* urxvt */

    /* f5 */
    WEE_CHECK_EXP_KEY(1, "meta-[15~", "f5", "\001[[15~");
    WEE_CHECK_EXP_KEY(1, "meta-[[E", "f5", "\001[[[E");  /* Linux console */
    WEE_CHECK_EXP_KEY(1, "meta-[15;2~", "shift-f5", "\001[[15;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[15$", "shift-f5", "\001[[15$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[15;3~", "meta-f5", "\001[[15;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[15~", "meta-f5", "\001[\001[[15~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[15;4~", "meta-shift-f5", "\001[[15;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[15$", "meta-shift-f5", "\001[\001[[15$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[15;5~", "ctrl-f5", "\001[[15;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[15^", "ctrl-f5", "\001[[15^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[15;6~", "ctrl-shift-f5", "\001[[15;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[15@", "ctrl-shift-f5", "\001[[15@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[15;7~", "meta-ctrl-f5", "\001[[15;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[15^", "meta-ctrl-f5", "\001[\001[[15^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[15;8~", "meta-ctrl-shift-f5", "\001[[15;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[15@", "meta-ctrl-shift-f5", "\001[\001[[15@");  /* urxvt */

    /* f6 */
    WEE_CHECK_EXP_KEY(1, "meta-[17~", "f6", "\001[[17~");
    WEE_CHECK_EXP_KEY(1, "meta-[17;2~", "shift-f6", "\001[[17;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[17$", "shift-f6", "\001[[17$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[17;3~", "meta-f6", "\001[[17;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[17~", "meta-f6", "\001[\001[[17~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[17;4~", "meta-shift-f6", "\001[[17;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[17$", "meta-shift-f6", "\001[\001[[17$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[17;5~", "ctrl-f6", "\001[[17;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[17^", "ctrl-f6", "\001[[17^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[17;6~", "ctrl-shift-f6", "\001[[17;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[17@", "ctrl-shift-f6", "\001[[17@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[17;7~", "meta-ctrl-f6", "\001[[17;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[17^", "meta-ctrl-f6", "\001[\001[[17^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[17;8~", "meta-ctrl-shift-f6", "\001[[17;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[17@", "meta-ctrl-shift-f6", "\001[\001[[17@");  /* urxvt */

    /* f7 */
    WEE_CHECK_EXP_KEY(1, "meta-[18~", "f7", "\001[[18~");
    WEE_CHECK_EXP_KEY(1, "meta-[18;2~", "shift-f7", "\001[[18;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[18$", "shift-f7", "\001[[18$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[18;3~", "meta-f7", "\001[[18;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[18~", "meta-f7", "\001[\001[[18~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[18;4~", "meta-shift-f7", "\001[[18;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[18$", "meta-shift-f7", "\001[\001[[18$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[18;5~", "ctrl-f7", "\001[[18;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[18^", "ctrl-f7", "\001[[18^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[18;6~", "ctrl-shift-f7", "\001[[18;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[18@", "ctrl-shift-f7", "\001[[18@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[18;7~", "meta-ctrl-f7", "\001[[18;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[18^", "meta-ctrl-f7", "\001[\001[[18^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[18;8~", "meta-ctrl-shift-f7", "\001[[18;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[18@", "meta-ctrl-shift-f7", "\001[\001[[18@");  /* urxvt */

    /* f8 */
    WEE_CHECK_EXP_KEY(1, "meta-[19~", "f8", "\001[[19~");
    WEE_CHECK_EXP_KEY(1, "meta-[19;2~", "shift-f8", "\001[[19;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[19$", "shift-f8", "\001[[19$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[19;3~", "meta-f8", "\001[[19;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[19~", "meta-f8", "\001[\001[[19~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[19;4~", "meta-shift-f8", "\001[[19;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[19$", "meta-shift-f8", "\001[\001[[19$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[19;5~", "ctrl-f8", "\001[[19;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[19^", "ctrl-f8", "\001[[19^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[19;6~", "ctrl-shift-f8", "\001[[19;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[19@", "ctrl-shift-f8", "\001[[19@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[19;7~", "meta-ctrl-f8", "\001[[19;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[19^", "meta-ctrl-f8", "\001[\001[[19^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[19;8~", "meta-ctrl-shift-f8", "\001[[19;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[19@", "meta-ctrl-shift-f8", "\001[\001[[19@");  /* urxvt */

    /* f9 */
    WEE_CHECK_EXP_KEY(1, "meta-[20~", "f9", "\001[[20~");
    WEE_CHECK_EXP_KEY(1, "meta-[20;2~", "shift-f9", "\001[[20;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[20$", "shift-f9", "\001[[20$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[20;3~", "meta-f9", "\001[[20;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[20~", "meta-f9", "\001[\001[[20~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[20;4~", "meta-shift-f9", "\001[[20;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[20$", "meta-shift-f9", "\001[\001[[20$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[20;5~", "ctrl-f9", "\001[[20;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[20^", "ctrl-f9", "\001[[20^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[20;6~", "ctrl-shift-f9", "\001[[20;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[20@", "ctrl-shift-f9", "\001[[20@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[20;7~", "meta-ctrl-f9", "\001[[20;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[20^", "meta-ctrl-f9", "\001[\001[[20^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[20;8~", "meta-ctrl-shift-f9", "\001[[20;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[20@", "meta-ctrl-shift-f9", "\001[\001[[20@");  /* urxvt */

    /* f10 */
    WEE_CHECK_EXP_KEY(1, "meta-[21~", "f10", "\001[[21~");
    WEE_CHECK_EXP_KEY(1, "meta-[21;2~", "shift-f10", "\001[[21;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[21$", "shift-f10", "\001[[21$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[21;3~", "meta-f10", "\001[[21;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[21~", "meta-f10", "\001[\001[[21~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[21;4~", "meta-shift-f10", "\001[[21;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[21$", "meta-shift-f10", "\001[\001[[21$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[21;5~", "ctrl-f10", "\001[[21;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[21^", "ctrl-f10", "\001[[21^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[21;6~", "ctrl-shift-f10", "\001[[21;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[21@", "ctrl-shift-f10", "\001[[21@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[21;7~", "meta-ctrl-f10", "\001[[21;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[21^", "meta-ctrl-f10", "\001[\001[[21^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[21;8~", "meta-ctrl-shift-f10", "\001[[21;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[21@", "meta-ctrl-shift-f10", "\001[\001[[21@");  /* urxvt */

    /* f11 */
    WEE_CHECK_EXP_KEY(1, "meta-[23~", "f11", "\001[[23~");
    WEE_CHECK_EXP_KEY(1, "meta-[23;2~", "shift-f11", "\001[[23;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[23$", "shift-f11", "\001[[23$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[23;3~", "meta-f11", "\001[[23;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[23~", "meta-f11", "\001[\001[[23~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[23;4~", "meta-shift-f11", "\001[[23;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[23$", "meta-shift-f11", "\001[\001[[23$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[23;5~", "ctrl-f11", "\001[[23;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[23^", "ctrl-f11", "\001[[23^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[23;6~", "ctrl-shift-f11", "\001[[23;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[23@", "ctrl-shift-f11", "\001[[23@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[23;7~", "meta-ctrl-f11", "\001[[23;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[23^", "meta-ctrl-f11", "\001[\001[[23^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[23;8~", "meta-ctrl-shift-f11", "\001[[23;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[23@", "meta-ctrl-shift-f11", "\001[\001[[23@");  /* urxvt */

    /* f12 */
    WEE_CHECK_EXP_KEY(1, "meta-[24~", "f12", "\001[[24~");
    WEE_CHECK_EXP_KEY(1, "meta-[24;2~", "shift-f12", "\001[[24;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[24$", "shift-f12", "\001[[24$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[24;3~", "meta-f12", "\001[[24;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[24~", "meta-f12", "\001[\001[[24~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[24;4~", "meta-shift-f12", "\001[[24;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[24$", "meta-shift-f12", "\001[\001[[24$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[24;5~", "ctrl-f12", "\001[[24;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[24^", "ctrl-f12", "\001[[24^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[24;6~", "ctrl-shift-f12", "\001[[24;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[24@", "ctrl-shift-f12", "\001[[24@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[24;7~", "meta-ctrl-f12", "\001[[24;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[24^", "meta-ctrl-f12", "\001[\001[[24^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[24;8~", "meta-ctrl-shift-f12", "\001[[24;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[24@", "meta-ctrl-shift-f12", "\001[\001[[24@");  /* urxvt */

    /* f13 */
    WEE_CHECK_EXP_KEY(1, "meta-[25~", "f13", "\001[[25~");
    WEE_CHECK_EXP_KEY(1, "meta-[25;2~", "shift-f13", "\001[[25;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[25$", "shift-f13", "\001[[25$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[25;3~", "meta-f13", "\001[[25;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[25~", "meta-f13", "\001[\001[[25~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[25;4~", "meta-shift-f13", "\001[[25;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[25$", "meta-shift-f13", "\001[\001[[25$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[25;5~", "ctrl-f13", "\001[[25;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[25^", "ctrl-f13", "\001[[25^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[25;6~", "ctrl-shift-f13", "\001[[25;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[25@", "ctrl-shift-f13", "\001[[25@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[25;7~", "meta-ctrl-f13", "\001[[25;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[25^", "meta-ctrl-f13", "\001[\001[[25^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[25;8~", "meta-ctrl-shift-f13", "\001[[25;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[25@", "meta-ctrl-shift-f13", "\001[\001[[25@");  /* urxvt */

    /* f14 */
    WEE_CHECK_EXP_KEY(1, "meta-[26~", "f14", "\001[[26~");
    WEE_CHECK_EXP_KEY(1, "meta-[26;2~", "shift-f14", "\001[[26;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[26$", "shift-f14", "\001[[26$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[26;3~", "meta-f14", "\001[[26;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[26~", "meta-f14", "\001[\001[[26~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[26;4~", "meta-shift-f14", "\001[[26;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[26$", "meta-shift-f14", "\001[\001[[26$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[26;5~", "ctrl-f14", "\001[[26;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[26^", "ctrl-f14", "\001[[26^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[26;6~", "ctrl-shift-f14", "\001[[26;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[26@", "ctrl-shift-f14", "\001[[26@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[26;7~", "meta-ctrl-f14", "\001[[26;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[26^", "meta-ctrl-f14", "\001[\001[[26^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[26;8~", "meta-ctrl-shift-f14", "\001[[26;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[26@", "meta-ctrl-shift-f14", "\001[\001[[26@");  /* urxvt */

    /* f15 */
    WEE_CHECK_EXP_KEY(1, "meta-[28~", "f15", "\001[[28~");
    WEE_CHECK_EXP_KEY(1, "meta-[28;2~", "shift-f15", "\001[[28;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[28$", "shift-f15", "\001[[28$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[28;3~", "meta-f15", "\001[[28;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[28~", "meta-f15", "\001[\001[[28~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[28;4~", "meta-shift-f15", "\001[[28;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[28$", "meta-shift-f15", "\001[\001[[28$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[28;5~", "ctrl-f15", "\001[[28;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[28^", "ctrl-f15", "\001[[28^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[28;6~", "ctrl-shift-f15", "\001[[28;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[28@", "ctrl-shift-f15", "\001[[28@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[28;7~", "meta-ctrl-f15", "\001[[28;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[28^", "meta-ctrl-f15", "\001[\001[[28^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[28;8~", "meta-ctrl-shift-f15", "\001[[28;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[28@", "meta-ctrl-shift-f15", "\001[\001[[28@");  /* urxvt */

    /* f16 */
    WEE_CHECK_EXP_KEY(1, "meta-[29~", "f16", "\001[[29~");
    WEE_CHECK_EXP_KEY(1, "meta-[29;2~", "shift-f16", "\001[[29;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[29$", "shift-f16", "\001[[29$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[29;3~", "meta-f16", "\001[[29;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[29~", "meta-f16", "\001[\001[[29~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[29;4~", "meta-shift-f16", "\001[[29;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[29$", "meta-shift-f16", "\001[\001[[29$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[29;5~", "ctrl-f16", "\001[[29;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[29^", "ctrl-f16", "\001[[29^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[29;6~", "ctrl-shift-f16", "\001[[29;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[29@", "ctrl-shift-f16", "\001[[29@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[29;7~", "meta-ctrl-f16", "\001[[29;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[29^", "meta-ctrl-f16", "\001[\001[[29^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[29;8~", "meta-ctrl-shift-f16", "\001[[29;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[29@", "meta-ctrl-shift-f16", "\001[\001[[29@");  /* urxvt */

    /* f17 */
    WEE_CHECK_EXP_KEY(1, "meta-[31~", "f17", "\001[[31~");
    WEE_CHECK_EXP_KEY(1, "meta-[31;2~", "shift-f17", "\001[[31;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[31$", "shift-f17", "\001[[31$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[31;3~", "meta-f17", "\001[[31;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[31~", "meta-f17", "\001[\001[[31~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[31;4~", "meta-shift-f17", "\001[[31;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[31$", "meta-shift-f17", "\001[\001[[31$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[31;5~", "ctrl-f17", "\001[[31;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[31^", "ctrl-f17", "\001[[31^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[31;6~", "ctrl-shift-f17", "\001[[31;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[31@", "ctrl-shift-f17", "\001[[31@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[31;7~", "meta-ctrl-f17", "\001[[31;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[31^", "meta-ctrl-f17", "\001[\001[[31^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[31;8~", "meta-ctrl-shift-f17", "\001[[31;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[31@", "meta-ctrl-shift-f17", "\001[\001[[31@");  /* urxvt */

    /* f18 */
    WEE_CHECK_EXP_KEY(1, "meta-[32~", "f18", "\001[[32~");
    WEE_CHECK_EXP_KEY(1, "meta-[32;2~", "shift-f18", "\001[[32;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[32$", "shift-f18", "\001[[32$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[32;3~", "meta-f18", "\001[[32;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[32~", "meta-f18", "\001[\001[[32~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[32;4~", "meta-shift-f18", "\001[[32;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[32$", "meta-shift-f18", "\001[\001[[32$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[32;5~", "ctrl-f18", "\001[[32;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[32^", "ctrl-f18", "\001[[32^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[32;6~", "ctrl-shift-f18", "\001[[32;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[32@", "ctrl-shift-f18", "\001[[32@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[32;7~", "meta-ctrl-f18", "\001[[32;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[32^", "meta-ctrl-f18", "\001[\001[[32^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[32;8~", "meta-ctrl-shift-f18", "\001[[32;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[32@", "meta-ctrl-shift-f18", "\001[\001[[32@");  /* urxvt */

    /* f19 */
    WEE_CHECK_EXP_KEY(1, "meta-[33~", "f19", "\001[[33~");
    WEE_CHECK_EXP_KEY(1, "meta-[33;2~", "shift-f19", "\001[[33;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[33$", "shift-f19", "\001[[33$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[33;3~", "meta-f19", "\001[[33;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[33~", "meta-f19", "\001[\001[[33~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[33;4~", "meta-shift-f19", "\001[[33;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[33$", "meta-shift-f19", "\001[\001[[33$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[33;5~", "ctrl-f19", "\001[[33;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[33^", "ctrl-f19", "\001[[33^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[33;6~", "ctrl-shift-f19", "\001[[33;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[33@", "ctrl-shift-f19", "\001[[33@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[33;7~", "meta-ctrl-f19", "\001[[33;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[33^", "meta-ctrl-f19", "\001[\001[[33^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[33;8~", "meta-ctrl-shift-f19", "\001[[33;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[33@", "meta-ctrl-shift-f19", "\001[\001[[33@");  /* urxvt */

    /* f20 */
    WEE_CHECK_EXP_KEY(1, "meta-[34~", "f20", "\001[[34~");
    WEE_CHECK_EXP_KEY(1, "meta-[34;2~", "shift-f20", "\001[[34;2~");
    WEE_CHECK_EXP_KEY(1, "meta-[34$", "shift-f20", "\001[[34$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[34;3~", "meta-f20", "\001[[34;3~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[34~", "meta-f20", "\001[\001[[34~");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[34;4~", "meta-shift-f20", "\001[[34;4~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[34$", "meta-shift-f20", "\001[\001[[34$");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[34;5~", "ctrl-f20", "\001[[34;5~");
    WEE_CHECK_EXP_KEY(1, "meta-[34^", "ctrl-f20", "\001[[34^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[34;6~", "ctrl-shift-f20", "\001[[34;6~");
    WEE_CHECK_EXP_KEY(1, "meta-[34@", "ctrl-shift-f20", "\001[[34@");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[34;7~", "meta-ctrl-f20", "\001[[34;7~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[34^", "meta-ctrl-f20", "\001[\001[[34^");  /* urxvt */
    WEE_CHECK_EXP_KEY(1, "meta-[34;8~", "meta-ctrl-shift-f20", "\001[[34;8~");
    WEE_CHECK_EXP_KEY(1, "meta-meta-[34@", "meta-ctrl-shift-f20", "\001[\001[[34@");  /* urxvt */
}

/*
 * Test functions:
 *   gui_key_legacy_to_alias
 */

TEST(GuiKey, LegacyToAlias)
{
    char *str;

    WEE_TEST_STR(NULL, gui_key_legacy_to_alias (NULL));
    WEE_TEST_STR("", gui_key_legacy_to_alias (""));

    WEE_TEST_STR("@chat:button1", gui_key_legacy_to_alias ("@chat:button1"));

    WEE_TEST_STR("", gui_key_legacy_to_alias ("ctrl-"));
    WEE_TEST_STR("", gui_key_legacy_to_alias ("meta-"));
    WEE_TEST_STR("", gui_key_legacy_to_alias ("meta2-"));

    WEE_TEST_STR("ctrl-a", gui_key_legacy_to_alias ("ctrl-A"));
    WEE_TEST_STR("ctrl-a", gui_key_legacy_to_alias ("ctrl-a"));
    WEE_TEST_STR("return", gui_key_legacy_to_alias ("ctrl-j"));
    WEE_TEST_STR("return", gui_key_legacy_to_alias ("ctrl-m"));
    WEE_TEST_STR("ctrl-c,b", gui_key_legacy_to_alias ("ctrl-Cb"));
    WEE_TEST_STR("ctrl-c,b", gui_key_legacy_to_alias ("ctrl-cb"));
    WEE_TEST_STR("meta-space", gui_key_legacy_to_alias ("meta-space"));
    WEE_TEST_STR("meta-c,o,m,m,a", gui_key_legacy_to_alias ("meta-comma"));
    WEE_TEST_STR("meta-comma", gui_key_legacy_to_alias ("meta-,"));
    WEE_TEST_STR("meta-comma,x", gui_key_legacy_to_alias ("meta-,x"));
    WEE_TEST_STR("meta-left", gui_key_legacy_to_alias ("meta2-1;3D"));
    WEE_TEST_STR("meta-w,meta-up", gui_key_legacy_to_alias ("meta-wmeta2-1;3A"));
    WEE_TEST_STR("meta-w,comma,meta-u,p", gui_key_legacy_to_alias ("meta-w,meta-up"));
}

/*
 * Test functions:
 *   gui_key_fix_mouse
 *   gui_key_fix
 */

TEST(GuiKey, Fix)
{
    char *str;

    WEE_TEST_STR(NULL, gui_key_fix (NULL));

    /* No changes */
    WEE_TEST_STR("", gui_key_fix (""));
    WEE_TEST_STR("a", gui_key_fix ("a"));
    WEE_TEST_STR("@chat:button1", gui_key_fix ("@chat:button1"));
    WEE_TEST_STR("meta-A", gui_key_fix ("meta-A"));
    WEE_TEST_STR("ctrl-a", gui_key_fix ("ctrl-a"));
    WEE_TEST_STR("return", gui_key_fix ("return"));
    WEE_TEST_STR("@chat:wheelup", gui_key_fix ("@chat:wheelup"));
    WEE_TEST_STR("@chat:alt-wheelup", gui_key_fix ("@chat:alt-wheelup"));
    WEE_TEST_STR("@chat:ctrl-wheelup", gui_key_fix ("@chat:ctrl-wheelup"));
    WEE_TEST_STR("@chat:alt-ctrl-wheelup", gui_key_fix ("@chat:alt-ctrl-wheelup"));

    /* Changes */
    WEE_TEST_STR("ctrl-a", gui_key_fix ("ctrl-A"));
    WEE_TEST_STR("ctrl-c,b", gui_key_fix ("ctrl-C,b"));
    WEE_TEST_STR("ctrl-c,ctrl-b,A", gui_key_fix ("ctrl-C,ctrl-B,A"));
    WEE_TEST_STR("space", gui_key_fix (" "));
    WEE_TEST_STR("meta-space", gui_key_fix ("meta- "));
    WEE_TEST_STR("meta-[A", gui_key_fix ("meta2-A"));
    WEE_TEST_STR("@chat:alt-ctrl-wheelup", gui_key_fix ("@chat:ctrl-alt-wheelup"));
}

/*
 * Test functions:
 *   gui_key_find_pos
 */

TEST(GuiKey, FindPos)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_insert_sorted
 */

TEST(GuiKey, InsertSorted)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_set_area_type_name
 */

TEST(GuiKey, SetAreaTypeName)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_set_areas
 */

TEST(GuiKey, SetAreas)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_set_score
 */

TEST(GuiKey, SetScore)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_is_safe
 */

TEST(GuiKey, IsSafe)
{
    /* NOT safe: NULL or empty string */
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, NULL));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, ""));

    /* NOT safe: simple keys */
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "a"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "A"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "é"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "/"));

    /* NOT safe: "@" in default/search context */
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "@"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_SEARCH, "@"));

    /* NOT safe: partial modifier */
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "ctrl"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "meta"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "shift"));

    /* NOT safe: comma / space */
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "comma"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "space"));

    /* NOT safe: starts with capital letter (keys are case-sensitive) */
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Ctrl-a"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Meta-a"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Shift-home"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "F1"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Home"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Insert"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Delete"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "End"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Backspace"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Pgup"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Pgdn"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Up"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Down"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Right"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Left"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Tab"));
    LONGS_EQUAL(0, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "Return"));

    /* Safe keys */
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "ctrl-a"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "meta-a"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "meta-A"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "shift-home"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f0"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f1"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f2"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f3"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f4"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f5"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f6"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f7"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f8"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f9"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f10"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f11"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f12"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f13"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f14"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f15"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f16"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f17"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f18"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f19"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "f20"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "home"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "insert"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "delete"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "end"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "backspace"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "pgup"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "pgdn"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "up"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "down"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "right"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "left"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "tab"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_DEFAULT, "return"));

    /* Safe keys: "@" in cursor/mouse context */
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_CURSOR, "@"));
    LONGS_EQUAL(1, gui_key_is_safe (GUI_KEY_CONTEXT_MOUSE, "@"));
}

/*
 * Test functions:
 *   gui_key_chunk_seems_valid
 *   gui_key_seems_valid
 */

TEST(GuiKey, SeemsValid)
{
    /* Invalid: NULL or empty string */
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, NULL));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, ""));

    /* Raw codes: considered not valid */
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-[A"));

    /* Invalid keys: missing comma */
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "ab"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "@a"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "homeZ"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-cb"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-updown"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "@chat:button1"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-test"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "ctrl-test"));
    LONGS_EQUAL(0, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "shift-test"));

    /* Valid keys */
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "a"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "A"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "é"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "/"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "f1"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "f10"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "f11"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "f2"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "f20"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-a"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-ctrl-a"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-c,b"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "meta-w,meta-up"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "ctrl-left"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "ctrl-u"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "shift-home"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "shift-f1"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "shift-f10"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "shift-f11"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "shift-f2"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_DEFAULT, "shift-f20"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_CURSOR, "@chat:q"));
    LONGS_EQUAL(1, gui_key_seems_valid (GUI_KEY_CONTEXT_MOUSE, "@chat:button1"));
}

/*
 * Test functions:
 *   gui_key_option_change_cb
 */

TEST(GuiKey, OptionChangeCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_new_option
 */

TEST(GuiKey, NewOption)
{
    struct t_config_option *ptr_option;
    int context;

    POINTERS_EQUAL(NULL, gui_key_new_option (GUI_KEY_CONTEXT_DEFAULT,
                                             NULL, NULL));
    POINTERS_EQUAL(NULL, gui_key_new_option (GUI_KEY_CONTEXT_DEFAULT,
                                             "meta-a,meta-b,meta-c", NULL));
    POINTERS_EQUAL(NULL, gui_key_new_option (GUI_KEY_CONTEXT_DEFAULT,
                                             NULL, "/mute"));

    for (context = 0; context < GUI_KEY_NUM_CONTEXTS; context++)
    {
        POINTERS_EQUAL(NULL,
                       config_file_search_option (
                           weechat_config_file,
                           weechat_config_section_key[context],
                           "meta-a,meta-b,meta-c"));
        ptr_option = gui_key_new_option (context,
                                         "meta-a,meta-b,meta-c", "/mute");
        CHECK(ptr_option);
        POINTERS_EQUAL(ptr_option,
                       config_file_search_option (
                           weechat_config_file,
                           weechat_config_section_key[context],
                           "meta-a,meta-b,meta-c"));
        STRCMP_EQUAL("/mute", CONFIG_STRING(ptr_option));
        config_file_option_free (ptr_option, 0);
    }
}

/*
 * Test functions:
 *   gui_key_new
 */

TEST(GuiKey, New)
{
    struct t_gui_key *ptr_key;

    POINTERS_EQUAL(NULL, gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                      NULL, NULL, 1));
    POINTERS_EQUAL(NULL, gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                      "meta-a,meta-b,meta-c", NULL, 1));
    POINTERS_EQUAL(NULL, gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                      NULL, "/mute", 1));

    ptr_key = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT,
                           "meta-a,meta-b,meta-c", "/mute", 1);
    CHECK(ptr_key);
    STRCMP_EQUAL("meta-a,meta-b,meta-c", ptr_key->key);
    LONGS_EQUAL(3, ptr_key->chunks_count);
    STRCMP_EQUAL("meta-a", ptr_key->chunks[0]);
    STRCMP_EQUAL("meta-b", ptr_key->chunks[1]);
    STRCMP_EQUAL("meta-c", ptr_key->chunks[2]);
    LONGS_EQUAL(GUI_KEY_FOCUS_ANY, ptr_key->area_type[0]);
    LONGS_EQUAL(GUI_KEY_FOCUS_ANY, ptr_key->area_type[1]);
    STRCMP_EQUAL(NULL, ptr_key->area_key);
    STRCMP_EQUAL("/mute", ptr_key->command);
    LONGS_EQUAL(0, ptr_key->score);
    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                  &last_gui_key[GUI_KEY_CONTEXT_DEFAULT],
                  &gui_keys_count[GUI_KEY_CONTEXT_DEFAULT],
                  ptr_key,
                  1);

    ptr_key = gui_key_new (NULL, GUI_KEY_CONTEXT_CURSOR,
                           "@chat:z", "/print z", 1);
    CHECK(ptr_key);
    STRCMP_EQUAL("@chat:z", ptr_key->key);
    LONGS_EQUAL(1, ptr_key->chunks_count);
    STRCMP_EQUAL("@chat:z", ptr_key->chunks[0]);
    LONGS_EQUAL(GUI_KEY_FOCUS_CHAT, ptr_key->area_type[0]);
    LONGS_EQUAL(GUI_KEY_FOCUS_ANY, ptr_key->area_type[1]);
    STRCMP_EQUAL("z", ptr_key->area_key);
    STRCMP_EQUAL("/print z", ptr_key->command);
    LONGS_EQUAL(368, ptr_key->score);
    gui_key_free (GUI_KEY_CONTEXT_CURSOR,
                  &gui_keys[GUI_KEY_CONTEXT_CURSOR],
                  &last_gui_key[GUI_KEY_CONTEXT_CURSOR],
                  &gui_keys_count[GUI_KEY_CONTEXT_CURSOR],
                  ptr_key,
                  1);

    ptr_key = gui_key_new (NULL, GUI_KEY_CONTEXT_MOUSE,
                           "@chat:wheelup", "/print wheelup", 1);
    CHECK(ptr_key);
    STRCMP_EQUAL("@chat:wheelup", ptr_key->key);
    LONGS_EQUAL(1, ptr_key->chunks_count);
    STRCMP_EQUAL("@chat:wheelup", ptr_key->chunks[0]);
    LONGS_EQUAL(GUI_KEY_FOCUS_CHAT, ptr_key->area_type[0]);
    LONGS_EQUAL(GUI_KEY_FOCUS_ANY, ptr_key->area_type[1]);
    STRCMP_EQUAL("wheelup", ptr_key->area_key);
    STRCMP_EQUAL("/print wheelup", ptr_key->command);
    LONGS_EQUAL(368, ptr_key->score);
    gui_key_free (GUI_KEY_CONTEXT_MOUSE,
                  &gui_keys[GUI_KEY_CONTEXT_MOUSE],
                  &last_gui_key[GUI_KEY_CONTEXT_MOUSE],
                  &gui_keys_count[GUI_KEY_CONTEXT_MOUSE],
                  ptr_key,
                  1);

    ptr_key = gui_key_new (NULL, GUI_KEY_CONTEXT_MOUSE,
                           "@bar(nicklist)>chat:button1", "/print button1", 1);
    CHECK(ptr_key);
    STRCMP_EQUAL("@bar(nicklist)>chat:button1", ptr_key->key);
    LONGS_EQUAL(1, ptr_key->chunks_count);
    STRCMP_EQUAL("@bar(nicklist)>chat:button1", ptr_key->chunks[0]);
    LONGS_EQUAL(GUI_KEY_FOCUS_BAR, ptr_key->area_type[0]);
    LONGS_EQUAL(GUI_KEY_FOCUS_CHAT, ptr_key->area_type[1]);
    STRCMP_EQUAL("button1", ptr_key->area_key);
    STRCMP_EQUAL("/print button1", ptr_key->command);
    LONGS_EQUAL(272, ptr_key->score);
    gui_key_free (GUI_KEY_CONTEXT_MOUSE,
                  &gui_keys[GUI_KEY_CONTEXT_MOUSE],
                  &last_gui_key[GUI_KEY_CONTEXT_MOUSE],
                  &gui_keys_count[GUI_KEY_CONTEXT_MOUSE],
                  ptr_key,
                  1);
}

/*
 * Test functions:
 *   gui_key_search
 */

TEST(GuiKey, Search)
{
    struct t_gui_key *ptr_key;

    POINTERS_EQUAL(NULL, gui_key_search (NULL, NULL));
    POINTERS_EQUAL(NULL, gui_key_search (NULL, "meta-a"));
    POINTERS_EQUAL(NULL,
                   gui_key_search (
                       gui_keys[GUI_KEY_CONTEXT_DEFAULT], NULL));
    POINTERS_EQUAL(NULL,
                   gui_key_search (
                       gui_keys[GUI_KEY_CONTEXT_DEFAULT], ""));
    POINTERS_EQUAL(NULL,
                   gui_key_search (
                       gui_keys[GUI_KEY_CONTEXT_DEFAULT], "meta-"));
    POINTERS_EQUAL(NULL,
                   gui_key_search (
                       gui_keys[GUI_KEY_CONTEXT_DEFAULT], "unknown"));
    POINTERS_EQUAL(NULL,
                   gui_key_search (
                       gui_keys[GUI_KEY_CONTEXT_SEARCH], "meta-a"));
    POINTERS_EQUAL(NULL,
                   gui_key_search (
                       gui_keys[GUI_KEY_CONTEXT_CURSOR], "meta-a"));
    POINTERS_EQUAL(NULL,
                   gui_key_search (
                       gui_keys[GUI_KEY_CONTEXT_MOUSE], "meta-a"));

    ptr_key = gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT], "meta-a");
    CHECK(ptr_key);
    STRCMP_EQUAL("meta-a", ptr_key->key);
    STRCMP_EQUAL("/buffer jump smart", ptr_key->command);

    ptr_key = gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                              "meta-w,meta-up");
    CHECK(ptr_key);
    STRCMP_EQUAL("meta-w,meta-up", ptr_key->key);
    STRCMP_EQUAL("/window up", ptr_key->command);
}

/*
 * Test functions:
 *   gui_key_compare_chunks
 */

TEST(GuiKey, CompareChunks)
{
    struct t_gui_key *ptr_key1, *ptr_key2;

    ptr_key1 = gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT], "meta-a");
    ptr_key2 = gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT], "meta-w,meta-down");
    LONGS_EQUAL(0,
                gui_key_compare_chunks (
                    (const char **)ptr_key1->chunks, ptr_key1->chunks_count,
                    (const char **)ptr_key2->chunks, ptr_key2->chunks_count));

    ptr_key1 = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT, "meta-w", "/mute", 1);
    ptr_key2 = gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT], "meta-w,meta-down");
    LONGS_EQUAL(1,
                gui_key_compare_chunks (
                    (const char **)ptr_key1->chunks, ptr_key1->chunks_count,
                    (const char **)ptr_key2->chunks, ptr_key2->chunks_count));
    gui_key_free (GUI_KEY_CONTEXT_MOUSE,
                  &gui_keys[GUI_KEY_CONTEXT_MOUSE],
                  &last_gui_key[GUI_KEY_CONTEXT_MOUSE],
                  &gui_keys_count[GUI_KEY_CONTEXT_MOUSE],
                  ptr_key1,
                  1);

    ptr_key1 = gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT], "meta-w,meta-down");
    ptr_key2 = gui_key_search (gui_keys[GUI_KEY_CONTEXT_DEFAULT], "meta-w,meta-down");
    LONGS_EQUAL(2,
                gui_key_compare_chunks (
                    (const char **)ptr_key1->chunks, ptr_key1->chunks_count,
                    (const char **)ptr_key2->chunks, ptr_key2->chunks_count));
}

/*
 * Test functions:
 *   gui_key_search_part
 */

TEST(GuiKey, SearchPart)
{
    struct t_gui_key *new_key, *ptr_key;
    char **chunks1, **chunks2;
    int chunks1_count, chunks2_count, exact_match;

    /* Keys meta-a and meta-w */
    chunks1 = string_split ("meta-a", ",", NULL, 0, 0, &chunks1_count);
    chunks2 = string_split ("meta-w", ",", NULL, 0, 0, &chunks2_count);

    POINTERS_EQUAL(NULL, gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                              NULL, 0, NULL, 0, NULL));
    POINTERS_EQUAL(NULL, gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                              (const char **)chunks1, 0,
                                              NULL, 0,
                                              NULL));
    POINTERS_EQUAL(NULL, gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                              NULL, 0,
                                              (const char **)chunks2, 0,
                                              NULL));
    POINTERS_EQUAL(NULL, gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                              (const char **)chunks1, 0,
                                              (const char **)chunks2, 0,
                                              NULL));

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   (const char **)chunks1, chunks1_count,
                                   NULL, 0,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("meta-a", ptr_key->key);
    LONGS_EQUAL(1, exact_match);

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   NULL, 0,
                                   (const char **)chunks2, chunks2_count,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("meta-w,meta-b", ptr_key->key);
    LONGS_EQUAL(0, exact_match);

    new_key = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT,
                           "meta-w", "/print meta-w", 1);

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   NULL, 0,
                                   (const char **)chunks2, chunks2_count,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("meta-w", ptr_key->key);
    STRCMP_EQUAL("/print meta-w", ptr_key->command);
    LONGS_EQUAL(1, exact_match);

    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                  &last_gui_key[GUI_KEY_CONTEXT_DEFAULT],
                  &gui_keys_count[GUI_KEY_CONTEXT_DEFAULT],
                  new_key,
                  1);

    string_free_split (chunks1);
    string_free_split (chunks2);

    /* Keys ctrl-h and backspace */
    chunks1 = string_split ("ctrl-h", ",", NULL, 0, 0, &chunks1_count);
    chunks2 = string_split ("backspace", ",", NULL, 0, 0, &chunks2_count);

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   (const char **)chunks1, chunks1_count,
                                   (const char **)chunks2, chunks2_count,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("backspace", ptr_key->key);
    STRCMP_EQUAL("/input delete_previous_char", ptr_key->command);
    LONGS_EQUAL(1, exact_match);

    new_key = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT,
                           "ctrl-h", "/print ctrl-h", 1);

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   (const char **)chunks1, chunks1_count,
                                   (const char **)chunks2, chunks2_count,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("ctrl-h", ptr_key->key);
    STRCMP_EQUAL("/print ctrl-h", ptr_key->command);
    LONGS_EQUAL(1, exact_match);

    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                  &last_gui_key[GUI_KEY_CONTEXT_DEFAULT],
                  &gui_keys_count[GUI_KEY_CONTEXT_DEFAULT],
                  new_key,
                  1);

    new_key = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT,
                           "ctrl-h,j", "/print ctrl-h,j", 1);

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   (const char **)chunks1, chunks1_count,
                                   (const char **)chunks2, chunks2_count,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("ctrl-h,j", ptr_key->key);
    STRCMP_EQUAL("/print ctrl-h,j", ptr_key->command);
    LONGS_EQUAL(0, exact_match);

    string_free_split (chunks1);
    chunks1 = string_split ("ctrl-h,j", ",", NULL, 0, 0, &chunks1_count);

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   (const char **)chunks1, chunks1_count,
                                   (const char **)chunks2, chunks2_count,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("ctrl-h,j", ptr_key->key);
    STRCMP_EQUAL("/print ctrl-h,j", ptr_key->command);
    LONGS_EQUAL(1, exact_match);

    string_free_split (chunks1);
    chunks1 = string_split ("ctrl-q,j", ",", NULL, 0, 0, &chunks1_count);

    exact_match = -1;
    ptr_key = gui_key_search_part (NULL, GUI_KEY_CONTEXT_DEFAULT,
                                   (const char **)chunks1, chunks1_count,
                                   (const char **)chunks2, chunks2_count,
                                   &exact_match);
    CHECK(ptr_key);
    STRCMP_EQUAL("backspace", ptr_key->key);
    STRCMP_EQUAL("/input delete_previous_char", ptr_key->command);
    LONGS_EQUAL(1, exact_match);

    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                  &last_gui_key[GUI_KEY_CONTEXT_DEFAULT],
                  &gui_keys_count[GUI_KEY_CONTEXT_DEFAULT],
                  new_key,
                  1);

    string_free_split (chunks1);
    string_free_split (chunks2);
}

/*
 * Test functions:
 *   gui_key_bind
 */

TEST(GuiKey, Bind)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_bind_plugin_hashtable_map_cb
 */

TEST(GuiKey, BindPluginHashtableMapCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_bind_plugin
 */

TEST(GuiKey, BindPlugin)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_unbind
 */

TEST(GuiKey, Unbind)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_unbind_plugin
 */

TEST(GuiKey, UnbindPlugin)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_focus_matching
 */

TEST(GuiKey, FocusMatching)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_focus_command
 */

TEST(GuiKey, FocusCommand)
{
    struct t_gui_key *ptr_key1, *ptr_key2, *ptr_key3;
    struct t_hashtable *hashtable_focus[2];

    hashtable_focus[0] = hashtable_new (32,
                                        WEECHAT_HASHTABLE_STRING,
                                        WEECHAT_HASHTABLE_STRING,
                                        NULL, NULL);
    CHECK(hashtable_focus[0]);
    hashtable_focus[1] = NULL;
    hashtable_set (hashtable_focus[0], "_chat", "1");
    hashtable_set (hashtable_focus[0], "_buffer_full_name", "core.weechat");

    ptr_key1 = gui_key_new (NULL, GUI_KEY_CONTEXT_CURSOR,
                            "@chat(core.weechat):f1",
                            "/buffer set localvar_set_test_focus f1", 1);
    CHECK(ptr_key1);
    ptr_key2 = gui_key_new (NULL, GUI_KEY_CONTEXT_CURSOR,
                            "@chat:meta-OQ",
                            "/buffer set localvar_set_test_focus f2", 1);
    CHECK(ptr_key2);
    ptr_key3 = gui_key_new (NULL, GUI_KEY_CONTEXT_CURSOR,
                            "@chat:z",
                            "/buffer set localvar_set_test_focus z", 1);
    CHECK(ptr_key3);

    /* key not bound */
    LONGS_EQUAL(0, gui_key_focus_command ("f3", "meta-OR",
                                          GUI_KEY_CONTEXT_CURSOR,
                                          hashtable_focus));
    POINTERS_EQUAL(NULL, hashtable_get (gui_buffers->local_variables,
                                        "test_focus"));

    /* key bound with alias: F1 */
    LONGS_EQUAL(1, gui_key_focus_command ("f1", "meta-OP",
                                          GUI_KEY_CONTEXT_CURSOR,
                                          hashtable_focus));
    STRCMP_EQUAL("f1", (const char *)hashtable_get (gui_buffers->local_variables,
                                                    "test_focus"));

    /* key bound with raw name: F2 */
    LONGS_EQUAL(1, gui_key_focus_command ("f2", "meta-OQ",
                                          GUI_KEY_CONTEXT_CURSOR,
                                          hashtable_focus));
    STRCMP_EQUAL("f2", (const char *)hashtable_get (gui_buffers->local_variables,
                                                    "test_focus"));

    /* printable char */
    LONGS_EQUAL(1, gui_key_focus_command ("z", "z",
                                          GUI_KEY_CONTEXT_CURSOR,
                                          hashtable_focus));
    STRCMP_EQUAL("z", (const char *)hashtable_get (gui_buffers->local_variables,
                                                   "test_focus"));

    /* key name with a printable char as prefix: no match */
    LONGS_EQUAL(0, gui_key_focus_command ("z,y", "z,y",
                                          GUI_KEY_CONTEXT_CURSOR,
                                          hashtable_focus));

    /* area not matching: not in chat area */
    hashtable_set (hashtable_focus[0], "_chat", "0");
    LONGS_EQUAL(0, gui_key_focus_command ("f1", "meta-OP",
                                          GUI_KEY_CONTEXT_CURSOR,
                                          hashtable_focus));

    /* area not matching: other buffer */
    hashtable_set (hashtable_focus[0], "_chat", "1");
    hashtable_set (hashtable_focus[0], "_buffer_full_name", "core.test");
    LONGS_EQUAL(0, gui_key_focus_command ("f1", "meta-OP",
                                          GUI_KEY_CONTEXT_CURSOR,
                                          hashtable_focus));

    input_data (gui_buffers, "/buffer set localvar_del_test_focus", NULL, 0, 0);

    gui_key_free (GUI_KEY_CONTEXT_CURSOR,
                  &gui_keys[GUI_KEY_CONTEXT_CURSOR],
                  &last_gui_key[GUI_KEY_CONTEXT_CURSOR],
                  &gui_keys_count[GUI_KEY_CONTEXT_CURSOR],
                  ptr_key1,
                  1);
    gui_key_free (GUI_KEY_CONTEXT_CURSOR,
                  &gui_keys[GUI_KEY_CONTEXT_CURSOR],
                  &last_gui_key[GUI_KEY_CONTEXT_CURSOR],
                  &gui_keys_count[GUI_KEY_CONTEXT_CURSOR],
                  ptr_key2,
                  1);
    gui_key_free (GUI_KEY_CONTEXT_CURSOR,
                  &gui_keys[GUI_KEY_CONTEXT_CURSOR],
                  &last_gui_key[GUI_KEY_CONTEXT_CURSOR],
                  &gui_keys_count[GUI_KEY_CONTEXT_CURSOR],
                  ptr_key3,
                  1);

    hashtable_free (hashtable_focus[0]);
}

/*
 * Test functions:
 *   gui_key_focus
 */

TEST(GuiKey, Focus)
{
    struct t_gui_key *ptr_key1, *ptr_key2;
    int old_cursor_x, old_cursor_y;

    old_cursor_x = gui_cursor_x;
    old_cursor_y = gui_cursor_y;

    gui_cursor_x = gui_windows->win_chat_x;
    gui_cursor_y = gui_windows->win_chat_y;

    ptr_key1 = gui_key_new (NULL, GUI_KEY_CONTEXT_CURSOR,
                            "@chat(core.weechat):f1",
                            "/buffer set localvar_set_test_focus ${_key}", 1);
    CHECK(ptr_key1);
    ptr_key2 = gui_key_new (NULL, GUI_KEY_CONTEXT_CURSOR,
                            "@chat(core.weechat):meta-OQ",
                            "/buffer set localvar_set_test_focus ${_key}", 1);
    CHECK(ptr_key2);

    /* key not bound */
    LONGS_EQUAL(0, gui_key_focus ("f3", "meta-OR", GUI_KEY_CONTEXT_CURSOR));
    POINTERS_EQUAL(NULL, hashtable_get (gui_buffers->local_variables,
                                        "test_focus"));

    /* key bound with alias: "_key" is the key name with alias */
    LONGS_EQUAL(1, gui_key_focus ("f1", "meta-OP", GUI_KEY_CONTEXT_CURSOR));
    STRCMP_EQUAL("f1", (const char *)hashtable_get (gui_buffers->local_variables,
                                                    "test_focus"));

    /* key bound with raw name: "_key" is the key name with alias */
    LONGS_EQUAL(1, gui_key_focus ("f2", "meta-OQ", GUI_KEY_CONTEXT_CURSOR));
    STRCMP_EQUAL("f2", (const char *)hashtable_get (gui_buffers->local_variables,
                                                    "test_focus"));

    input_data (gui_buffers, "/buffer set localvar_del_test_focus", NULL, 0, 0);

    gui_key_free (GUI_KEY_CONTEXT_CURSOR,
                  &gui_keys[GUI_KEY_CONTEXT_CURSOR],
                  &last_gui_key[GUI_KEY_CONTEXT_CURSOR],
                  &gui_keys_count[GUI_KEY_CONTEXT_CURSOR],
                  ptr_key1,
                  1);
    gui_key_free (GUI_KEY_CONTEXT_CURSOR,
                  &gui_keys[GUI_KEY_CONTEXT_CURSOR],
                  &last_gui_key[GUI_KEY_CONTEXT_CURSOR],
                  &gui_keys_count[GUI_KEY_CONTEXT_CURSOR],
                  ptr_key2,
                  1);

    gui_cursor_x = old_cursor_x;
    gui_cursor_y = old_cursor_y;
}

/*
 * Test functions:
 *   gui_key_debug_print_key
 */

TEST(GuiKey, DebugPrintKey)
{
    record_start ();

    gui_key_debug_print_key ("\x01[y", "meta-y", "meta-y", "/print test", 0);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"^[y\" -> meta-y -> meta-y -> \"/print test\"",
                     NULL);

    gui_key_debug_print_key ("\x01[[A", "meta-[A", "up", NULL, 0);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"^[[A\" -> meta-[A -> up  [no key binding]",
                     NULL);

    gui_key_debug_print_key ("\x01[[<0;10;5M", NULL, NULL, NULL, 1);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"^[[<0;10;5M\"  [mouse]",
                     NULL);

    record_stop ();
}

/*
 * Test functions:
 *   gui_key_pressed
 */

TEST(GuiKey, Pressed)
{
    struct t_gui_key *ptr_key1, *ptr_key2, *ptr_key_buffer;
    struct t_hook *ptr_hook, *ptr_timer;

    /* Keys of core buffer would have priority over global keys. */
    POINTERS_EQUAL(NULL, gui_buffers->keys);

    ptr_key1 = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT, "meta-y",
                            "/buffer set localvar_set_test_key y", 1);
    CHECK(ptr_key1);
    ptr_key2 = gui_key_new (NULL, GUI_KEY_CONTEXT_DEFAULT, "meta-q",
                            "/buffer set localvar_set_test_key q;"
                            "/buffer set localvar_set_test_key2 q2", 1);
    CHECK(ptr_key2);

    gui_key_combo[0] = '\0';

    /* Printable char not bound: inserted in input. */
    LONGS_EQUAL(1, gui_key_pressed ("a"));
    STRCMP_EQUAL("", gui_key_combo);
    LONGS_EQUAL(1, gui_key_pressed ("é"));
    STRCMP_EQUAL("", gui_key_combo);

    /* Partial match: combo is kept, waiting for the next key. */
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    STRCMP_EQUAL("\x01[", gui_key_combo);
    POINTERS_EQUAL(NULL, hashtable_get (gui_buffers->local_variables,
                                        "test_key"));

    /* Exact match: command executed. */
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("", gui_key_combo);
    STRCMP_EQUAL("y", (const char *)hashtable_get (gui_buffers->local_variables,
                                                   "test_key"));

    /* Exact match with multiple commands. */
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("q"));
    STRCMP_EQUAL("", gui_key_combo);
    STRCMP_EQUAL("q", (const char *)hashtable_get (gui_buffers->local_variables,
                                                   "test_key"));
    STRCMP_EQUAL("q2", (const char *)hashtable_get (gui_buffers->local_variables,
                                                    "test_key2"));

    /* Key not bound (not a partial match): discarded. */
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("v"));
    STRCMP_EQUAL("", gui_key_combo);
    LONGS_EQUAL(1, gui_key_pressed ("\x01g"));
    STRCMP_EQUAL("", gui_key_combo);

    /* Buffer key has higher priority than the global key. */
    ptr_key_buffer = gui_key_new (gui_buffers, GUI_KEY_CONTEXT_DEFAULT,
                                  "meta-y",
                                  "/buffer set localvar_set_test_key buffer",
                                  0);
    CHECK(ptr_key_buffer);
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("buffer",
                 (const char *)hashtable_get (gui_buffers->local_variables,
                                              "test_key"));
    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_buffers->keys,
                  &gui_buffers->last_key,
                  &gui_buffers->keys_count,
                  ptr_key_buffer,
                  0);

    /* Signal "key_combo_default" eaten: command not executed. */
    test_gui_key_signal_rc = WEECHAT_RC_OK_EAT;
    test_gui_key_signal_count = 0;
    test_gui_key_signal_data[0] = '\0';
    ptr_hook = hook_signal (NULL, "key_combo_default",
                            &test_gui_key_signal_cb, NULL, NULL);
    CHECK(ptr_hook);
    input_data (gui_buffers, "/buffer set localvar_del_test_key", NULL, 0, 0);
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, test_gui_key_signal_count);
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    LONGS_EQUAL(1, test_gui_key_signal_count);
    STRCMP_EQUAL("\x01[y", test_gui_key_signal_data);
    STRCMP_EQUAL("", gui_key_combo);
    POINTERS_EQUAL(NULL, hashtable_get (gui_buffers->local_variables,
                                        "test_key"));

    /* Signal "key_combo_default" eaten for a key not bound. */
    LONGS_EQUAL(0, gui_key_pressed ("a"));
    LONGS_EQUAL(2, test_gui_key_signal_count);
    STRCMP_EQUAL("a", test_gui_key_signal_data);
    STRCMP_EQUAL("", gui_key_combo);

    /* Signal "key_combo_default" not eaten: command executed. */
    test_gui_key_signal_rc = WEECHAT_RC_OK;
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    LONGS_EQUAL(3, test_gui_key_signal_count);
    STRCMP_EQUAL("y", (const char *)hashtable_get (gui_buffers->local_variables,
                                                   "test_key"));
    LONGS_EQUAL(1, gui_key_pressed ("a"));
    LONGS_EQUAL(4, test_gui_key_signal_count);
    unhook (ptr_hook);

    /* Search context: fallback to keys of default context. */
    input_data (gui_buffers, "/buffer set localvar_del_test_key", NULL, 0, 0);
    input_data (gui_buffers, "/input search_text_here", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_SEARCH, gui_key_get_current_context ());
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("y", (const char *)hashtable_get (gui_buffers->local_variables,
                                                   "test_key"));
    /* Key of search context: ctrl-q = stop search. */
    LONGS_EQUAL(0, gui_key_pressed ("\x01q"));
    LONGS_EQUAL(GUI_KEY_CONTEXT_DEFAULT, gui_key_get_current_context ());

    /* Cursor context: no fallback to keys of default context. */
    input_data (gui_buffers, "/buffer set localvar_del_test_key", NULL, 0, 0);
    input_data (gui_buffers, "/cursor", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_CURSOR, gui_key_get_current_context ());
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("", gui_key_combo);
    POINTERS_EQUAL(NULL, hashtable_get (gui_buffers->local_variables,
                                        "test_key"));
    LONGS_EQUAL(1, gui_key_pressed ("a"));
    STRCMP_EQUAL("", gui_key_combo);
    /* Signal "key_combo_cursor" eaten. */
    test_gui_key_signal_rc = WEECHAT_RC_OK_EAT;
    test_gui_key_signal_count = 0;
    ptr_hook = hook_signal (NULL, "key_combo_cursor",
                            &test_gui_key_signal_cb, NULL, NULL);
    CHECK(ptr_hook);
    LONGS_EQUAL(0, gui_key_pressed ("a"));
    LONGS_EQUAL(1, test_gui_key_signal_count);
    STRCMP_EQUAL("a", test_gui_key_signal_data);
    STRCMP_EQUAL("", gui_key_combo);
    unhook (ptr_hook);
    input_data (gui_buffers, "/cursor stop", NULL, 0, 0);
    LONGS_EQUAL(GUI_KEY_CONTEXT_DEFAULT, gui_key_get_current_context ());

    /* Debug mode: keys are displayed, commands are not executed. */
    input_data (gui_buffers, "/buffer set localvar_del_test_key", NULL, 0, 0);
    record_start ();
    gui_key_debug = 1;
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    STRCMP_EQUAL("\x01[", gui_key_combo);
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("", gui_key_combo);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"^[y\" -> meta-y -> meta-y -> "
                     "\"/buffer set localvar_set_test_key y\"",
                     NULL);
    POINTERS_EQUAL(NULL, hashtable_get (gui_buffers->local_variables,
                                        "test_key"));
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("v"));
    STRCMP_EQUAL("", gui_key_combo);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"^[v\" -> meta-v -> meta-v  [no key binding]",
                     NULL);
    LONGS_EQUAL(0, gui_key_pressed ("a"));
    STRCMP_EQUAL("", gui_key_combo);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"a\" -> a -> a  [no key binding]",
                     NULL);
    /* Mouse event in debug mode (SGR): displayed, not executed. */
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("["));
    LONGS_EQUAL(0, gui_key_pressed ("<"));
    LONGS_EQUAL(1, gui_mouse_event_pending);
    LONGS_EQUAL(0, gui_key_pressed ("0"));
    LONGS_EQUAL(0, gui_key_pressed (";"));
    LONGS_EQUAL(0, gui_key_pressed ("1"));
    LONGS_EQUAL(0, gui_key_pressed (";"));
    LONGS_EQUAL(0, gui_key_pressed ("1"));
    STRCMP_EQUAL("\x01[[<0;1;1", gui_key_combo);
    LONGS_EQUAL(0, gui_key_pressed ("M"));
    LONGS_EQUAL(0, gui_mouse_event_pending);
    STRCMP_EQUAL("", gui_key_combo);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"^[[<0;1;1M\"  [mouse]",
                     NULL);
    LONGS_EQUAL(1, gui_key_debug);
    /* Mouse event in debug mode (UTF-8). */
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("["));
    LONGS_EQUAL(0, gui_key_pressed ("M"));
    LONGS_EQUAL(1, gui_mouse_event_pending);
    LONGS_EQUAL(0, gui_key_pressed ("#"));
    LONGS_EQUAL(0, gui_key_pressed ("!"));
    LONGS_EQUAL(1, gui_mouse_event_pending);
    LONGS_EQUAL(0, gui_key_pressed ("!"));
    LONGS_EQUAL(0, gui_mouse_event_pending);
    STRCMP_EQUAL("", gui_key_combo);
    RECORD_CHECK_MSG("core.weechat", "",
                     "debug: \"^[[M#!!\"  [mouse]",
                     NULL);
    /* "q" ends debug mode. */
    LONGS_EQUAL(0, gui_key_pressed ("q"));
    LONGS_EQUAL(0, gui_key_debug);
    STRCMP_EQUAL("", gui_key_combo);
    record_stop ();

    /* Grab mode: keys are added to combo, a timer is created once. */
    gui_key_grab_init (0, NULL);
    ptr_timer = last_weechat_hook[HOOK_TYPE_TIMER];
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    CHECK(last_weechat_hook[HOOK_TYPE_TIMER] != ptr_timer);
    ptr_timer = last_weechat_hook[HOOK_TYPE_TIMER];
    LONGS_EQUAL(1, gui_key_grab_count);
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    POINTERS_EQUAL(ptr_timer, last_weechat_hook[HOOK_TYPE_TIMER]);
    LONGS_EQUAL(2, gui_key_grab_count);
    STRCMP_EQUAL("\x01[y", gui_key_combo);
    POINTERS_EQUAL(NULL, hashtable_get (gui_buffers->local_variables,
                                        "test_key"));
    unhook (ptr_timer);
    LONGS_EQUAL(WEECHAT_RC_OK, gui_key_grab_end_timer_cb (NULL, NULL, 0));
    STRCMP_EQUAL("meta-y", gui_buffers->input_buffer);
    input_data (gui_buffers, "/input delete_line", NULL, 0, 0);

    input_data (gui_buffers, "/buffer set localvar_del_test_key", NULL, 0, 0);
    input_data (gui_buffers, "/buffer set localvar_del_test_key2", NULL, 0, 0);

    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                  &last_gui_key[GUI_KEY_CONTEXT_DEFAULT],
                  &gui_keys_count[GUI_KEY_CONTEXT_DEFAULT],
                  ptr_key1,
                  1);
    gui_key_free (GUI_KEY_CONTEXT_DEFAULT,
                  &gui_keys[GUI_KEY_CONTEXT_DEFAULT],
                  &last_gui_key[GUI_KEY_CONTEXT_DEFAULT],
                  &gui_keys_count[GUI_KEY_CONTEXT_DEFAULT],
                  ptr_key2,
                  1);
}

/*
 * Test functions:
 *   gui_key_pressed (key in a buffer of a relay remote)
 */

TEST(GuiKey, PressedRemoteBuffer)
{
    struct t_gui_buffer *buffer;

    buffer = gui_buffer_new (NULL, "test_remote",
                             &test_gui_key_input_cb, NULL, NULL,
                             NULL, NULL, NULL);
    CHECK(buffer);
    gui_buffer_set (buffer, "key_bind_meta-y",
                    "/buffer set localvar_set_test_key y");
    gui_window_switch_to_buffer (gui_current_window, buffer, 1);
    POINTERS_EQUAL(buffer, gui_current_window->buffer);
    gui_key_combo[0] = '\0';

    /* Local buffer: command executed. */
    test_gui_key_input[0] = '\0';
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("", test_gui_key_input);
    STRCMP_EQUAL("y", (const char *)hashtable_get (buffer->local_variables,
                                                   "test_key"));
    gui_buffer_set (buffer, "localvar_del_test_key", "");

    /* Remote buffer with local commands: command sent to the callback. */
    gui_buffer_set (buffer, "localvar_set_relay_remote", "test");
    LONGS_EQUAL(0, buffer->input_get_any_user_data);
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("/buffer set localvar_set_test_key y", test_gui_key_input);
    POINTERS_EQUAL(NULL, hashtable_get (buffer->local_variables, "test_key"));

    /* Remote buffer with remote commands: command sent to the callback. */
    test_gui_key_input[0] = '\0';
    gui_buffer_set (buffer, "input_get_any_user_data", "1");
    LONGS_EQUAL(0, gui_key_pressed ("\x01["));
    LONGS_EQUAL(0, gui_key_pressed ("y"));
    STRCMP_EQUAL("/buffer set localvar_set_test_key y", test_gui_key_input);
    POINTERS_EQUAL(NULL, hashtable_get (buffer->local_variables, "test_key"));

    gui_buffer_close (buffer);
}

/*
 * Test functions:
 *   gui_key_free
 */

TEST(GuiKey, Free)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_free_all
 */

TEST(GuiKey, FreeAll)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_buffer_optimize
 */

TEST(GuiKey, BufferOptimize)
{
    int i;

    gui_key_buffer_reset ();
    LONGS_EQUAL(GUI_KEY_BUFFER_BLOCK_SIZE, gui_key_buffer_alloc);

    /* Buffer grows by blocks. */
    for (i = 0; i < GUI_KEY_BUFFER_BLOCK_SIZE; i++)
    {
        gui_key_buffer_add ('a');
    }
    LONGS_EQUAL(GUI_KEY_BUFFER_BLOCK_SIZE, gui_key_buffer_size);
    LONGS_EQUAL(
        ((GUI_KEY_BUFFER_BLOCK_SIZE * sizeof (int)) / GUI_KEY_BUFFER_BLOCK_SIZE)
        * GUI_KEY_BUFFER_BLOCK_SIZE + GUI_KEY_BUFFER_BLOCK_SIZE,
        gui_key_buffer_alloc);
    LONGS_EQUAL('a', gui_key_buffer[0]);
    LONGS_EQUAL('a', gui_key_buffer[GUI_KEY_BUFFER_BLOCK_SIZE - 1]);

    /* Size reduced: buffer is shrunk. */
    gui_key_buffer_size = 0;
    gui_key_buffer_optimize ();
    LONGS_EQUAL(GUI_KEY_BUFFER_BLOCK_SIZE, gui_key_buffer_alloc);
    CHECK(gui_key_buffer);

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_buffer_reset
 */

TEST(GuiKey, BufferReset)
{
    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef\n");
    LONGS_EQUAL(8, gui_key_buffer_size);
    LONGS_EQUAL(2, gui_key_paste_lines);
    gui_key_last_key_pressed_sent = 3;

    gui_key_buffer_reset ();
    CHECK(gui_key_buffer);
    LONGS_EQUAL(0, gui_key_buffer_size);
    LONGS_EQUAL(GUI_KEY_BUFFER_BLOCK_SIZE, gui_key_buffer_alloc);
    LONGS_EQUAL(0, gui_key_paste_lines);
    LONGS_EQUAL(-1, gui_key_last_key_pressed_sent);
}

/*
 * Test functions:
 *   gui_key_buffer_add
 */

TEST(GuiKey, BufferAdd)
{
    gui_key_buffer_reset ();

    gui_key_buffer_add ('a');
    LONGS_EQUAL(1, gui_key_buffer_size);
    LONGS_EQUAL('a', gui_key_buffer[0]);
    LONGS_EQUAL(0, gui_key_paste_lines);

    gui_key_buffer_add (0xE9);
    LONGS_EQUAL(2, gui_key_buffer_size);
    LONGS_EQUAL(0xE9, gui_key_buffer[1]);

    gui_key_buffer_add ('\n');
    LONGS_EQUAL(3, gui_key_buffer_size);
    LONGS_EQUAL(1, gui_key_paste_lines);

    gui_key_buffer_add ('\r');
    LONGS_EQUAL(4, gui_key_buffer_size);
    LONGS_EQUAL(2, gui_key_paste_lines);

    /* Newline as first key is not counted as a pasted line. */
    gui_key_buffer_reset ();
    gui_key_buffer_add ('\r');
    LONGS_EQUAL(1, gui_key_buffer_size);
    LONGS_EQUAL(0, gui_key_paste_lines);
    gui_key_buffer_add ('\n');
    LONGS_EQUAL(1, gui_key_paste_lines);

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_buffer_search
 */

TEST(GuiKey, BufferSearch)
{
    gui_key_buffer_reset ();

    /* Empty buffer. */
    LONGS_EQUAL(-1, gui_key_buffer_search (0, -1, "a"));

    buffer_add_string ("abcabc");

    LONGS_EQUAL(-1, gui_key_buffer_search (0, -1, NULL));
    LONGS_EQUAL(-1, gui_key_buffer_search (0, -1, ""));
    LONGS_EQUAL(-1, gui_key_buffer_search (0, -1, "abcabca"));
    LONGS_EQUAL(-1, gui_key_buffer_search (0, -1, "x"));
    LONGS_EQUAL(-1, gui_key_buffer_search (0, -1, "cb"));

    LONGS_EQUAL(0, gui_key_buffer_search (0, -1, "abcabc"));
    LONGS_EQUAL(0, gui_key_buffer_search (0, -1, "a"));
    LONGS_EQUAL(1, gui_key_buffer_search (0, -1, "bc"));
    LONGS_EQUAL(4, gui_key_buffer_search (2, -1, "bc"));
    LONGS_EQUAL(5, gui_key_buffer_search (5, -1, "c"));
    LONGS_EQUAL(-1, gui_key_buffer_search (6, -1, "c"));

    /* With max index. */
    LONGS_EQUAL(1, gui_key_buffer_search (0, 1, "bc"));
    LONGS_EQUAL(-1, gui_key_buffer_search (0, 0, "bc"));
    LONGS_EQUAL(-1, gui_key_buffer_search (2, 3, "bc"));
    LONGS_EQUAL(4, gui_key_buffer_search (2, 4, "bc"));
    LONGS_EQUAL(4, gui_key_buffer_search (2, 100, "bc"));

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_buffer_remove
 */

TEST(GuiKey, BufferRemove)
{
    gui_key_buffer_reset ();
    buffer_add_string ("abcdef");

    gui_key_buffer_remove (1, 2);
    LONGS_EQUAL(4, gui_key_buffer_size);
    LONGS_EQUAL('a', gui_key_buffer[0]);
    LONGS_EQUAL('d', gui_key_buffer[1]);
    LONGS_EQUAL('e', gui_key_buffer[2]);
    LONGS_EQUAL('f', gui_key_buffer[3]);

    /* Remove at end. */
    gui_key_buffer_remove (3, 1);
    LONGS_EQUAL(3, gui_key_buffer_size);
    LONGS_EQUAL('e', gui_key_buffer[2]);

    /* Remove everything. */
    gui_key_buffer_remove (0, 3);
    LONGS_EQUAL(0, gui_key_buffer_size);

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_paste_remove_newline
 */

TEST(GuiKey, PasteRemoveNewline)
{
    /* Empty buffer: no change. */
    gui_key_buffer_reset ();
    gui_key_paste_remove_newline ();
    LONGS_EQUAL(0, gui_key_buffer_size);
    LONGS_EQUAL(0, gui_key_paste_lines);

    /* No newline at end: no change. */
    buffer_add_string ("abc\ndef");
    gui_key_paste_remove_newline ();
    LONGS_EQUAL(7, gui_key_buffer_size);
    LONGS_EQUAL(1, gui_key_paste_lines);

    /* Final "\n" removed. */
    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef\n");
    LONGS_EQUAL(2, gui_key_paste_lines);
    gui_key_paste_remove_newline ();
    LONGS_EQUAL(7, gui_key_buffer_size);
    LONGS_EQUAL(1, gui_key_paste_lines);

    /* Final "\r" removed. */
    gui_key_buffer_reset ();
    buffer_add_string ("abc\r");
    gui_key_paste_remove_newline ();
    LONGS_EQUAL(3, gui_key_buffer_size);
    LONGS_EQUAL(0, gui_key_paste_lines);

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_paste_replace_tabs
 */

TEST(GuiKey, PasteReplaceTabs)
{
    gui_key_buffer_reset ();
    gui_key_paste_replace_tabs ();
    LONGS_EQUAL(0, gui_key_buffer_size);

    buffer_add_string ("\ta\tb\t\t");
    gui_key_paste_replace_tabs ();
    LONGS_EQUAL(6, gui_key_buffer_size);
    LONGS_EQUAL(' ', gui_key_buffer[0]);
    LONGS_EQUAL('a', gui_key_buffer[1]);
    LONGS_EQUAL(' ', gui_key_buffer[2]);
    LONGS_EQUAL('b', gui_key_buffer[3]);
    LONGS_EQUAL(' ', gui_key_buffer[4]);
    LONGS_EQUAL(' ', gui_key_buffer[5]);

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_paste_start
 */

TEST(GuiKey, PasteStart)
{
    gui_key_paste_complete = 1;

    gui_key_paste_start ();
    LONGS_EQUAL(1, gui_key_paste_pending);
    LONGS_EQUAL(0, gui_key_paste_complete);

    gui_key_paste_cancel ();
}

/*
 * Test functions:
 *   gui_key_paste_finish
 */

TEST(GuiKey, PasteFinish)
{
    gui_key_buffer_reset ();
    buffer_add_string ("a\tb\nc\n");
    gui_key_paste_finish ();
    LONGS_EQUAL(5, gui_key_buffer_size);
    LONGS_EQUAL(1, gui_key_paste_lines);
    LONGS_EQUAL('a', gui_key_buffer[0]);
    LONGS_EQUAL(' ', gui_key_buffer[1]);
    LONGS_EQUAL('b', gui_key_buffer[2]);
    LONGS_EQUAL('\n', gui_key_buffer[3]);
    LONGS_EQUAL('c', gui_key_buffer[4]);

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_get_paste_lines
 */

TEST(GuiKey, GetPasteLines)
{
    gui_key_buffer_reset ();
    LONGS_EQUAL(1, gui_key_get_paste_lines ());

    buffer_add_string ("abc");
    LONGS_EQUAL(1, gui_key_get_paste_lines ());

    gui_key_buffer_reset ();
    buffer_add_string ("abc\n");
    LONGS_EQUAL(1, gui_key_get_paste_lines ());

    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef");
    LONGS_EQUAL(2, gui_key_get_paste_lines ());

    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef\n");
    LONGS_EQUAL(2, gui_key_get_paste_lines ());

    gui_key_buffer_reset ();
    buffer_add_string ("abc\rdef\rghi");
    LONGS_EQUAL(3, gui_key_get_paste_lines ());

    /* End of bracketed paste is ignored. */
    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef\n" GUI_KEY_BRACKETED_PASTE_END);
    LONGS_EQUAL(2, gui_key_get_paste_lines ());

    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef" GUI_KEY_BRACKETED_PASTE_END);
    LONGS_EQUAL(2, gui_key_get_paste_lines ());

    gui_key_buffer_reset ();
    buffer_add_string (GUI_KEY_BRACKETED_PASTE_END);
    LONGS_EQUAL(1, gui_key_get_paste_lines ());

    gui_key_buffer_reset ();
}

/*
 * Test functions:
 *   gui_key_paste_check
 */

TEST(GuiKey, PasteCheck)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_paste_bracketed_timer_cb
 */

TEST(GuiKey, PasteBracketedTimerCb)
{
    config_file_option_set (config_look_paste_max_lines, "1", 1);

    /* Bracketed paste not enabled: timer reset only. */
    gui_key_buffer_reset ();
    gui_key_paste_bracketed_timer_add ();
    CHECK(gui_key_paste_bracketed_timer);
    unhook (gui_key_paste_bracketed_timer);
    gui_key_paste_bracketed = 0;
    LONGS_EQUAL(WEECHAT_RC_OK,
                gui_key_paste_bracketed_timer_cb (NULL, NULL, 0));
    POINTERS_EQUAL(NULL, gui_key_paste_bracketed_timer);
    LONGS_EQUAL(0, gui_key_paste_pending);

    /* Bracketed paste enabled: stopped (end not received). */
    buffer_add_string ("abc\ndef");
    gui_key_paste_bracketed_start ();
    CHECK(gui_key_paste_bracketed_timer);
    unhook (gui_key_paste_bracketed_timer);
    LONGS_EQUAL(WEECHAT_RC_OK,
                gui_key_paste_bracketed_timer_cb (NULL, NULL, 0));
    POINTERS_EQUAL(NULL, gui_key_paste_bracketed_timer);
    LONGS_EQUAL(0, gui_key_paste_bracketed);
    LONGS_EQUAL(1, gui_key_paste_pending);
    LONGS_EQUAL(0, gui_key_paste_complete);
    gui_key_paste_cancel ();

    config_file_option_reset (config_look_paste_max_lines, 1);
}

/*
 * Test functions:
 *   gui_key_paste_bracketed_timer_remove
 */

TEST(GuiKey, PasteBracketedTimerRemove)
{
    /* No timer: no crash. */
    POINTERS_EQUAL(NULL, gui_key_paste_bracketed_timer);
    gui_key_paste_bracketed_timer_remove ();
    POINTERS_EQUAL(NULL, gui_key_paste_bracketed_timer);

    gui_key_paste_bracketed_timer_add ();
    CHECK(gui_key_paste_bracketed_timer);
    gui_key_paste_bracketed_timer_remove ();
    POINTERS_EQUAL(NULL, gui_key_paste_bracketed_timer);
}

/*
 * Test functions:
 *   gui_key_paste_bracketed_timer_add
 */

TEST(GuiKey, PasteBracketedTimerAdd)
{
    struct t_hook *ptr_timer;

    gui_key_paste_bracketed_timer_add ();
    ptr_timer = gui_key_paste_bracketed_timer;
    CHECK(ptr_timer);
    POINTERS_EQUAL(ptr_timer, last_weechat_hook[HOOK_TYPE_TIMER]);
    LONGS_EQUAL(CONFIG_INTEGER(config_look_paste_bracketed_timer_delay) * 1000,
                HOOK_TIMER(ptr_timer, interval));
    LONGS_EQUAL(1, HOOK_TIMER(ptr_timer, remaining_calls));

    /* Timer is replaced. */
    gui_key_paste_bracketed_timer_add ();
    CHECK(gui_key_paste_bracketed_timer);
    POINTERS_EQUAL(gui_key_paste_bracketed_timer,
                   last_weechat_hook[HOOK_TYPE_TIMER]);

    gui_key_paste_bracketed_timer_remove ();
}

/*
 * Test functions:
 *   gui_key_paste_bracketed_start
 */

TEST(GuiKey, PasteBracketedStart)
{
    gui_key_paste_bracketed = 0;
    gui_key_paste_bracketed_start ();
    LONGS_EQUAL(1, gui_key_paste_bracketed);
    CHECK(gui_key_paste_bracketed_timer);

    gui_key_paste_bracketed = 0;
    gui_key_paste_bracketed_timer_remove ();
}

/*
 * Test functions:
 *   gui_key_paste_bracketed_stop
 */

TEST(GuiKey, PasteBracketedStop)
{
    config_file_option_set (config_look_paste_max_lines, "1", 1);

    /* one line: no confirmation asked */
    gui_key_buffer_reset ();
    buffer_add_string ("abc");
    gui_key_paste_bracketed_start ();
    gui_key_paste_bracketed_stop (1);
    LONGS_EQUAL(0, gui_key_paste_bracketed);
    LONGS_EQUAL(0, gui_key_paste_pending);
    LONGS_EQUAL(0, gui_key_paste_complete);
    gui_key_buffer_reset ();

    /* two lines, end of bracketed paste not received (timeout) */
    buffer_add_string ("abc\ndef");
    gui_key_paste_bracketed_start ();
    gui_key_paste_bracketed_stop (0);
    LONGS_EQUAL(0, gui_key_paste_bracketed);
    LONGS_EQUAL(1, gui_key_paste_pending);
    LONGS_EQUAL(0, gui_key_paste_complete);
    gui_key_paste_cancel ();

    /* two lines, end of bracketed paste received */
    buffer_add_string ("abc\ndef");
    gui_key_paste_bracketed_start ();
    gui_key_paste_bracketed_stop (1);
    LONGS_EQUAL(0, gui_key_paste_bracketed);
    LONGS_EQUAL(1, gui_key_paste_pending);
    LONGS_EQUAL(1, gui_key_paste_complete);
    gui_key_paste_cancel ();

    gui_key_paste_bracketed_timer_remove ();
    config_file_option_reset (config_look_paste_max_lines, 1);
}

/*
 * Test functions:
 *   gui_key_paste_accept
 */

TEST(GuiKey, PasteAccept)
{
    config_file_option_set (config_look_paste_max_lines, "1", 1);

    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef\n");
    gui_key_paste_bracketed_start ();
    gui_key_paste_bracketed_stop (1);
    LONGS_EQUAL(1, gui_key_paste_pending);
    LONGS_EQUAL(1, gui_key_paste_complete);

    gui_key_paste_accept ();
    LONGS_EQUAL(0, gui_key_paste_pending);
    LONGS_EQUAL(0, gui_key_paste_complete);
    LONGS_EQUAL(7, gui_key_buffer_size);

    gui_key_buffer_reset ();
    gui_key_paste_bracketed_timer_remove ();
    config_file_option_reset (config_look_paste_max_lines, 1);
}

/*
 * Test functions:
 *   gui_key_paste_cancel
 */

TEST(GuiKey, PasteCancel)
{
    config_file_option_set (config_look_paste_max_lines, "1", 1);

    gui_key_buffer_reset ();
    buffer_add_string ("abc\ndef\n");
    gui_key_paste_bracketed_start ();
    gui_key_paste_bracketed_stop (1);
    LONGS_EQUAL(1, gui_key_paste_pending);
    LONGS_EQUAL(1, gui_key_paste_complete);

    gui_key_paste_cancel ();
    LONGS_EQUAL(0, gui_key_paste_pending);
    LONGS_EQUAL(0, gui_key_paste_complete);
    LONGS_EQUAL(0, gui_key_buffer_size);

    gui_key_paste_bracketed_timer_remove ();
    config_file_option_reset (config_look_paste_max_lines, 1);
}

/*
 * Test functions:
 *   gui_key_end
 */

TEST(GuiKey, End)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_hdata_key_cb
 */

TEST(GuiKey, HdataKeyCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_add_to_infolist
 */

TEST(GuiKey, AddToInfolist)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_print_log_key
 */

TEST(GuiKey, PrintLogKey)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   gui_key_print_log
 */

TEST(GuiKey, PrintLog)
{
    /* TODO: write tests */
}
