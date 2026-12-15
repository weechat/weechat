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
#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <stdlib.h>
#include "src/core/core-string.h"
#include "src/core/hook/hook-hdata.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-key.h"
#include "src/gui/gui-line.h"
#include "src/plugins/irc/irc-channel.h"
#include "src/plugins/irc/irc-server.h"
#include "src/plugins/relay/weechat/relay-weechat-msg.h"

extern int relay_weechat_msg_hdata_check_pointer (struct t_hdata *hdata,
                                                  void *pointer);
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
    msg = relay_weechat_msg_new ("test");                               \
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

TEST_GROUP(RelayWeechatMsg)
{
};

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
    msg = relay_weechat_msg_new ("test");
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
}
