/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay WeeChat protocol (messages) */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include <zlib.h>
#ifdef HAVE_ZSTD
#include <zstd.h>
#endif
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-hdata.h"
#include "src/core/hook/hook-infolist.h"
#include "src/core/core-config.h"
#include "src/gui/gui-bar.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-key.h"
#include "src/gui/gui-line.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-color.h"
#include "src/gui/gui-nicklist.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-client.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-server.h"
#include "src/plugins/relay/weechat/relay-weechat.h"
#include "src/plugins/relay/weechat/relay-weechat-msg.h"

extern int relay_weechat_msg_hdata_check_pointer (struct t_hdata *hdata,
                                                  void *pointer);
extern int relay_weechat_msg_compress_zlib (struct t_relay_client *client,
                                            struct t_relay_weechat_msg *msg);
extern int relay_weechat_msg_compress_zstd (struct t_relay_client *client,
                                            struct t_relay_weechat_msg *msg);
extern void relay_weechat_msg_add_color_name (struct t_relay_weechat_msg *msg,
                                              const char *name);
}

/*
 * Get a string in a message at a given position (the string is
 * prefixed by its length on 4 bytes).
 *
 * Position is updated to the byte after the string.
 *
 * Note: result must be freed after use.
 */

char *
test_relay_weechat_msg_get_string (struct t_relay_weechat_msg *msg,
                                   int *position)
{
    uint32_t length32;
    int length;
    char *string;

    if (*position + 4 > msg->data_size)
        return NULL;
    memcpy (&length32, msg->data + *position, 4);
    length = (int)ntohl (length32);
    *position += 4;
    if ((length < 0) || (*position + length > msg->data_size))
        return NULL;
    string = (char *)malloc (length + 1);
    if (!string)
        return NULL;
    memcpy (string, msg->data + *position, length);
    string[length] = '\0';
    *position += length;
    return string;
}

/*
 * Get path of hdata added in a message (first object after the message id).
 *
 * Note: result must be freed after use.
 */

char *
test_relay_weechat_msg_get_hdata_path (struct t_relay_weechat_msg *msg)
{
    char *id;
    int position;

    /* Skip size (4 bytes) and compression flag (1 byte). */
    position = 5;

    id = test_relay_weechat_msg_get_string (msg, &position);
    free (id);

    if ((position + 3 > msg->data_size)
        || (strncmp (msg->data + position, RELAY_WEECHAT_MSG_OBJ_HDATA, 3) != 0))
    {
        return NULL;
    }
    position += 3;

    return test_relay_weechat_msg_get_string (msg, &position);
}

#define WEE_CHECK_ADD_HDATA(__result, __path_returned, __path, __keys)  \
    msg = relay_weechat_msg_new (NULL, "test");                         \
    CHECK(msg);                                                         \
    LONGS_EQUAL(__result,                                               \
                relay_weechat_msg_add_hdata (msg, __path, __keys, 1));  \
    path_returned = test_relay_weechat_msg_get_hdata_path (msg);        \
    if (__path_returned == NULL)                                        \
    {                                                                   \
        POINTERS_EQUAL(NULL, path_returned);                            \
    }                                                                   \
    else                                                                \
    {                                                                   \
        STRCMP_EQUAL(__path_returned, path_returned);                   \
    }                                                                   \
    free (path_returned);                                               \
    relay_weechat_msg_free (msg);

/*
 * Get a short string in a message at a given position (the string is
 * prefixed by its length on 1 byte), used for types "lon", "ptr", "tim".
 *
 * Position is updated to the byte after the string.
 */

void
test_relay_weechat_msg_get_short_string (struct t_relay_weechat_msg *msg,
                                         int *position,
                                         char *string, int size)
{
    int length;

    string[0] = '\0';
    if (*position + 1 > msg->data_size)
        return;
    length = (unsigned char)msg->data[*position];
    *position += 1;
    if ((length >= size) || (*position + length > msg->data_size))
        return;
    memcpy (string, msg->data + *position, length);
    string[length] = '\0';
    *position += length;
}

/*
 * Get an integer (4 bytes) in a message at a given position.
 *
 * Position is updated to the byte after the integer.
 */

int
test_relay_weechat_msg_get_int (struct t_relay_weechat_msg *msg,
                                int *position)
{
    uint32_t value32;

    if (*position + 4 > msg->data_size)
        return -1;
    memcpy (&value32, msg->data + *position, 4);
    *position += 4;
    return (int)ntohl (value32);
}

#define WEE_CHECK_INFOLIST_VAR(__name, __type)                          \
    str = test_relay_weechat_msg_get_string (msg, &position);           \
    STRCMP_EQUAL(__name, str);                                          \
    free (str);                                                         \
    CHECK(position + 3 <= msg->data_size);                              \
    STRNCMP_EQUAL(__type, msg->data + position, 3);                     \
    position += 3;

