/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test OTR message functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/core-string.h"
#include "src/plugins/otr/otr-message.h"

extern const char *otr_message_action_text (const char *message, int *length);
extern int otr_message_utf8_append (char **string, unsigned long code_point);
}

TEST_GROUP(OtrMessage)
{
};

/*
 * Test functions:
 *   otr_message_is_ctcp
 *   otr_message_is_action
 */

TEST(OtrMessage, IsCtcpIsAction)
{
    LONGS_EQUAL(0, otr_message_is_ctcp (""));
    LONGS_EQUAL(0, otr_message_is_ctcp ("abc"));
    LONGS_EQUAL(0, otr_message_is_ctcp ("\x01"));
    LONGS_EQUAL(0, otr_message_is_ctcp ("\x01VERSION"));
    LONGS_EQUAL(1, otr_message_is_ctcp ("\x01\x01"));
    LONGS_EQUAL(1, otr_message_is_ctcp ("\x01VERSION\x01"));
    LONGS_EQUAL(1, otr_message_is_ctcp ("\x01" "ACTION waves\x01"));

    LONGS_EQUAL(0, otr_message_is_action (""));
    LONGS_EQUAL(0, otr_message_is_action ("ACTION waves"));
    LONGS_EQUAL(0, otr_message_is_action ("\x01VERSION\x01"));
    LONGS_EQUAL(0, otr_message_is_action ("\x01" "ACTION waves"));
    LONGS_EQUAL(1, otr_message_is_action ("\x01" "ACTION waves\x01"));
    LONGS_EQUAL(1, otr_message_is_action ("\x01" "action waves\x01"));
    LONGS_EQUAL(1, otr_message_is_action ("\x01" "Action\x01"));
    LONGS_EQUAL(0, otr_message_is_action ("\x01" "ACTIONS waves\x01"));
}

/*
 * Test functions:
 *   otr_message_action_text
 */

TEST(OtrMessage, ActionText)
{
    int length;

    POINTERS_EQUAL(NULL, otr_message_action_text ("", &length));
    POINTERS_EQUAL(NULL, otr_message_action_text ("hello", &length));
    POINTERS_EQUAL(NULL, otr_message_action_text ("\x01VERSION\x01", &length));
    POINTERS_EQUAL(NULL, otr_message_action_text ("\x01" "ACTIONX\x01",
                                                  &length));
    POINTERS_EQUAL(NULL, otr_message_action_text ("\x01" "ACTION waves",
                                                  &length));

    length = -1;
    STRCMP_EQUAL("waves\x01",
                 otr_message_action_text ("\x01" "ACTION waves\x01", &length));
    LONGS_EQUAL(5, length);
    length = -1;
    STRCMP_EQUAL("waves\x01",
                 otr_message_action_text ("\x01" "aCtIoN waves\x01", &length));
    LONGS_EQUAL(5, length);
    length = -1;
    STRCMP_EQUAL("\x01",
                 otr_message_action_text ("\x01" "ACTION\x01", &length));
    LONGS_EQUAL(0, length);
    length = -1;
    STRCMP_EQUAL("\x01",
                 otr_message_action_text ("\x01" "ACTION \x01", &length));
    LONGS_EQUAL(0, length);
    STRCMP_EQUAL("waves\x01",
                 otr_message_action_text ("\x01" "ACTION waves\x01", NULL));
}

/*
 * Test functions:
 *   otr_message_plain_from_irc
 */

TEST(OtrMessage, PlainFromIrc)
{
    char *str;

    WEE_TEST_STR("", otr_message_plain_from_irc (""));
    WEE_TEST_STR("hello", otr_message_plain_from_irc ("hello"));
    WEE_TEST_STR("\x01VERSION\x01",
                 otr_message_plain_from_irc ("\x01VERSION\x01"));
    WEE_TEST_STR("/me ", otr_message_plain_from_irc ("\x01" "ACTION \x01"));
    WEE_TEST_STR("/me ", otr_message_plain_from_irc ("\x01" "ACTION\x01"));
    WEE_TEST_STR("/me waves",
                 otr_message_plain_from_irc ("\x01" "action waves\x01"));
    WEE_TEST_STR("/me waves",
                 otr_message_plain_from_irc ("\x01" "ACTION waves\x01"));
}

/*
 * Test functions:
 *   otr_message_html_escape
 */

