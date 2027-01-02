/*
 * SPDX-FileCopyrightText: 2017-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test scripting API */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#ifndef HAVE_CONFIG_H
#define HAVE_CONFIG_H
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "src/core/weechat.h"
#include "src/core/core-dir.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hdata.h"
#include "src/core/core-string.h"
#include "src/core/core-hook.h"
#include "src/core/core-util.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-chat.h"
#include "src/plugins/plugin.h"
}

struct t_hook *api_hook_print = NULL;
int api_tests_ok = 0;
int api_tests_errors = 0;
int api_tests_count = 0;
int api_tests_end = 0;
int api_tests_other = 0;

/*
 * Create a TCP socket bound to a free port on 127.0.0.1 (listening on it if
 * "listening" is 1), and set the port in environment variable "env_var".
 *
 * Return the socket, -1 if error.
 */

int
test_scripts_create_socket (int listening, const char *env_var)
{
    struct sockaddr_in addr;
    socklen_t length;
    char str_port[16];
    int sock;

    sock = socket (AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
        return -1;
    memset (&addr, 0, sizeof (addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    addr.sin_port = 0;
    length = sizeof (addr);
    if ((bind (sock, (struct sockaddr *)&addr, sizeof (addr)) < 0)
        || (listening && (listen (sock, 16) < 0))
        || (getsockname (sock, (struct sockaddr *)&addr, &length) < 0))
    {
        close (sock);
        return -1;
    }
    snprintf (str_port, sizeof (str_port), "%d", ntohs (addr.sin_port));
    setenv (env_var, str_port, 1);

    return sock;
}

/*
 * Write content in a file.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
test_scripts_write_file (const char *path, const char *content)
{
    FILE *file;
    int rc;

    file = fopen (path, "w");
    if (!file)
        return 0;
    rc = (fputs (content, file) >= 0);
    if (fclose (file) != 0)
        rc = 0;

    return rc;
}

/*
 * Run the main loop (timers, file descriptors and processes) until all the
 * tests are done (some tests are in callbacks of hooks called later, like
 * hook_process), or until timeout (in milliseconds) is reached.
 */

void
test_scripts_wait_tests (int timeout)
{
    struct timeval time_start, time_now;

    gettimeofday (&time_start, NULL);
    while (api_tests_ok + api_tests_errors < api_tests_count)
    {
        hook_timer_exec ();
        /*
         * Stop now if the last tests were done in a timer callback:
         * hook_fd_exec would wait in poll() until the next timer.
         */
        if (api_tests_ok + api_tests_errors >= api_tests_count)
            break;
        hook_fd_exec ();
        hook_process_exec ();
        gettimeofday (&time_now, NULL);
        if (util_timeval_diff (&time_start, &time_now) >= (long long)timeout * 1000)
            break;
    }
}

/*
 * Check if a script is loaded.
 *
 * Return:
 *   1: script is loaded
 *   0: script is not loaded
 */

int
test_scripts_is_loaded (const char *language, const char *name)
{
    struct t_hdata *hdata;
    char str_hdata[128], str_search[256];

    snprintf (str_hdata, sizeof (str_hdata), "%s_script", language);
    hdata = hook_hdata_get (NULL, str_hdata);
    if (!hdata)
        return 0;
    snprintf (str_search, sizeof (str_search),
              "${%s_script.name} == %s", language, name);
    return (hdata_search (hdata, hdata_get_list (hdata, "scripts"),
                          str_search, NULL, NULL, NULL, 1) != NULL) ? 1 : 0;
}

/*
 * Run the timers until the script is unloaded, or until timeout (in
 * milliseconds) is reached.
 */

void
test_scripts_wait_unload (const char *language, const char *name, int timeout)
{
    struct timeval time_start, time_now;

    gettimeofday (&time_start, NULL);
    while (test_scripts_is_loaded (language, name))
    {
        hook_timer_exec ();
        gettimeofday (&time_now, NULL);
        if (util_timeval_diff (&time_start, &time_now) >= (long long)timeout * 1000)
            break;
    }
}

/*
 * Callback for info_hashtable "test_null_value": return a hashtable with a
 * NULL value.
 */

struct t_hashtable *
test_scripts_info_hashtable_null_value_cb (const void *pointer, void *data,
                                           const char *info_name,
                                           struct t_hashtable *hashtable)
{
    struct t_hashtable *result;

    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) info_name;
    (void) hashtable;

    result = hashtable_new (8,
                            WEECHAT_HASHTABLE_STRING,
                            WEECHAT_HASHTABLE_STRING,
                            NULL, NULL);
    if (result)
    {
        hashtable_set (result, "key1", "value1");
        hashtable_set (result, "key2", NULL);
    }

    return result;
}

/*
 * Run the timers until the file is removed, or until timeout (in milliseconds)
 * is reached.
 */

void
test_scripts_wait_file_removed (const char *path, int timeout)
{
    struct timeval time_start, time_now;

    gettimeofday (&time_start, NULL);
    while (access (path, F_OK) == 0)
    {
        hook_timer_exec ();
        gettimeofday (&time_now, NULL);
        if (util_timeval_diff (&time_start, &time_now) >= (long long)timeout * 1000)
            break;
    }
}

/*
 * Write code of a script in a file, load it (messages displayed are recorded)
 * and remove the file.
 */

void
test_scripts_load_code (const char *language, const char *filename,
                        const char *code)
{
    char *path, str_command[PATH_MAX + 128];

    path = string_eval_path_home ("${weechat_data_dir}", NULL, NULL, NULL);
    CHECK(path);
    snprintf (str_command, sizeof (str_command),
              "/%s load %s/%s", language, path, filename);
    free (path);
    path = strstr (str_command, " load ") + 6;
    LONGS_EQUAL(1, test_scripts_write_file (path, code));
    record_start ();
    run_cmd_quiet (str_command);
    record_stop ();
    unlink (path);
}

TEST_GROUP(Scripts)
{
    /*
     * Callback for any message displayed by WeeChat or a plugin.
     */

    static int
    test_print_cb (const void *pointer, void *data, struct t_gui_buffer *buffer,
                   time_t date, int date_usec, int tags_count, const char **tags,
                   int displayed, int highlight,
                   const char *prefix, const char *message)
    {
        const char *pos;
        char *error;
        int value;

        /* Make C++ compiler happy. */
        (void) pointer;
        (void) data;
        (void) buffer;
        (void) date;
        (void) date_usec;
        (void) tags_count;
        (void) tags;
        (void) displayed;
        (void) highlight;
        (void) prefix;

        if (message)
        {
            pos = strstr (message, "> TESTS: ");
            if (pos)
            {
                error = NULL;
                value = (int)strtol (pos + 9, &error, 10);
                if (error && !error[0])
                    api_tests_count = value;
            }
            else if (strstr (message, "TEST OK"))
                api_tests_ok++;
            else if (strstr (message, "ERROR"))
                api_tests_errors++;
            else if (strstr (message, "TESTS END"))
                api_tests_end++;
            else if ((message[0] != '>') && (message[0] != ' ')
                     && (strncmp (message, "## ", 3) != 0))
            {
                api_tests_other++;
            }
        }

        return WEECHAT_RC_OK;
    }

    void setup()
    {
        api_hook_print = hook_print (NULL,  /* plugin */
                                     NULL,  /* buffer */
                                     NULL,  /* tags */
                                     NULL,  /* message */
                                     1,     /* strip colors */
                                     &test_print_cb,
                                     NULL,
                                     NULL);
    }

    void teardown()
    {
        unhook (api_hook_print);
    }
};

/*
 * Tests scripting API.
 */

#if defined(HAVE_PYTHON) && defined(HAVE_SCRIPT)
TEST(Scripts, API)
{
    char path_testapigen[PATH_MAX], path_testapi[PATH_MAX];
    char *path_testapi_output_dir, *path_testapi_dir;
    int sock_listen, sock_refused, fd_pipe[2];
    char str_fd[16];
    char str_command[(PATH_MAX * 2) + 128];
    char str_condition[128], str_error[128];
    struct timeval time_start, time_end;
    long long diff;
    const char *ptr_test_scripts_dir;
    const char *languages[][2] = {
#ifdef HAVE_PYTHON
        { "python",     "py"  },
#endif
#ifdef HAVE_PERL
        { "perl",       "pl"  },
#endif
#ifdef HAVE_RUBY
        { "ruby",       "rb"  },
#endif
#ifdef HAVE_LUA
        { "lua",        "lua" },
#endif
#ifdef HAVE_TCL
        { "tcl",        "tcl" },
#endif
#ifdef HAVE_GUILE
        { "guile",      "scm" },
#endif
#ifdef HAVE_JAVASCRIPT
        { "javascript", "js"  },
#endif
#ifdef HAVE_PHP
        { "php",        "php" },
#endif
        { NULL,         NULL  }
    };
    int i, turnoff_memleak;
    struct t_hdata *hdata;
    void *plugins;

    printf ("...\n");

    ptr_test_scripts_dir = getenv ("WEECHAT_TESTS_SCRIPTS_DIR");
    if (!ptr_test_scripts_dir)
        ptr_test_scripts_dir = "./scripts/python";

    /* Build paths for scripting API tests. */
    snprintf (path_testapigen, sizeof (path_testapigen),
              "%s%s%s",
              ptr_test_scripts_dir,
              DIR_SEPARATOR,
              "testapigen.py");
    snprintf (path_testapi, sizeof (path_testapi),
              "%s%s%s",
              ptr_test_scripts_dir,
              DIR_SEPARATOR,
              "testapi.py");
    path_testapi_output_dir = string_eval_path_home (
        "${weechat_data_dir}/testapi",
        NULL, NULL, NULL);
    CHECK(path_testapi_output_dir);
    path_testapi_dir = string_eval_path_home (
        "${weechat_data_dir}/testapi_dir",
        NULL, NULL, NULL);
    CHECK(path_testapi_dir);

    /*
     * Ports used to test hook_connect: one with a listening socket
     * (connection OK), one free (connection refused): the socket is closed
     * right away, because a connection to a socket bound but not listening is
     * not refused on all systems (on macOS, the connection attempt is dropped
     * and the client waits until timeout).
     */
    sock_listen = test_scripts_create_socket (1, "WEECHAT_TESTS_CONNECT_PORT");
    CHECK(sock_listen >= 0);
    sock_refused = test_scripts_create_socket (0, "WEECHAT_TESTS_CONNECT_PORT_REFUSED");
    CHECK(sock_refused >= 0);
    close (sock_refused);

    /*
     * Pipe used to test hook_fd: data is written in the pipe (and never read),
     * so that the read end is always ready for reading.
     */
    LONGS_EQUAL(0, pipe (fd_pipe));
    LONGS_EQUAL(1, write (fd_pipe[1], "x", 1));
    snprintf (str_fd, sizeof (str_fd), "%d", fd_pipe[0]);
    setenv ("WEECHAT_TESTS_FD", str_fd, 1);

    api_tests_ok = 0;
    api_tests_errors = 0;

    /* Load generator script. */
    snprintf (str_command, sizeof (str_command),
              "/script load %s", path_testapigen);
    run_cmd (str_command);

    /* Generate scripts to test API. */
    snprintf (str_command, sizeof (str_command),
              "/testapigen %s %s",
              path_testapi,
              path_testapi_output_dir);
    run_cmd (str_command);

    /* Check that there was no errors in script generation. */
    LONGS_EQUAL(0, api_tests_errors);

    /* Unload generator script. */
    snprintf (str_command, sizeof (str_command),
              "/script unload testapigen.py");
    run_cmd (str_command);

    hdata = hook_hdata_get (NULL, "plugin");
    plugins = hdata_get_list (hdata, "weechat_plugins");

    /* Test the scripting API. */
    for (i = 0; languages[i][0]; i++)
    {
        /* Test if the plugin is loaded. */
        snprintf (str_condition, sizeof (str_condition),
                  "${plugin.name} == %s",
                  languages[i][0]);
        if (!hdata_search (hdata, plugins, str_condition, NULL, NULL, NULL, 1))
        {
            /* Plugin not loaded */
            snprintf (str_error, sizeof (str_error),
                      "Plugin \"%s\" is not loaded",
                      languages[i][0]);
            FAIL(str_error);
        }

        /*
         * TODO: fix memory leaks in javascript plugin
         * and keep memory leak detection enabled.
         */
        turnoff_memleak = (strcmp (languages[i][0], "javascript") == 0);

        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();

        api_tests_ok = 0;
        api_tests_errors = 0;
        api_tests_count = 0;
        api_tests_end = 0;
        api_tests_other = 0;

        /* Remove directories created by previous tests. */
        dir_rmtree (path_testapi_dir);

        /* Load script (run tests). */
        snprintf (str_command, sizeof (str_command),
                  "/script load -q %s/weechat_testapi.%s",
                  path_testapi_output_dir,
                  languages[i][1]);
        run_cmd (str_command);

        /* Get date/time before running tests. */
        gettimeofday (&time_start, NULL);

        /* Run tests. */
        snprintf (str_command, sizeof (str_command),
                  "/weechat_testapi.%s",
                  languages[i][1]);
        run_cmd (str_command);

        /* Wait for tests run in callbacks of hooks (like hook_process). */
        test_scripts_wait_tests (10000);

        /* Compute elapsed time. */
        gettimeofday (&time_end, NULL);
        diff = util_timeval_diff (&time_start, &time_end);

        /* Display results. */
        printf ("\n");
        printf (">>> Tests %s: %d tests, %d OK, %d errors, "
                "%d unexpected messages, %lld ms\n",
                languages[i][0],
                api_tests_count,
                api_tests_ok,
                api_tests_errors,
                api_tests_other,
                diff / 1000);
        printf ("\n");

        /* Unload script. */
        snprintf (str_command, sizeof (str_command),
                  "/script unload -q weechat_testapi.%s",
                  languages[i][1]);
        run_cmd (str_command);

        /*
         * Enable memory leak detection again before checks:
         * a failed check exits the test immediately.
         */
        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();

        /* Check that tests were found in script. */
        CHECK(api_tests_count > 0);

        /* Check that all tests are OK. */
        LONGS_EQUAL(api_tests_count, api_tests_ok);

        /* Check that there was no errors. */
        LONGS_EQUAL(0, api_tests_errors);

        /* Check that end of script was reached (no syntax error). */
        LONGS_EQUAL(1, api_tests_end);

        /*
         * Check that there was no warning/error from plugin
         * (if everything is OK, there are 2 messages when the script is loaded
         * and 2 messages when it is unloaded, so total is 4).
         */
        LONGS_EQUAL(0, api_tests_other);
    }

    dir_rmtree (path_testapi_dir);

    close (sock_listen);
    unsetenv ("WEECHAT_TESTS_CONNECT_PORT");
    unsetenv ("WEECHAT_TESTS_CONNECT_PORT_REFUSED");
    close (fd_pipe[0]);
    close (fd_pipe[1]);
    unsetenv ("WEECHAT_TESTS_FD");

    free (path_testapi_output_dir);
    free (path_testapi_dir);

    printf ("TEST(Scripts, API)");
}
#endif /* defined(HAVE_PYTHON) && defined(HAVE_SCRIPT) */

/*
 * Tests load of scripts by a script during its initialization: the outer
 * script loads a script with an error, then a valid script, and must still
 * be able to call the API after each load.
 */

TEST(Scripts, NestedLoad)
{
    /*
     * Language, extension, code of outer script (the two "%s" are replaced
     * by the directory with scripts), code of script with an error, code of
     * valid script.
     */
    const char *languages[][5] = {
#ifdef HAVE_PYTHON
        { "python", "py",
          "import weechat\n"
          "weechat.register('nested_outer', 'me', '0.1', 'GPL3', '', '', '')\n"
          "weechat.command('', '/python load %s/nested_bad.py')\n"
          "weechat.prnt('', 'nested: after bad')\n"
          "weechat.command('', '/python load %s/nested_good.py')\n"
          "weechat.prnt('', 'nested: after good')\n",
          "this is ( not python\n",
          "import weechat\n"
          "weechat.register('nested_good', 'me', '0.1', 'GPL3', '', '', '')\n" },
#endif
#ifdef HAVE_PERL
        { "perl", "pl",
          "weechat::register('nested_outer', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat::command('', '/perl load %s/nested_bad.pl');\n"
          "weechat::print('', 'nested: after bad');\n"
          "weechat::command('', '/perl load %s/nested_good.pl');\n"
          "weechat::print('', 'nested: after good');\n",
          "this is ( not perl\n",
          "weechat::register('nested_good', 'me', '0.1', 'GPL3', '', '', '');\n" },
#endif
#ifdef HAVE_RUBY
        { "ruby", "rb",
          "def weechat_init\n"
          "  Weechat.register('nested_outer', 'me', '0.1', 'GPL3', '', '', '')\n"
          "  Weechat.command('', '/ruby load %s/nested_bad.rb')\n"
          "  Weechat.print('', 'nested: after bad')\n"
          "  Weechat.command('', '/ruby load %s/nested_good.rb')\n"
          "  Weechat.print('', 'nested: after good')\n"
          "  return Weechat::WEECHAT_RC_OK\n"
          "end\n",
          "def (\n",
          "def weechat_init\n"
          "  Weechat.register('nested_good', 'me', '0.1', 'GPL3', '', '', '')\n"
          "  return Weechat::WEECHAT_RC_OK\n"
          "end\n" },
#endif
#ifdef HAVE_LUA
        { "lua", "lua",
          "weechat.register('nested_outer', 'me', '0.1', 'GPL3', '', '', '')\n"
          "weechat.command('', '/lua load %s/nested_bad.lua')\n"
          "weechat.print('', 'nested: after bad')\n"
          "weechat.command('', '/lua load %s/nested_good.lua')\n"
          "weechat.print('', 'nested: after good')\n",
          "this is ( not lua\n",
          "weechat.register('nested_good', 'me', '0.1', 'GPL3', '', '', '')\n" },
#endif
#ifdef HAVE_TCL
        { "tcl", "tcl",
          "weechat::register nested_outer me 0.1 GPL3 {} {} {}\n"
          "weechat::command {} {/tcl load %s/nested_bad.tcl}\n"
          "weechat::print {} {nested: after bad}\n"
          "weechat::command {} {/tcl load %s/nested_good.tcl}\n"
          "weechat::print {} {nested: after good}\n",
          "this is { not tcl\n",
          "weechat::register nested_good me 0.1 GPL3 {} {} {}\n" },
#endif
#ifdef HAVE_GUILE
        { "guile", "scm",
          "(weechat:register \"nested_outer\" \"me\" \"0.1\" \"GPL3\" \"\" \"\" \"\")\n"
          "(weechat:command \"\" \"/guile load %s/nested_bad.scm\")\n"
          "(weechat:print \"\" \"nested: after bad\")\n"
          "(weechat:command \"\" \"/guile load %s/nested_good.scm\")\n"
          "(weechat:print \"\" \"nested: after good\")\n",
          "(this is not ( scheme\n",
          "(weechat:register \"nested_good\" \"me\" \"0.1\" \"GPL3\" \"\" \"\" \"\")\n" },
#endif
#ifdef HAVE_JAVASCRIPT
        { "javascript", "js",
          "weechat.register('nested_outer', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat.command('', '/javascript load %s/nested_bad.js');\n"
          "weechat.print('', 'nested: after bad');\n"
          "weechat.command('', '/javascript load %s/nested_good.js');\n"
          "weechat.print('', 'nested: after good');\n",
          "this is ( not javascript\n",
          "weechat.register('nested_good', 'me', '0.1', 'GPL3', '', '', '');\n" },
#endif
#ifdef HAVE_PHP
        { "php", "php",
          "<?php\n"
          "weechat_register('nested_outer', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat_command('', '/php load %s/nested_bad.php');\n"
          "weechat_print('', 'nested: after bad');\n"
          "weechat_command('', '/php load %s/nested_good.php');\n"
          "weechat_print('', 'nested: after good');\n",
          "<?php\nthis is ( not php\n",
          "<?php\n"
          "weechat_register('nested_good', 'me', '0.1', 'GPL3', '', '', '');\n" },
#endif
        { NULL, NULL, NULL, NULL, NULL }
    };
    char *path_dir, path[PATH_MAX], content[(PATH_MAX * 2) + 1024];
    char str_hdata[128], str_command[PATH_MAX + 128];
    struct t_hdata *hdata;
    void *scripts;
    int i, turnoff_memleak, outer_loaded, good_loaded;

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_nested_load",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));

    for (i = 0; languages[i][0]; i++)
    {
        /* Write the scripts. */
        snprintf (content, sizeof (content), languages[i][2],
                  path_dir, path_dir);
        snprintf (path, sizeof (path), "%s/nested_outer.%s",
                  path_dir, languages[i][1]);
        LONGS_EQUAL(1, test_scripts_write_file (path, content));
        snprintf (path, sizeof (path), "%s/nested_bad.%s",
                  path_dir, languages[i][1]);
        LONGS_EQUAL(1, test_scripts_write_file (path, languages[i][3]));
        snprintf (path, sizeof (path), "%s/nested_good.%s",
                  path_dir, languages[i][1]);
        LONGS_EQUAL(1, test_scripts_write_file (path, languages[i][4]));

        /*
         * TODO: fix memory leaks in javascript plugin
         * and keep memory leak detection enabled.
         */
        turnoff_memleak = (strcmp (languages[i][0], "javascript") == 0);

        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();

        /* Load the outer script, which loads the two other scripts. */
        record_start ();
        snprintf (str_command, sizeof (str_command),
                  "/%s load %s/nested_outer.%s",
                  languages[i][0], path_dir, languages[i][1]);
        run_cmd (str_command);
        record_stop ();

        /* Check which scripts are loaded. */
        snprintf (str_hdata, sizeof (str_hdata),
                  "%s_script", languages[i][0]);
        hdata = hook_hdata_get (NULL, str_hdata);
        scripts = hdata_get_list (hdata, "scripts");
        snprintf (str_command, sizeof (str_command),
                  "${%s_script.name} == nested_outer", languages[i][0]);
        outer_loaded = (hdata_search (hdata, scripts, str_command,
                                      NULL, NULL, NULL, 1) != NULL);
        snprintf (str_command, sizeof (str_command),
                  "${%s_script.name} == nested_good", languages[i][0]);
        good_loaded = (hdata_search (hdata, scripts, str_command,
                                     NULL, NULL, NULL, 1) != NULL);

        /* Unload the scripts. */
        snprintf (str_command, sizeof (str_command),
                  "/%s unload nested_outer", languages[i][0]);
        run_cmd_quiet (str_command);
        snprintf (str_command, sizeof (str_command),
                  "/%s unload nested_good", languages[i][0]);
        run_cmd_quiet (str_command);

        /*
         * Enable memory leak detection again before checks:
         * a failed check exits the test immediately.
         */
        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();

        /* The outer script can still call the API after each load. */
        RECORD_CHECK_MSG("core.weechat", "", "nested: after bad", NULL);
        RECORD_CHECK_MSG("core.weechat", "", "nested: after good", NULL);

        /* The outer script and the valid script are both registered. */
        CHECK(outer_loaded);
        CHECK(good_loaded);
    }

    dir_rmtree (path_dir);
    free (path_dir);
}

/*
 * Tests load of a script which is registered, creates a buffer and then fails:
 * the script is removed, and the close callback of its buffer is called before
 * the interpreter is deleted.
 */

TEST(Scripts, LoadErrorCloseBuffer)
{
    /* Language, extension, code of script. */
    const char *languages[][3] = {
#ifdef HAVE_PYTHON
        { "python", "py",
          "import weechat\n"
          "def close_cb(data, buffer):\n"
          "    weechat.prnt('', 'load_error: close')\n"
          "    return weechat.WEECHAT_RC_OK\n"
          "weechat.register('load_error', 'me', '0.1', 'GPL3', '', '', '')\n"
          "weechat.buffer_new('load_error', '', '', 'close_cb', '')\n"
          "raise Exception('error')\n" },
#endif
#ifdef HAVE_LUA
        { "lua", "lua",
          "function close_cb(data, buffer)\n"
          "  weechat.print('', 'load_error: close')\n"
          "  return weechat.WEECHAT_RC_OK\n"
          "end\n"
          "weechat.register('load_error', 'me', '0.1', 'GPL3', '', '', '')\n"
          "weechat.buffer_new('load_error', '', '', 'close_cb', '')\n"
          "error('error')\n" },
#endif
#ifdef HAVE_TCL
        { "tcl", "tcl",
          "proc close_cb {data buffer} {\n"
          "  weechat::print {} {load_error: close}\n"
          "  return $::weechat::WEECHAT_RC_OK\n"
          "}\n"
          "weechat::register load_error me 0.1 GPL3 {} {} {}\n"
          "weechat::buffer_new load_error {} {} close_cb {}\n"
          "error error\n" },
#endif
#ifdef HAVE_JAVASCRIPT
        { "javascript", "js",
          "function close_cb(data, buffer) {\n"
          "  weechat.print('', 'load_error: close');\n"
          "  return weechat.WEECHAT_RC_OK;\n"
          "}\n"
          "weechat.register('load_error', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat.buffer_new('load_error', '', '', 'close_cb', '');\n"
          "throw 'error';\n" },
#endif
        { NULL, NULL, NULL }
    };
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128];
    char str_buffer[128];
    int i, turnoff_memleak, loaded;
    struct t_gui_buffer *ptr_buffer;

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_load_error",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));

    for (i = 0; languages[i][0]; i++)
    {
        snprintf (path, sizeof (path), "%s/load_error.%s",
                  path_dir, languages[i][1]);
        LONGS_EQUAL(1, test_scripts_write_file (path, languages[i][2]));

        /*
         * TODO: fix memory leaks in javascript plugin
         * and keep memory leak detection enabled.
         */
        turnoff_memleak = (strcmp (languages[i][0], "javascript") == 0);

        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();

        record_start ();
        snprintf (str_command, sizeof (str_command),
                  "/%s load %s", languages[i][0], path);
        run_cmd_quiet (str_command);
        record_stop ();

        loaded = test_scripts_is_loaded (languages[i][0], "load_error");
        snprintf (str_buffer, sizeof (str_buffer),
                  "%s.load_error", languages[i][0]);
        ptr_buffer = gui_buffer_search_by_full_name (str_buffer);

        /*
         * Enable memory leak detection again before checks:
         * a failed check exits the test immediately.
         */
        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();

        RECORD_CHECK_MSG("core.weechat", "", "load_error: close", NULL);
        LONGS_EQUAL(0, loaded);
        POINTERS_EQUAL(NULL, ptr_buffer);
    }

    dir_rmtree (path_dir);
    free (path_dir);
}

/*
 * Tests unload of a script by itself, in one of its callbacks: the unload is
 * delayed until the callback has returned (unloading the script while its
 * callback is running would crash WeeChat).
 */

TEST(Scripts, UnloadRunning)
{
    /* Language, extension, code of script. */
    const char *languages[][3] = {
#ifdef HAVE_PYTHON
        { "python", "py",
          "import weechat\n"
          "weechat.register('unload_running', 'me', '0.1', 'GPL3', '', '', '')\n"
          "def cmd_cb(data, buffer, args):\n"
          "    weechat.command('', '/python unload unload_running')\n"
          "    weechat.prnt('', 'unload_running: after unload')\n"
          "    return weechat.WEECHAT_RC_OK\n"
          "weechat.hook_command('unload_running_cmd', '', '', '', '', "
          "'cmd_cb', '')\n" },
#endif
#ifdef HAVE_PERL
        { "perl", "pl",
          "weechat::register('unload_running', 'me', '0.1', 'GPL3', '', '', '');\n"
          "sub cmd_cb {\n"
          "    weechat::command('', '/perl unload unload_running');\n"
          "    weechat::print('', 'unload_running: after unload');\n"
          "    return weechat::WEECHAT_RC_OK;\n"
          "}\n"
          "weechat::hook_command('unload_running_cmd', '', '', '', '', "
          "'cmd_cb', '');\n" },
#endif
#ifdef HAVE_RUBY
        { "ruby", "rb",
          "def weechat_init\n"
          "  Weechat.register('unload_running', 'me', '0.1', 'GPL3', '', '', '')\n"
          "  Weechat.hook_command('unload_running_cmd', '', '', '', '', "
          "'cmd_cb', '')\n"
          "  return Weechat::WEECHAT_RC_OK\n"
          "end\n"
          "def cmd_cb(data, buffer, args)\n"
          "  Weechat.command('', '/ruby unload unload_running')\n"
          "  Weechat.print('', 'unload_running: after unload')\n"
          "  return Weechat::WEECHAT_RC_OK\n"
          "end\n" },
#endif
#ifdef HAVE_LUA
        { "lua", "lua",
          "weechat.register('unload_running', 'me', '0.1', 'GPL3', '', '', '')\n"
          "function cmd_cb(data, buffer, args)\n"
          "  weechat.command('', '/lua unload unload_running')\n"
          "  weechat.print('', 'unload_running: after unload')\n"
          "  return weechat.WEECHAT_RC_OK\n"
          "end\n"
          "weechat.hook_command('unload_running_cmd', '', '', '', '', "
          "'cmd_cb', '')\n" },
#endif
#ifdef HAVE_TCL
        { "tcl", "tcl",
          "weechat::register unload_running me 0.1 GPL3 {} {} {}\n"
          "proc cmd_cb {data buffer arguments} {\n"
          "  weechat::command {} {/tcl unload unload_running}\n"
          "  weechat::print {} {unload_running: after unload}\n"
          "  return $::weechat::WEECHAT_RC_OK\n"
          "}\n"
          "weechat::hook_command unload_running_cmd {} {} {} {} cmd_cb {}\n" },
#endif
#ifdef HAVE_GUILE
        { "guile", "scm",
          "(weechat:register \"unload_running\" \"me\" \"0.1\" \"GPL3\" "
          "\"\" \"\" \"\")\n"
          "(define (cmd_cb data buffer args)\n"
          "  (weechat:command \"\" \"/guile unload unload_running\")\n"
          "  (weechat:print \"\" \"unload_running: after unload\")\n"
          "  weechat:WEECHAT_RC_OK)\n"
          "(weechat:hook_command \"unload_running_cmd\" \"\" \"\" \"\" "
          "\"\" \"cmd_cb\" \"\")\n" },
#endif
#ifdef HAVE_JAVASCRIPT
        { "javascript", "js",
          "weechat.register('unload_running', 'me', '0.1', 'GPL3', '', '', '');\n"
          "function cmd_cb(data, buffer, args) {\n"
          "  weechat.command('', '/javascript unload unload_running');\n"
          "  weechat.print('', 'unload_running: after unload');\n"
          "  return weechat.WEECHAT_RC_OK;\n"
          "}\n"
          "weechat.hook_command('unload_running_cmd', '', '', '', '', "
          "'cmd_cb', '');\n" },
#endif
#ifdef HAVE_PHP
        { "php", "php",
          "<?php\n"
          "weechat_register('unload_running', 'me', '0.1', 'GPL3', '', '', '');\n"
          "function cmd_cb($data, $buffer, $args) {\n"
          "  weechat_command('', '/php unload unload_running');\n"
          "  weechat_print('', 'unload_running: after unload');\n"
          "  return WEECHAT_RC_OK;\n"
          "}\n"
          "weechat_hook_command('unload_running_cmd', '', '', '', '', "
          "'cmd_cb', '');\n" },
#endif
        { NULL, NULL, NULL }
    };
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128];
    int i, turnoff_memleak, loaded_after_cmd, loaded_after_timers;

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_unload_running",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));

    for (i = 0; languages[i][0]; i++)
    {
        snprintf (path, sizeof (path), "%s/unload_running.%s",
                  path_dir, languages[i][1]);
        LONGS_EQUAL(1, test_scripts_write_file (path, languages[i][2]));

        /*
         * TODO: fix memory leaks in javascript plugin
         * and keep memory leak detection enabled.
         */
        turnoff_memleak = (strcmp (languages[i][0], "javascript") == 0);

        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();

        snprintf (str_command, sizeof (str_command),
                  "/%s load %s", languages[i][0], path);
        run_cmd_quiet (str_command);
        LONGS_EQUAL(1, test_scripts_is_loaded (languages[i][0],
                                               "unload_running"));

        /*
         * The script unloads itself in its command callback: the unload is
         * delayed, then done by a timer.
         */
        record_start ();
        run_cmd_quiet ("/unload_running_cmd");
        record_stop ();
        loaded_after_cmd = test_scripts_is_loaded (languages[i][0],
                                                   "unload_running");
        test_scripts_wait_unload (languages[i][0], "unload_running", 1000);
        loaded_after_timers = test_scripts_is_loaded (languages[i][0],
                                                      "unload_running");

        /*
         * Enable memory leak detection again before checks:
         * a failed check exits the test immediately.
         */
        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();

        RECORD_CHECK_MSG("core.weechat", "", "unload_running: after unload",
                         NULL);
        LONGS_EQUAL(1, loaded_after_cmd);
        LONGS_EQUAL(0, loaded_after_timers);
    }

    dir_rmtree (path_dir);
    free (path_dir);
}