TEST_GROUP(RelayWeechatMsg)
{
    /*
     * Return an infolist with one item and variables of all types
     * (callback used in tests).
     */

    static struct t_infolist *
    test_infolist_cb (const void *pointer, void *data,
                      const char *infolist_name, void *obj_pointer,
                      const char *arguments)
    {
        struct t_infolist *infolist;
        struct t_infolist_item *ptr_item;

        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) infolist_name;
        (void) obj_pointer;
        (void) arguments;

        infolist = infolist_new (NULL);
        ptr_item = infolist_new_item (infolist);
        infolist_new_var_integer (ptr_item, "int", -123);
        infolist_new_var_string (ptr_item, "str", "abc");
        infolist_new_var_pointer (ptr_item, "ptr", (void *)0x1234abcd);
        infolist_new_var_buffer (ptr_item, "buf", (void *)"xyz", 3);
        infolist_new_var_time (ptr_item, "time", 1321993456);
        infolist_new_var_long (ptr_item, "long", -1234567890L);
        infolist_new_var_longlong (ptr_item, "longlong", -9876543210123LL);

        return infolist;
    }
};

/*
 * Test functions:
 *   relay_weechat_msg_add_bytes
 */

TEST(RelayWeechatMsg, AddBytes)
{
    struct t_relay_weechat_msg *msg;
    char buffer[8192];
    int size;

    memset (buffer, 'x', sizeof (buffer));

    relay_weechat_msg_add_bytes (NULL, "abc", 3);

    msg = relay_weechat_msg_new (NULL, "test");
    CHECK(msg);
    size = msg->data_size;
    LONGS_EQUAL(RELAY_WEECHAT_MSG_INITIAL_ALLOC, msg->data_alloc);

    relay_weechat_msg_add_bytes (msg, "abc", 3);
    LONGS_EQUAL(size + 3, msg->data_size);
    MEMCMP_EQUAL("abc", msg->data + size, 3);

    /* Empty or negative size: nothing is added. */
    relay_weechat_msg_add_bytes (msg, "abc", 0);
    relay_weechat_msg_add_bytes (msg, "abc", -1);
    LONGS_EQUAL(size + 3, msg->data_size);

    /* Message enlarged. */
    relay_weechat_msg_add_bytes (msg, buffer, sizeof (buffer));
    LONGS_EQUAL(size + 3 + (int)sizeof (buffer), msg->data_size);
    LONGS_EQUAL(4 * RELAY_WEECHAT_MSG_INITIAL_ALLOC, msg->data_alloc);
    MEMCMP_EQUAL(buffer, msg->data + size + 3, sizeof (buffer));

    /* Size of message too big (only the size is set, nothing is written). */
    msg->data_size = INT_MAX - 2;
    relay_weechat_msg_add_bytes (msg, "abc", 3);
    POINTERS_EQUAL(NULL, msg->data);
    LONGS_EQUAL(0, msg->data_size);
    LONGS_EQUAL(0, msg->data_alloc);

    /* Message without data: nothing is added. */
    relay_weechat_msg_add_bytes (msg, "abc", 3);
    POINTERS_EQUAL(NULL, msg->data);
    LONGS_EQUAL(0, msg->data_size);

    relay_weechat_msg_free (msg);

    /*
     * Allocated size of message too big to be doubled (only the sizes are
     * set, nothing is written).
     */
    msg = relay_weechat_msg_new (NULL, "test");
    CHECK(msg);
    msg->data_alloc = (INT_MAX / 2) + 1;
    msg->data_size = msg->data_alloc;
    relay_weechat_msg_add_bytes (msg, "abc", 3);
    POINTERS_EQUAL(NULL, msg->data);
    LONGS_EQUAL(0, msg->data_size);
    LONGS_EQUAL(0, msg->data_alloc);
    relay_weechat_msg_free (msg);
}

/*
 * Test functions:
 *   relay_weechat_msg_new
 *   relay_weechat_msg_add_string
 */

TEST(RelayWeechatMsg, AddStringRgbColors)
{
    struct t_relay_weechat_msg *msg;
    char string[256], expected[256], *str;
    int position, fg, rgb_colors;

    fg = gui_color_convert_rgb_to_term_display (0xff8800, 256);

    /*
     * RGB colors with attributes (as built for IRC hex colors and ANSI
     * colors), the string does not contain "@#"
     */
    snprintf (string, sizeof (string), "%s" "a" "%s" "b #ff8800",
              "\x19" "F@|#ff8800", "\x19" "*@*#ff8800~@#000080");
    snprintf (expected, sizeof (expected), "%s%05d" "a" "%s%05d~@%05d" "b #ff8800",
              "\x19" "F@|", fg, "\x19" "*@*", fg,
              gui_color_convert_rgb_to_term_display (0x000080, 256));

    for (rgb_colors = 0; rgb_colors <= 1; rgb_colors++)
    {
        msg = relay_weechat_msg_new (NULL, "test");
        CHECK(msg);
        LONGS_EQUAL(0, msg->rgb_colors);
        msg->rgb_colors = rgb_colors;
        position = msg->data_size;
        relay_weechat_msg_add_string (msg, string);
        str = test_relay_weechat_msg_get_string (msg, &position);
        /*
         * Without client or if client does not support RGB colors: replaced
         * by nearest terminal color; otherwise string unchanged.
         */
        STRCMP_EQUAL((rgb_colors) ? string : expected, str);
        free (str);
        relay_weechat_msg_free (msg);
    }
}

/*
 * Test functions:
 *   relay_weechat_msg_add_color_name
 */

