/*
 * SPDX-FileCopyrightText: 2014-2026 Sébastien Helleu <flashcode@flashtux.org>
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
 * along with WeeChat.  If not, see <https://www.gnu.org/licenses/>.
 */

/* Test directory/file functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <limits.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "src/core/core-dir.h"
#include "src/core/core-string.h"

extern int dir_set_home_path (char *path);
extern void dir_remove_trailing_separators (char *path);
}

/*
 * Callback for function dir_exec_on_files: count files.
 */

void
test_dir_exec_on_files_cb (void *data, const char *filename)
{
    /* make C++ compiler happy */
    (void) filename;

    (*((int *)data))++;
}

/*
 * Write a file with the given content.
 */

void
test_dir_write_file (const char *filename, const char *content, int length)
{
    FILE *file;

    file = fopen (filename, "wb");
    CHECK(file);
    if (length > 0)
        LONGS_EQUAL(length, fwrite (content, 1, length, file));
    fclose (file);
}

TEST_GROUP(CoreDir)
{
};

/*
 * Test functions:
 *   dir_get_temp_dir
 */

TEST(CoreDir, GetTempDir)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_mkdir_home
 *   dir_mkdir
 *   dir_mkdir_parents
 */

TEST(CoreDir, Mkdir)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_unlink_cb
 *   dir_rmtree
 */

TEST(CoreDir, Rmtree)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_set_home_path
 */

