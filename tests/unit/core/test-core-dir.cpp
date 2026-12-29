/*
 * SPDX-FileCopyrightText: 2014-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test directory/file functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#ifndef HAVE_CONFIG_H
#define HAVE_CONFIG_H
#endif
#include <limits.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <zlib.h>
#ifdef HAVE_ZSTD
#include <zstd.h>
#endif
#include "src/core/weechat.h"
#include "src/core/core-config.h"
#include "src/core/core-dir.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-string.h"
#include "src/plugins/weechat-plugin.h"

extern int dir_set_home_path (char *path);
extern int dir_create_home_temp_dir (void);
extern int dir_find_xdg_dirs (char **config_dir, char **data_dir,
                              char **state_dir, char **cache_dir,
                              char **runtime_dir);
extern int dir_find_home_dirs (void);
extern void dir_remove_trailing_separators (char *path);
extern int dir_create_home_dir (char *path);
extern char *dir_search_full_lib_name_ext (const char *filename,
                                           const char *extension,
                                           const char *plugins_dir);
extern int dir_file_compress_gzip (const char *from, const char *to,
                                   int compression_level);
extern int dir_file_compress_zstd (const char *from, const char *to,
                                   int compression_level);
}

#define TEST_DIR_NUM_ENV 9

/* Data for callback of function dir_exec_on_files. */
struct t_test_dir_exec_data
{
    int base_length;                   /* Length of base directory + "/".   */
    struct t_hashtable *files;         /* Files found (relative names).     */
};

/*
 * Callback for function dir_exec_on_files: add file (without base
 * directory) in a hashtable.
 */