TEST(OtrMessage, HtmlEscape)
{
    char *str;

    WEE_TEST_STR("", otr_message_html_escape (""));
    WEE_TEST_STR("abc", otr_message_html_escape ("abc"));
    WEE_TEST_STR("a &lt;b&gt; &amp; c",
                 otr_message_html_escape ("a <b> & c"));
}

/*
 * Test functions:
 *   otr_message_utf8_append
 */

TEST(OtrMessage, Utf8Append)
{
    char **string;

    string = string_dyn_alloc (64);
    CHECK(string);

    LONGS_EQUAL(0, otr_message_utf8_append (string, 0));
    STRCMP_EQUAL("", *string);
    LONGS_EQUAL(1, otr_message_utf8_append (string, 0x41));
    STRCMP_EQUAL("A", *string);
    LONGS_EQUAL(2, otr_message_utf8_append (string, 0xE9));
    STRCMP_EQUAL("Aé", *string);
    LONGS_EQUAL(3, otr_message_utf8_append (string, 0x20AC));
    STRCMP_EQUAL("Aé€", *string);
    LONGS_EQUAL(4, otr_message_utf8_append (string, 0x1F600));
    STRCMP_EQUAL("Aé€😀", *string);
    LONGS_EQUAL(0, otr_message_utf8_append (string, 0x110000));
    STRCMP_EQUAL("Aé€😀", *string);
    LONGS_EQUAL(0, otr_message_utf8_append (string, 0xD800));
    STRCMP_EQUAL("Aé€😀", *string);
    LONGS_EQUAL(0, otr_message_utf8_append (string, 0xDFFF));
    STRCMP_EQUAL("Aé€😀", *string);

    string_dyn_free (string, 1);
}

/*
 * Test functions:
 *   otr_message_html_filter
 */

TEST(OtrMessage, HtmlFilter)
{
    char *str;

    WEE_TEST_STR("", otr_message_html_filter (""));
    WEE_TEST_STR("hello", otr_message_html_filter ("hello"));
    WEE_TEST_STR("a < b", otr_message_html_filter ("a < b"));
    WEE_TEST_STR("a\nb", otr_message_html_filter ("a<br>b"));
    WEE_TEST_STR("a\nb", otr_message_html_filter ("a<BR/>b"));
    WEE_TEST_STR("bold", otr_message_html_filter ("<b>bold</b>"));
    WEE_TEST_STR("[link](https://x.org)",
                 otr_message_html_filter ("<a href=\"https://x.org\">link</a>"));
    WEE_TEST_STR("[link](https://x.org)",
                 otr_message_html_filter ("<a href='https://x.org'>link</a>"));
    WEE_TEST_STR("[https://y.org]",
                 otr_message_html_filter (
                     "<a href=\"https://y.org\">https://y.org</a>"));
    WEE_TEST_STR("&<>\"' ",
                 otr_message_html_filter ("&amp;&lt;&gt;&quot;&apos;&nbsp;"));
    WEE_TEST_STR("éé", otr_message_html_filter ("&#233;&#xE9;"));
    WEE_TEST_STR("ab", otr_message_html_filter ("a&#xD800;b"));
    WEE_TEST_STR("&unknown;", otr_message_html_filter ("&unknown;"));
    WEE_TEST_STR("&;", otr_message_html_filter ("&;"));
    WEE_TEST_STR("&#0;", otr_message_html_filter ("&#0;"));
    WEE_TEST_STR("&;amp;", otr_message_html_filter ("&;amp;"));
    WEE_TEST_STR("é", otr_message_html_filter ("&#00000233;"));
    WEE_TEST_STR("&#000000233;", otr_message_html_filter ("&#000000233;"));
}

/*
 * Test function:
 *   otr_message_html_filter (large input)
 */