TEST(CoreDir, SetHomePath)
{
    char path[64], *path_stderr, *output;
    int fd_stderr, fd_file;

    LONGS_EQUAL(0, dir_set_home_path (NULL));

    /* empty path: error displayed on stderr */
    path_stderr = string_eval_path_home (
        "${weechat_data_dir}/test_set_home_path_stderr", NULL, NULL, NULL);
    CHECK(path_stderr);
    fflush (stderr);
    fd_stderr = dup (STDERR_FILENO);
    CHECK(fd_stderr >= 0);
    fd_file = open (path_stderr, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    CHECK(fd_file >= 0);
    dup2 (fd_file, STDERR_FILENO);
    close (fd_file);
    path[0] = '\0';
    LONGS_EQUAL(0, dir_set_home_path (path));
    fflush (stderr);
    dup2 (fd_stderr, STDERR_FILENO);
    close (fd_stderr);
    output = dir_file_get_content (path_stderr);
    STRCMP_EQUAL("Error: wrong number of paths for home directories "
                 "(expected: 1 or 5, received: 0)\n",
                 output);
    free (output);
    unlink (path_stderr);
    free (path_stderr);
}

/*
 * Test functions:
 *   dir_create_home_temp_dir
 */

TEST(CoreDir, CreateHomeTempDir)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_find_xdg_dirs
 */

TEST(CoreDir, FindXdgDirs)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_find_home_dirs
 */

TEST(CoreDir, FindHomeDirs)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_remove_trailing_separators
 */

TEST(CoreDir, RemoveTrailingSeparators)
{
    char path[128];

    dir_remove_trailing_separators (NULL);

    path[0] = '\0';
    dir_remove_trailing_separators (path);
    STRCMP_EQUAL("", path);

    snprintf (path, sizeof (path), "/");
    dir_remove_trailing_separators (path);
    STRCMP_EQUAL("/", path);

    snprintf (path, sizeof (path), "///");
    dir_remove_trailing_separators (path);
    STRCMP_EQUAL("/", path);

    snprintf (path, sizeof (path), "/tmp");
    dir_remove_trailing_separators (path);
    STRCMP_EQUAL("/tmp", path);

    snprintf (path, sizeof (path), "/tmp/");
    dir_remove_trailing_separators (path);
    STRCMP_EQUAL("/tmp", path);

    snprintf (path, sizeof (path), "/tmp///////");
    dir_remove_trailing_separators (path);
    STRCMP_EQUAL("/tmp", path);
}

/*
 * Test functions:
 *   dir_create_home_dir
 */

TEST(CoreDir, CreateHomeDir)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_create_home_dirs
 */

TEST(CoreDir, CreateHomeDirs)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_remove_home_dirs
 */

TEST(CoreDir, RemoveHomeDirs)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_get_string_home_dirs
 */

TEST(CoreDir, GetStringHomeDirs)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_exec_on_files
 */

TEST(CoreDir, ExecOnFiles)
{
    char *path, cwd[PATH_MAX], path_long[PATH_MAX];
    char name_dir[251], name_file[256];
    int i, levels, length, count;
    FILE *f;

    path = string_eval_path_home ("${weechat_data_dir}/test_exec_on_files",
                                  NULL, NULL, NULL);
    CHECK(path);
    LONGS_EQUAL(1, dir_mkdir (path, 0700));

    /*
     * file with a path too long: ignored (directories are created in the
     * current directory, the full path of the file would be too long)
     */
    CHECK(getcwd (cwd, sizeof (cwd)));
    memset (name_dir, 'd', sizeof (name_dir) - 1);
    name_dir[sizeof (name_dir) - 1] = '\0';
    memset (name_file, 'f', sizeof (name_file) - 1);
    name_file[sizeof (name_file) - 1] = '\0';
    snprintf (path_long, sizeof (path_long), "%s", path);
    LONGS_EQUAL(0, chdir (path));
    levels = 0;
    while (strlen (path_long) + strlen (name_dir) + 1 < PATH_MAX - 1)
    {
        LONGS_EQUAL(0, mkdir (name_dir, 0700));
        LONGS_EQUAL(0, chdir (name_dir));
        length = strlen (path_long);
        path_long[length] = '/';
        memcpy (path_long + length + 1, name_dir, sizeof (name_dir));
        levels++;
    }
    f = fopen (name_file, "wb");
    CHECK(f);
    fclose (f);
    LONGS_EQUAL(0, chdir (cwd));
    count = 0;
    dir_exec_on_files (path_long, 0, 0, &test_dir_exec_on_files_cb, &count);
    LONGS_EQUAL(0, count);
    LONGS_EQUAL(0, chdir (path_long));
    LONGS_EQUAL(0, unlink (name_file));
    for (i = 0; i < levels; i++)
    {
        LONGS_EQUAL(0, chdir (".."));
        LONGS_EQUAL(0, rmdir (name_dir));
    }
    LONGS_EQUAL(0, chdir (cwd));

    dir_rmtree (path);
    free (path);
}

/*
 * Test functions:
 *   dir_search_full_lib_name_ext
 *   dir_search_full_lib_name
 */

TEST(CoreDir, SearchFullLibName)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_create_private_file
 */

TEST(CoreDir, CreatePrivateFile)
{
    char *path, *path_target, *content;
    int rc_symlink;
    mode_t old_umask;
    struct stat st;
    FILE *f;

    /* invalid filename */
    POINTERS_EQUAL(NULL, dir_create_private_file (NULL));
    POINTERS_EQUAL(NULL, dir_create_private_file (""));
    POINTERS_EQUAL(NULL, dir_create_private_file ("/tmp/does/not/exist.xyz"));

    path = string_eval_path_home ("${weechat_data_dir}/test_private_file.txt",
                                  NULL, NULL, NULL);
    path_target = string_eval_path_home (
        "${weechat_data_dir}/test_private_target.txt", NULL, NULL, NULL);
    unlink (path);
    unlink (path_target);

    /* new file (umask 0 forced, so that default permissions would be 0666) */
    old_umask = umask (0);
    f = dir_create_private_file (path);
    umask (old_umask);
    CHECK(f);
    LONGS_EQUAL(0, fstat (fileno (f), &st));
    LONGS_EQUAL(0600, st.st_mode & 0777);
    LONGS_EQUAL(4, fwrite ("test", 1, 4, f));
    LONGS_EQUAL(0, fclose (f));
    content = dir_file_get_content (path);
    STRCMP_EQUAL("test", content);
    free (content);

    /* existing file with other permissions: replaced by a new file */
    LONGS_EQUAL(0, chmod (path, 0644));
    f = dir_create_private_file (path);
    CHECK(f);
    LONGS_EQUAL(0, fclose (f));
    LONGS_EQUAL(0, stat (path, &st));
    LONGS_EQUAL(0600, st.st_mode & 0777);
    LONGS_EQUAL(0, st.st_size);
    unlink (path);

    /* symbolic link: replaced by a new file, the target is unchanged */
    test_dir_write_file (path_target, "target", 6);
    rc_symlink = symlink (path_target, path);
    f = dir_create_private_file (path);
    CHECK(f);
    LONGS_EQUAL(0, fclose (f));
    LONGS_EQUAL(0, rc_symlink);
    LONGS_EQUAL(0, lstat (path, &st));
    CHECK(S_ISREG(st.st_mode));
    content = dir_file_get_content (path_target);
    STRCMP_EQUAL("target", content);
    free (content);

    unlink (path);
    unlink (path_target);
    free (path);
    free (path_target);
}

/*
 * Test functions:
 *   dir_file_get_content
 *   dir_open_regular_file
 *   dir_file_copy
 */

TEST(CoreDir, FileGetContentCopy)
{
    char *path1, *path2, *content, *content_read1, *content_read2;
    const char *content_small = "line 1\nline 2\nend";
    int length, i, rc, rc2, rc_access, rc_errno;
    mode_t old_umask;
    struct stat st;
    FILE *f;

    /* file not found */
    LONGS_EQUAL(0, dir_file_copy (NULL, NULL));
    LONGS_EQUAL(0, dir_file_copy ("", ""));
    LONGS_EQUAL(0, dir_file_copy ("/tmp/does/not/exist.xyz", "/tmp/test.txt"));

    path1 = string_eval_path_home ("${weechat_data_dir}/test_content_file1.txt",
                                   NULL, NULL, NULL);
    path2 = string_eval_path_home ("${weechat_data_dir}/test_content_file2.txt",
                                   NULL, NULL, NULL);

    /*
     * source is a directory: refused, the destination file is not created,
     * and an existing destination file is unchanged (the directory is
     * removed before checks, so that a failed check does not break the next
     * runs)
     */
    LONGS_EQUAL(0, mkdir (path1, 0700));
    errno = 0;
    rc = dir_file_copy (path1, path2);
    rc_errno = errno;
    rc_access = access (path2, F_OK);
    unlink (path2);
    test_dir_write_file (path2, "test", 4);
    rc2 = dir_file_copy (path1, path2);
    rmdir (path1);
    LONGS_EQUAL(0, rc);
    LONGS_EQUAL(EISDIR, rc_errno);
    LONGS_EQUAL(-1, rc_access);
    LONGS_EQUAL(0, rc2);
    content = dir_file_get_content (path2);
    STRCMP_EQUAL("test", content);
    free (content);
    unlink (path2);

    /*
     * error on write (device "/dev/full", if available): error ENOSPC, the
     * device is not removed
     */
    if (access ("/dev/full", W_OK) == 0)
    {
        test_dir_write_file (path1, "test", 4);
        errno = 0;
        rc = dir_file_copy (path1, "/dev/full");
        rc_errno = errno;
        unlink (path1);
        LONGS_EQUAL(0, rc);
        LONGS_EQUAL(ENOSPC, rc_errno);
        LONGS_EQUAL(0, access ("/dev/full", F_OK));
    }

    /* destination is a FIFO without reader: refused (without blocking) */
    test_dir_write_file (path1, "test", 4);
    LONGS_EQUAL(0, mkfifo (path2, 0600));
    errno = 0;
    rc = dir_file_copy (path1, path2);
    rc_errno = errno;
    rc_access = access (path2, F_OK);
    unlink (path1);
    unlink (path2);
    LONGS_EQUAL(0, rc);
    LONGS_EQUAL(ENXIO, rc_errno);
    LONGS_EQUAL(0, rc_access);

    /*
     * permissions of the source file are kept in a new destination file
     * (umask 022 forced, so that the default permissions would be 0644)
     */
    test_dir_write_file (path1, "test", 4);
    LONGS_EQUAL(0, chmod (path1, 0600));
    old_umask = umask (022);
    rc = dir_file_copy (path1, path2);
    umask (old_umask);
    LONGS_EQUAL(1, rc);
    LONGS_EQUAL(0, stat (path2, &st));
    unlink (path1);
    unlink (path2);
    LONGS_EQUAL(0600, st.st_mode & 0777);

    /* source is a FIFO: refused (without blocking) */
    LONGS_EQUAL(0, mkfifo (path1, 0600));
    errno = 0;
    rc = dir_file_copy (path1, path2);
    rc_errno = errno;
    rc_access = access (path2, F_OK);
    unlink (path1);
    unlink (path2);
    LONGS_EQUAL(0, rc);
    LONGS_EQUAL(EINVAL, rc_errno);
    LONGS_EQUAL(-1, rc_access);

    /* small file */
    length = strlen (content_small);
    f = fopen (path1, "wb");
    fwrite (content_small, 1, length, f);
    fclose (f);
    LONGS_EQUAL(1, dir_file_copy (path1, path2));
    content_read1 = dir_file_get_content (path1);
    content_read2 = dir_file_get_content (path2);
    STRCMP_EQUAL(content_small, content_read1);
    MEMCMP_EQUAL(content_read1, content_read2, length);
    free (content_read1);
    free (content_read2);
    unlink (path1);
    unlink (path2);

    /* read: empty file, size multiple of 1024 bytes */
    f = fopen (path1, "wb");
    fclose (f);
    content_read1 = dir_file_get_content (path1);
    STRCMP_EQUAL("", content_read1);
    free (content_read1);
    content = (char *)malloc (2048 + 1);
    CHECK(content);
    memset (content, 'a', 2048);
    content[2048] = '\0';
    f = fopen (path1, "wb");
    fwrite (content, 1, 2048, f);
    fclose (f);
    content_read1 = dir_file_get_content (path1);
    STRCMP_EQUAL(content, content_read1);
    free (content_read1);
    free (content);
    unlink (path1);

    /* copy: empty file, size multiple of 65536 bytes */
    f = fopen (path1, "wb");
    fclose (f);
    LONGS_EQUAL(1, dir_file_copy (path1, path2));
    content_read2 = dir_file_get_content (path2);
    STRCMP_EQUAL("", content_read2);
    free (content_read2);
    content = (char *)malloc ((2 * 65536) + 1);
    CHECK(content);
    memset (content, 'a', 2 * 65536);
    content[2 * 65536] = '\0';
    f = fopen (path1, "wb");
    fwrite (content, 1, 2 * 65536, f);
    fclose (f);
    LONGS_EQUAL(1, dir_file_copy (path1, path2));
    content_read2 = dir_file_get_content (path2);
    STRCMP_EQUAL(content, content_read2);
    free (content_read2);
    free (content);
    unlink (path1);
    unlink (path2);

    /* bigger file: 26 lines of 5000 bytes */
    length = 26 * 5001;
    content = (char *)malloc (length + 1);
    CHECK(content);
    for (i = 0; i < 26; i++)
    {
        memset (content + (i * 5001), 'a' + i, 5000);
        content[(i * 5001) + 5000] = '\n';
    }
    content[26 * 5001] = '\0';
    f = fopen (path1, "wb");
    fwrite (content, 1, length, f);
    fclose (f);
    LONGS_EQUAL(1, dir_file_copy (path1, path2));
    content_read1 = dir_file_get_content (path1);
    content_read2 = dir_file_get_content (path2);
    STRCMP_EQUAL(content, content_read1);
    MEMCMP_EQUAL(content_read1, content_read2, length);
    free (content_read1);
    free (content_read2);
    unlink (path1);
    unlink (path2);
    free (content);
}

/*
 * Test functions:
 *   dir_file_compress_gzip
 */

TEST(CoreDir, FileCompressGzip)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_file_compress_zstd
 */

TEST(CoreDir, FileCompressZstd)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_file_compress
 */

TEST(CoreDir, FileCompress)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   dir_file_compare
 */

TEST(CoreDir, FileCompare)
{
    char *path1, *path2, *content;
    const char *content_small = "line 1\nline 2\nend";
    int length, i, rc, rc2;
    FILE *f;

    /* file not found */
    LONGS_EQUAL(2, dir_file_compare (NULL, NULL));
    LONGS_EQUAL(2, dir_file_compare ("", ""));
    LONGS_EQUAL(2, dir_file_compare ("/tmp/does/not/exist1.xyz", "/tmp/does/not/exist2.xyz"));

    path1 = string_eval_path_home ("${weechat_data_dir}/test_compare_file1.txt",
                                   NULL, NULL, NULL);
    path2 = string_eval_path_home ("${weechat_data_dir}/test_compare_file2.txt",
                                   NULL, NULL, NULL);

    /*
     * one file is a FIFO: refused (without blocking), even if the other file
     * is empty (same size)
     */
    test_dir_write_file (path1, "", 0);
    LONGS_EQUAL(0, mkfifo (path2, 0600));
    rc = dir_file_compare (path1, path2);
    rc2 = dir_file_compare (path2, path1);
    unlink (path2);
    LONGS_EQUAL(2, rc);
    LONGS_EQUAL(2, rc2);

    /* one file is a directory: refused */
    LONGS_EQUAL(0, mkdir (path2, 0700));
    rc = dir_file_compare (path1, path2);
    rc2 = dir_file_compare (path2, path1);
    rmdir (path2);
    LONGS_EQUAL(2, rc);
    LONGS_EQUAL(2, rc2);

    /* empty files */
    f = fopen (path1, "wb");
    fclose (f);
    f = fopen (path2, "wb");
    fclose (f);
    LONGS_EQUAL(0, dir_file_compare (path1, path2));

    /* files with a size multiple of 4096 bytes */
    content = (char *)malloc (2 * 4096);
    CHECK(content);
    memset (content, 'a', 2 * 4096);
    f = fopen (path1, "wb");
    fwrite (content, 1, 2 * 4096, f);
    fclose (f);
    f = fopen (path2, "wb");
    fwrite (content, 1, 2 * 4096, f);
    fclose (f);
    LONGS_EQUAL(0, dir_file_compare (path1, path2));
    content[(2 * 4096) - 1] = 'b';
    f = fopen (path2, "wb");
    fwrite (content, 1, 2 * 4096, f);
    fclose (f);
    LONGS_EQUAL(1, dir_file_compare (path1, path2));
    free (content);

    /* small file */
    length = strlen (content_small);
    f = fopen (path1, "wb");
    fwrite (content_small, 1, length, f);
    fclose (f);
    f = fopen (path2, "wb");
    fwrite (content_small, 1, length, f);
    fclose (f);
    LONGS_EQUAL(0, dir_file_compare (path1, path2));
    f = fopen (path1, "ab");
    fwrite ("A", 1, 1, f);
    fclose (f);
    f = fopen (path2, "ab");
    fwrite ("B", 1, 1, f);
    fclose (f);
    LONGS_EQUAL(1, dir_file_compare (path1, path2));

    /* bigger file: 26 lines of 5000 bytes + 1 byte */
    length = 26 * 5001;
    content = (char *)malloc (length + 1);
    CHECK(content);
    for (i = 0; i < 26; i++)
    {
        memset (content + (i * 5001), 'a' + i, 5000);
        content[(i * 5001) + 5000] = '\n';
    }
    content[26 * 5001] = '\0';
    f = fopen (path1, "wb");
    fwrite (content, 1, length, f);
    fclose (f);
    f = fopen (path2, "wb");
    fwrite (content, 1, length, f);
    fclose (f);
    LONGS_EQUAL(0, dir_file_compare (path1, path2));
    f = fopen (path1, "ab");
    fwrite ("A", 1, 1, f);
    fclose (f);
    f = fopen (path2, "ab");
    fwrite ("B", 1, 1, f);
    fclose (f);
    LONGS_EQUAL(1, dir_file_compare (path1, path2));

    unlink (path1);
    unlink (path2);
}