TEST(RelayWeechatMsg, AddColorNameRgbColors)
{
    struct t_relay_weechat_msg *msg;
    char expected[64], *str;
    int position, rgb_colors;

    snprintf (expected, sizeof (expected), "*%d:red",
              gui_color_convert_rgb_to_term_display (0xff8800, 256));

    for (rgb_colors = 0; rgb_colors <= 1; rgb_colors++)
    {
        msg = relay_weechat_msg_new (NULL, "test");
        CHECK(msg);
        msg->rgb_colors = rgb_colors;
        position = msg->data_size;
        relay_weechat_msg_add_color_name (msg, "*#ff8800:red");
        relay_weechat_msg_add_color_name (msg, "lightred");
        relay_weechat_msg_add_color_name (msg, NULL);
        str = test_relay_weechat_msg_get_string (msg, &position);
        STRCMP_EQUAL((rgb_colors) ? "*#ff8800:red" : expected, str);
        free (str);
        str = test_relay_weechat_msg_get_string (msg, &position);
        STRCMP_EQUAL("lightred", str);
        free (str);
        POINTERS_EQUAL(NULL, test_relay_weechat_msg_get_string (msg, &position));
        relay_weechat_msg_free (msg);
    }
}

/*
 * Test functions:
 *   relay_weechat_msg_add_var_string
 */

TEST(RelayWeechatMsg, AddVarStringRgbColors)
{
    struct t_relay_weechat_msg *msg;
    char expected_color[64], expected_tag[64], expected_tags[128], *str;
    int position, rgb_colors, i;

    snprintf (expected_color, sizeof (expected_color), "%d",
              gui_color_convert_rgb_to_term_display (0xff8800, 256));
    snprintf (expected_tag, sizeof (expected_tag), "prefix_nick_%d",
              gui_color_convert_rgb_to_term_display (0xff8800, 256));
    snprintf (expected_tags, sizeof (expected_tags),
              "irc_privmsg,prefix_nick_%d,log1",
              gui_color_convert_rgb_to_term_display (0xff8800, 256));

    for (rgb_colors = 0; rgb_colors <= 1; rgb_colors++)
    {
        msg = relay_weechat_msg_new (NULL, "test");
        CHECK(msg);
        msg->rgb_colors = rgb_colors;
        position = msg->data_size;

        /* Color names and tags: converted without RGB colors. */
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_HDATA,
                                          "nick", "color", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_INFOLIST,
                                          "hotlist", "color", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_INFOLIST,
                                          "bar", "color_bg", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_INFO,
                                          "nick_color_name", "", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_HDATA,
                                          "line_data", "tags_array",
                                          "prefix_nick_#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_INFOLIST,
                                          "buffer_lines", "tags",
                                          "irc_privmsg,prefix_nick_#ff8800,log1");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_INFOLIST,
                                          "buffer_lines", "tag_00002",
                                          "prefix_nick_#ff8800");
        for (i = 0; i < 4; i++)
        {
            str = test_relay_weechat_msg_get_string (msg, &position);
            STRCMP_EQUAL((rgb_colors) ? "#ff8800" : expected_color, str);
            free (str);
        }
        str = test_relay_weechat_msg_get_string (msg, &position);
        STRCMP_EQUAL((rgb_colors) ? "prefix_nick_#ff8800" : expected_tag, str);
        free (str);
        str = test_relay_weechat_msg_get_string (msg, &position);
        STRCMP_EQUAL((rgb_colors) ?
                     "irc_privmsg,prefix_nick_#ff8800,log1" : expected_tags,
                     str);
        free (str);
        str = test_relay_weechat_msg_get_string (msg, &position);
        STRCMP_EQUAL((rgb_colors) ? "prefix_nick_#ff8800" : expected_tag, str);
        free (str);

        /*
         * Other variables or infos, or infolist instead of hdata: unchanged.
         */
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_HDATA,
                                          "buffer", "name", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_HDATA,
                                          "nicklist", "color", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_INFO,
                                          "version", "", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_INFOLIST,
                                          "option", "value", "#ff8800");
        relay_weechat_msg_add_var_string (msg, RELAY_WEECHAT_MSG_VAR_HDATA,
                                          "nick", "color", NULL);
        for (i = 0; i < 4; i++)
        {
            str = test_relay_weechat_msg_get_string (msg, &position);
            STRCMP_EQUAL("#ff8800", str);
            free (str);
        }
        POINTERS_EQUAL(NULL, test_relay_weechat_msg_get_string (msg, &position));

        relay_weechat_msg_free (msg);
    }
}

/*
 * Test functions:
 *   relay_weechat_msg_add_hdata (RGB colors)
 *   relay_weechat_msg_add_infolist (RGB colors)
 */