/*
 * Tests unload of a script by itself, while it is being loaded: the unload is
 * delayed until the script is loaded (unloading the script while its code is
 * being executed would crash WeeChat).
 */

TEST(Scripts, UnloadLoading)
{
    /* Language, extension, code of script. */
    const char *languages[][3] = {
#ifdef HAVE_PYTHON
        { "python", "py",
          "import weechat\n"
          "weechat.register('unload_loading', 'me', '0.1', 'GPL3', '', '', '')\n"
          "weechat.command('', '/python unload unload_loading')\n"
          "weechat.prnt('', 'unload_loading: after unload')\n" },
#endif
#ifdef HAVE_PERL
        { "perl", "pl",
          "weechat::register('unload_loading', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat::command('', '/perl unload unload_loading');\n"
          "weechat::print('', 'unload_loading: after unload');\n" },
#endif
#ifdef HAVE_RUBY
        { "ruby", "rb",
          "def weechat_init\n"
          "  Weechat.register('unload_loading', 'me', '0.1', 'GPL3', '', '', '')\n"
          "  Weechat.command('', '/ruby unload unload_loading')\n"
          "  Weechat.print('', 'unload_loading: after unload')\n"
          "  return Weechat::WEECHAT_RC_OK\n"
          "end\n" },
#endif
#ifdef HAVE_LUA
        { "lua", "lua",
          "weechat.register('unload_loading', 'me', '0.1', 'GPL3', '', '', '')\n"
          "weechat.command('', '/lua unload unload_loading')\n"
          "weechat.print('', 'unload_loading: after unload')\n" },
#endif
#ifdef HAVE_TCL
        { "tcl", "tcl",
          "weechat::register unload_loading me 0.1 GPL3 {} {} {}\n"
          "weechat::command {} {/tcl unload unload_loading}\n"
          "weechat::print {} {unload_loading: after unload}\n" },
#endif
#ifdef HAVE_GUILE
        { "guile", "scm",
          "(weechat:register \"unload_loading\" \"me\" \"0.1\" \"GPL3\" \"\" \"\" \"\")\n"
          "(weechat:command \"\" \"/guile unload unload_loading\")\n"
          "(weechat:print \"\" \"unload_loading: after unload\")\n" },
#endif
#ifdef HAVE_JAVASCRIPT
        { "javascript", "js",
          "weechat.register('unload_loading', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat.command('', '/javascript unload unload_loading');\n"
          "weechat.print('', 'unload_loading: after unload');\n" },
#endif
#ifdef HAVE_PHP
        { "php", "php",
          "<?php\n"
          "weechat_register('unload_loading', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat_command('', '/php unload unload_loading');\n"
          "weechat_print('', 'unload_loading: after unload');\n" },
#endif
        { NULL, NULL, NULL }
    };
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128];
    int i, turnoff_memleak, loaded_after_load, loaded_after_timers;

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_unload_loading",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));

    for (i = 0; languages[i][0]; i++)
    {
        snprintf (path, sizeof (path), "%s/unload_loading.%s",
                  path_dir, languages[i][1]);
        LONGS_EQUAL(1, test_scripts_write_file (path, languages[i][2]));

        /*
         * TODO: fix memory leaks in javascript plugin
         * and keep memory leak detection enabled.
         */
        turnoff_memleak = (strcmp (languages[i][0], "javascript") == 0);

        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();

        /*
         * The script unloads itself during its load: the unload is delayed,
         * then done by a timer.
         */
        snprintf (str_command, sizeof (str_command),
                  "/%s load %s", languages[i][0], path);
        record_start ();
        run_cmd_quiet (str_command);
        record_stop ();
        loaded_after_load = test_scripts_is_loaded (languages[i][0],
                                                    "unload_loading");
        test_scripts_wait_unload (languages[i][0], "unload_loading", 1000);
        loaded_after_timers = test_scripts_is_loaded (languages[i][0],
                                                      "unload_loading");

        /*
         * Enable memory leak detection again before checks:
         * a failed check exits the test immediately.
         */
        if (turnoff_memleak)
            MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();

        RECORD_CHECK_MSG("core.weechat", "", "unload_loading: after unload",
                         NULL);
        LONGS_EQUAL(1, loaded_after_load);
        LONGS_EQUAL(0, loaded_after_timers);
    }

    dir_rmtree (path_dir);
    free (path_dir);
}