TEST(OtrMessage, HtmlFilterLargeInput)
{
    char *html, *str, *expected;
    size_t i, count;

    count = 10000;

    /* Many "&" without ";". */
    html = (char *)malloc (count + 1);
    CHECK(html);
    memset (html, '&', count);
    html[count] = '\0';
    str = otr_message_html_filter (html);
    STRCMP_EQUAL(html, str);
    free (str);
    free (html);

    /* Many "<a" without ">". */
    html = (char *)malloc ((count * 2) + 1);
    CHECK(html);
    for (i = 0; i < count; i++)
    {
        html[i * 2] = '<';
        html[(i * 2) + 1] = 'a';
    }
    html[count * 2] = '\0';
    str = otr_message_html_filter (html);
    STRCMP_EQUAL(html, str);
    free (str);
    free (html);

    /* Many links. */
    html = (char *)malloc ((count * 17) + 1);
    CHECK(html);
    expected = (char *)malloc ((count * 6) + 1);
    CHECK(expected);
    for (i = 0; i < count; i++)
    {
        memcpy (html + (i * 17), "<a href=\"u\">t</a>", 17);
        memcpy (expected + (i * 6), "[t](u)", 6);
    }
    html[count * 17] = '\0';
    expected[count * 6] = '\0';
    str = otr_message_html_filter (html);
    STRCMP_EQUAL(expected, str);
    free (str);
    free (html);
    free (expected);
}

/*
 * Test functions:
 *   otr_message_add_decrypted_line
 *   otr_message_build_in_privmsgs
 */

TEST(OtrMessage, BuildInPrivmsgs)
{
    char *str, *message;
    const char *ptr_str, *ptr_last_line;
    int i, decrypted, num_lines;

    /* Plain text, not decrypted. */
    WEE_TEST_STR("",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice", "",
                                                "", 0));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :hello",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "hello", "", 0));
    WEE_TEST_STR("@time=x :bob!u@h PRIVMSG alice :prefix: hello",
                 otr_message_build_in_privmsgs ("@time=x ", "bob!u@h",
                                                "alice", "hello", "prefix:",
                                                0));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :l1\n"
                 ":bob!u@h PRIVMSG alice :l2",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "l1\r\nl2", "", 0));

    /* Decrypted: "/me" becomes a CTCP ACTION, CTCP markers are removed. */
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :hello",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "hello", "", 1));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :\x01" "ACTION waves\x01",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "/me waves", "", 1));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :\x01" "ACTION waves\x01",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "\x01" "ACTION waves\x01", "",
                                                1));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :\x01" "ACTION waves\x01",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "\x01" "action waves\x01", "",
                                                1));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :\x01" "ACTION \x01",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "\x01" "ACTION\x01", "", 1));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :VERSION",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "\x01VERSION\x01", "", 1));
    WEE_TEST_STR(":bob!u@h PRIVMSG alice :l1\n"
                 ":bob!u@h PRIVMSG alice :\x01" "ACTION l2\x01",
                 otr_message_build_in_privmsgs ("", "bob!u@h", "alice",
                                                "l1\n/me l2", "", 1));

    /* Max number of lines: the remaining lines are joined. */
    message = (char *)malloc ((OTR_MESSAGE_MAX_LINES * 2) + 16);
    CHECK(message);
    for (i = 0; i < OTR_MESSAGE_MAX_LINES; i++)
    {
        memcpy (message + (i * 2), "a\n", 2);
    }
    strcpy (message + (OTR_MESSAGE_MAX_LINES * 2), "b\r\nc\n\n");
    for (decrypted = 0; decrypted <= 1; decrypted++)
    {
        str = otr_message_build_in_privmsgs ("", "n", "t", message, "",
                                             decrypted);
        CHECK(str);
        num_lines = 1;
        ptr_last_line = str;
        for (ptr_str = str; ptr_str[0]; ptr_str++)
        {
            if (ptr_str[0] == '\n')
            {
                num_lines++;
                ptr_last_line = ptr_str + 1;
            }
        }
        LONGS_EQUAL(OTR_MESSAGE_MAX_LINES, num_lines);
        STRNCMP_EQUAL(":n PRIVMSG t :a\n:n PRIVMSG t :a\n", str, 32);
        STRCMP_EQUAL(":n PRIVMSG t :a b c", ptr_last_line);
        free (str);
    }
    free (message);
}

/*
 * Test functions:
 *   otr_message_get_tags
 */

TEST(OtrMessage, GetTags)
{
    char *str;

    POINTERS_EQUAL(NULL, otr_message_get_tags (""));
    POINTERS_EQUAL(NULL, otr_message_get_tags (":bob!u@h PRIVMSG alice :hi"));
    POINTERS_EQUAL(NULL, otr_message_get_tags ("@time=x"));
    WEE_TEST_STR("@time=x ",
                 otr_message_get_tags ("@time=x :bob!u@h PRIVMSG alice :hi"));
}
