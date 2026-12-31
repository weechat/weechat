/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of WeeChat, the extensible chat client.
 *
 * WeeChat is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * WeeChat is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with WeeChat.  If not, see <http://www.gnu.org/licenses/>.
 */

/* Test IRC CTCP functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <string.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include "src/core/core-config-file.h"
#include "src/core/core-hook.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-ctcp.h"
#include "src/plugins/irc/irc-server.h"

extern int irc_ctcp_get_ping_lag (const char *arguments,
                                  struct timeval *tv_now, long long *lag);
extern char *irc_ctcp_get_supported_ctcp (struct t_irc_server *server);
}

#define WEE_CHECK_PING_LAG(__result, __lag, __arguments)                \
    lag = -99;                                                          \
    LONGS_EQUAL(__result,                                               \
                irc_ctcp_get_ping_lag (__arguments, &tv_now, &lag));    \
    CHECK(lag == __lag);

TEST_GROUP(IrcCtcp)
{
};

/*
 * Test functions:
 *   irc_ctcp_convert_legacy_format
 */

TEST(IrcCtcp, ConvertLegacyFormat)
{
    char *str;

    WEE_TEST_STR(NULL, irc_ctcp_convert_legacy_format (NULL));
    WEE_TEST_STR("", irc_ctcp_convert_legacy_format (""));

    WEE_TEST_STR("abc", irc_ctcp_convert_legacy_format ("abc"));

    WEE_TEST_STR(
        "${clientinfo} ${version} ${git} ${versiongit} ${date} "
        "${osinfo} ${site} ${download} ${time} ${username} ${realname}",
        irc_ctcp_convert_legacy_format (
            "$clientinfo $version $git $versiongit $date "
            "$osinfo $site $download $time $username $realname"));
}

/*
 * Test functions:
 *   irc_ctcp_get_default_reply
 */

TEST(IrcCtcp, GetDefaultReply)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_ctcp_get_reply
 */