TEST(RelayWeechatMsg, AddHdataInfolistRgbColors)
{
    struct t_relay_weechat_msg *msg;
    struct t_gui_buffer *buffer;
    struct t_gui_bar *bar;
    char path[128];
    int rgb_colors;

    buffer = gui_buffer_new_user ("test_rgb", GUI_BUFFER_TYPE_FORMATTED);
    CHECK(buffer);
    gui_buffer_set (buffer, "nicklist", "1");
    CHECK(gui_nicklist_add_nick (buffer, NULL, "test_rgb_nick", "#ff8800", "@",
                                 "#00ff80", 1));
    gui_chat_printf_date_tags (buffer, 0, "test_rgb,prefix_nick_#ff8800",
                               "test RGB color in tags");

    for (rgb_colors = 0; rgb_colors <= 1; rgb_colors++)
    {
        /* Nicks: hdata "nick" and infolist "nicklist". */
        msg = relay_weechat_msg_new (NULL, "test");
        CHECK(msg);
        msg->rgb_colors = rgb_colors;
        snprintf (path, sizeof (path), "buffer:%p/nicklist_root/nicks",
                  buffer);
        LONGS_EQUAL(1, relay_weechat_msg_add_hdata (
                        msg, path, "name,color,prefix_color", 1));
        relay_weechat_msg_add_infolist (msg, "nicklist", buffer, NULL);
        LONGS_EQUAL(rgb_colors,
                    (memmem (msg->data, msg->data_size, "#ff8800", 7)) ? 1 : 0);
        LONGS_EQUAL(rgb_colors,
                    (memmem (msg->data, msg->data_size, "#00ff80", 7)) ? 1 : 0);
        relay_weechat_msg_free (msg);

        /* Tags: hdata "line_data" and infolist "buffer_lines". */
        msg = relay_weechat_msg_new (NULL, "test");
        CHECK(msg);
        msg->rgb_colors = rgb_colors;
        snprintf (path, sizeof (path), "buffer:%p/own_lines/last_line/data",
                  buffer);
        LONGS_EQUAL(1, relay_weechat_msg_add_hdata (
                        msg, path, "tags_array", 1));
        relay_weechat_msg_add_infolist (msg, "buffer_lines", buffer, NULL);
        CHECK(memmem (msg->data, msg->data_size, "test_rgb", 8));
        LONGS_EQUAL(rgb_colors,
                    (memmem (msg->data, msg->data_size,
                             "prefix_nick_#ff8800", 19)) ? 1 : 0);
        relay_weechat_msg_free (msg);
    }

    gui_buffer_close (buffer);

    /* Bars: infolist "bar". */
    bar = gui_bar_search ("status");
    CHECK(bar);
    config_file_option_set (bar->options[GUI_BAR_OPTION_COLOR_BG], "#ff8800", 1);
    for (rgb_colors = 0; rgb_colors <= 1; rgb_colors++)
    {
        msg = relay_weechat_msg_new (NULL, "test");
        CHECK(msg);
        msg->rgb_colors = rgb_colors;
        relay_weechat_msg_add_infolist (msg, "bar", bar, NULL);
        CHECK(memmem (msg->data, msg->data_size, "color_bg", 8));
        LONGS_EQUAL(rgb_colors,
                    (memmem (msg->data, msg->data_size, "#ff8800", 7)) ? 1 : 0);
        relay_weechat_msg_free (msg);
    }
    config_file_option_reset (bar->options[GUI_BAR_OPTION_COLOR_BG], 1);

    /*
     * Options: values of color options in infolist "option" (other options
     * are sent as-is).
     */
    config_file_option_set (config_color_chat_nick_self, "#ff8800", 1);
    config_file_option_set (config_look_prefix_suffix, "#00ff80", 1);
    for (rgb_colors = 0; rgb_colors <= 1; rgb_colors++)
    {
        msg = relay_weechat_msg_new (NULL, "test");
        CHECK(msg);
        msg->rgb_colors = rgb_colors;
        relay_weechat_msg_add_infolist (msg, "option", NULL,
                                        "weechat.color.chat_nick_self");
        CHECK(memmem (msg->data, msg->data_size, "chat_nick_self", 14));
        LONGS_EQUAL(rgb_colors,
                    (memmem (msg->data, msg->data_size, "#ff8800", 7)) ? 1 : 0);
        relay_weechat_msg_add_infolist (msg, "option", NULL,
                                        "weechat.look.prefix_suffix");
        CHECK(memmem (msg->data, msg->data_size, "#00ff80", 7));
        relay_weechat_msg_free (msg);
    }
    config_file_option_reset (config_color_chat_nick_self, 1);
    config_file_option_reset (config_look_prefix_suffix, 1);
}

/*
 * Test functions:
 *   relay_weechat_msg_add_infolist
 */