/*
 * Tests info "<language>_eval" (evaluation of source code).
 */

TEST(Scripts, InfoEval)
{
    char str_info[128], *value;
    /* Language, code to evaluate, expected output. */
    const char *languages[][3] = {
#ifdef HAVE_PYTHON
        { "python", "print(6 * 7)",        "42" },
#endif
#ifdef HAVE_PERL
        { "perl",   "print 6 * 7;",        "42" },
#endif
#ifdef HAVE_RUBY
        { "ruby",   "puts (6 * 7).to_s",   "42" },
#endif
#ifdef HAVE_LUA
        { "lua",    "print(6 * 7)",        "42" },
#endif
#ifdef HAVE_TCL
        { "tcl",    "puts [expr {6 * 7}]", "42" },
#endif
#ifdef HAVE_GUILE
        { "guile",  "(display (* 6 7))",   "42" },
#endif
#ifdef HAVE_PHP
        { "php",    "echo 6 * 7;",         "42" },
#endif
        { NULL,     NULL,                  NULL }
    };
    /*
     * Language, code with an error, expected output, regex of error
     * displayed in core buffer: the error must not be returned by the info
     * (the output before the error is kept).
     */
    const char *errors[][4] = {
#ifdef HAVE_PYTHON
        { "python",
          "print('a'); print('b', end=''); 1 / 0",
          "ab",
          "^python: stdout/stderr \\(__eval__\\): "
          "ZeroDivisionError: division by zero$" },
#endif
#ifdef HAVE_PERL
        { "perl",
          "print \"a\\nb\"; die \"boom\\n\";",
          "ab",
          "^perl: error: boom$" },
#endif
#ifdef HAVE_RUBY
        { "ruby",
          "puts 'a'; print 'b'; raise 'boom'",
          "ab",
          "^ruby: error: .*: boom \\(RuntimeError\\)$" },
#endif
#ifdef HAVE_LUA
        { "lua",
          "print('a') io.write('b') error('boom')",
          "ab",
          "^lua: error: .*: boom$" },
#endif
#ifdef HAVE_TCL
        { "tcl",
          "puts a; puts -nonewline b; error boom",
          "ab",
          "^tcl: unable to run function \"script_tcl_eval\": boom$" },
#endif
#ifdef HAVE_GUILE
        { "guile",
          "(display \"a\") (newline) (display \"b\") (error \"boom\")",
          "ab",
          "^guile: stdout/stderr \\(__eval__\\): boom$" },
#endif
#ifdef HAVE_PHP
        { "php",
          "echo \"a\\nb\"; throw new Exception('boom');",
          "ab",
          "^php: stdout/stderr \\(__eval__\\): PHP Fatal error: +"
          "Uncaught Exception: boom" },
#endif
        { NULL, NULL, NULL, NULL }
    };
    int i;

    for (i = 0; languages[i][0]; i++)
    {
        snprintf (str_info, sizeof (str_info), "%s_eval", languages[i][0]);

        value = hook_info_get (NULL, str_info, languages[i][1]);
        STRCMP_EQUAL(languages[i][2], value);
        free (value);

        value = hook_info_get (NULL, str_info, "");
        STRCMP_EQUAL("", value);
        free (value);
    }

    for (i = 0; errors[i][0]; i++)
    {
        snprintf (str_info, sizeof (str_info), "%s_eval", errors[i][0]);

        record_start ();
        value = hook_info_get (NULL, str_info, errors[i][1]);
        record_stop ();
        STRCMP_EQUAL(errors[i][2], value);
        free (value);
        RECORD_CHECK_MSG_REGEX("core.weechat", errors[i][3]);
    }

#ifdef HAVE_PYTHON
    /* sys.excepthook must not be called (it can be replaced by the system). */
    record_start ();
    value = hook_info_get (NULL, "python_eval",
                           "import sys; "
                           "sys.excepthook = lambda *args: print('hook'); "
                           "1 / 0");
    record_stop ();
    STRCMP_EQUAL("", value);
    free (value);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^python: stdout/stderr \\(__eval__\\): "
                           "ZeroDivisionError: division by zero$");

    /* SystemExit must not exit the process. */
    record_start ();
    value = hook_info_get (NULL, "python_eval",
                           "print('a'); import sys; sys.exit(3)");
    record_stop ();
    STRCMP_EQUAL("a", value);
    free (value);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^python: stdout/stderr \\(__eval__\\): "
                           "SystemExit: 3$");
