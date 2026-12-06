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
#include "src/core/core-hashtable.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-config.h"

extern struct t_hashtable *irc_config_update_cb (const void *pointer,
                                                 void *data,
                                                 struct t_config_file *config_file,
                                                 int version_read,
                                                 struct t_hashtable *data_read);
}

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

/*
 * Test functions:
 *   irc_config_update_cb
 */

TEST(IrcConfig, UpdateCb)
{
    struct t_hashtable *data_read;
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

    hashtable_free (data_read);
}
