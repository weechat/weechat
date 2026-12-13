/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC configuration functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-ignore.h"
#include "src/plugins/irc/irc-server.h"

extern struct t_hashtable *irc_config_update_cb (const void *pointer,
                                                 void *data,
                                                 struct t_config_file *config_file,
                                                 int version_read,
                                                 struct t_hashtable *data_read);
extern int irc_config_ignore_read_cb (const void *pointer, void *data,
                                      struct t_config_file *config_file,
                                      struct t_config_section *section,
                                      const char *option_name,
                                      const char *value);
extern int irc_config_server_read_cb (const void *pointer, void *data,
                                      struct t_config_file *config_file,
                                      struct t_config_section *section,
                                      const char *option_name,
                                      const char *value);
}

#define READ_SERVER(__rc, __option, __value)                            \
    LONGS_EQUAL(__rc,                                                   \
                irc_config_server_read_cb (NULL, NULL, irc_config_file, \
                                           irc_config_section_server,   \
                                           __option, __value));

#define READ_IGNORE(__option, __value)                                  \
    LONGS_EQUAL(1,                                                      \
                irc_config_ignore_read_cb (NULL, NULL, irc_config_file, \
                                           NULL, __option, __value));

TEST_GROUP(IrcConfig)
{
};

/*
 * Test functions:
 *   irc_config_notice_nick_notify
 */

TEST(IrcConfig, NoticeNickNotify)
{
    LONGS_EQUAL(0, irc_config_notice_nick_notify (NULL));
    LONGS_EQUAL(1, irc_config_notice_nick_notify (""));

    LONGS_EQUAL(1, irc_config_notice_nick_notify ("test"));
    LONGS_EQUAL(1, irc_config_notice_nick_notify ("memoserv"));

    /* Default list of nicks preventing notification */
    LONGS_EQUAL(0, irc_config_notice_nick_notify ("chanserv"));
    LONGS_EQUAL(0, irc_config_notice_nick_notify ("ChanServ"));
    LONGS_EQUAL(0, irc_config_notice_nick_notify ("nickserv"));
    LONGS_EQUAL(0, irc_config_notice_nick_notify ("NickServ"));
}

/*
 * Test functions:
 *   irc_config_check_autojoin
 */

TEST(IrcConfig, CheckAutojoin)
{
    /* NULL/empty string */
    LONGS_EQUAL(1, irc_config_check_autojoin (NULL));
    LONGS_EQUAL(1, irc_config_check_autojoin (""));

    /* Wrong delimiter: space instead of comma */
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1 #chan2 #chan3"));

    /* No spaces allowed around comma */
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1, #chan2"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1 ,#chan2"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1 , #chan2"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1, #chan2, #chan3"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1 ,#chan2 ,#chan3"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1 , #chan2 , #chan3"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1,#chan2 key1, key2"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1,#chan2 key1 ,key2"));
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1,#chan2 key1 , key2"));

    /* Too many keys */
    LONGS_EQUAL(0, irc_config_check_autojoin ("#chan1,#chan2 key1,key2,key3"));

    /* Correct values */
    LONGS_EQUAL(1, irc_config_check_autojoin ("#chan1"));
    LONGS_EQUAL(1, irc_config_check_autojoin ("#chan1 "));
    LONGS_EQUAL(1, irc_config_check_autojoin ("#chan1  "));
    LONGS_EQUAL(1, irc_config_check_autojoin (" #chan1"));
    LONGS_EQUAL(1, irc_config_check_autojoin ("  #chan1"));
    LONGS_EQUAL(1, irc_config_check_autojoin (" #chan1 "));
    LONGS_EQUAL(1, irc_config_check_autojoin ("  #chan1  "));
    LONGS_EQUAL(1, irc_config_check_autojoin ("#c1,#c2"));
    LONGS_EQUAL(1, irc_config_check_autojoin ("#c1,#c2,#c3"));
    LONGS_EQUAL(1, irc_config_check_autojoin ("#c1,#c2,#c3 key1"));
    LONGS_EQUAL(1, irc_config_check_autojoin ("#c1,#c2,#c3 key1,key2"));
    LONGS_EQUAL(1, irc_config_check_autojoin ("#c1,#c2,#c3 key1,key2,key3"));
}

