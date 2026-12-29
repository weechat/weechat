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

/* Test xfer file functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/plugins/xfer/xfer.h"
#include "src/plugins/xfer/xfer-config.h"
#include "src/plugins/xfer/xfer-file.h"

extern struct t_xfer *xfer_alloc (void);
extern int xfer_file_is_used (struct t_xfer *xfer, const char *filename);
extern int xfer_file_check_suffix (struct t_xfer *xfer, int suffix);
}

TEST_GROUP(XferFile)
{
};

/*
 * Build a "file recv" xfer with the given remote nick and filename, call
 * xfer_file_find_filename and return a copy of the basename of the local
 * filename (the part after the last directory separator).
 *
 * Note: result must be freed after use.
 */

static char *
test_find_filename_basename (const char *remote_nick, const char *filename)
{
    struct t_xfer xfer;
    char *pos, *result;

    memset (&xfer, 0, sizeof (xfer));
    xfer.type = XFER_TYPE_FILE_RECV_ACTIVE;
    xfer.remote_nick = strdup (remote_nick);
    xfer.filename = strdup (filename);

    xfer_file_find_filename (&xfer);

    result = NULL;
    if (xfer.local_filename)
    {
        pos = strrchr (xfer.local_filename, DIR_SEPARATOR_CHAR);
        result = strdup ((pos) ? pos + 1 : xfer.local_filename);
    }

    free (xfer.remote_nick);
    free (xfer.filename);
    free (xfer.local_filename);
    free (xfer.temp_local_filename);

    return result;
}

/*
 * Test functions:
 *   xfer_file_search_crc32
 */

TEST(XferFile, SearchCrc32)
{
    STRCMP_EQUAL(NULL, xfer_file_search_crc32 (NULL));
    STRCMP_EQUAL(NULL, xfer_file_search_crc32 (""));
    STRCMP_EQUAL(NULL, xfer_file_search_crc32 ("a"));
    STRCMP_EQUAL(NULL, xfer_file_search_crc32 ("z"));
    STRCMP_EQUAL(NULL, xfer_file_search_crc32 ("123456781234abcd"));
    STRCMP_EQUAL(NULL, xfer_file_search_crc32 ("test_filename"));

    /* valid CRC32 */
    STRCMP_EQUAL("1234abcd", xfer_file_search_crc32 ("test_1234abcd"));
    STRCMP_EQUAL("1234aBCd", xfer_file_search_crc32 ("test_1234aBCd"));
    STRCMP_EQUAL("1234abcd_test", xfer_file_search_crc32 ("1234abcd_test"));
    STRCMP_EQUAL("1234Abcd_test", xfer_file_search_crc32 ("1234Abcd_test"));
    STRCMP_EQUAL("12345678", xfer_file_search_crc32 ("1234abcd_12345678"));
}

/*
 * Test functions:
 *   xfer_file_resume
 */

TEST(XferFile, Resume)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   xfer_file_is_used
 */

TEST(XferFile, IsUsed)
{
    struct t_xfer *xfer1, *xfer2;

    xfer1 = xfer_alloc ();
    CHECK(xfer1);
    xfer1->type = XFER_TYPE_FILE_RECV_ACTIVE;
    xfer1->status = XFER_STATUS_WAITING;
    xfer1->local_filename = strdup ("/tmp/file.txt");
    xfer1->temp_local_filename = strdup ("/tmp/file.txt.part");
    xfer2 = xfer_alloc ();
    CHECK(xfer2);
    xfer2->type = XFER_TYPE_FILE_RECV_PASSIVE;
    xfer2->status = XFER_STATUS_WAITING;

    /* filename used by another xfer */
    LONGS_EQUAL(1, xfer_file_is_used (xfer2, "/tmp/file.txt"));
    LONGS_EQUAL(1, xfer_file_is_used (xfer2, "/tmp/file.txt.part"));
    LONGS_EQUAL(0, xfer_file_is_used (xfer2, "/tmp/file.txt.1"));

    /* filename used by the xfer itself */
    LONGS_EQUAL(0, xfer_file_is_used (xfer1, "/tmp/file.txt"));

    /* connecting or active */
    xfer1->status = XFER_STATUS_CONNECTING;
    LONGS_EQUAL(1, xfer_file_is_used (xfer2, "/tmp/file.txt"));
    xfer1->status = XFER_STATUS_ACTIVE;
    LONGS_EQUAL(1, xfer_file_is_used (xfer2, "/tmp/file.txt"));

    /* file sent */
    xfer1->type = XFER_TYPE_FILE_SEND_PASSIVE;
    LONGS_EQUAL(0, xfer_file_is_used (xfer2, "/tmp/file.txt"));
    xfer1->type = XFER_TYPE_FILE_RECV_ACTIVE;

    /* ended */
    xfer1->status = XFER_STATUS_DONE;
    LONGS_EQUAL(0, xfer_file_is_used (xfer2, "/tmp/file.txt"));
    xfer1->status = XFER_STATUS_FAILED;
    LONGS_EQUAL(0, xfer_file_is_used (xfer2, "/tmp/file.txt"));
    xfer1->status = XFER_STATUS_ABORTED;
    LONGS_EQUAL(0, xfer_file_is_used (xfer2, "/tmp/file.txt"));

    xfer_free (xfer1);
    xfer_free (xfer2);
}

/*
 * Test functions:
 *   xfer_file_check_suffix
 */