#endif

#ifdef HAVE_PHP
    /* Errors are reported only with log_message, whatever the php.ini. */
    value = hook_info_get (NULL, "php_eval",
                           "echo ini_get('display_errors') . ',' "
                           ". ini_get('log_errors');");
    STRCMP_EQUAL("0,1", value);
    free (value);
#endif

#ifdef HAVE_RUBY
    /* The exception must be cleared after an error. */
    record_start ();
    value = hook_info_get (NULL, "ruby_eval", "raise 'boom'");
    record_stop ();
    STRCMP_EQUAL("", value);
    free (value);
    value = hook_info_get (NULL, "ruby_eval", "print $!.inspect");
    STRCMP_EQUAL("nil", value);
    free (value);

    /* Exception without backtrace. */
    record_start ();
    value = hook_info_get (NULL, "ruby_eval",
                           "class NoBacktrace < StandardError; "
                           "def backtrace; nil; end; end; "
                           "raise NoBacktrace, 'boom'");
    record_stop ();
    STRCMP_EQUAL("", value);
    free (value);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^ruby: error: boom \\(.*::NoBacktrace\\)$");
#endif

#ifdef HAVE_JAVASCRIPT
    /*
     * There is no stdout in javascript: the info always returns an empty
     * string, so the evaluation is checked with a message displayed.
     *
     * TODO: fix memory leaks in javascript plugin
     * and keep memory leak detection enabled.
     *
     * Checks are done after memory leak detection is enabled again:
     * a failed check exits the test immediately.
     */
    record_start ();
    MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();
    value = hook_info_get (NULL, "javascript_eval",
                           "weechat.print('', 'js eval: ' + (6 * 7));");
    MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();
    record_stop ();
    STRCMP_EQUAL("", value);
    free (value);
    RECORD_CHECK_MSG("core.weechat", "", "js eval: 42", NULL);

    MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();
    value = hook_info_get (NULL, "javascript_eval", "");
    MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();
    STRCMP_EQUAL("", value);
    free (value);

    record_start ();
    MemoryLeakWarningPlugin::turnOffNewDeleteOverloads();
    value = hook_info_get (NULL, "javascript_eval",
                           "throw new Error('boom');");
    MemoryLeakWarningPlugin::turnOnThreadSafeNewDeleteOverloads();
    record_stop ();
    STRCMP_EQUAL("", value);
    free (value);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^javascript: exception: Error: boom$");