#define WEE_UPDATE(__version, __section, __option, __value)       \
    hashtable_set (data_read, "config", "irc");                     \
    hashtable_set (data_read, "section", __section);                \
    hashtable_set (data_read, "option", __option);                  \
    hashtable_set (data_read, "value", __value);                    \
    ptr_data = irc_config_update_cb (NULL, NULL, NULL,              \
                                     __version, data_read);

#define WEE_CHECK_UPDATE(__option, __value)                             \
    POINTERS_EQUAL(data_read, ptr_data);                                \
    STRCMP_EQUAL(__option,                                              \
                 (const char *)hashtable_get (data_read, "option"));    \
    STRCMP_EQUAL(__value,                                               \
                 (const char *)hashtable_get (data_read, "value"));

/*
 * Test functions:
 *   irc_config_update_cb
 */

TEST(IrcConfig, UpdateCb)
{
    struct t_hashtable *data_read, *ptr_data;
    const char *options_renamed[][2] = {
        { "item_tls_version_ok", "item_tls_modern" },
        { "item_tls_version_deprecated", "item_tls_acceptable" },
        { "item_tls_version_insecure", "item_tls_insecure" },
        { NULL, NULL },
    };
    int i;

    data_read = hashtable_new (32,
                               WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING,
                               NULL, NULL);
    CHECK(data_read);

    hashtable_set (data_read, "config", "irc");
    hashtable_set (data_read, "section", "color");
    hashtable_set (data_read, "option", "item_tls_version_ok");
    hashtable_set (data_read, "value", "lightgreen");

    /* Config file up-to-date: nothing is changed. */
    POINTERS_EQUAL(NULL,
                   irc_config_update_cb (NULL, NULL, NULL,
                                         IRC_CONFIG_VERSION, data_read));
    STRCMP_EQUAL("item_tls_version_ok",
                 (const char *)hashtable_get (data_read, "option"));

    /* Version 5: options "irc.color.item_tls_version_*" are renamed. */
    for (i = 0; options_renamed[i][0]; i++)
    {
        hashtable_set (data_read, "option", options_renamed[i][0]);
        POINTERS_EQUAL(data_read,
                       irc_config_update_cb (NULL, NULL, NULL, 5, data_read));
        STRCMP_EQUAL(options_renamed[i][1],
                     (const char *)hashtable_get (data_read, "option"));
        STRCMP_EQUAL("lightgreen",
                     (const char *)hashtable_get (data_read, "value"));
    }

    /* Version 5: other color option is not changed. */
    hashtable_set (data_read, "option", "item_lag_counting");
    POINTERS_EQUAL(NULL,
                   irc_config_update_cb (NULL, NULL, NULL, 5, data_read));
    STRCMP_EQUAL("item_lag_counting",
                 (const char *)hashtable_get (data_read, "option"));

    /* Version 5: same name in another section is not changed. */
    hashtable_set (data_read, "section", "look");
    hashtable_set (data_read, "option", "item_tls_version_ok");
    POINTERS_EQUAL(NULL,
                   irc_config_update_cb (NULL, NULL, NULL, 5, data_read));
    STRCMP_EQUAL("item_tls_version_ok",
                 (const char *)hashtable_get (data_read, "option"));

    /* Version 4: server option "ipv6" converted. */
    WEE_UPDATE(4, "server_default", "ipv6", "on");
    WEE_CHECK_UPDATE("ipv6", "auto");
    WEE_UPDATE(4, "server_default", "ipv6", "off");
    WEE_CHECK_UPDATE("ipv6", "disable");
    WEE_UPDATE(4, "server", "libera.ipv6", "on");
    WEE_CHECK_UPDATE("libera.ipv6", "auto");
    WEE_UPDATE(4, "server", "libera.ipv6", "off");
    WEE_CHECK_UPDATE("libera.ipv6", "disable");
    WEE_UPDATE(1, "server", "libera.ipv6", "off");
    WEE_CHECK_UPDATE("libera.ipv6", "disable");

    /* Version 4: option "ipv6" not changed (no value or other section). */
    WEE_UPDATE(4, "server_default", "ipv6", NULL);
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(4, "server", "libera.ipv6", NULL);
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(4, "server", "ipv6", "off");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(4, "server", "libera.ipv6_test", "off");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(4, "network", "ipv6", "off");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(5, "server", "libera.ipv6", "off");
    POINTERS_EQUAL(NULL, ptr_data);

    /* Version 3: option "command_delay" renamed to "autojoin_delay". */
    WEE_UPDATE(3, "server_default", "command_delay", "5");
    WEE_CHECK_UPDATE("autojoin_delay", "5");
    WEE_UPDATE(3, "server", "libera.command_delay", "10");
    WEE_CHECK_UPDATE("libera.autojoin_delay", "10");
    WEE_UPDATE(3, "server", "my.server.command_delay", NULL);
    WEE_CHECK_UPDATE("my.server.autojoin_delay", NULL);
    WEE_UPDATE(1, "server", "libera.command_delay", "10");
    WEE_CHECK_UPDATE("libera.autojoin_delay", "10");

    /* Version 3: other options or sections are not changed. */
    WEE_UPDATE(3, "server_default", "command_delay_test", "5");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "server", "command_delay", "5");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "server", "libera.command", "/test");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "look", "command_delay", "5");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(4, "server_default", "command_delay", "5");
    POINTERS_EQUAL(NULL, ptr_data);

    /* Version 2: CTCP format converted. */
    WEE_UPDATE(2, "ctcp", "version", "WeeChat $version ($date)");
    WEE_CHECK_UPDATE("version", "WeeChat ${version} (${date})");
    WEE_UPDATE(1, "ctcp", "libera.clientinfo", "$clientinfo");
    WEE_CHECK_UPDATE("libera.clientinfo", "${clientinfo}");

    /* Version 2: CTCP not changed (no legacy format, empty or no value). */
    WEE_UPDATE(2, "ctcp", "version", "WeeChat ${version}");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(2, "ctcp", "version", "");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(2, "ctcp", "version", NULL);
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(2, "look", "version", "$version");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(3, "ctcp", "version", "$version");
    POINTERS_EQUAL(NULL, ptr_data);

    /* Version 1: options "ssl*" renamed to "tls*". */
    WEE_UPDATE(1, "server_default", "ssl", "on");
    WEE_CHECK_UPDATE("tls", "on");
    WEE_UPDATE(1, "server_default", "ssl_verify", "off");
    WEE_CHECK_UPDATE("tls_verify", "off");
    WEE_UPDATE(1, "server", "libera.ssl", "on");
    WEE_CHECK_UPDATE("libera.tls", "on");
    WEE_UPDATE(1, "server", "irc.libera.chat.ssl_priorities", "NORMAL");
    WEE_CHECK_UPDATE("irc.libera.chat.tls_priorities", "NORMAL");

    /* Version 1: other options or sections are not changed. */
    WEE_UPDATE(1, "server_default", "sasl_mechanism", "plain");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(1, "server", "ssl", "on");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(1, "server", "ssl.sasl_mechanism", "plain");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(1, "look", "ssl", "on");
    POINTERS_EQUAL(NULL, ptr_data);
    WEE_UPDATE(2, "server_default", "ssl", "on");
    POINTERS_EQUAL(NULL, ptr_data);

    /* Version 1: only the prefix "ssl" is renamed. */
    WEE_UPDATE(1, "server", "libera.ssl_command_delay", "on");
    WEE_CHECK_UPDATE("libera.tls_command_delay", "on");

    /* Missing section or option. */
    hashtable_remove_all (data_read);
    POINTERS_EQUAL(NULL,
                   irc_config_update_cb (NULL, NULL, NULL, 1, data_read));
    hashtable_set (data_read, "section", "server");
    POINTERS_EQUAL(NULL,
                   irc_config_update_cb (NULL, NULL, NULL, 1, data_read));

    hashtable_free (data_read);
}

