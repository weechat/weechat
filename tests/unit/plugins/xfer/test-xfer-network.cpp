/*
 * SPDX-FileCopyrightText: 2022-2026 Sébastien Helleu <flashcode@flashtux.org>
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

/* Test xfer network functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "src/core/core-string.h"
#include "src/plugins/xfer/xfer.h"
#include "src/plugins/xfer/xfer-network.h"

extern char *xfer_network_convert_integer_to_ipv4 (const char *str_address);

extern struct t_xfer *xfer_alloc (void);
extern void xfer_network_recv_file_fork (struct t_xfer *xfer);
}

TEST_GROUP(XferNetwork)
{
};

/*
 * Test functions:
 *   xfer_network_convert_integer_to_ipv4
 */

TEST(XferNetwork, ConvertIntegerToIpv4)
{
    char *str;

    STRCMP_EQUAL(NULL, xfer_network_convert_integer_to_ipv4 (NULL));
    STRCMP_EQUAL(NULL, xfer_network_convert_integer_to_ipv4 (""));
    STRCMP_EQUAL(NULL, xfer_network_convert_integer_to_ipv4 ("abc"));
    STRCMP_EQUAL(NULL, xfer_network_convert_integer_to_ipv4 ("0"));
    STRCMP_EQUAL(NULL, xfer_network_convert_integer_to_ipv4 ("-1"));

    /* too big: UINT32_MAX + 1 = 4294967296 */
    STRCMP_EQUAL(NULL, xfer_network_convert_integer_to_ipv4 ("4294967296"));

    WEE_TEST_STR("0.0.0.1", xfer_network_convert_integer_to_ipv4 ("1"));
    WEE_TEST_STR("0.0.1.0", xfer_network_convert_integer_to_ipv4 ("256"));
    WEE_TEST_STR("0.1.0.0", xfer_network_convert_integer_to_ipv4 ("65536"));
    WEE_TEST_STR("1.0.0.0", xfer_network_convert_integer_to_ipv4 ("16777216"));
    WEE_TEST_STR("127.0.0.1", xfer_network_convert_integer_to_ipv4 ("2130706433"));
    WEE_TEST_STR("192.168.1.2", xfer_network_convert_integer_to_ipv4 ("3232235778"));
}

/*
 * Test functions:
 *   xfer_network_recv_file_fork (file already exists)
 */

TEST(XferNetwork, RecvFileForkFileExists)
{
    struct t_xfer *xfer;
    struct stat st;
    char *path;
    int i, rc_stat, status, child_pid;
    FILE *file;

    path = string_eval_path_home ("${weechat_data_dir}/test_xfer_exists.txt",
                                  NULL, NULL, NULL);

    /* existing file (with 3 bytes, then empty): xfer failed, file unchanged */
    for (i = 0; i < 2; i++)
    {
        file = fopen (path, "w");
        CHECK(file);
        if (i == 0)
            fputs ("abc", file);
        fclose (file);

        xfer = xfer_alloc ();
        CHECK(xfer);
        xfer->plugin_name = strdup ("irc");
        xfer->plugin_id = strdup ("test");
        xfer->type = XFER_TYPE_FILE_RECV_ACTIVE;
        xfer->protocol = XFER_NO_PROTOCOL;
        xfer->status = XFER_STATUS_CONNECTING;
        xfer->remote_nick = strdup ("alice");
        xfer->filename = strdup ("file.txt");
        xfer->remote_address_str = strdup ("127.0.0.1");
        xfer->local_filename = strdup (path);
        xfer->temp_local_filename = strdup (path);

        xfer_network_recv_file_fork (xfer);
        status = xfer->status;
        child_pid = xfer->child_pid;
        xfer_free (xfer);
        rc_stat = stat (path, &st);
        unlink (path);

        LONGS_EQUAL(XFER_STATUS_FAILED, status);
        LONGS_EQUAL(0, child_pid);
        LONGS_EQUAL(0, rc_stat);
        LONGS_EQUAL((i == 0) ? 3 : 0, st.st_size);
    }

    free (path);
}