#endif
}

/*
 * Tests errors in conversion of strings in arguments and return value of a
 * guile callback: the error is displayed and the callback returns NULL
 * (WeeChat must not exit).
 */

#ifdef HAVE_GUILE
TEST(Scripts, GuileConversionError)
{
    const char *code =
        "(weechat:register \"test_conv\" \"me\" \"0.1\" \"GPL3\" "
        "\"\" \"\" \"\")\n"
        "(define default_strategy (port-conversion-strategy #f))\n"
        "(define (conv_cb data modifier modifier_data string)\n"
        "  (if (string=? modifier_data \"error\")\n"
        "      (set-port-conversion-strategy! #f 'error))\n"
        "  (if (string=? modifier_data \"default\")\n"
        "      (set-port-conversion-strategy! #f default_strategy))\n"
        "  (if (string=? modifier_data \"api_info1\")\n"
        "      (weechat:info_get \"version\" string))\n"
        "  (if (string=? modifier_data \"api_info2\")\n"
        "      (weechat:info_get string \"version\"))\n"
        "  (if (string=? modifier_data \"api\")\n"
        "      (weechat:string_eval_expression \"x\" '()\n"
        "                                      (list (cons \"a\" string))\n"
        "                                      '()))\n"
        "  (string-append string \"!\"))\n"
        "(weechat:hook_modifier \"test_guile_conv\" \"conv_cb\" \"\")\n"
        "(define (conv_ht_cb data info_name hashtable)\n"
        "  (list (cons \"key1\" \"value1\")\n"
        "        (cons \"key2\" (cdr (assoc \"key\" hashtable)))))\n"
        "(weechat:hook_info_hashtable \"test_guile_conv_ht\" \"\" \"\" \"\" "
        "\"conv_ht_cb\" \"\")\n";
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128];
    char *str, *str2, *str3;
    struct t_hashtable *hashtable, *result;

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_guile_conv",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));

    snprintf (path, sizeof (path), "%s/test_conv.scm", path_dir);
    LONGS_EQUAL(1, test_scripts_write_file (path, code));
    snprintf (str_command, sizeof (str_command), "/guile load %s", path);
    run_cmd_quiet (str_command);
    LONGS_EQUAL(1, test_scripts_is_loaded ("guile", "test_conv"));

    str = hook_modifier_exec (NULL, "test_guile_conv", "", "abc");
    STRCMP_EQUAL("abc!", str);
    free (str);

    /* Return value with a char > U+10FFFF: error in conversion. */
    record_start ();
    str = hook_modifier_exec (NULL, "test_guile_conv", "",
                              "a\xf4\x90\x80\x80" "b");
    record_stop ();
    STRCMP_EQUAL("a\xf4\x90\x80\x80" "b", str);
    free (str);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^guile: error in function \"conv_cb\"$");

    /*
     * Argument with invalid UTF-8 and strategy 'error: error in conversion;
     * the default strategy is restored before any check, so that a failure
     * here does not affect the other tests.
     */
    str = hook_modifier_exec (NULL, "test_guile_conv", "error", "abc");
    record_start ();
    str2 = hook_modifier_exec (NULL, "test_guile_conv", "", "a\xff" "b");
    record_stop ();
    str3 = hook_modifier_exec (NULL, "test_guile_conv", "default", "abc");
    STRCMP_EQUAL("abc!", str);
    STRCMP_EQUAL("a\xff" "b", str2);
    STRCMP_EQUAL("abc!", str3);
    free (str);
    free (str2);
    free (str3);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^guile: error in function \"conv_cb\"$");

    /*
     * String with a char > U+10FFFF given to an API function, before or
     * after a valid string (the order of conversion of arguments depends
     * on the C compiler), and in a hashtable.
     */
    str = hook_modifier_exec (NULL, "test_guile_conv", "api_info1", "abc");
    STRCMP_EQUAL("abc!", str);
    free (str);
    record_start ();
    str = hook_modifier_exec (NULL, "test_guile_conv", "api_info1",
                              "a\xf4\x90\x80\x80" "b");
    record_stop ();
    STRCMP_EQUAL("a\xf4\x90\x80\x80" "b", str);
    free (str);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^guile: error in function \"conv_cb\"$");
    str = hook_modifier_exec (NULL, "test_guile_conv", "api_info2", "abc");
    STRCMP_EQUAL("abc!", str);
    free (str);
    record_start ();
    str = hook_modifier_exec (NULL, "test_guile_conv", "api_info2",
                              "a\xf4\x90\x80\x80" "b");
    record_stop ();
    STRCMP_EQUAL("a\xf4\x90\x80\x80" "b", str);
    free (str);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^guile: error in function \"conv_cb\"$");
    str = hook_modifier_exec (NULL, "test_guile_conv", "api", "abc");
    STRCMP_EQUAL("abc!", str);
    free (str);
    record_start ();
    str = hook_modifier_exec (NULL, "test_guile_conv", "api",
                              "a\xf4\x90\x80\x80" "b");
    record_stop ();
    STRCMP_EQUAL("a\xf4\x90\x80\x80" "b", str);
    free (str);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^guile: error in function \"conv_cb\"$");

    /* Hashtable returned with a char > U+10FFFF: error in conversion. */
    hashtable = hashtable_new (8, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(hashtable);
    hashtable_set (hashtable, "key", "abc");
    result = hook_info_get_hashtable (NULL, "test_guile_conv_ht", hashtable);
    CHECK(result);
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (result, "key1"));
    STRCMP_EQUAL("abc",
                 (const char *)hashtable_get (result, "key2"));
    hashtable_free (result);
    record_start ();
    hashtable_set (hashtable, "key", "a\xf4\x90\x80\x80" "b");
    result = hook_info_get_hashtable (NULL, "test_guile_conv_ht", hashtable);
    record_stop ();
    POINTERS_EQUAL(NULL, result);
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^guile: error in function \"conv_ht_cb\"$");
    hashtable_free (hashtable);

    /* The script is not running any more and can be unloaded right now. */
    run_cmd_quiet ("/guile unload test_conv");
    LONGS_EQUAL(0, test_scripts_is_loaded ("guile", "test_conv"));

    dir_rmtree (path_dir);
    free (path_dir);
}