/*
 * Test functions:
 *   irc_config_ignore_read_cb
 */

TEST(IrcConfig, IgnoreReadCb)
{
    struct t_irc_ignore *ptr_ignore;

    POINTERS_EQUAL(NULL, irc_ignore_list);

    /* Invalid name or value: ignored. */
    READ_IGNORE(NULL, "libera;#test;^nick$");
    READ_IGNORE("ignore", NULL);
    READ_IGNORE("ignore", "");
    READ_IGNORE("ignore", "libera;#test");
    POINTERS_EQUAL(NULL, irc_ignore_list);

    /* Invalid regex: ignored. */
    READ_IGNORE("ignore", "libera;#test;nick[");
    POINTERS_EQUAL(NULL, irc_ignore_list);

    /* Valid ignores (the mask can contain ";"). */
    READ_IGNORE("ignore", "libera;#test;^nick$");
    READ_IGNORE("ignore", "*;*;^(a;b)$");
    ptr_ignore = irc_ignore_list;
    CHECK(ptr_ignore);
    LONGS_EQUAL(1, ptr_ignore->number);
    STRCMP_EQUAL("^nick$", ptr_ignore->mask);
    STRCMP_EQUAL("libera", ptr_ignore->server);
    STRCMP_EQUAL("#test", ptr_ignore->channel);
    ptr_ignore = ptr_ignore->next_ignore;
    CHECK(ptr_ignore);
    LONGS_EQUAL(2, ptr_ignore->number);
    STRCMP_EQUAL("^(a;b)$", ptr_ignore->mask);
    STRCMP_EQUAL("*", ptr_ignore->server);
    STRCMP_EQUAL("*", ptr_ignore->channel);
    POINTERS_EQUAL(NULL, ptr_ignore->next_ignore);

    irc_ignore_free_all ();
}