TEST(RelayWeechatMsg, AddInfolist)
{
    struct t_relay_weechat_msg *msg;
    struct t_hook *hook;
    char *str, value[256];
    int position, size_before;

    hook = hook_infolist (NULL, "test_relay_msg", "", "", "",
                          &test_infolist_cb, NULL, NULL);
    CHECK(hook);

    msg = relay_weechat_msg_new (NULL, "test");
    CHECK(msg);

    /* Unknown infolist: nothing added. */
    size_before = msg->data_size;
    relay_weechat_msg_add_infolist (msg, "test_relay_msg_unknown", NULL,
                                    NULL);
    LONGS_EQUAL(size_before, msg->data_size);

    relay_weechat_msg_add_infolist (msg, "test_relay_msg", NULL, NULL);

    /* Skip size (4 bytes), compression flag (1 byte) and id. */
    position = 5;
    str = test_relay_weechat_msg_get_string (msg, &position);
    STRCMP_EQUAL("test", str);
    free (str);

    STRNCMP_EQUAL(RELAY_WEECHAT_MSG_OBJ_INFOLIST, msg->data + position, 3);
    position += 3;
    str = test_relay_weechat_msg_get_string (msg, &position);
    STRCMP_EQUAL("test_relay_msg", str);
    free (str);
    LONGS_EQUAL(1, test_relay_weechat_msg_get_int (msg, &position));
    LONGS_EQUAL(7, test_relay_weechat_msg_get_int (msg, &position));

    WEE_CHECK_INFOLIST_VAR("int", RELAY_WEECHAT_MSG_OBJ_INT);
    LONGS_EQUAL(-123, test_relay_weechat_msg_get_int (msg, &position));

    WEE_CHECK_INFOLIST_VAR("str", RELAY_WEECHAT_MSG_OBJ_STRING);
    str = test_relay_weechat_msg_get_string (msg, &position);
    STRCMP_EQUAL("abc", str);
    free (str);

    WEE_CHECK_INFOLIST_VAR("ptr", RELAY_WEECHAT_MSG_OBJ_POINTER);
    test_relay_weechat_msg_get_short_string (msg, &position,
                                             value, sizeof (value));
    STRCMP_EQUAL("1234abcd", value);

    WEE_CHECK_INFOLIST_VAR("buf", RELAY_WEECHAT_MSG_OBJ_BUFFER);
    str = test_relay_weechat_msg_get_string (msg, &position);
    STRCMP_EQUAL("xyz", str);
    free (str);

    WEE_CHECK_INFOLIST_VAR("time", RELAY_WEECHAT_MSG_OBJ_TIME);
    test_relay_weechat_msg_get_short_string (msg, &position,
                                             value, sizeof (value));
    STRCMP_EQUAL("1321993456", value);

    WEE_CHECK_INFOLIST_VAR("long", RELAY_WEECHAT_MSG_OBJ_LONG);
    test_relay_weechat_msg_get_short_string (msg, &position,
                                             value, sizeof (value));
    STRCMP_EQUAL("-1234567890", value);

    WEE_CHECK_INFOLIST_VAR("longlong", RELAY_WEECHAT_MSG_OBJ_LONG);
    test_relay_weechat_msg_get_short_string (msg, &position,
                                             value, sizeof (value));
    STRCMP_EQUAL("-9876543210123", value);

    /* End of message. */
    LONGS_EQUAL(msg->data_size, position);

    relay_weechat_msg_free (msg);

    unhook (hook);
}

/*
 * Test functions:
 *   relay_weechat_msg_hdata_check_pointer
 */

TEST(RelayWeechatMsg, HdataCheckPointer)
{
    struct t_hdata *hdata_buffer, *hdata_key, *hdata_line_data;
    struct t_gui_line_data line_data;
    struct t_gui_key key;

    hdata_buffer = hook_hdata_get (NULL, "buffer");
    CHECK(hdata_buffer);
    hdata_key = hook_hdata_get (NULL, "key");
    CHECK(hdata_key);
    hdata_line_data = hook_hdata_get (NULL, "line_data");
    CHECK(hdata_line_data);

    memset (&line_data, 0, sizeof (line_data));
    memset (&key, 0, sizeof (key));

    LONGS_EQUAL(0, relay_weechat_msg_hdata_check_pointer (NULL, NULL));
    LONGS_EQUAL(0, relay_weechat_msg_hdata_check_pointer (NULL, gui_buffers));
    LONGS_EQUAL(0, relay_weechat_msg_hdata_check_pointer (hdata_buffer, NULL));

    /* Pointer found in a list with flag "check_pointers". */
    LONGS_EQUAL(1, relay_weechat_msg_hdata_check_pointer (hdata_buffer,
                                                          gui_buffers));
    LONGS_EQUAL(1, relay_weechat_msg_hdata_check_pointer (hdata_buffer,
                                                          last_gui_buffer));

    /* Pointer found in a list without flag "check_pointers". */
    LONGS_EQUAL(1, relay_weechat_msg_hdata_check_pointer (
                    hdata_key, gui_keys[GUI_KEY_CONTEXT_DEFAULT]));
    CHECK(gui_keys[GUI_KEY_CONTEXT_DEFAULT]->next_key);
    CHECK(gui_keys[GUI_KEY_CONTEXT_DEFAULT]->next_key->next_key);
    LONGS_EQUAL(1, relay_weechat_msg_hdata_check_pointer (
                    hdata_key,
                    gui_keys[GUI_KEY_CONTEXT_DEFAULT]->next_key->next_key));
    CHECK(gui_keys[GUI_KEY_CONTEXT_CURSOR]);
    CHECK(gui_keys[GUI_KEY_CONTEXT_CURSOR]->next_key);
    LONGS_EQUAL(1, relay_weechat_msg_hdata_check_pointer (
                    hdata_key, gui_keys[GUI_KEY_CONTEXT_CURSOR]->next_key));

    /* Pointer not found in any list. */
    LONGS_EQUAL(0, relay_weechat_msg_hdata_check_pointer (hdata_buffer,
                                                          &line_data));
    LONGS_EQUAL(0, relay_weechat_msg_hdata_check_pointer (hdata_key, &key));

    /* Hdata without list: pointer can not be checked. */
    LONGS_EQUAL(0, relay_weechat_msg_hdata_check_pointer (hdata_line_data,
                                                          &line_data));
    CHECK(gui_buffers->own_lines->first_line);
    LONGS_EQUAL(0, relay_weechat_msg_hdata_check_pointer (
                    hdata_line_data,
                    gui_buffers->own_lines->first_line->data));
}

/*
 * Test functions:
 *   relay_weechat_msg_add_hdata
 */