/*
 * Tests registration of a guile script with the name of a script already
 * loaded: an error is displayed with the script name.
 */

TEST(Scripts, GuileRegisterSameName)
{
    const char *code =
        "(weechat:register \"test_reg\" \"me\" \"0.1\" \"GPL3\" "
        "\"\" \"\" \"\")\n";
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128];

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_guile_reg",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));

    snprintf (path, sizeof (path), "%s/test_reg1.scm", path_dir);
    LONGS_EQUAL(1, test_scripts_write_file (path, code));
    snprintf (str_command, sizeof (str_command), "/guile load %s", path);
    run_cmd_quiet (str_command);
    LONGS_EQUAL(1, test_scripts_is_loaded ("guile", "test_reg"));

    snprintf (path, sizeof (path), "%s/test_reg2.scm", path_dir);
    LONGS_EQUAL(1, test_scripts_write_file (path, code));
    snprintf (str_command, sizeof (str_command), "/guile load %s", path);
    record_start ();
    run_cmd_quiet (str_command);
    record_stop ();
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^guile: unable to register script \"test_reg\" "
                           "\\(another script already exists with this "
                           "name\\)$");

    run_cmd_quiet ("/guile unload test_reg");
    LONGS_EQUAL(0, test_scripts_is_loaded ("guile", "test_reg"));

    dir_rmtree (path_dir);
    free (path_dir);
}
#endif /* HAVE_GUILE */

/*
 * Tests conversion of a hashtable with a NULL value to a PHP array.
 */

#ifdef HAVE_PHP
TEST(Scripts, PhpHashtableNullValue)
{
    struct t_hook *hook;
    char *value;

    hook = hook_info_hashtable (NULL, "test_null_value", "", "", "",
                                &test_scripts_info_hashtable_null_value_cb,
                                NULL, NULL);
    CHECK(hook);

    value = hook_info_get (
        NULL, "php_eval",
        "$h = weechat_info_get_hashtable('test_null_value', array()); "
        "echo $h['key1'] . ',' "
        ". (array_key_exists('key2', $h) ? var_export($h['key2'], true) "
        ": 'missing');");
    STRCMP_EQUAL("value1,NULL", value);
    free (value);

    /*
     * Array with a null value, an integer key and an integer value converted
     * back to a hashtable: the null value is kept, other items are ignored.
     */
    value = hook_info_get (
        NULL, "php_eval",
        "$h = weechat_info_get_hashtable('test_null_value', array()); "
        "$h[] = 'int_key'; "
        "$h['int_value'] = 42; "
        "echo weechat_string_eval_expression("
        "'${key1}/${key2}/${int_value}', array(), $h, array());");
    unhook (hook);
    STRCMP_EQUAL("value1//", value);
    free (value);
}
#endif /* HAVE_PHP */

/*
 * Tests conversion of a hashtable with a NULL value to a guile alist, in API
 * function info_get_hashtable and in argument of a callback.
 */

#ifdef HAVE_GUILE
TEST(Scripts, GuileHashtableNullValue)
{
    const char *code =
        "(weechat:register \"test_scm_null\" \"me\" \"0.1\" \"GPL3\" "
        "\"\" \"\" \"\")\n"
        "(define (hsignal_cb data signal hashtable)\n"
        "  (weechat:print \"\"\n"
        "    (format #f \"test_scm_null: ~a,~s\"\n"
        "      (assoc-ref hashtable \"key1\")\n"
        "      (assoc \"key2\" hashtable)))\n"
        "  weechat:WEECHAT_RC_OK)\n"
        "(weechat:hook_hsignal \"test_guile_null\" \"hsignal_cb\" \"\")\n";
    struct t_hook *hook;
    struct t_hashtable *hashtable;
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128], *value;

    hook = hook_info_hashtable (NULL, "test_null_value", "", "", "",
                                &test_scripts_info_hashtable_null_value_cb,
                                NULL, NULL);
    CHECK(hook);

    value = hook_info_get (
        NULL, "guile_eval",
        "(let ((h (weechat:info_get_hashtable \"test_null_value\" '())))"
        "  (display (assoc-ref h \"key1\"))"
        "  (display \",\")"
        "  (display (assoc \"key2\" h)))");
    unhook (hook);
    STRCMP_EQUAL("value1,(key2 . #f)", value);
    free (value);

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_guile_null",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));
    snprintf (path, sizeof (path), "%s/test_scm_null.scm", path_dir);
    LONGS_EQUAL(1, test_scripts_write_file (path, code));
    snprintf (str_command, sizeof (str_command), "/guile load %s", path);
    run_cmd_quiet (str_command);
    LONGS_EQUAL(1, test_scripts_is_loaded ("guile", "test_scm_null"));

    hashtable = hashtable_new (8, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(hashtable);
    hashtable_set (hashtable, "key1", "value1");
    hashtable_set (hashtable, "key2", NULL);
    record_start ();
    hook_hsignal_send ("test_guile_null", hashtable);
    record_stop ();
    hashtable_free (hashtable);
    RECORD_CHECK_MSG("core.weechat", "",
                     "test_scm_null: value1,(\"key2\" . #f)", NULL);

    run_cmd_quiet ("/guile unload test_scm_null");
    LONGS_EQUAL(0, test_scripts_is_loaded ("guile", "test_scm_null"));

    dir_rmtree (path_dir);
    free (path_dir);
}
#endif /* HAVE_GUILE */

/*
 * Tests conversion of a hashtable with a NULL value to a ruby hash, in API
 * function info_get_hashtable and in argument of a callback.
 */

#ifdef HAVE_RUBY
TEST(Scripts, RubyHashtableNullValue)
{
    const char *code =
        "def weechat_init\n"
        "  Weechat.register('test_rb_null', 'me', '0.1', 'GPL3', '', '', '')\n"
        "  Weechat.hook_hsignal('test_ruby_null', 'hsignal_cb', '')\n"
        "  return Weechat::WEECHAT_RC_OK\n"
        "end\n"
        "def hsignal_cb(data, signal, hashtable)\n"
        "  Weechat.print('', \"test_rb_null: #{hashtable['key1']},\" \\\n"
        "                \"#{hashtable['key2'].inspect}\")\n"
        "  return Weechat::WEECHAT_RC_OK\n"
        "end\n";
    struct t_hook *hook;
    struct t_hashtable *hashtable;
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128], *value;

    hook = hook_info_hashtable (NULL, "test_null_value", "", "", "",
                                &test_scripts_info_hashtable_null_value_cb,
                                NULL, NULL);
    CHECK(hook);
    value = hook_info_get (
        NULL, "ruby_eval",
        "h = Weechat.info_get_hashtable('test_null_value', {}); "
        "print \"#{h['key1']},#{h.key?('key2')},#{h['key2'].inspect}\"");
    unhook (hook);
    STRCMP_EQUAL("value1,true,nil", value);
    free (value);

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_ruby_null",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));
    snprintf (path, sizeof (path), "%s/test_rb_null.rb", path_dir);
    LONGS_EQUAL(1, test_scripts_write_file (path, code));
    snprintf (str_command, sizeof (str_command), "/ruby load %s", path);
    run_cmd_quiet (str_command);
    LONGS_EQUAL(1, test_scripts_is_loaded ("ruby", "test_rb_null"));

    hashtable = hashtable_new (8, WEECHAT_HASHTABLE_STRING,
                               WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(hashtable);
    hashtable_set (hashtable, "key1", "value1");
    hashtable_set (hashtable, "key2", NULL);
    record_start ();
    hook_hsignal_send ("test_ruby_null", hashtable);
    record_stop ();
    hashtable_free (hashtable);
    RECORD_CHECK_MSG("core.weechat", "", "test_rb_null: value1,nil", NULL);

    run_cmd_quiet ("/ruby unload test_rb_null");
    LONGS_EQUAL(0, test_scripts_is_loaded ("ruby", "test_rb_null"));

    dir_rmtree (path_dir);
    free (path_dir);
}
#endif /* HAVE_RUBY */