/*
 * Test functions:
 *   irc_config_server_read_cb
 */

TEST(IrcConfig, ServerReadCb)
{
    struct t_irc_server *ptr_server;

    /* Invalid option names: error. */
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_ERROR, NULL, "value");
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_ERROR, "addresses", "value");
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_ERROR, "srvtest.unknown", "value");
    POINTERS_EQUAL(NULL, irc_server_search ("srvtest"));

    /* New server. */
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                "srvtest.addresses", "irc.example.org/6697");
    ptr_server = irc_server_search ("srvtest");
    CHECK(ptr_server);
    STRCMP_EQUAL("irc.example.org/6697",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_ADDRESSES]));

    /* Existing server. */
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                "srvtest.nicks", "alice,bob");
    POINTERS_EQUAL(ptr_server, irc_server_search ("srvtest"));
    STRCMP_EQUAL("alice,bob",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_NICKS]));
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                "srvtest.nicks", "alice,bob");

    /* Invalid value. */
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_ERROR,
                "srvtest.autoconnect", "invalid");

    /* Reload: all options are reset before the first option read. */
    ptr_server->reloading_from_config = 1;
    ptr_server->reloaded_from_config = 0;
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                "srvtest.addresses", "irc2.example.org/6697");
    LONGS_EQUAL(1, ptr_server->reloaded_from_config);
    STRCMP_EQUAL("irc2.example.org/6697",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_ADDRESSES]));
    LONGS_EQUAL(1, config_file_option_is_null (
                    ptr_server->options[IRC_SERVER_OPTION_NICKS]));
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                "srvtest.nicks", "carol");
    STRCMP_EQUAL("irc2.example.org/6697",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_ADDRESSES]));
    STRCMP_EQUAL("carol",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_NICKS]));
    irc_server_free (ptr_server);

    /* Server name with dots. */
    READ_SERVER(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                "irc.example.org.addresses", "irc.example.org");
    ptr_server = irc_server_search ("irc.example.org");
    CHECK(ptr_server);
    STRCMP_EQUAL("irc.example.org",
                 CONFIG_STRING(ptr_server->options[IRC_SERVER_OPTION_ADDRESSES]));
    irc_server_free (ptr_server);
}