TEST(XferFile, CheckSuffix)
{
    struct t_xfer *xfer1, *xfer2;
    char *path, *path_part, *path_suffix;
    unsigned long long start_resume;
    int rc_pending, rc_active, rc_suffix, rc_failed;
    FILE *file;

    path = string_eval_path_home ("${weechat_data_dir}/test_xfer_suffix.txt",
                                  NULL, NULL, NULL);
    path_part = string_eval_path_home (
        "${weechat_data_dir}/test_xfer_suffix.txt.part", NULL, NULL, NULL);
    path_suffix = string_eval_path_home (
        "${weechat_data_dir}/test_xfer_suffix.txt.1", NULL, NULL, NULL);
    unlink (path);
    unlink (path_part);

    xfer1 = xfer_alloc ();
    CHECK(xfer1);
    xfer1->type = XFER_TYPE_FILE_RECV_ACTIVE;
    xfer1->status = XFER_STATUS_WAITING;
    xfer1->size = 100;
    xfer1->local_filename = strdup (path);
    xfer2 = xfer_alloc ();
    CHECK(xfer2);
    xfer2->type = XFER_TYPE_FILE_RECV_ACTIVE;
    xfer2->status = XFER_STATUS_WAITING;
    xfer2->size = 100;
    xfer2->local_filename = strdup (path);

    /* first xfer: no file, filename not used by another xfer */
    xfer2->status = XFER_STATUS_ABORTED;
    LONGS_EQUAL(1, xfer_file_check_suffix (xfer1, 0));
    STRCMP_EQUAL(path, xfer1->local_filename);
    STRCMP_EQUAL(path_part, xfer1->temp_local_filename);
    xfer2->status = XFER_STATUS_WAITING;

    /* second xfer with same filename, the first one is still waiting */
    rc_pending = xfer_file_check_suffix (xfer2, 0);

    /* the first one is active: the partial file must not be resumed */
    file = fopen (path_part, "w");
    CHECK(file);
    fputs ("abc", file);
    fclose (file);
    xfer1->status = XFER_STATUS_ACTIVE;
    rc_active = xfer_file_check_suffix (xfer2, 0);
    start_resume = xfer2->start_resume;

    /* the first one has failed: the partial file is resumed */
    xfer1->status = XFER_STATUS_FAILED;
    rc_failed = xfer_file_check_suffix (xfer2, 0);
    unlink (path_part);
    LONGS_EQUAL(0, rc_pending);
    LONGS_EQUAL(0, rc_active);
    UNSIGNED_LONGS_EQUAL(0, start_resume);
    LONGS_EQUAL(1, rc_failed);
    UNSIGNED_LONGS_EQUAL(3, xfer2->start_resume);
    STRCMP_EQUAL(path, xfer2->local_filename);
    STRCMP_EQUAL(path_part, xfer2->temp_local_filename);

    /* next suffix is available */
    free (xfer2->temp_local_filename);
    xfer2->temp_local_filename = NULL;
    xfer1->status = XFER_STATUS_ACTIVE;
    rc_suffix = xfer_file_check_suffix (xfer2, 1);
    LONGS_EQUAL(1, rc_suffix);
    STRCMP_EQUAL(path_suffix, xfer2->local_filename);

    xfer_free (xfer1);
    xfer_free (xfer2);
    free (path);
    free (path_part);
    free (path_suffix);
}

/*
 * Test functions:
 *   xfer_file_find_suffix
 */

TEST(XferFile, FindSuffix)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   xfer_file_find_filename
 */

TEST(XferFile, FindFilename)
{
    char *basename;

    config_file_option_set (xfer_config_file_download_path, "/tmp/weechat_test_xfer", 1);

    /* remote nick without directory separator: used as-is */
    basename = test_find_filename_basename ("alice", "test.txt");
    STRCMP_EQUAL("alice.test.txt", basename);
    free (basename);

    /*
     * remote nick with a directory separator: the separator is replaced by
     * "_" so the nick cannot make the file be written outside the download
     * directory
     */
    basename = test_find_filename_basename ("../foo", "test.txt");
    STRCMP_EQUAL(".._foo.test.txt", basename);
    free (basename);

    /* all directory separators in the nick are replaced */
    basename = test_find_filename_basename ("a/b/c", "test.txt");
    STRCMP_EQUAL("a_b_c.test.txt", basename);
    free (basename);

    /*
     * the filename comes from the remote peer: only the filename component is
     * kept, so the filename cannot make the file be written outside the
     * download directory
     */
    basename = test_find_filename_basename ("alice", "dir/test.txt");
    STRCMP_EQUAL("alice.test.txt", basename);
    free (basename);

    basename = test_find_filename_basename ("alice", "../../etc/passwd");
    STRCMP_EQUAL("alice.passwd", basename);
    free (basename);

    /* both directory separators are removed, on any platform */
    basename = test_find_filename_basename ("alice", "dir\\test.txt");
    STRCMP_EQUAL("alice.test.txt", basename);
    free (basename);

    basename = test_find_filename_basename ("alice", "..\\..\\etc\\passwd");
    STRCMP_EQUAL("alice.passwd", basename);
    free (basename);

    /* filename with a mix of both directory separators */
    basename = test_find_filename_basename ("alice", "a\\b/c\\test.txt");
    STRCMP_EQUAL("alice.test.txt", basename);
    free (basename);

    basename = test_find_filename_basename ("alice", "a/b\\c/test.txt");
    STRCMP_EQUAL("alice.test.txt", basename);
    free (basename);

    config_file_option_unset (xfer_config_file_download_path);
}

/*
 * Test functions:
 *   xfer_file_calculate_speed
 */

TEST(XferFile, CalculateSpeed)
{
    /* TODO: write tests */
}