/*
 * Tests conversion of a lua table with keys which are not strings to a
 * hashtable, in argument of API function string_eval_expression and in the
 * return value of a callback.
 */

#ifdef HAVE_LUA
TEST(Scripts, LuaHashtableKeys)
{
    const char *code =
        "weechat.register('test_lua_keys', 'me', '0.1', 'GPL3', '', '', '')\n"
        "weechat.hook_info_hashtable('test_lua_keys', '', '', '', "
        "'info_cb', '')\n"
        "function info_cb(data, info_name, hashtable)\n"
        "  return {[true]='bool', [1]='number', a='va', [{}]='table'}\n"
        "end\n";
    struct t_hashtable *hashtable;
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128], *value;

    value = hook_info_get (
        NULL, "lua_eval",
        "io.write(weechat.string_eval_expression("
        "'${a}/${b}', {}, "
        "{[true]='bool', [1]='number', a='va', [{}]='table', b='vb'}, "
        "{}))");
    STRCMP_EQUAL("va/vb", value);
    free (value);

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_lua_keys",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));
    snprintf (path, sizeof (path), "%s/test_lua_keys.lua", path_dir);
    LONGS_EQUAL(1, test_scripts_write_file (path, code));
    snprintf (str_command, sizeof (str_command), "/lua load %s", path);
    run_cmd_quiet (str_command);
    LONGS_EQUAL(1, test_scripts_is_loaded ("lua", "test_lua_keys"));

    hashtable = hook_info_get_hashtable (NULL, "test_lua_keys", NULL);
    CHECK(hashtable);
    LONGS_EQUAL(1, hashtable->items_count);
    STRCMP_EQUAL("va", (const char *)hashtable_get (hashtable, "a"));
    hashtable_free (hashtable);

    run_cmd_quiet ("/lua unload test_lua_keys");
    LONGS_EQUAL(0, test_scripts_is_loaded ("lua", "test_lua_keys"));

    dir_rmtree (path_dir);
    free (path_dir);
}
#endif /* HAVE_LUA */

/*
 * Tests conversion of a python dict with keys and values which are not
 * strings to a hashtable.
 */

#ifdef HAVE_PYTHON
TEST(Scripts, PythonHashtableTypes)
{
    char *value;

    value = hook_info_get (
        NULL, "python_eval",
        "print(weechat.string_eval_expression("
        "'${a}/${b}/${c}', {}, "
        "{1: 'number', 'a': 'va', 'b': 2, 'c': None, (1, 2): 'tuple'}, "
        "{}), end='')");
    STRCMP_EQUAL("va//", value);
    free (value);
}
#endif /* HAVE_PYTHON */

/*
 * Tests strings received by a python callback: "str" if the string is UTF-8
 * valid, "bytes" otherwise.
 */

#ifdef HAVE_PYTHON
TEST(Scripts, PythonCallbackString)
{
    const char *strings[][2] = {
        { "abc", "str" },
        { "no\xc3\xabl", "str" },
        { "no\xebl", "bytes" },
        /* Last Unicode char (U+10FFFF) and first value after it (U+110000). */
        { "\xf4\x8f\xbf\xbf", "str" },
        { "\xf4\x90\x80\x80", "bytes" },
        { NULL, NULL },
    };
    char *value;
    int i;

    value = hook_info_get (
        NULL, "python_eval",
        "import __main__; "
        "__main__.test_string_cb = lambda data, modifier, modifier_data, "
        "string: type(string).__name__; "
        "__main__.test_string_hook = weechat.hook_modifier("
        "'test_python_string', 'test_string_cb', '')");
    STRCMP_EQUAL("", value);
    free (value);

    for (i = 0; strings[i][0]; i++)
    {
        value = hook_modifier_exec (NULL, "test_python_string", "",
                                    strings[i][0]);
        STRCMP_EQUAL(strings[i][1], value);
        free (value);
    }

    value = hook_info_get (NULL, "python_eval",
                           "import __main__; "
                           "weechat.unhook(__main__.test_string_hook)");
    STRCMP_EQUAL("", value);
    free (value);
}
#endif /* HAVE_PYTHON */

/*
 * Tests callbacks which return a value of another type instead of a hashtable
 * (and API functions called with such value, if the language allows it): the
 * value is converted to an empty hashtable.
 */

TEST(Scripts, HashtableWrongType)
{
    /* Language, extension, code of script. */
    const char *languages[][3] = {
#ifdef HAVE_PYTHON
        { "python", "py",
          "import weechat\n"
          "weechat.register('hashtable_type', 'me', '0.1', 'GPL3', '', '', '')\n"
          "def info_cb(data, info_name, hashtable): return 42\n"
          "def line_cb(data, line): return 'abc'\n"
          "weechat.hook_info_hashtable('hashtable_type', '', '', '', "
          "'info_cb', '')\n"
          "weechat.hook_line('', '', '', 'line_cb', '')\n" },
#endif
#ifdef HAVE_PERL
        { "perl", "pl",
          "weechat::register('hashtable_type', 'me', '0.1', 'GPL3', '', '', '');\n"
          "sub info_cb { return 42; }\n"
          "sub line_cb { return 'abc'; }\n"
          "weechat::hook_info_hashtable('hashtable_type', '', '', '', "
          "'info_cb', '');\n"
          "weechat::hook_line('', '', '', 'line_cb', '');\n" },
#endif
#ifdef HAVE_LUA
        { "lua", "lua",
          "weechat.register('hashtable_type', 'me', '0.1', 'GPL3', '', '', '')\n"
          "function info_cb(data, info_name, hashtable) return 42 end\n"
          "function line_cb(data, line) return 'abc' end\n"
          "weechat.hook_info_hashtable('hashtable_type', '', '', '', "
          "'info_cb', '')\n"
          "weechat.hook_line('', '', '', 'line_cb', '')\n"
          "weechat.hook_hsignal_send('hashtable_type', nil)\n"
          "weechat.string_eval_expression('a', 'b', 12345, nil)\n" },
#endif
#ifdef HAVE_PHP
        { "php", "php",
          "<?php\n"
          "weechat_register('hashtable_type', 'me', '0.1', 'GPL3', '', '', '');\n"
          "function test_type_info_cb($data, $info_name, $hashtable) "
          "{ return 42; }\n"
          "function test_type_line_cb($data, $line) { return 'abc'; }\n"
          "weechat_hook_info_hashtable('hashtable_type', '', '', '', "
          "'test_type_info_cb', '');\n"
          "weechat_hook_line('', '', '', 'test_type_line_cb', '');\n" },
#endif
#ifdef HAVE_RUBY
        { "ruby", "rb",
          "def weechat_init\n"
          "  Weechat.register('hashtable_type', 'me', '0.1', 'GPL3', '', '', '')\n"
          "  Weechat.hook_info_hashtable('hashtable_type', '', '', '', "
          "'info_cb', '')\n"
          "  Weechat.hook_line('', '', '', 'line_cb', '')\n"
          "  return Weechat::WEECHAT_RC_OK\n"
          "end\n"
          "def info_cb(data, info_name, hashtable) return 42 end\n"
          "def line_cb(data, line) return 'abc' end\n" },
#endif
#ifdef HAVE_TCL
        { "tcl", "tcl",
          "weechat::register hashtable_type me 0.1 GPL3 {} {} {}\n"
          "proc info_cb {data info_name hashtable} { return 42 }\n"
          "proc line_cb {data line} { return abc }\n"
          "weechat::hook_info_hashtable hashtable_type {} {} {} info_cb {}\n"
          "weechat::hook_line {} {} {} line_cb {}\n"
          "weechat::hook_hsignal_send hashtable_type abc\n" },
#endif
        { NULL, NULL, NULL }
    };
    char *path_dir, path[PATH_MAX], str_command[PATH_MAX + 128];
    struct t_hashtable *hashtable;
    int i;

    path_dir = string_eval_path_home ("${weechat_data_dir}/test_hashtable_type",
                                      NULL, NULL, NULL);
    CHECK(path_dir);
    dir_rmtree (path_dir);
    LONGS_EQUAL(1, dir_mkdir_parents (path_dir, 0755));

    for (i = 0; languages[i][0]; i++)
    {
        snprintf (path, sizeof (path), "%s/hashtable_type.%s",
                  path_dir, languages[i][1]);
        LONGS_EQUAL(1, test_scripts_write_file (path, languages[i][2]));

        snprintf (str_command, sizeof (str_command),
                  "/%s load %s", languages[i][0], path);
        run_cmd_quiet (str_command);
        LONGS_EQUAL(1, test_scripts_is_loaded (languages[i][0],
                                               "hashtable_type"));

        /* Callback of hook_info_hashtable. */
        hashtable = hook_info_get_hashtable (NULL, "hashtable_type", NULL);
        CHECK(hashtable);
        LONGS_EQUAL(0, hashtable->items_count);
        hashtable_free (hashtable);

        /* Callback of hook_line: the line is unchanged. */
        record_start ();
        gui_chat_printf (NULL, "hashtable_type: %s", languages[i][0]);
        record_stop ();
        snprintf (str_command, sizeof (str_command),
                  "hashtable_type: %s", languages[i][0]);
        RECORD_CHECK_MSG("core.weechat", "", str_command, NULL);

        snprintf (str_command, sizeof (str_command),
                  "/%s unload hashtable_type", languages[i][0]);
        run_cmd_quiet (str_command);
        LONGS_EQUAL(0, test_scripts_is_loaded (languages[i][0],
                                               "hashtable_type"));
    }

    dir_rmtree (path_dir);
    free (path_dir);
}