TEST(RelayWeechatMsg, AddHdata)
{
    struct t_relay_weechat_msg *msg;
    struct t_irc_server *server;
    struct t_gui_line_data line_data;
    struct t_gui_key key;
    char *path_returned, **path, **path_expected, str_pointer[64];
    int i;

    /* Invalid paths. */
    WEE_CHECK_ADD_HDATA(0, NULL, "", NULL);
    WEE_CHECK_ADD_HDATA(0, NULL, "buffer", NULL);
    WEE_CHECK_ADD_HDATA(0, NULL, "xxx:gui_buffers", NULL);
    WEE_CHECK_ADD_HDATA(0, NULL, "buffer:xxx", NULL);
    WEE_CHECK_ADD_HDATA(0, NULL, "buffer:gui_buffers/xxx", NULL);
    WEE_CHECK_ADD_HDATA(0, NULL, "buffer:gui_buffers", "xxx");

    /* Invalid pointers (not found in any list of hdata). */
    memset (&line_data, 0, sizeof (line_data));
    memset (&key, 0, sizeof (key));
    snprintf (str_pointer, sizeof (str_pointer), "buffer:%p", &line_data);
    WEE_CHECK_ADD_HDATA(0, NULL, str_pointer, "number");
    snprintf (str_pointer, sizeof (str_pointer), "key:%p", &key);
    WEE_CHECK_ADD_HDATA(0, NULL, str_pointer, "key");
    snprintf (str_pointer, sizeof (str_pointer), "line_data:%p", &line_data);
    WEE_CHECK_ADD_HDATA(0, NULL, str_pointer, "message");
    CHECK(gui_buffers->own_lines->first_line);
    snprintf (str_pointer, sizeof (str_pointer),
              "line_data:%p", gui_buffers->own_lines->first_line->data);
    WEE_CHECK_ADD_HDATA(0, NULL, str_pointer, "message");
    WEE_CHECK_ADD_HDATA(0, NULL, "line_data:0x4141414141", "message");

    /* Valid paths. */
    WEE_CHECK_ADD_HDATA(1, "buffer", "buffer:gui_buffers", "number");
    WEE_CHECK_ADD_HDATA(1, "buffer", "buffer:gui_buffers(*)", "number");
    WEE_CHECK_ADD_HDATA(1, "buffer/lines/line/line_data",
                        "buffer:gui_buffers/lines/first_line/data",
                        "message");
    WEE_CHECK_ADD_HDATA(1, "buffer/lines/line/line_data",
                        "buffer:gui_buffers(*)/lines/first_line(-2)/data",
                        "message");
    snprintf (str_pointer, sizeof (str_pointer),
              "buffer:%p/lines/last_line/data", gui_buffers);
    WEE_CHECK_ADD_HDATA(1, "buffer/lines/line/line_data", str_pointer,
                        "message");
    snprintf (str_pointer, sizeof (str_pointer),
              "key:%p", gui_keys[GUI_KEY_CONTEXT_DEFAULT]);
    WEE_CHECK_ADD_HDATA(1, "key", str_pointer, "key");
    snprintf (str_pointer, sizeof (str_pointer),
              "key:%p(2)", gui_keys[GUI_KEY_CONTEXT_DEFAULT]->next_key);
    WEE_CHECK_ADD_HDATA(1, "key", str_pointer, "key");
    snprintf (str_pointer, sizeof (str_pointer),
              "buffer:%p(1)", gui_buffers);
    WEE_CHECK_ADD_HDATA(1, "buffer", str_pointer, "number");
    snprintf (str_pointer, sizeof (str_pointer),
              "buffer:%p(*)", gui_buffers->own_lines);
    WEE_CHECK_ADD_HDATA(0, NULL, str_pointer, "number");

    /* Pointer not checked in lists (not received from a client). */
    snprintf (str_pointer, sizeof (str_pointer),
              "line_data:%p", gui_buffers->own_lines->first_line->data);
    msg = relay_weechat_msg_new (NULL, "test");
    CHECK(msg);
    LONGS_EQUAL(1,
                relay_weechat_msg_add_hdata (msg, str_pointer, "message", 0));
    path_returned = test_relay_weechat_msg_get_hdata_path (msg);
    STRCMP_EQUAL("line_data", path_returned);
    free (path_returned);
    relay_weechat_msg_free (msg);

    /*
     * Path returned longer than twice the path received: each "/next_nick"
     * (10 bytes) is replaced by "/irc_channel_speaking" (21 bytes).
     */
    server = irc_server_alloc ("test_relay");
    CHECK(server);
    path = string_dyn_alloc (256);
    path_expected = string_dyn_alloc (256);
    string_dyn_concat (path,
                       "irc_server:irc_servers/channels/nicks_speaking_time",
                       -1);
    string_dyn_concat (path_expected,
                       "irc_server/irc_channel/irc_channel_speaking",
                       -1);
    for (i = 0; i < 100; i++)
    {
        string_dyn_concat (path, "/next_nick", -1);
        string_dyn_concat (path_expected, "/irc_channel_speaking", -1);
    }
    WEE_CHECK_ADD_HDATA(1, *path_expected, *path, "nick");
    string_dyn_free (path, 1);
    string_dyn_free (path_expected, 1);
    irc_server_free (server);

    /* Path with the max number of elements: OK. */
    path = string_dyn_alloc (256);
    path_expected = string_dyn_alloc (256);
    string_dyn_concat (path, "buffer:gui_buffers", -1);
    string_dyn_concat (path_expected, "buffer", -1);
    for (i = 1; i < RELAY_WEECHAT_MSG_HDATA_MAX_PATH; i++)
    {
        string_dyn_concat (path, "/next_buffer", -1);
        string_dyn_concat (path_expected, "/buffer", -1);
    }
    WEE_CHECK_ADD_HDATA(1, *path_expected, *path, "number");

    /* Path with too many elements: refused. */
    string_dyn_concat (path, "/next_buffer", -1);
    WEE_CHECK_ADD_HDATA(0, NULL, *path, "number");
    string_dyn_free (path, 1);
    string_dyn_free (path_expected, 1);
}