TEST(IrcCtcp, GetReply)
{
    struct t_irc_server *server;
    struct t_config_option *ptr_option;

    server = irc_server_alloc ("server");
    CHECK(server);

    /* default replies */
    STRCMP_EQUAL("WeeChat ${version}", irc_ctcp_get_reply (server, "version"));
    STRCMP_EQUAL("WeeChat ${version}", irc_ctcp_get_reply (server, "VERSION"));
    STRCMP_EQUAL("${time}", irc_ctcp_get_reply (server, "time"));
    POINTERS_EQUAL(NULL, irc_ctcp_get_reply (server, "xxx"));
    POINTERS_EQUAL(NULL, irc_ctcp_get_reply (server, NULL));

    /* reply defined for all servers */
    config_file_option_set_with_string ("irc.ctcp.version", "global");
    config_file_option_set_with_string ("irc.ctcp.xxx", "custom");
    STRCMP_EQUAL("global", irc_ctcp_get_reply (server, "VERSION"));
    STRCMP_EQUAL("custom", irc_ctcp_get_reply (server, "XXX"));

    /* reply defined for the server (it has priority) */
    config_file_option_set_with_string ("irc.ctcp.server.version", "");
    STRCMP_EQUAL("", irc_ctcp_get_reply (server, "VERSION"));

    /* CTCP with a dot: options of servers are not used */
    config_file_option_set_with_string ("irc.ctcp.other.version", "other");
    config_file_option_set_with_string ("irc.ctcp.server.b.version", "b");
    POINTERS_EQUAL(NULL, irc_ctcp_get_reply (server, "other.version"));
    POINTERS_EQUAL(NULL, irc_ctcp_get_reply (server, "OTHER.VERSION"));
    POINTERS_EQUAL(NULL, irc_ctcp_get_reply (server, "server.version"));
    POINTERS_EQUAL(NULL, irc_ctcp_get_reply (server, "b.version"));
    STRCMP_EQUAL("", irc_ctcp_get_reply (server, "VERSION"));
    config_file_search_with_string ("irc.ctcp.other.version", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.server.b.version", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    config_file_search_with_string ("irc.ctcp.server.version", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.version", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.xxx", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    STRCMP_EQUAL("WeeChat ${version}", irc_ctcp_get_reply (server, "version"));
    POINTERS_EQUAL(NULL, irc_ctcp_get_reply (server, "xxx"));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_ctcp_display_request
 */

TEST(IrcCtcp, DisplayRequest)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_ctcp_display_reply_from_nick
 */

TEST(IrcCtcp, DisplayReplyFromNick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_ctcp_reply_to_nick
 */

TEST(IrcCtcp, ReplyToNick)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_ctcp_get_ping_lag
 */

TEST(IrcCtcp, GetPingLag)
{
    struct timeval tv_now;
    long long lag;

    tv_now.tv_sec = 1703496549;
    tv_now.tv_usec = 905284;

    /* invalid pointers */
    LONGS_EQUAL(0, irc_ctcp_get_ping_lag (NULL, &tv_now, &lag));
    LONGS_EQUAL(0, irc_ctcp_get_ping_lag ("1 2", NULL, &lag));
    LONGS_EQUAL(0, irc_ctcp_get_ping_lag ("1 2", &tv_now, NULL));

    /* invalid format */
    WEE_CHECK_PING_LAG(0, -99, "");
    WEE_CHECK_PING_LAG(0, -99, "1703496547");
    WEE_CHECK_PING_LAG(0, -99, "1703496547 ");
    WEE_CHECK_PING_LAG(0, -99, " 905284");
    WEE_CHECK_PING_LAG(0, -99, "a b");
    WEE_CHECK_PING_LAG(0, -99, "1703496547a 905284");
    WEE_CHECK_PING_LAG(0, -99, "1703496547 905284a");
    WEE_CHECK_PING_LAG(0, -99, "1703496547 905284 1");

    /* values out of range */
    WEE_CHECK_PING_LAG(0, -99, "-1 905284");
    WEE_CHECK_PING_LAG(0, -99, "1703496547 -1");
    WEE_CHECK_PING_LAG(0, -99, "1703496547 1000000");
    WEE_CHECK_PING_LAG(0, -99, "1703496550 905284");
    WEE_CHECK_PING_LAG(0, -99, "99999999999999999999 0");
    WEE_CHECK_PING_LAG(0, -99, "9223372036854775807 9223372036854775807");
    WEE_CHECK_PING_LAG(0, -99, "-9223372036854775808 -9223372036854775808");

    /* valid arguments */
    WEE_CHECK_PING_LAG(1, 0, "1703496549 905284");
    WEE_CHECK_PING_LAG(1, 2000000, "1703496547 905284");
    WEE_CHECK_PING_LAG(1, 905285, "1703496548 999999");
    WEE_CHECK_PING_LAG(1, -1, "1703496549 905285");
    WEE_CHECK_PING_LAG(1, 1703496549905284LL, "0 0");
}

/*
 * Test functions:
 *   irc_ctcp_get_supported_ctcp
 */

TEST(IrcCtcp, GetSupportedCtcp)
{
    struct t_irc_server *server;
    struct t_config_option *ptr_option;
    char *str;

    server = irc_server_alloc ("server");
    CHECK(server);

    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE TIME VERSION",
                 irc_ctcp_get_supported_ctcp (server));

    config_file_option_set_with_string ("irc.ctcp.version", "");
    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE TIME",
                 irc_ctcp_get_supported_ctcp (server));

    config_file_option_set_with_string ("irc.ctcp.time", "");
    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE",
                 irc_ctcp_get_supported_ctcp (server));

    config_file_option_set_with_string ("irc.ctcp.version", "test");
    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE VERSION",
                 irc_ctcp_get_supported_ctcp (server));

    /* CTCPs of other servers are ignored */
    config_file_option_set_with_string ("irc.ctcp.server2.yyy", "test");
    config_file_option_set_with_string ("irc.ctcp.other.zzz", "test");
    config_file_option_set_with_string ("irc.ctcp.server.b.zzz", "test");
    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE VERSION",
                 irc_ctcp_get_supported_ctcp (server));

    /* CTCPs of the server are displayed without the server name */
    config_file_option_set_with_string ("irc.ctcp.server.xxx", "test");
    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE VERSION XXX",
                 irc_ctcp_get_supported_ctcp (server));

    /* CTCP defined for all servers and blocked on the server */
    config_file_option_set_with_string ("irc.ctcp.server.version", "");
    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE XXX",
                 irc_ctcp_get_supported_ctcp (server));

    config_file_search_with_string ("irc.ctcp.server2.yyy", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.other.zzz", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.server.b.zzz", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.server.xxx", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);
    config_file_search_with_string ("irc.ctcp.server.version", NULL, NULL,
                                    &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    config_file_search_with_string ("irc.ctcp.version", NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    config_file_search_with_string ("irc.ctcp.time", NULL, NULL, &ptr_option, NULL);
    config_file_option_unset (ptr_option);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_ctcp_eval_reply
 */

TEST(IrcCtcp, EvalReply)
{
    struct t_irc_server *server;
    char *str, *info_version, *info_version_git, *info_date, *info_site;
    char *info_site_download, *username, *realname, buf[4096];
    struct utsname *buf_uname;

    server = irc_server_alloc ("server");
    CHECK(server);

    info_version = hook_info_get (NULL, "version", "");
    info_version_git = hook_info_get (NULL, "version_git", "");
    info_date = hook_info_get (NULL, "date", "");
    info_site = hook_info_get (NULL, "weechat_site", "");
    info_site_download = hook_info_get (NULL, "weechat_site_download", "");

    WEE_TEST_STR(NULL, irc_ctcp_eval_reply (NULL, NULL));
    WEE_TEST_STR(NULL, irc_ctcp_eval_reply (NULL, ""));

    WEE_TEST_STR(NULL, irc_ctcp_eval_reply (server, NULL));
    WEE_TEST_STR("", irc_ctcp_eval_reply (server, ""));

    WEE_TEST_STR("abc", irc_ctcp_eval_reply (server, "abc"));

    /* ${clientinfo} */
    WEE_TEST_STR("ACTION CLIENTINFO DCC PING SOURCE TIME VERSION",
                 irc_ctcp_eval_reply (server, "${clientinfo}"));

    /* ${version} */
    WEE_TEST_STR(info_version, irc_ctcp_eval_reply (server, "${version}"));

    /* ${git} */
    WEE_TEST_STR(info_version_git, irc_ctcp_eval_reply (server, "${git}"));

    /* ${versiongit} */
    snprintf (buf, sizeof (buf),
              "%s (git: %s)",
              info_version,
              info_version_git);
    WEE_TEST_STR(buf, irc_ctcp_eval_reply (server, "${versiongit}"));

    /* ${compilation} */
    WEE_TEST_STR(info_date, irc_ctcp_eval_reply (server, "${compilation}"));

    /* ${osinfo} */
    buf_uname = (struct utsname *)malloc (sizeof (struct utsname));
    CHECK(buf_uname);
    CHECK(uname (buf_uname) >= 0);
    snprintf (buf, sizeof (buf),
              "%s %s / %s",
              buf_uname->sysname,
              buf_uname->release,
              buf_uname->machine);
    WEE_TEST_STR(buf, irc_ctcp_eval_reply (server, "${osinfo}"));
    free (buf_uname);

    /* ${site} */
    WEE_TEST_STR(info_site, irc_ctcp_eval_reply (server, "${site}"));

    /* ${download} */
    WEE_TEST_STR(info_site_download, irc_ctcp_eval_reply (server, "${download}"));

    /* ${time} */
    str = irc_ctcp_eval_reply (server, "${time}");
    CHECK(strcmp (str, "") != 0);
    free (str);

    /* ${username} */
    username = irc_server_eval_expression (
        server,
        CONFIG_STRING(irc_config_server_default[IRC_SERVER_OPTION_USERNAME]));
    CHECK(username);
    WEE_TEST_STR(username, irc_ctcp_eval_reply (server, "${username}"));
    free (username);

    /* ${realname} */
    realname = irc_server_eval_expression (
        server,
        CONFIG_STRING(irc_config_server_default[IRC_SERVER_OPTION_REALNAME]));
    CHECK(realname);
    WEE_TEST_STR(realname, irc_ctcp_eval_reply (server, "${realname}"));
    free (realname);

    free (info_version);
    free (info_version_git);
    free (info_date);
    free (info_site);
    free (info_site_download);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_ctcp_dcc_filename_without_quotes
 */

TEST(IrcCtcp, DccFilenameWithoutQuotes)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_ctcp_recv_dcc
 */

TEST(IrcCtcp, RecvDcc)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_ctcp_recv
 */

TEST(IrcCtcp, Recv)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   irc_ctcp_send
 */

TEST(IrcCtcp, Send)
{
    /* TODO: write tests */
}