/*
 * Tests function upgrade_new in php with an empty callback: the file is opened
 * in write mode.
 */

#ifdef HAVE_PHP
TEST(Scripts, PhpUpgradeNewWrite)
{
    char *path;

    test_scripts_load_code (
        "php", "test_php_upgrade.php",
        "<?php\n"
        "weechat_register('php_upgrade', 'me', '0.1', 'GPL3', '', '', '');\n"
        "$upgrade = weechat_upgrade_new('test_php_upgrade', '', '');\n"
        "weechat_print('', 'upgrade_new: ' . ($upgrade ? 'ok' : 'error'));\n"
        "if ($upgrade) weechat_upgrade_close($upgrade);\n");
    run_cmd_quiet ("/php unload php_upgrade");
    RECORD_CHECK_MSG("core.weechat", "", "upgrade_new: ok", NULL);

    /* Check that the file has been written. */
    path = string_eval_path_home (
        "${weechat_data_dir}/test_php_upgrade.upgrade", NULL, NULL, NULL);
    CHECK(path);
    LONGS_EQUAL(0, unlink (path));
    free (path);
}
#endif /* HAVE_PHP */

/*
 * Tests that values returned by callbacks are freed in php (string and array).
 */

#ifdef HAVE_PHP
TEST(Scripts, PhpCallbackReturnFree)
{
    test_scripts_load_code (
        "php", "test_php_free.php",
        "<?php\n"
        "weechat_register('php_free', 'me', '0.1', 'GPL3', '', '', '');\n"
        "function php_free_modifier_cb($data, $modifier, $modifier_data, "
        "$string) { return $string; }\n"
        "function php_free_info_cb($data, $info_name, $hashtable) "
        "{ return array('key' => str_repeat('y', 1000)); }\n"
        "weechat_hook_modifier('php_free', 'php_free_modifier_cb', '');\n"
        "weechat_hook_info_hashtable('php_free', '', '', '', "
        "'php_free_info_cb', '');\n"
        "$string = str_repeat('x', 1000);\n"
        "$memory = memory_get_usage();\n"
        "for ($i = 0; $i < 100; $i++)\n"
        "    weechat_hook_modifier_exec('php_free', '', $string);\n"
        "$diff = memory_get_usage() - $memory;\n"
        "weechat_print('', 'string: ' . (($diff < 50000) ? 'ok' : $diff));\n"
        "$memory = memory_get_usage();\n"
        "for ($i = 0; $i < 100; $i++)\n"
        "    weechat_info_get_hashtable('php_free', array());\n"
        "$diff = memory_get_usage() - $memory;\n"
        "weechat_print('', 'array: ' . (($diff < 50000) ? 'ok' : $diff));\n");
    run_cmd_quiet ("/php unload php_free");
    RECORD_CHECK_MSG("core.weechat", "", "string: ok", NULL);
    RECORD_CHECK_MSG("core.weechat", "", "array: ok", NULL);
}
#endif /* HAVE_PHP */

/*
 * Tests that hashes created from hashtables are freed in perl: argument of a
 * callback and value returned by an API function.
 */

#ifdef HAVE_PERL
TEST(Scripts, PerlHashtableFree)
{
    test_scripts_load_code (
        "perl", "test_perl_free.pl",
        "weechat::register('perl_free', 'me', '0.1', 'GPL3', '', '', '');\n"
        "sub TestFree::DESTROY {\n"
        "    weechat::print('', 'hash freed: ' . $_[0]->{'id'});\n"
        "}\n"
        "sub info_cb {\n"
        "    my ($data, $info_name, $hashtable) = @_;\n"
        "    bless $hashtable, 'TestFree';\n"
        "    return { 'id' => 'returned' };\n"
        "}\n"
        "weechat::hook_info_hashtable('perl_free', '', '', '', "
        "'info_cb', '');\n"
        "{\n"
        "    my $hash = weechat::info_get_hashtable('perl_free', "
        "{ 'id' => 'argument' });\n"
        "    bless $hash, 'TestFree';\n"
        "}\n");
    run_cmd_quiet ("/perl unload perl_free");
    RECORD_CHECK_MSG("core.weechat", "", "hash freed: argument", NULL);
    RECORD_CHECK_MSG("core.weechat", "", "hash freed: returned", NULL);
}
#endif /* HAVE_PERL */

/*
 * Tests install and remove of several scripts at once, when all of them are
 * loaded: the first script in the list of scripts is unloaded first.
 *
 * The code is common to all languages: only the ones with a fast load of
 * scripts are tested.
 */

TEST(Scripts, InstallRemoveSeveral)
{
    /*
     * Language, extension, code of script (the two "%s" are replaced by the
     * name of script and the message displayed).
     */
    const char *languages[][3] = {
#ifdef HAVE_RUBY
        { "ruby", "rb",
          "def weechat_init\n"
          "  Weechat.register('%s', 'me', '0.1', 'GPL3', '', '', '')\n"
          "  Weechat.print('', '%s')\n"
          "  return Weechat::WEECHAT_RC_OK\n"
          "end\n" },
#endif
#ifdef HAVE_LUA
        { "lua", "lua",
          "weechat.register('%s', 'me', '0.1', 'GPL3', '', '', '')\n"
          "weechat.print('', '%s')\n" },
#endif
#ifdef HAVE_PHP
        { "php", "php",
          "<?php\n"
          "weechat_register('%s', 'me', '0.1', 'GPL3', '', '', '');\n"
          "weechat_print('', '%s');\n" },
#endif
        { NULL, NULL, NULL }
    };
    const char *names[2] = { "action_a", "action_b" };
    char *data_dir, *path_install, path[2][PATH_MAX], path2[2][PATH_MAX];
    char content[PATH_MAX + 128], str_signal[128], str_name[128], *command;
    int i, j, installed[2], loaded[2];

    data_dir = string_eval_path_home ("${weechat_data_dir}", NULL, NULL, NULL);
    CHECK(data_dir);
    path_install = string_eval_path_home ("${weechat_data_dir}/test_action",
                                          NULL, NULL, NULL);
    CHECK(path_install);
    dir_rmtree (path_install);
    LONGS_EQUAL(1, dir_mkdir_parents (path_install, 0755));

    for (i = 0; languages[i][0]; i++)
    {
        /* Load the scripts. */
        for (j = 0; j < 2; j++)
        {
            snprintf (path[j], sizeof (path[j]), "%s/%s/%s.%s",
                      data_dir, languages[i][0], names[j], languages[i][1]);
            snprintf (content, sizeof (content), languages[i][2],
                      names[j], "action: old");
            test_scripts_write_file (path[j], content);
            string_asprintf (&command, "/%s load %s",
                             languages[i][0], path[j]);
            run_cmd_quiet (command);
            free (command);
        }

        /* Install a new version of the scripts: they are loaded again. */
        record_start ();
        snprintf (str_signal, sizeof (str_signal),
                  "%s_script_install", languages[i][0]);
        for (j = 0; j < 2; j++)
        {
            snprintf (path2[j], sizeof (path2[j]), "%s/%s.%s",
                      path_install, names[j], languages[i][1]);
            snprintf (str_name, sizeof (str_name), "action: new %s", names[j]);
            snprintf (content, sizeof (content), languages[i][2],
                      names[j], str_name);
            test_scripts_write_file (path2[j], content);
            hook_signal_send (str_signal, WEECHAT_HOOK_SIGNAL_STRING, path2[j]);
        }
        test_scripts_wait_file_removed (path2[1], 1000);
        record_stop ();
        for (j = 0; j < 2; j++)
        {
            installed[j] = test_scripts_is_loaded (languages[i][0], names[j]);
        }

        /* Remove the scripts: they are unloaded. */
        snprintf (str_signal, sizeof (str_signal),
                  "%s_script_remove", languages[i][0]);
        for (j = 0; j < 2; j++)
        {
            snprintf (str_name, sizeof (str_name),
                      "%s.%s", names[j], languages[i][1]);
            hook_signal_send (str_signal, WEECHAT_HOOK_SIGNAL_STRING, str_name);
        }
        test_scripts_wait_file_removed (path[1], 1000);
        for (j = 0; j < 2; j++)
        {
            loaded[j] = test_scripts_is_loaded (languages[i][0], names[j]);
        }

        RECORD_CHECK_MSG("core.weechat", "", "action: new action_a", NULL);
        RECORD_CHECK_MSG("core.weechat", "", "action: new action_b", NULL);
        for (j = 0; j < 2; j++)
        {
            LONGS_EQUAL(1, installed[j]);
            LONGS_EQUAL(0, loaded[j]);
            LONGS_EQUAL(-1, access (path[j], F_OK));
            LONGS_EQUAL(-1, access (path2[j], F_OK));
        }
    }

    dir_rmtree (path_install);
    free (path_install);
    free (data_dir);
}