void
test_dir_exec_on_files_cb (void *data, const char *filename)
{
    struct t_test_dir_exec_data *ptr_data;

    ptr_data = (struct t_test_dir_exec_data *)data;
    hashtable_set (ptr_data->files, filename + ptr_data->base_length, "");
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

/*
 * Decompress a gzip file.
 *
 * Return the decompressed content (with a final NUL char, not counted in
 * "size"), NULL if error.
 */

char *
test_dir_read_gzip (const char *filename, int *size)
{
    gzFile file;
    char *buffer, *buffer2;
    int count;

    *size = 0;
    file = gzopen (filename, "rb");
    if (!file)
        return NULL;
    buffer = (char *)malloc (1);
    while (buffer)
    {
        buffer2 = (char *)realloc (buffer, *size + 65536 + 1);
        if (!buffer2)
        {
            free (buffer);
            buffer = NULL;
            break;
        }
        buffer = buffer2;
        count = gzread (file, buffer + *size, 65536);
        if (count < 0)
        {
            free (buffer);
            buffer = NULL;
            break;
        }
        if (count == 0)
            break;
        *size += count;
    }
    if (buffer)
        buffer[*size] = '\0';
    gzclose (file);
    return buffer;
}

#ifdef HAVE_ZSTD
/*
 * Decompress a zstd file.
 *
 * Return the decompressed content (with a final NUL char, not counted in
 * "size"), NULL if error.
 */

char *
test_dir_read_zstd (const char *filename, int *size)
{
    char *content, *buffer, *buffer2, buffer_out[65536];
    int length;
    size_t rc;
    ZSTD_DCtx *dctx;
    ZSTD_inBuffer input;
    ZSTD_outBuffer output;
    struct stat st;

    *size = 0;
    if (stat (filename, &st) != 0)
        return NULL;
    length = st.st_size;
    content = dir_file_get_content (filename);
    if (!content)
        return NULL;
    dctx = ZSTD_createDCtx ();
    buffer = (char *)malloc (1);
    input.src = content;
    input.size = length;
    input.pos = 0;
    while (buffer && (input.pos < input.size))
    {
        output.dst = buffer_out;
        output.size = sizeof (buffer_out);
        output.pos = 0;
        rc = ZSTD_decompressStream (dctx, &output, &input);
        if (ZSTD_isError (rc))
        {
            free (buffer);
            buffer = NULL;
            break;
        }
        buffer2 = (char *)realloc (buffer, *size + output.pos + 1);
        if (!buffer2)
        {
            free (buffer);
            buffer = NULL;
            break;
        }
        buffer = buffer2;
        memcpy (buffer + *size, buffer_out, output.pos);
        *size += output.pos;
    }
    if (buffer)
        buffer[*size] = '\0';
    ZSTD_freeDCtx (dctx);
    free (content);
    return buffer;
}
#endif /* HAVE_ZSTD */

TEST_GROUP(CoreDir)
{
    const char *env_names[TEST_DIR_NUM_ENV] = {
        "TMPDIR", "HOME", "WEECHAT_HOME", "WEECHAT_EXTRA_LIBDIR",
        "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME",
        "XDG_CACHE_HOME", "XDG_RUNTIME_DIR",
    };
    char *env_values[TEST_DIR_NUM_ENV];
    char *home_dirs[5];
    char *home_force;
    int home_temp, home_delete_on_exit;

    /*
     * Set WeeChat home directories.
     */

    void set_home_dirs (const char *config_dir, const char *data_dir,
                        const char *state_dir, const char *cache_dir,
                        const char *runtime_dir)
    {
        weechat_config_dir = (config_dir) ? strdup (config_dir) : NULL;
        weechat_data_dir = (data_dir) ? strdup (data_dir) : NULL;
        weechat_state_dir = (state_dir) ? strdup (state_dir) : NULL;
        weechat_cache_dir = (cache_dir) ? strdup (cache_dir) : NULL;
        weechat_runtime_dir = (runtime_dir) ? strdup (runtime_dir) : NULL;
    }

    /*
     * Free WeeChat home directories (and set them to NULL).
     */

    void free_home_dirs ()
    {
        free (weechat_config_dir);
        weechat_config_dir = NULL;
        free (weechat_data_dir);
        weechat_data_dir = NULL;
        free (weechat_state_dir);
        weechat_state_dir = NULL;
        free (weechat_cache_dir);
        weechat_cache_dir = NULL;
        free (weechat_runtime_dir);
        weechat_runtime_dir = NULL;
    }

    /*
     * Check WeeChat home directories.
     */

    void check_home_dirs (const char *config_dir, const char *data_dir,
                          const char *state_dir, const char *cache_dir,
                          const char *runtime_dir)
    {
        STRCMP_EQUAL(config_dir, weechat_config_dir);
        STRCMP_EQUAL(data_dir, weechat_data_dir);
        STRCMP_EQUAL(state_dir, weechat_state_dir);
        STRCMP_EQUAL(cache_dir, weechat_cache_dir);
        STRCMP_EQUAL(runtime_dir, weechat_runtime_dir);
    }

    /*
     * Build a path in the WeeChat data directory of tests.
     *
     * Note: result must be freed after use.
     */

    char *data_path (const char *name)
    {
        char *path;

        string_asprintf (&path, "%s/%s", home_dirs[1], name);
        CHECK(path);
        return path;
    }

    /*
     * Redirect stderr to a file.
     *
     * Return the file descriptor of the original stderr.
     */

    int stderr_start_capture (const char *filename)
    {
        int fd_stderr, fd_file;

        fflush (stderr);
        fd_stderr = dup (STDERR_FILENO);
        CHECK(fd_stderr >= 0);
        fd_file = open (filename, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        CHECK(fd_file >= 0);
        dup2 (fd_file, STDERR_FILENO);
        close (fd_file);
        return fd_stderr;
    }

    /*
     * Restore stderr redirected with stderr_start_capture.
     *
     * Return the content written on stderr (must be freed after use).
     */

    char *stderr_stop_capture (const char *filename, int fd_stderr)
    {
        char *content;

        fflush (stderr);
        dup2 (fd_stderr, STDERR_FILENO);
        close (fd_stderr);
        content = dir_file_get_content (filename);
        unlink (filename);
        return content;
    }

    void setup ()
    {
        int i;
        const char *ptr_value;

        for (i = 0; i < TEST_DIR_NUM_ENV; i++)
        {
            ptr_value = getenv (env_names[i]);
            env_values[i] = (ptr_value) ? strdup (ptr_value) : NULL;
        }
        home_dirs[0] = weechat_config_dir;
        home_dirs[1] = weechat_data_dir;
        home_dirs[2] = weechat_state_dir;
        home_dirs[3] = weechat_cache_dir;
        home_dirs[4] = weechat_runtime_dir;
        home_force = weechat_home_force;
        home_temp = weechat_home_temp;
        home_delete_on_exit = weechat_home_delete_on_exit;
    }

    void teardown ()
    {
        int i;

        for (i = 0; i < TEST_DIR_NUM_ENV; i++)
        {
            if (env_values[i])
                setenv (env_names[i], env_values[i], 1);
            else
                unsetenv (env_names[i]);
            free (env_values[i]);
        }
        weechat_config_dir = home_dirs[0];
        weechat_data_dir = home_dirs[1];
        weechat_state_dir = home_dirs[2];
        weechat_cache_dir = home_dirs[3];
        weechat_runtime_dir = home_dirs[4];
        weechat_home_force = home_force;
        weechat_home_temp = home_temp;
        weechat_home_delete_on_exit = home_delete_on_exit;
    }
};

/*
 * Test functions:
 *   dir_get_temp_dir
 */

TEST(CoreDir, GetTempDir)
{
    char *path, *path_file, *temp_dir;

    path = data_path ("test_temp_dir");
    path_file = data_path ("test_temp_dir_file");
    LONGS_EQUAL(1, dir_mkdir (path, 0700));
    test_dir_write_file (path_file, "test", 4);

    /* Directory from $TMPDIR. */
    setenv ("TMPDIR", path, 1);
    temp_dir = dir_get_temp_dir ();
    STRCMP_EQUAL(path, temp_dir);
    free (temp_dir);

    /* $TMPDIR is not a directory or empty: use P_tmpdir. */
    setenv ("TMPDIR", "/does/not/exist", 1);
    temp_dir = dir_get_temp_dir ();
    STRCMP_EQUAL(P_tmpdir, temp_dir);
    free (temp_dir);
    setenv ("TMPDIR", path_file, 1);
    temp_dir = dir_get_temp_dir ();
    STRCMP_EQUAL(P_tmpdir, temp_dir);
    free (temp_dir);
    setenv ("TMPDIR", "", 1);
    temp_dir = dir_get_temp_dir ();
    STRCMP_EQUAL(P_tmpdir, temp_dir);
    free (temp_dir);
    unsetenv ("TMPDIR");
    temp_dir = dir_get_temp_dir ();
    STRCMP_EQUAL(P_tmpdir, temp_dir);
    free (temp_dir);

    dir_rmtree (path);
    unlink (path_file);
    free (path);
    free (path_file);
}

/*
 * Test functions:
 *   dir_mkdir_home
 *   dir_mkdir
 *   dir_mkdir_parents
 */

TEST(CoreDir, Mkdir)
{
    char *path, *path_file, *path_sub, *path_file_sub;
    struct stat st;
    FILE *file;

    path = string_eval_path_home ("${weechat_data_dir}/test_mkdir",
                                  NULL, NULL, NULL);
    CHECK(path);
    dir_rmtree (path);
    string_asprintf (&path_sub, "%s/a/b", path);
    string_asprintf (&path_file, "%s/file", path);
    string_asprintf (&path_file_sub, "%s/file/sub", path);
    CHECK(path_sub);
    CHECK(path_file);
    CHECK(path_file_sub);

    LONGS_EQUAL(0, dir_mkdir_home (NULL, 0700));
    LONGS_EQUAL(0, dir_mkdir (NULL, 0700));
    LONGS_EQUAL(0, dir_mkdir_parents (NULL, 0700));

    /* Create directory, then directory already exists. */
    LONGS_EQUAL(1, dir_mkdir (path, 0700));
    LONGS_EQUAL(0, stat (path, &st));
    CHECK(S_ISDIR(st.st_mode));
    LONGS_EQUAL(1, dir_mkdir (path, 0700));

    /* Create directory in WeeChat home, then directory already exists. */
    LONGS_EQUAL(1, dir_mkdir_home ("test_mkdir/home", 0700));
    LONGS_EQUAL(1, dir_mkdir_home ("${weechat_data_dir}/test_mkdir/home",
                                   0700));
    LONGS_EQUAL(1, dir_mkdir_home ("test_mkdir/home", 0700));

    /* Create directory and parent directories. */
    LONGS_EQUAL(1, dir_mkdir_parents (path_sub, 0700));
    LONGS_EQUAL(0, stat (path_sub, &st));
    CHECK(S_ISDIR(st.st_mode));

    /* Directory already exists. */
    LONGS_EQUAL(1, dir_mkdir_parents (path_sub, 0700));

    /* A file exists with the name of the directory or of a parent. */
    file = fopen (path_file, "w");
    CHECK(file);
    fclose (file);
    LONGS_EQUAL(0, dir_mkdir_home ("test_mkdir/file", 0700));
    LONGS_EQUAL(0, dir_mkdir_home ("${weechat_data_dir}/test_mkdir/file",
                                   0700));
    LONGS_EQUAL(0, dir_mkdir (path_file, 0700));
    LONGS_EQUAL(0, dir_mkdir_parents (path_file, 0700));
    LONGS_EQUAL(0, dir_mkdir_parents (path_file_sub, 0700));
    LONGS_EQUAL(0, stat (path_file, &st));
    CHECK(S_ISREG(st.st_mode));

    dir_rmtree (path);
    free (path);
    free (path_sub);
    free (path_file);
    free (path_file_sub);
}

/*
 * Test functions:
 *   dir_unlink_cb
 *   dir_rmtree
 */

TEST(CoreDir, Rmtree)
{
    char *path, *path_sub, *path_file, *path_link, *path_target;
    struct stat st;

    path = data_path ("test_rmtree");
    path_target = data_path ("test_rmtree_target");
    string_asprintf (&path_sub, "%s/a/b", path);
    string_asprintf (&path_file, "%s/a/b/file", path);
    string_asprintf (&path_link, "%s/a/link", path);

    LONGS_EQUAL(0, dir_rmtree (NULL));
    LONGS_EQUAL(0, dir_rmtree (""));
    LONGS_EQUAL(0, dir_rmtree ("/tmp/does/not/exist.xyz"));

    /* Directories, file and symbolic link (the target is kept). */
    LONGS_EQUAL(1, dir_mkdir_parents (path_sub, 0700));
    test_dir_write_file (path_file, "test", 4);
    test_dir_write_file (path_target, "target", 6);
    LONGS_EQUAL(0, symlink (path_target, path_link));
    LONGS_EQUAL(1, dir_rmtree (path));
    LONGS_EQUAL(-1, lstat (path, &st));
    LONGS_EQUAL(0, stat (path_target, &st));
    CHECK(S_ISREG(st.st_mode));
    unlink (path_target);

    free (path);
    free (path_sub);
    free (path_file);
    free (path_link);
    free (path_target);
}

/*
 * Test functions:
 *   dir_set_home_path
 */

TEST(CoreDir, SetHomePath)
{
    char path[1024], home[1024], *path_stderr, *output;
    int fd_stderr;

    setenv ("HOME", "/home/test", 1);
    set_home_dirs (NULL, NULL, NULL, NULL, NULL);

    LONGS_EQUAL(0, dir_set_home_path (NULL));
    check_home_dirs (NULL, NULL, NULL, NULL, NULL);

    /* Empty path. */
    path_stderr = data_path ("test_set_home_path_stderr");
    fd_stderr = stderr_start_capture (path_stderr);
    path[0] = '\0';
    LONGS_EQUAL(0, dir_set_home_path (path));
    output = stderr_stop_capture (path_stderr, fd_stderr);
    STRCMP_EQUAL("Error: wrong number of paths for home directories "
                 "(expected: 1 or 5, received: 0)\n",
                 output);
    free (output);
    free (path_stderr);
    check_home_dirs (NULL, NULL, NULL, NULL, NULL);

    /* Wrong number of paths. */
    snprintf (path, sizeof (path), "/a:/b");
    LONGS_EQUAL(0, dir_set_home_path (path));
    check_home_dirs (NULL, NULL, NULL, NULL, NULL);
    snprintf (path, sizeof (path), "/a:/b:/c");
    LONGS_EQUAL(0, dir_set_home_path (path));
    check_home_dirs (NULL, NULL, NULL, NULL, NULL);
    snprintf (path, sizeof (path), "/a:/b:/c:/d:/e:/f");
    LONGS_EQUAL(0, dir_set_home_path (path));
    check_home_dirs (NULL, NULL, NULL, NULL, NULL);

    /* One path. */
    snprintf (path, sizeof (path), "/weechat");
    LONGS_EQUAL(1, dir_set_home_path (path));
    check_home_dirs ("/weechat", "/weechat", "/weechat", "/weechat",
                     "/weechat");
    free_home_dirs ();

    /* One path, with "~". */
    snprintf (path, sizeof (path), "~/weechat");
    LONGS_EQUAL(1, dir_set_home_path (path));
    snprintf (home, sizeof (home), "%s/weechat", getenv ("HOME"));
    check_home_dirs (home, home, home, home, home);
    free_home_dirs ();

    /* Four paths (compatibility): state dir is the data dir. */
    snprintf (path, sizeof (path), "/c:/d:/ca:/r");
    LONGS_EQUAL(1, dir_set_home_path (path));
    check_home_dirs ("/c", "/d", "/d", "/ca", "/r");
    free_home_dirs ();

    /* Five paths. */
    snprintf (path, sizeof (path), "/c:/d:/s:/ca:~/r");
    LONGS_EQUAL(1, dir_set_home_path (path));
    snprintf (home, sizeof (home), "%s/r", getenv ("HOME"));
    check_home_dirs ("/c", "/d", "/s", "/ca", home);
    free_home_dirs ();
}

/*
 * Test functions:
 *   dir_create_home_temp_dir
 */

TEST(CoreDir, CreateHomeTempDir)
{
    char *path, *path_slash, prefix[1024];
    struct stat st;

    path = data_path ("test_home_temp");
    string_asprintf (&path_slash, "%s/", path);
    CHECK(path_slash);
    LONGS_EQUAL(1, dir_mkdir (path, 0700));
    snprintf (prefix, sizeof (prefix), "%s/weechat_temp_", path);

    /* Temporary directory without trailing separator. */
    setenv ("TMPDIR", path, 1);
    weechat_home_delete_on_exit = 0;
    set_home_dirs (NULL, NULL, NULL, NULL, NULL);
    LONGS_EQUAL(1, dir_create_home_temp_dir ());
    CHECK(weechat_config_dir);
    LONGS_EQUAL(strlen (prefix) + 6, strlen (weechat_config_dir));
    LONGS_EQUAL(0, strncmp (weechat_config_dir, prefix, strlen (prefix)));
    check_home_dirs (weechat_config_dir, weechat_config_dir,
                     weechat_config_dir, weechat_config_dir,
                     weechat_config_dir);
    LONGS_EQUAL(0, stat (weechat_config_dir, &st));
    CHECK(S_ISDIR(st.st_mode));
    LONGS_EQUAL(1, weechat_home_delete_on_exit);
    free_home_dirs ();

    /* Temporary directory with trailing separator: no separator added. */
    setenv ("TMPDIR", path_slash, 1);
    LONGS_EQUAL(1, dir_create_home_temp_dir ());
    CHECK(weechat_config_dir);
    LONGS_EQUAL(0, strncmp (weechat_config_dir, prefix, strlen (prefix)));
    LONGS_EQUAL(0, stat (weechat_config_dir, &st));
    CHECK(S_ISDIR(st.st_mode));
    free_home_dirs ();

    dir_rmtree (path);
    free (path);
    free (path_slash);
}

/*
 * Test functions:
 *   dir_find_xdg_dirs
 */

TEST(CoreDir, FindXdgDirs)
{
    char *config_dir, *data_dir, *state_dir, *cache_dir, *runtime_dir;

    /* No $HOME. */
    unsetenv ("HOME");
    LONGS_EQUAL(0, dir_find_xdg_dirs (&config_dir, &data_dir, &state_dir,
                                      &cache_dir, &runtime_dir));
    POINTERS_EQUAL(NULL, config_dir);
    POINTERS_EQUAL(NULL, data_dir);
    POINTERS_EQUAL(NULL, state_dir);
    POINTERS_EQUAL(NULL, cache_dir);
    POINTERS_EQUAL(NULL, runtime_dir);

    /* No XDG variables: default directories in $HOME. */
    setenv ("HOME", "/home/test", 1);
    unsetenv ("XDG_CONFIG_HOME");
    unsetenv ("XDG_DATA_HOME");
    unsetenv ("XDG_STATE_HOME");
    unsetenv ("XDG_CACHE_HOME");
    unsetenv ("XDG_RUNTIME_DIR");
    LONGS_EQUAL(1, dir_find_xdg_dirs (&config_dir, &data_dir, &state_dir,
                                      &cache_dir, &runtime_dir));
    STRCMP_EQUAL("/home/test/.config/weechat", config_dir);
    STRCMP_EQUAL("/home/test/.local/share/weechat", data_dir);
    STRCMP_EQUAL("/home/test/.local/state/weechat", state_dir);
    STRCMP_EQUAL("/home/test/.cache/weechat", cache_dir);
    STRCMP_EQUAL("/home/test/.cache/weechat", runtime_dir);
    free (config_dir);
    free (data_dir);
    free (state_dir);
    free (cache_dir);
    free (runtime_dir);

    /* Empty XDG variables: default directories in $HOME. */
    setenv ("XDG_CONFIG_HOME", "", 1);
    setenv ("XDG_DATA_HOME", "", 1);
    setenv ("XDG_STATE_HOME", "", 1);
    setenv ("XDG_CACHE_HOME", "", 1);
    setenv ("XDG_RUNTIME_DIR", "", 1);
    LONGS_EQUAL(1, dir_find_xdg_dirs (&config_dir, &data_dir, &state_dir,
                                      &cache_dir, &runtime_dir));
    STRCMP_EQUAL("/home/test/.config/weechat", config_dir);
    STRCMP_EQUAL("/home/test/.local/share/weechat", data_dir);
    STRCMP_EQUAL("/home/test/.local/state/weechat", state_dir);
    STRCMP_EQUAL("/home/test/.cache/weechat", cache_dir);
    STRCMP_EQUAL("/home/test/.cache/weechat", runtime_dir);
    free (config_dir);
    free (data_dir);
    free (state_dir);
    free (cache_dir);
    free (runtime_dir);

    /* XDG variables. */
    setenv ("XDG_CONFIG_HOME", "/xdg/config", 1);
    setenv ("XDG_DATA_HOME", "/xdg/data", 1);
    setenv ("XDG_STATE_HOME", "/xdg/state", 1);
    setenv ("XDG_CACHE_HOME", "/xdg/cache", 1);
    setenv ("XDG_RUNTIME_DIR", "/xdg/runtime", 1);
    LONGS_EQUAL(1, dir_find_xdg_dirs (&config_dir, &data_dir, &state_dir,
                                      &cache_dir, &runtime_dir));
    STRCMP_EQUAL("/xdg/config/weechat", config_dir);
    STRCMP_EQUAL("/xdg/data/weechat", data_dir);
    STRCMP_EQUAL("/xdg/state/weechat", state_dir);
    STRCMP_EQUAL("/xdg/cache/weechat", cache_dir);
    STRCMP_EQUAL("/xdg/runtime/weechat", runtime_dir);
    free (config_dir);
    free (data_dir);
    free (state_dir);
    free (cache_dir);
    free (runtime_dir);
}

/*
 * Test functions:
 *   dir_find_home_dirs
 */

TEST(CoreDir, FindHomeDirs)
{
    char *path, *path_tmp, *path_legacy, *path_xdg, *path_conf;
    char path_force[64], dir[1024], dir2[1024], dir3[1024], dir4[1024];

    path = data_path ("test_find_home");
    path_tmp = data_path ("test_find_home/tmp");
    string_asprintf (&path_legacy, "%s/.weechat", path);
    string_asprintf (&path_xdg, "%s/.config/weechat", path);
    CHECK(path_legacy);
    CHECK(path_xdg);
    LONGS_EQUAL(1, dir_mkdir_parents (path_tmp, 0700));

    /* Temporary home directory. */
    setenv ("TMPDIR", path_tmp, 1);
    weechat_home_temp = 1;
    weechat_home_force = NULL;
    set_home_dirs (NULL, NULL, NULL, NULL, NULL);
    LONGS_EQUAL(1, dir_find_home_dirs ());
    CHECK(weechat_config_dir);
    snprintf (dir, sizeof (dir), "%s/weechat_temp_", path_tmp);
    LONGS_EQUAL(0, strncmp (weechat_config_dir, dir, strlen (dir)));
    free_home_dirs ();
    weechat_home_temp = 0;

    /* Home forced with command line option "-d". */
    snprintf (path_force, sizeof (path_force), "/c:/d:/s:/ca:/r");
    weechat_home_force = path_force;
    setenv ("WEECHAT_HOME", "/env", 1);
    LONGS_EQUAL(1, dir_find_home_dirs ());
    check_home_dirs ("/c", "/d", "/s", "/ca", "/r");
    free_home_dirs ();
    weechat_home_force = NULL;

    /* Home with environment variable "WEECHAT_HOME". */
    LONGS_EQUAL(1, dir_find_home_dirs ());
    check_home_dirs ("/env", "/env", "/env", "/env", "/env");
    free_home_dirs ();

    setenv ("WEECHAT_HOME", "", 1);

    if (!WEECHAT_HOME[0])
    {
        setenv ("HOME", path, 1);
        unsetenv ("XDG_CONFIG_HOME");
        unsetenv ("XDG_DATA_HOME");
        unsetenv ("XDG_STATE_HOME");
        unsetenv ("XDG_CACHE_HOME");
        unsetenv ("XDG_RUNTIME_DIR");
        snprintf (dir, sizeof (dir), "%s/.local/share/weechat", path);
        snprintf (dir2, sizeof (dir2), "%s/.local/state/weechat", path);
        snprintf (dir3, sizeof (dir3), "%s/.cache/weechat", path);

        /* No config file found: XDG directories. */
        LONGS_EQUAL(1, dir_find_home_dirs ());
        check_home_dirs (path_xdg, dir, dir2, dir3, dir3);
        free_home_dirs ();

        /* Legacy directory "~/.weechat" (with config file). */
        LONGS_EQUAL(1, dir_mkdir (path_legacy, 0700));
        snprintf (dir4, sizeof (dir4), "%s/weechat.conf", path_legacy);
        test_dir_write_file (dir4, "test", 4);
        LONGS_EQUAL(1, dir_find_home_dirs ());
        check_home_dirs (path_legacy, path_legacy, path_legacy, path_legacy,
                         path_legacy);
        free_home_dirs ();

        /* Config file in XDG config directory: XDG directories. */
        LONGS_EQUAL(1, dir_mkdir_parents (path_xdg, 0700));
        string_asprintf (&path_conf, "%s/weechat.conf", path_xdg);
        CHECK(path_conf);
        test_dir_write_file (path_conf, "test", 4);
        LONGS_EQUAL(1, dir_find_home_dirs ());
        check_home_dirs (path_xdg, dir, dir2, dir3, dir3);
        free_home_dirs ();
        free (path_conf);

        /* No $HOME. */
        unsetenv ("HOME");
        LONGS_EQUAL(0, dir_find_home_dirs ());
        check_home_dirs (NULL, NULL, NULL, NULL, NULL);
    }

    dir_rmtree (path);
    free (path);
    free (path_tmp);
    free (path_legacy);
    free (path_xdg);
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
    char *path, *path_sub, *path_file, *path_file_sub;
    struct stat st;

    path = data_path ("test_create_home");
    string_asprintf (&path_sub, "%s/a/b", path);
    string_asprintf (&path_file, "%s/file", path);
    string_asprintf (&path_file_sub, "%s/file/sub", path);
    CHECK(path_sub);
    CHECK(path_file);
    CHECK(path_file_sub);

    /* Create directory and parents, then directory already exists. */
    LONGS_EQUAL(1, dir_create_home_dir (path_sub));
    LONGS_EQUAL(0, stat (path_sub, &st));
    CHECK(S_ISDIR(st.st_mode));
    LONGS_EQUAL(1, dir_create_home_dir (path_sub));

    /* Path is a file, or a parent is a file. */
    test_dir_write_file (path_file, "test", 4);
    LONGS_EQUAL(0, dir_create_home_dir (path_file));
    LONGS_EQUAL(0, dir_create_home_dir (path_file_sub));

    dir_rmtree (path);
    free (path);
    free (path_sub);
    free (path_file);
    free (path_file_sub);
}

/*
 * Test functions:
 *   dir_create_home_dirs
 */

TEST(CoreDir, CreateHomeDirs)
{
    char *path, *path_force, dir[5][1024];
    struct stat st;
    int i;

    path = data_path ("test_create_home_dirs");
    snprintf (dir[0], sizeof (dir[0]), "%s/config", path);
    snprintf (dir[1], sizeof (dir[1]), "%s/data", path);
    snprintf (dir[2], sizeof (dir[2]), "%s/state", path);
    snprintf (dir[3], sizeof (dir[3]), "%s/cache", path);

    /* Trailing separators are removed, runtime dir is the config dir. */
    string_asprintf (&path_force, "%s/:%s//:%s:%s:%s",
                     dir[0], dir[1], dir[2], dir[3], dir[0]);
    CHECK(path_force);
    weechat_home_temp = 0;
    weechat_home_force = path_force;
    set_home_dirs (NULL, NULL, NULL, NULL, NULL);
    dir_create_home_dirs ();
    check_home_dirs (dir[0], dir[1], dir[2], dir[3], dir[0]);
    for (i = 0; i < 4; i++)
    {
        LONGS_EQUAL(0, stat (dir[i], &st));
        CHECK(S_ISDIR(st.st_mode));
    }
    free_home_dirs ();

    dir_rmtree (path);
    free (path);
    free (path_force);
}

/*
 * Test functions:
 *   dir_remove_home_dirs
 */

TEST(CoreDir, RemoveHomeDirs)
{
    char *path, dir[4][1024];
    struct stat st;
    int i;

    path = data_path ("test_remove_home_dirs");
    snprintf (dir[0], sizeof (dir[0]), "%s/config", path);
    snprintf (dir[1], sizeof (dir[1]), "%s/state", path);
    snprintf (dir[2], sizeof (dir[2]), "%s/cache", path);
    snprintf (dir[3], sizeof (dir[3]), "%s/runtime", path);
    for (i = 0; i < 4; i++)
    {
        LONGS_EQUAL(1, dir_mkdir_parents (dir[i], 0700));
    }

    /* Data dir is the config dir. */
    set_home_dirs (dir[0], dir[0], dir[1], dir[2], dir[3]);
    dir_remove_home_dirs ();
    for (i = 0; i < 4; i++)
    {
        LONGS_EQUAL(-1, stat (dir[i], &st));
    }
    LONGS_EQUAL(0, stat (path, &st));
    free_home_dirs ();

    /* All home dirs are the same. */
    LONGS_EQUAL(1, dir_mkdir (dir[0], 0700));
    set_home_dirs (dir[0], dir[0], dir[0], dir[0], dir[0]);
    dir_remove_home_dirs ();
    LONGS_EQUAL(-1, stat (dir[0], &st));
    free_home_dirs ();

    dir_rmtree (path);
    free (path);
}

/*
 * Test functions:
 *   dir_get_string_home_dirs
 */

TEST(CoreDir, GetStringHomeDirs)
{
    char *str;

    set_home_dirs ("/c", "/d", "/s", "/ca", "/r");
    WEE_TEST_STR("/c:/d:/s:/ca:/r", dir_get_string_home_dirs ());
    free_home_dirs ();

    set_home_dirs ("/weechat", "/weechat", "/weechat", "/weechat",
                   "/weechat");
    str = dir_get_string_home_dirs ();
    STRCMP_EQUAL("/weechat:/weechat:/weechat:/weechat:/weechat", str);
    free (str);
    free_home_dirs ();
}

/*
 * Test functions:
 *   dir_exec_on_files
 */

TEST(CoreDir, ExecOnFiles)
{
    struct t_test_dir_exec_data data;
    char *path, filename[1024], cwd[PATH_MAX], path_long[PATH_MAX];
    char name_dir[251], name_file[256];
    const char *files[] = { "f1", ".h1", "sub/f2", "sub/.h2", ".hdir/f3",
                            NULL };
    int i, levels, length;

    path = data_path ("test_exec_on_files");
    snprintf (filename, sizeof (filename), "%s/sub", path);
    LONGS_EQUAL(1, dir_mkdir_parents (filename, 0700));
    snprintf (filename, sizeof (filename), "%s/.hdir", path);
    LONGS_EQUAL(1, dir_mkdir (filename, 0700));
    for (i = 0; files[i]; i++)
    {
        snprintf (filename, sizeof (filename), "%s/%s", path, files[i]);
        test_dir_write_file (filename, "test", 4);
    }

    /* Symbolic link to a directory: not followed, given to the callback. */
    snprintf (filename, sizeof (filename), "%s/link", path);
    LONGS_EQUAL(0, symlink ("sub", filename));

    data.base_length = strlen (path) + 1;
    data.files = hashtable_new (32,
                                WEECHAT_HASHTABLE_STRING,
                                WEECHAT_HASHTABLE_STRING,
                                NULL, NULL);
    CHECK(data.files);

    /* Invalid arguments or directory not found. */
    dir_exec_on_files (NULL, 1, 1, &test_dir_exec_on_files_cb, &data);
    dir_exec_on_files (path, 1, 1, NULL, &data);
    dir_exec_on_files ("/tmp/does/not/exist.xyz", 1, 1,
                       &test_dir_exec_on_files_cb, &data);
    LONGS_EQUAL(0, data.files->items_count);

    /* No recursion, no hidden files. */
    dir_exec_on_files (path, 0, 0, &test_dir_exec_on_files_cb, &data);
    LONGS_EQUAL(2, data.files->items_count);
    CHECK(hashtable_has_key (data.files, "f1"));
    CHECK(hashtable_has_key (data.files, "link"));
    hashtable_remove_all (data.files);

    /* No recursion, hidden files. */
    dir_exec_on_files (path, 0, 1, &test_dir_exec_on_files_cb, &data);
    LONGS_EQUAL(3, data.files->items_count);
    CHECK(hashtable_has_key (data.files, "f1"));
    CHECK(hashtable_has_key (data.files, ".h1"));
    CHECK(hashtable_has_key (data.files, "link"));
    hashtable_remove_all (data.files);

    /* Recursion, no hidden files. */
    dir_exec_on_files (path, 1, 0, &test_dir_exec_on_files_cb, &data);
    LONGS_EQUAL(3, data.files->items_count);
    CHECK(hashtable_has_key (data.files, "f1"));
    CHECK(hashtable_has_key (data.files, "sub/f2"));
    CHECK(hashtable_has_key (data.files, "link"));
    hashtable_remove_all (data.files);

    /* Recursion, hidden files. */
    dir_exec_on_files (path, 1, 1, &test_dir_exec_on_files_cb, &data);
    LONGS_EQUAL(6, data.files->items_count);
    for (i = 0; files[i]; i++)
    {
        CHECK(hashtable_has_key (data.files, files[i]));
    }
    CHECK(hashtable_has_key (data.files, "link"));
    hashtable_remove_all (data.files);

    /*
     * File with a path too long: ignored (directories are created in the
     * current directory, the full path of the file would be too long).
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
    test_dir_write_file (name_file, "test", 4);
    LONGS_EQUAL(0, chdir (cwd));
    dir_exec_on_files (path_long, 0, 0, &test_dir_exec_on_files_cb, &data);
    LONGS_EQUAL(0, data.files->items_count);
    LONGS_EQUAL(0, chdir (path_long));
    LONGS_EQUAL(0, unlink (name_file));
    for (i = 0; i < levels; i++)
    {
        LONGS_EQUAL(0, chdir (".."));
        LONGS_EQUAL(0, rmdir (name_dir));
    }
    LONGS_EQUAL(0, chdir (cwd));

    hashtable_free (data.files);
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
    char *path_plugins, *path_extra, *path_extra_plugins, filename[1024];
    char name_long[512], path_home[1024], path_user[1024], path_user2[1024];
    char path_extra_lib[1024], **old_extensions, *str;
    int old_num_extensions;

    path_plugins = data_path ("test_plugins");
    path_extra = data_path ("test_extra");
    string_asprintf (&path_extra_plugins, "%s/test_plugins", path_extra);
    CHECK(path_extra_plugins);
    LONGS_EQUAL(1, dir_mkdir (path_plugins, 0700));
    LONGS_EQUAL(1, dir_mkdir_parents (path_extra_plugins, 0700));
    snprintf (path_user, sizeof (path_user), "%s/myplug.so", path_plugins);
    test_dir_write_file (path_user, "test", 4);
    snprintf (path_user2, sizeof (path_user2), "%s/myplug.ext", path_plugins);
    test_dir_write_file (path_user2, "test", 4);
    snprintf (filename, sizeof (filename), "%s/empty.so", path_plugins);
    test_dir_write_file (filename, "", 0);
    snprintf (path_extra_lib, sizeof (path_extra_lib),
              "%s/myplug.so", path_extra_plugins);
    test_dir_write_file (path_extra_lib, "test", 4);

    memset (name_long, 'a', sizeof (name_long) - 1);
    name_long[sizeof (name_long) - 1] = '\0';

    unsetenv ("WEECHAT_EXTRA_LIBDIR");

    /* Search with extension. */
    WEE_TEST_STR(path_user,
                 dir_search_full_lib_name_ext ("myplug", ".so",
                                               "test_plugins"));
    WEE_TEST_STR(path_user2,
                 dir_search_full_lib_name_ext ("myplug.ext", ".so",
                                               "test_plugins"));
    WEE_TEST_STR(NULL,
                 dir_search_full_lib_name_ext ("myplug", ".dll",
                                               "test_plugins"));
    WEE_TEST_STR(NULL,
                 dir_search_full_lib_name_ext ("empty", ".so",
                                               "test_plugins"));
    WEE_TEST_STR(NULL,
                 dir_search_full_lib_name_ext ("unknown", ".so",
                                               "test_plugins"));
    WEE_TEST_STR(NULL,
                 dir_search_full_lib_name_ext (name_long, ".so",
                                               "test_plugins"));

    /* Search in extra lib directory first. */
    setenv ("WEECHAT_EXTRA_LIBDIR", path_extra, 1);
    WEE_TEST_STR(path_extra_lib,
                 dir_search_full_lib_name_ext ("myplug", ".so",
                                               "test_plugins"));
    WEE_TEST_STR(path_user2,
                 dir_search_full_lib_name_ext ("myplug.ext", ".so",
                                               "test_plugins"));
    unsetenv ("WEECHAT_EXTRA_LIBDIR");

    /* Full path. */
    WEE_TEST_STR("/path/to/lib.so",
                 dir_search_full_lib_name ("/path/to/lib.so", "test_plugins"));
    snprintf (path_home, sizeof (path_home), "%s/lib.so", getenv ("HOME"));
    WEE_TEST_STR(path_home,
                 dir_search_full_lib_name ("~/lib.so", "test_plugins"));

    /* Search with extensions of option "weechat.plugin.extension". */
    WEE_TEST_STR(path_user,
                 dir_search_full_lib_name ("myplug", "test_plugins"));
    WEE_TEST_STR(path_user2,
                 dir_search_full_lib_name ("myplug.ext", "test_plugins"));
    WEE_TEST_STR("unknown",
                 dir_search_full_lib_name ("unknown", "test_plugins"));

    /* Search without extensions. */
    old_extensions = config_plugin_extensions;
    old_num_extensions = config_num_plugin_extensions;
    config_plugin_extensions = NULL;
    config_num_plugin_extensions = 0;
    WEE_TEST_STR("myplug",
                 dir_search_full_lib_name ("myplug", "test_plugins"));
    WEE_TEST_STR(path_user,
                 dir_search_full_lib_name ("myplug.so", "test_plugins"));
    config_plugin_extensions = old_extensions;
    config_num_plugin_extensions = old_num_extensions;

    dir_rmtree (path_plugins);
    dir_rmtree (path_extra);
    free (path_plugins);
    free (path_extra);
    free (path_extra_plugins);
}

/*
 * Test functions:
 *   dir_create_private_file
 */

TEST(CoreDir, CreatePrivateFile)
{
    char *path, *path_target, *str;
    int rc_symlink;
    mode_t old_umask;
    struct stat st;
    FILE *f;

    /* Invalid filename */
    POINTERS_EQUAL(NULL, dir_create_private_file (NULL));
    POINTERS_EQUAL(NULL, dir_create_private_file (""));
    POINTERS_EQUAL(NULL, dir_create_private_file ("/tmp/does/not/exist.xyz"));

    path = string_eval_path_home ("${weechat_data_dir}/test_private_file.txt",
                                  NULL, NULL, NULL);
    path_target = string_eval_path_home (
        "${weechat_data_dir}/test_private_target.txt", NULL, NULL, NULL);
    unlink (path);
    unlink (path_target);

    /* New file (umask 0 forced, so that default permissions would be 0666) */
    old_umask = umask (0);
    f = dir_create_private_file (path);
    umask (old_umask);
    CHECK(f);
    LONGS_EQUAL(0, fstat (fileno (f), &st));
    LONGS_EQUAL(0600, st.st_mode & 0777);
    LONGS_EQUAL(4, fwrite ("test", 1, 4, f));
    LONGS_EQUAL(0, fclose (f));
    WEE_TEST_STR("test", dir_file_get_content (path));

    /* Existing file with other permissions: replaced by a new file */
    LONGS_EQUAL(0, chmod (path, 0644));
    f = dir_create_private_file (path);
    CHECK(f);
    LONGS_EQUAL(0, fclose (f));
    LONGS_EQUAL(0, stat (path, &st));
    LONGS_EQUAL(0600, st.st_mode & 0777);
    LONGS_EQUAL(0, st.st_size);
    unlink (path);

    /* Symbolic link: replaced by a new file, the target is unchanged */
    test_dir_write_file (path_target, "target", 6);
    rc_symlink = symlink (path_target, path);
    f = dir_create_private_file (path);
    CHECK(f);
    LONGS_EQUAL(0, fclose (f));
    LONGS_EQUAL(0, rc_symlink);
    LONGS_EQUAL(0, lstat (path, &st));
    CHECK(S_ISREG(st.st_mode));
    WEE_TEST_STR("target", dir_file_get_content (path_target));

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
    char *path1, *path2, *content, *content_read1, *content_read2, *str;
    const char *content_small = "line 1\nline 2\nend";
    int length, i, rc, rc2, rc_access, rc_errno;
    mode_t old_umask;
    struct stat st;
    FILE *f;

    /* File not found */
    LONGS_EQUAL(0, dir_file_copy (NULL, NULL));
    LONGS_EQUAL(0, dir_file_copy ("", ""));
    LONGS_EQUAL(0, dir_file_copy ("/tmp/does/not/exist.xyz", "/tmp/test.txt"));

    path1 = string_eval_path_home ("${weechat_data_dir}/test_content_file1.txt",
                                   NULL, NULL, NULL);
    path2 = string_eval_path_home ("${weechat_data_dir}/test_content_file2.txt",
                                   NULL, NULL, NULL);

    /*
     * Source is a directory: refused, the destination file is not created,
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
    WEE_TEST_STR("test", dir_file_get_content (path2));
    unlink (path2);

    /*
     * Error on write (device "/dev/full", if available): error ENOSPC, the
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

    /* Destination is a FIFO without reader: refused (without blocking) */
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
     * Permissions of the source file are kept in a new destination file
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

    /* Source is a FIFO: refused (without blocking) */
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

    /* Small file */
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

    /* Read: file not found, empty file, size multiple of 1024 bytes */
    POINTERS_EQUAL(NULL, dir_file_get_content (NULL));
    POINTERS_EQUAL(NULL, dir_file_get_content ("/tmp/does/not/exist.xyz"));
    test_dir_write_file (path1, "", 0);
    WEE_TEST_STR("", dir_file_get_content (path1));
    content = (char *)malloc (2048 + 1);
    CHECK(content);
    memset (content, 'a', 2048);
    content[2048] = '\0';
    test_dir_write_file (path1, content, 1024);
    content_read1 = dir_file_get_content (path1);
    CHECK(content_read1);
    LONGS_EQUAL(1024, strlen (content_read1));
    free (content_read1);
    test_dir_write_file (path1, content, 2048);
    WEE_TEST_STR(content, dir_file_get_content (path1));
    free (content);
    unlink (path1);

    /* Copy: empty file, size multiple of 65536 bytes */
    test_dir_write_file (path1, "", 0);
    LONGS_EQUAL(1, dir_file_copy (path1, path2));
    WEE_TEST_STR("", dir_file_get_content (path2));
    content = (char *)malloc ((2 * 65536) + 1);
    CHECK(content);
    memset (content, 'a', 2 * 65536);
    content[2 * 65536] = '\0';
    test_dir_write_file (path1, content, 2 * 65536);
    LONGS_EQUAL(1, dir_file_copy (path1, path2));
    WEE_TEST_STR(content, dir_file_get_content (path2));
    free (content);
    unlink (path1);
    unlink (path2);

    /* Bigger file: 26 lines of 5000 bytes */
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
    free (path1);
    free (path2);
}

/*
 * Test functions:
 *   dir_file_compress_gzip
 */

TEST(CoreDir, FileCompressGzip)
{
    char *path, *path_gz, *content, *content_read;
    const char *content_small = "line 1\nline 2\nend";
    int length, size, i;

    path = data_path ("test_compress_gzip.txt");
    path_gz = data_path ("test_compress_gzip.txt.gz");
    unlink (path_gz);

    /* Invalid arguments. */
    LONGS_EQUAL(0, dir_file_compress_gzip (NULL, path_gz, 1));
    LONGS_EQUAL(0, dir_file_compress_gzip (path, NULL, 1));
    LONGS_EQUAL(0, dir_file_compress_gzip (path, path_gz, 0));
    LONGS_EQUAL(0, dir_file_compress_gzip (path, path_gz, 10));

    /* Input file not found. */
    LONGS_EQUAL(0, dir_file_compress_gzip ("/tmp/does/not/exist.xyz",
                                           path_gz, 1));
    LONGS_EQUAL(0, access (path_gz, F_OK) == 0);

    /* Empty file. */
    test_dir_write_file (path, "", 0);
    LONGS_EQUAL(1, dir_file_compress_gzip (path, path_gz, 9));
    content_read = test_dir_read_gzip (path_gz, &size);
    STRCMP_EQUAL("", content_read);
    LONGS_EQUAL(0, size);
    free (content_read);

    /* Output file already exists: not overwritten. */
    test_dir_write_file (path, content_small, strlen (content_small));
    LONGS_EQUAL(0, dir_file_compress_gzip (path, path_gz, 9));
    content_read = test_dir_read_gzip (path_gz, &size);
    STRCMP_EQUAL("", content_read);
    free (content_read);
    unlink (path_gz);

    /* Small file. */
    LONGS_EQUAL(1, dir_file_compress_gzip (path, path_gz, 9));
    content_read = test_dir_read_gzip (path_gz, &size);
    STRCMP_EQUAL(content_small, content_read);
    free (content_read);
    unlink (path_gz);

    /* File bigger than the buffer (256 KB). */
    length = (300 * 1024) + 7;
    content = (char *)malloc (length + 1);
    CHECK(content);
    for (i = 0; i < length; i++)
    {
        content[i] = 'a' + (i % 26);
    }
    content[length] = '\0';
    test_dir_write_file (path, content, length);
    LONGS_EQUAL(1, dir_file_compress_gzip (path, path_gz, 1));
    content_read = test_dir_read_gzip (path_gz, &size);
    LONGS_EQUAL(length, size);
    STRCMP_EQUAL(content, content_read);
    free (content_read);
    unlink (path_gz);
    free (content);

    unlink (path);
    free (path);
    free (path_gz);
}

/*
 * Test functions:
 *   dir_file_compress_zstd
 */

TEST(CoreDir, FileCompressZstd)
{
#ifdef HAVE_ZSTD
    char *path, *path_zst, *content, *content_read;
    const char *content_small = "line 1\nline 2\nend";
    int length, size, i;

    path = data_path ("test_compress_zstd.txt");
    path_zst = data_path ("test_compress_zstd.txt.zst");
    unlink (path_zst);

    /* Invalid arguments. */
    LONGS_EQUAL(0, dir_file_compress_zstd (NULL, path_zst, 1));
    LONGS_EQUAL(0, dir_file_compress_zstd (path, NULL, 1));
    LONGS_EQUAL(0, dir_file_compress_zstd (path, path_zst, 0));
    LONGS_EQUAL(0, dir_file_compress_zstd (path, path_zst, 20));

    /* Input file not found. */
    LONGS_EQUAL(0, dir_file_compress_zstd ("/tmp/does/not/exist.xyz",
                                           path_zst, 1));
    LONGS_EQUAL(0, access (path_zst, F_OK) == 0);

    /* Empty file. */
    test_dir_write_file (path, "", 0);
    LONGS_EQUAL(1, dir_file_compress_zstd (path, path_zst, 19));
    content_read = test_dir_read_zstd (path_zst, &size);
    STRCMP_EQUAL("", content_read);
    LONGS_EQUAL(0, size);
    free (content_read);

    /* Output file already exists: not overwritten. */
    test_dir_write_file (path, content_small, strlen (content_small));
    LONGS_EQUAL(0, dir_file_compress_zstd (path, path_zst, 19));
    content_read = test_dir_read_zstd (path_zst, &size);
    STRCMP_EQUAL("", content_read);
    free (content_read);
    unlink (path_zst);

    /* Small file. */
    LONGS_EQUAL(1, dir_file_compress_zstd (path, path_zst, 19));
    content_read = test_dir_read_zstd (path_zst, &size);
    STRCMP_EQUAL(content_small, content_read);
    free (content_read);
    unlink (path_zst);

    /* File bigger than the input buffer, with size multiple of buffer. */
    length = ZSTD_CStreamInSize () * 2;
    content = (char *)malloc (length + 1);
    CHECK(content);
    for (i = 0; i < length; i++)
    {
        content[i] = 'a' + (i % 26);
    }
    content[length] = '\0';
    test_dir_write_file (path, content, length);
    LONGS_EQUAL(1, dir_file_compress_zstd (path, path_zst, 1));
    content_read = test_dir_read_zstd (path_zst, &size);
    LONGS_EQUAL(length, size);
    STRCMP_EQUAL(content, content_read);
    free (content_read);
    unlink (path_zst);

    /* File bigger than the input buffer. */
    test_dir_write_file (path, content, length - 7);
    LONGS_EQUAL(1, dir_file_compress_zstd (path, path_zst, 1));
    content_read = test_dir_read_zstd (path_zst, &size);
    LONGS_EQUAL(length - 7, size);
    MEMCMP_EQUAL(content, content_read, length - 7);
    free (content_read);
    unlink (path_zst);
    free (content);

    unlink (path);
    free (path);
    free (path_zst);
#else
    LONGS_EQUAL(0, dir_file_compress_zstd ("test.txt", "test.txt.zst", 1));
#endif /* HAVE_ZSTD */
}

/*
 * Test functions:
 *   dir_file_compress
 */

TEST(CoreDir, FileCompress)
{
    char *path, *path_out, *content_read;
    const char *content_small = "line 1\nline 2\nend";
    int size;

    path = data_path ("test_compress.txt");
    path_out = data_path ("test_compress.txt.out");
    unlink (path_out);
    test_dir_write_file (path, content_small, strlen (content_small));

    /* Invalid arguments. */
    LONGS_EQUAL(0, dir_file_compress (path, path_out, NULL, 50));
    LONGS_EQUAL(0, dir_file_compress (path, path_out, "gzip", 0));
    LONGS_EQUAL(0, dir_file_compress (path, path_out, "gzip", 101));
    LONGS_EQUAL(0, dir_file_compress (path, path_out, "xz", 50));
    LONGS_EQUAL(0, access (path_out, F_OK) == 0);

    /* gzip */
    LONGS_EQUAL(1, dir_file_compress (path, path_out, "gzip", 1));
    content_read = test_dir_read_gzip (path_out, &size);
    STRCMP_EQUAL(content_small, content_read);
    free (content_read);
    unlink (path_out);
    LONGS_EQUAL(1, dir_file_compress (path, path_out, "gzip", 100));
    content_read = test_dir_read_gzip (path_out, &size);
    STRCMP_EQUAL(content_small, content_read);
    free (content_read);
    unlink (path_out);

    /* zstd */
#ifdef HAVE_ZSTD
    LONGS_EQUAL(1, dir_file_compress (path, path_out, "zstd", 1));
    content_read = test_dir_read_zstd (path_out, &size);
    STRCMP_EQUAL(content_small, content_read);
    free (content_read);
    unlink (path_out);
    LONGS_EQUAL(1, dir_file_compress (path, path_out, "zstd", 100));
    content_read = test_dir_read_zstd (path_out, &size);
    STRCMP_EQUAL(content_small, content_read);
    free (content_read);
    unlink (path_out);
#else
    LONGS_EQUAL(0, dir_file_compress (path, path_out, "zstd", 50));
#endif /* HAVE_ZSTD */

    unlink (path);
    free (path);
    free (path_out);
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

    /* File not found */
    LONGS_EQUAL(2, dir_file_compare (NULL, NULL));
    LONGS_EQUAL(2, dir_file_compare ("", ""));
    LONGS_EQUAL(2, dir_file_compare ("/tmp/does/not/exist1.xyz", "/tmp/does/not/exist2.xyz"));

    path1 = string_eval_path_home ("${weechat_data_dir}/test_compare_file1.txt",
                                   NULL, NULL, NULL);
    path2 = string_eval_path_home ("${weechat_data_dir}/test_compare_file2.txt",
                                   NULL, NULL, NULL);

    /*
     * One file is a FIFO: refused (without blocking), even if the other file
     * is empty (same size)
     */
    test_dir_write_file (path1, "", 0);
    LONGS_EQUAL(0, mkfifo (path2, 0600));
    rc = dir_file_compare (path1, path2);
    rc2 = dir_file_compare (path2, path1);
    unlink (path2);
    LONGS_EQUAL(2, rc);
    LONGS_EQUAL(2, rc2);

    /* One file is a directory: refused */
    LONGS_EQUAL(0, mkdir (path2, 0700));
    rc = dir_file_compare (path1, path2);
    rc2 = dir_file_compare (path2, path1);
    rmdir (path2);
    LONGS_EQUAL(2, rc);
    LONGS_EQUAL(2, rc2);

    /* Empty files */
    test_dir_write_file (path1, "", 0);
    test_dir_write_file (path2, "", 0);
    LONGS_EQUAL(0, dir_file_compare (path1, path2));

    /* Files with a size multiple of 4096 bytes */
    content = (char *)malloc (2 * 4096);
    CHECK(content);
    memset (content, 'a', 2 * 4096);
    test_dir_write_file (path1, content, 2 * 4096);
    test_dir_write_file (path2, content, 2 * 4096);
    LONGS_EQUAL(0, dir_file_compare (path1, path2));
    content[(2 * 4096) - 1] = 'b';
    test_dir_write_file (path2, content, 2 * 4096);
    LONGS_EQUAL(1, dir_file_compare (path1, path2));
    free (content);

    /* Small file */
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

    /* Bigger file: 26 lines of 5000 bytes + 1 byte */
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
    free (content);
    free (path1);
    free (path2);
}