#define TEST_MAX_SENT 8

int test_sent_count = 0;
char *test_sent[TEST_MAX_SENT];
int test_sent_size[TEST_MAX_SENT];

TEST_GROUP(RelayWeechatMsgWithClient)
{
    struct t_relay_server *server = NULL;
    struct t_relay_client *client = NULL;

    /* Save data sent to the client. */
    static void fake_send_func (void *client, const char *data, int data_size)
    {
        (void) client;

        if (test_sent_count >= TEST_MAX_SENT)
            return;
        test_sent[test_sent_count] = (char *)malloc (data_size);
        memcpy (test_sent[test_sent_count], data, data_size);
        test_sent_size[test_sent_count] = data_size;
        test_sent_count++;
    }

    void free_sent ()
    {
        int i;

        for (i = 0; i < test_sent_count; i++)
        {
            free (test_sent[i]);
            test_sent[i] = NULL;
        }
        test_sent_count = 0;
    }

    /*
     * Build a message with "length" bytes after the message id: "a" repeated
     * (easy to compress) or pseudo-random bytes (impossible to compress).
     */

    struct t_relay_weechat_msg *build_msg (int length, int random)
    {
        struct t_relay_weechat_msg *msg;
        char *bytes;
        unsigned int seed;
        int i;

        msg = relay_weechat_msg_new (NULL, "test_id");
        CHECK(msg);
        bytes = (char *)malloc (length);
        CHECK(bytes);
        seed = 42;
        for (i = 0; i < length; i++)
        {
            if (random)
            {
                seed = (seed * 1103515245) + 12345;
                bytes[i] = (char)(seed >> 24);
            }
            else
            {
                bytes[i] = 'a';
            }
        }
        relay_weechat_msg_add_bytes (msg, bytes, length);
        free (bytes);
        return msg;
    }

    /*
     * Check a message sent to the client: size in header, compression flag
     * and content (decompressed if needed) which must be the same as the
     * message.
     */

    void check_sent (int index, struct t_relay_weechat_msg *msg,
                     int compression)
    {
        uint32_t size32;
        char *data;
        unsigned long data_size;

        CHECK(index < test_sent_count);
        CHECK(test_sent_size[index] > 5);
        memcpy (&size32, test_sent[index], 4);
        LONGS_EQUAL(test_sent_size[index], (int)ntohl (size32));
        LONGS_EQUAL(compression, test_sent[index][4]);

        data = (char *)malloc (msg->data_size);
        CHECK(data);
        data_size = msg->data_size;
        switch (compression)
        {
            case RELAY_WEECHAT_COMPRESSION_OFF:
                LONGS_EQUAL(msg->data_size, test_sent_size[index]);
                memcpy (data, test_sent[index] + 5, test_sent_size[index] - 5);
                data_size = test_sent_size[index] - 5;
                break;
            case RELAY_WEECHAT_COMPRESSION_ZLIB:
                CHECK(test_sent_size[index] < msg->data_size);
                LONGS_EQUAL(Z_OK,
                            uncompress ((Bytef *)data, &data_size,
                                        (Bytef *)test_sent[index] + 5,
                                        test_sent_size[index] - 5));
                break;
#ifdef HAVE_ZSTD
            case RELAY_WEECHAT_COMPRESSION_ZSTD:
                CHECK(test_sent_size[index] < msg->data_size);
                data_size = ZSTD_decompress (data, msg->data_size,
                                             test_sent[index] + 5,
                                             test_sent_size[index] - 5);
                CHECK(!ZSTD_isError (data_size));
                break;
#endif
            default:
                FAIL("unknown compression");
        }
        LONGS_EQUAL(msg->data_size - 5, (int)data_size);
        MEMCMP_EQUAL(msg->data + 5, data, data_size);
        free (data);
    }

    void setup ()
    {
        /* Disable auto-open of relay buffer (it would pollute other tests). */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);
        server = relay_server_new ("weechat", RELAY_PROTOCOL_WEECHAT, NULL,
                                   9000,
                                   NULL,  /* path */
                                   1,  /* ipv4 */
                                   0,  /* ipv6 */
                                   0,  /* tls */
                                   0);  /* unix_socket */
        CHECK(server);
        client = relay_client_new (-1, "test", server);
        CHECK(client);
        client->fake_send_func = &fake_send_func;
    }

    void teardown ()
    {
        free_sent ();
        relay_client_free (client);
        client = NULL;
        relay_server_free (server);
        server = NULL;
        config_file_option_reset (relay_config_network_compression, 1);
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

/*
 * Test functions:
 *   relay_weechat_msg_compress_zlib
 */

TEST(RelayWeechatMsgWithClient, CompressZlib)
{
    struct t_relay_weechat_msg *msg;
    const char *levels[] = { "1", "20", "100", NULL };
    int i;

    /* Compressed data not smaller than the message: nothing is sent. */
    msg = build_msg (4, 0);
    LONGS_EQUAL(0, relay_weechat_msg_compress_zlib (client, msg));
    LONGS_EQUAL(0, test_sent_count);
    relay_weechat_msg_free (msg);
    msg = build_msg (200, 1);
    LONGS_EQUAL(0, relay_weechat_msg_compress_zlib (client, msg));
    LONGS_EQUAL(0, test_sent_count);
    relay_weechat_msg_free (msg);

    /* Compressed message, with min/default/max compression level. */
    msg = build_msg (4096, 0);
    for (i = 0; levels[i]; i++)
    {
        config_file_option_set (relay_config_network_compression,
                                levels[i], 1);
        LONGS_EQUAL(1, relay_weechat_msg_compress_zlib (client, msg));
        LONGS_EQUAL(i + 1, test_sent_count);
        check_sent (i, msg, RELAY_WEECHAT_COMPRESSION_ZLIB);
    }
    relay_weechat_msg_free (msg);
}

/*
 * Test functions:
 *   relay_weechat_msg_compress_zstd
 */

TEST(RelayWeechatMsgWithClient, CompressZstd)
{
    struct t_relay_weechat_msg *msg;
#ifdef HAVE_ZSTD
    const char *levels[] = { "1", "20", "100", NULL };
    int i;
#endif

    /* Compressed data not smaller than the message: nothing is sent. */
    msg = build_msg (4, 0);
    LONGS_EQUAL(0, relay_weechat_msg_compress_zstd (client, msg));
    LONGS_EQUAL(0, test_sent_count);
    relay_weechat_msg_free (msg);

#ifdef HAVE_ZSTD
    msg = build_msg (200, 1);
    LONGS_EQUAL(0, relay_weechat_msg_compress_zstd (client, msg));
    LONGS_EQUAL(0, test_sent_count);
    relay_weechat_msg_free (msg);

    /* Compressed message, with min/default/max compression level. */
    msg = build_msg (4096, 0);
    for (i = 0; levels[i]; i++)
    {
        config_file_option_set (relay_config_network_compression,
                                levels[i], 1);
        LONGS_EQUAL(1, relay_weechat_msg_compress_zstd (client, msg));
        LONGS_EQUAL(i + 1, test_sent_count);
        check_sent (i, msg, RELAY_WEECHAT_COMPRESSION_ZSTD);
    }
    relay_weechat_msg_free (msg);
#else
    /* Without zstd, nothing is ever compressed. */
    msg = build_msg (4096, 0);
    LONGS_EQUAL(0, relay_weechat_msg_compress_zstd (client, msg));
    LONGS_EQUAL(0, test_sent_count);
    relay_weechat_msg_free (msg);
#endif
}

/*
 * Test functions:
 *   relay_weechat_msg_send
 */

TEST(RelayWeechatMsgWithClient, Send)
{
    struct t_relay_weechat_msg *msg, *msg_small;

    msg = build_msg (4096, 0);
    msg_small = build_msg (4, 0);

    /* Compression not asked by client. */
    RELAY_WEECHAT_DATA(client, compression) = RELAY_WEECHAT_COMPRESSION_OFF;
    relay_weechat_msg_send (client, msg);
    LONGS_EQUAL(1, test_sent_count);
    check_sent (0, msg, RELAY_WEECHAT_COMPRESSION_OFF);
    free_sent ();

    /* Compression with zlib. */
    RELAY_WEECHAT_DATA(client, compression) = RELAY_WEECHAT_COMPRESSION_ZLIB;
    relay_weechat_msg_send (client, msg);
    LONGS_EQUAL(1, test_sent_count);
    check_sent (0, msg, RELAY_WEECHAT_COMPRESSION_ZLIB);
    free_sent ();

    /* Compression with zlib, message too small: sent uncompressed. */
    relay_weechat_msg_send (client, msg_small);
    LONGS_EQUAL(1, test_sent_count);
    check_sent (0, msg_small, RELAY_WEECHAT_COMPRESSION_OFF);
    free_sent ();

    /* Compression disabled in relay option. */
    config_file_option_set (relay_config_network_compression, "0", 1);
    relay_weechat_msg_send (client, msg);
    LONGS_EQUAL(1, test_sent_count);
    check_sent (0, msg, RELAY_WEECHAT_COMPRESSION_OFF);
    free_sent ();
    config_file_option_reset (relay_config_network_compression, 1);

#ifdef HAVE_ZSTD
    /* Compression with zstd. */
    RELAY_WEECHAT_DATA(client, compression) = RELAY_WEECHAT_COMPRESSION_ZSTD;
    relay_weechat_msg_send (client, msg);
    LONGS_EQUAL(1, test_sent_count);
    check_sent (0, msg, RELAY_WEECHAT_COMPRESSION_ZSTD);
    free_sent ();

    /* Compression with zstd, message too small: sent uncompressed. */
    relay_weechat_msg_send (client, msg_small);
    LONGS_EQUAL(1, test_sent_count);
    check_sent (0, msg_small, RELAY_WEECHAT_COMPRESSION_OFF);
    free_sent ();
#endif

    /* Message without data (it could not be built): not sent. */
    RELAY_WEECHAT_DATA(client, compression) = RELAY_WEECHAT_COMPRESSION_OFF;
    free (msg->data);
    msg->data = NULL;
    msg->data_size = 0;
    msg->data_alloc = 0;
    relay_weechat_msg_send (client, msg);
    LONGS_EQUAL(0, test_sent_count);

    relay_weechat_msg_free (msg);
    relay_weechat_msg_free (msg_small);
}
