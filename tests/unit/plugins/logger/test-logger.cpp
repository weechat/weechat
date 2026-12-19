/*
 * SPDX-FileCopyrightText: 2023-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test logger functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include "src/core/core-config-file.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/logger/logger.h"
#include "src/plugins/logger/logger-config.h"

extern char *logger_get_file_path (void);

extern int logger_has_dir_separator (const char *string,
                                     const char *dir_separator);
extern char *logger_get_mask_expanded (struct t_gui_buffer *buffer,
                                       const char *mask);
extern char *logger_build_message (const char *line_start, const char *message,
                                   int split);
}

TEST_GROUP(Logger)
{
    void teardown ()
    {
        /* Restore state if a test failed in the middle. */
        config_file_option_reset (logger_config_file_replacement_char, 1);
        config_file_option_reset (logger_config_file_name_lower_case, 1);
        config_file_option_reset (logger_config_file_path, 1);
        gui_buffer_set (gui_buffers, "localvar_del_testmask", "");
    }
};

/*
 * Test functions:
 *   logger_check_conditions
 */

TEST(Logger, CheckConditions)
{
    LONGS_EQUAL(0, logger_check_conditions (NULL, NULL));
    LONGS_EQUAL(0, logger_check_conditions (NULL, ""));
    LONGS_EQUAL(0, logger_check_conditions (NULL, "1"));

    LONGS_EQUAL(1, logger_check_conditions (gui_buffers, NULL));
    LONGS_EQUAL(1, logger_check_conditions (gui_buffers, ""));
    LONGS_EQUAL(1, logger_check_conditions (gui_buffers, "1"));
    LONGS_EQUAL(1, logger_check_conditions (gui_buffers, "${name} == weechat"));

    LONGS_EQUAL(0, logger_check_conditions (gui_buffers, "0"));
    LONGS_EQUAL(0, logger_check_conditions (gui_buffers, "${name} == test"));
}

/*
 * Test functions:
 *   logger_get_file_path
 */

TEST(Logger, GetFilePath)
{
    char *str;

    config_file_option_set (logger_config_file_path, "/tmp/logs", 1);
    WEE_TEST_STR("/tmp/logs", logger_get_file_path ());

    /* Escaped "%" */
    config_file_option_set (logger_config_file_path, "/tmp/logs%%", 1);
    WEE_TEST_STR("/tmp/logs%", logger_get_file_path ());

    /* Extra specifier "%@" (UTC date) is supported */
    config_file_option_set (logger_config_file_path, "/tmp/%@logs", 1);
    WEE_TEST_STR("/tmp/logs", logger_get_file_path ());

    config_file_option_reset (logger_config_file_path, 1);
}

/*
 * Test functions:
 *   logger_create_directory
 */

TEST(Logger, CreateDirectory)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_build_option_name
 */

TEST(Logger, BuildOptionName)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_get_level_for_buffer
 */

TEST(Logger, GetLevelForBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_get_mask_for_buffer
 */

TEST(Logger, GetMaskForBuffer)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_has_dir_separator
 */

TEST(Logger, HasDirSeparator)
{
    LONGS_EQUAL(0, logger_has_dir_separator ("", "/"));
    LONGS_EQUAL(0, logger_has_dir_separator ("abc", "/"));
    LONGS_EQUAL(1, logger_has_dir_separator ("/", "/"));
    LONGS_EQUAL(1, logger_has_dir_separator ("a/b", "/"));
#ifdef __CYGWIN__
    LONGS_EQUAL(1, logger_has_dir_separator ("a\\b", "/"));
#else
    LONGS_EQUAL(0, logger_has_dir_separator ("a\\b", "/"));
#endif /* __CYGWIN__ */
}

/*
 * Test functions:
 *   logger_get_mask_expanded
 */

TEST(Logger, GetMaskExpanded)
{
    char *str;

    /* Empty mask */
    WEE_TEST_STR("", logger_get_mask_expanded (gui_buffers, ""));

    /* Mask without any special char */
    WEE_TEST_STR("test.weechatlog",
                 logger_get_mask_expanded (gui_buffers, "test.weechatlog"));

    /* Local variable of buffer is expanded (buffer "name" == "weechat") */
    WEE_TEST_STR("weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers, "$name.weechatlog"));

    /* Escaped "%" */
    WEE_TEST_STR("weechat.%.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$name.%%.weechatlog"));

    /* Extra specifier "%@" (UTC date) is supported */
    WEE_TEST_STR("weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers, "%@$name.weechatlog"));

    /* Directory separators of the mask itself are kept as directory levels. */
    WEE_TEST_STR("dir1/dir2/weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/dir2/$name.weechatlog"));

    gui_buffer_set (gui_buffers, "localvar_set_testmask", "aaa/bbb");

    /*
     * A directory separator inside a local variable value is replaced and can
     * not add a directory level to the path.
     */
    WEE_TEST_STR("aaa_bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "-", 1);
    WEE_TEST_STR("dir1/aaa-bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));

    /*
     * Replacement char containing a directory separator: the directory
     * separators are replaced by "_".
     */
    config_file_option_set (logger_config_file_replacement_char, "/", 1);
    WEE_TEST_STR("dir1/aaa_bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "a/", 1);
    WEE_TEST_STR("dir1/aaa_bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));

    /* Empty replacement char: the directory separators are removed. */
    config_file_option_set (logger_config_file_replacement_char, "", 1);
    WEE_TEST_STR("dir1/aaabbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);

#ifdef __CYGWIN__
    /*
     * On Cygwin, a backslash is also a directory separator: it is replaced
     * in each directory level, before the check of levels "." and "..".
     */
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "a\\b");
    WEE_TEST_STR("dir1/a_b.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    gui_buffer_set (gui_buffers, "localvar_set_testmask", ".\\.");
    WEE_TEST_STR("dir1/._./test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "", 1);
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "\\", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "a/b");
    WEE_TEST_STR("dir1/a_b.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "aaa/bbb");
#endif /* __CYGWIN__ */

    /*
     * Path traversal: the char used internally to protect directory separators
     * (0x01) must not be turned into a directory separator when it comes from a
     * local variable value (it is kept as-is in the file name).
     */
    gui_buffer_set (gui_buffers, "localvar_set_testmask",
                    "aaa\001..\001..\001bbb");
    WEE_TEST_STR("aaa\001..\001..\001bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask.weechatlog"));

    /*
     * A directory level which is "." or ".." after expansion of local
     * variables can not refer to the current or parent directory.
     */
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "..");
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    WEE_TEST_STR("__/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask/$testmask/test.weechatlog"));
    WEE_TEST_STR("dir1/__",
                 logger_get_mask_expanded (gui_buffers, "dir1/$testmask"));
    WEE_TEST_STR("dir1/...weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    gui_buffer_set (gui_buffers, "localvar_set_testmask", ".");
    WEE_TEST_STR("dir1/_/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask$testmask/test.weechatlog"));

    /*
     * Level which becomes "." or ".." after the replacement of directory
     * separators.
     */
    config_file_option_set (logger_config_file_replacement_char, ".", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "/");
    WEE_TEST_STR("dir1/_/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "//");
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "./.");
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);

    /* Other replacement char. */
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "..");
    config_file_option_set (logger_config_file_replacement_char, "-", 1);
    WEE_TEST_STR("dir1/--/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));

    /*
     * Replacement char empty or containing a dot or a directory separator:
     * the dots are replaced by "_".
     */
    config_file_option_set (logger_config_file_replacement_char, "", 1);
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, ".", 1);
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "a.", 1);
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "/", 1);
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);

    /*
     * A directory level which is empty after expansion of local variables
     * is replaced (it would remove a level or make the path absolute).
     */
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "");
    WEE_TEST_STR("dir1/_/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    WEE_TEST_STR("_/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask/test.weechatlog"));
    WEE_TEST_STR("dir1/_",
                 logger_get_mask_expanded (gui_buffers, "dir1/$testmask"));
    WEE_TEST_STR("dir1/.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "/");
    WEE_TEST_STR("_/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask/test.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "-", 1);
    WEE_TEST_STR("dir1/-/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);

    /* Empty levels of the mask itself are kept. */
    WEE_TEST_STR("dir1//weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1//$name.weechatlog"));

    /* Conversion to lower case. */
    config_file_option_set (logger_config_file_name_lower_case, "on", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "ABC");
    WEE_TEST_STR("dir1/abc/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "DIR1/$testmask/Test.weechatlog"));
    config_file_option_set (logger_config_file_name_lower_case, "off", 1);
    WEE_TEST_STR("DIR1/ABC/Test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "DIR1/$testmask/Test.weechatlog"));

    /* Replacement char converted to lower case. */
    config_file_option_set (logger_config_file_replacement_char, "X", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "A/B");
    WEE_TEST_STR("DIR1/AXB/Test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "DIR1/$testmask/Test.weechatlog"));
    config_file_option_set (logger_config_file_name_lower_case, "on", 1);
    WEE_TEST_STR("dir1/axb/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "DIR1/$testmask/Test.weechatlog"));
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "..");
    WEE_TEST_STR("dir1/xx/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "DIR1/$testmask/Test.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);

    /*
     * Invalid UTF-8 (overlong encoding of "." and "/"): the checks are done
     * after the conversion to lower case, so the level can not refer to the
     * parent directory and can not add a directory level.
     */
    config_file_option_set (logger_config_file_name_lower_case, "on", 1);
    gui_buffer_set (gui_buffers, "localvar_del_testmask", "");
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "\xC0\xAE\xC0\xAE");
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    gui_buffer_set (gui_buffers, "localvar_set_testmask",
                    "a\xC0\xAE\xC0\xAE\xC0\xAF" "b");
    WEE_TEST_STR("dir1/a.._b.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "a\xC0/b");
    WEE_TEST_STR("dir1/a_b.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));

    /* Level which becomes empty after conversion to lower case. */
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "\xC0\x80");
    WEE_TEST_STR("_/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask/test.weechatlog"));

    /*
     * Replacement char which becomes a directory separator or a dot after
     * conversion to lower case: "_" is used instead.
     */
    config_file_option_set (logger_config_file_replacement_char,
                            "\xC0\xAF", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "a/b");
    WEE_TEST_STR("dir1/a_b.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char,
                            "\xC0\xAE", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "..");
    WEE_TEST_STR("dir1/__/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);
    config_file_option_reset (logger_config_file_name_lower_case, 1);

    /* "." and ".." in the mask itself are kept. */
    WEE_TEST_STR("../dir1/./weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "../dir1/./$name.weechatlog"));

    gui_buffer_set (gui_buffers, "localvar_del_testmask", "");
}

/*
 * Test functions:
 *   logger_get_filename
 */

TEST(Logger, GetFilename)
{
    char *str;

    config_file_option_set (logger_config_file_path, "/tmp/logs", 1);
    WEE_TEST_STR("/tmp/logs/core.weechat.weechatlog",
                 logger_get_filename (gui_buffers));

    /* Path with a final directory separator. */
    config_file_option_set (logger_config_file_path, "/tmp/logs/", 1);
    WEE_TEST_STR("/tmp/logs/core.weechat.weechatlog",
                 logger_get_filename (gui_buffers));

    /* Empty path. */
    config_file_option_set (logger_config_file_path, "", 1);
    WEE_TEST_STR("core.weechat.weechatlog", logger_get_filename (gui_buffers));

    config_file_option_reset (logger_config_file_path, 1);
}

/*
 * Test functions:
 *   logger_buffer_opened_signal_cb
 */

TEST(Logger, BufferOpenedSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_buffer_closing_signal_cb
 */

TEST(Logger, BufferClosingSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_buffer_renamed_signal_cb
 */

TEST(Logger, BufferRenamedSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_start_signal_cb
 */

TEST(Logger, StartSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_stop_signal_cb
 */

TEST(Logger, StopSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_day_changed_signal_cb
 */

TEST(Logger, DayChangedSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_get_line_tag_info
 */

TEST(Logger, GetLineTagInfo)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_build_message
 */

TEST(Logger, BuildMessage)
{
    char *str;
    const char *start = "2026-11-15 10:00:00.123456Z\tnick\t";

    POINTERS_EQUAL(NULL, logger_build_message (NULL, NULL, 0));
    POINTERS_EQUAL(NULL, logger_build_message (NULL, "test", 0));
    POINTERS_EQUAL(NULL, logger_build_message (start, NULL, 0));

    /* Single line */
    WEE_TEST_STR(start, logger_build_message (start, "", 0));
    WEE_TEST_STR(start, logger_build_message (start, "", 1));
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tnick\tline 1",
                 logger_build_message (start, "line 1", 0));
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tnick\tline 1",
                 logger_build_message (start, "line 1", 1));
    WEE_TEST_STR("\t\ttab\tin message",
                 logger_build_message ("\t\t", "tab\tin message", 0));

    /* Multiline, not split */
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tnick\tline 1\n"
                 "\t\tline 2\n"
                 "\t\tline 3",
                 logger_build_message (start, "line 1\nline 2\rline 3", 0));
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tnick\t\n"
                 "\t\tline 2\n"
                 "\t\t\n"
                 "\t\t\n"
                 "\t\t",
                 logger_build_message (start, "\nline 2\n\r\n", 0));
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tnick\tline 1\n"
                 "\t\t2026-01-01 00:00:00\tfake\tmessage",
                 logger_build_message (
                     start, "line 1\n2026-01-01 00:00:00\tfake\tmessage", 0));

    /* Multiline prefix */
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tA\n"
                 "\t\t2026-01-01 00:00:00\tfake\tB",
                 logger_build_message ("2026-11-15 10:00:00.123456Z\tA\n"
                                       "2026-01-01 00:00:00\t",
                                       "fake\tB", 0));
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tA\n"
                 "\t\tB\tline 1\n"
                 "\t\tline 2",
                 logger_build_message ("2026-11-15 10:00:00.123456Z\tA\rB\t",
                                       "line 1\nline 2", 0));
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tA\n"
                 "\t\tB\tline 1\n"
                 "2026-11-15 10:00:00.123456Z\tA\n"
                 "\t\tB\tline 2",
                 logger_build_message ("2026-11-15 10:00:00.123456Z\tA\nB\t",
                                       "line 1\nline 2", 1));

    /* Multiline, split */
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tnick\tline 1\n"
                 "2026-11-15 10:00:00.123456Z\tnick\tline 2\n"
                 "2026-11-15 10:00:00.123456Z\tnick\tline 3",
                 logger_build_message (start, "line 1\nline 2\rline 3", 1));
    WEE_TEST_STR("2026-11-15 10:00:00.123456Z\tnick\t\n"
                 "2026-11-15 10:00:00.123456Z\tnick\tline 2\n"
                 "2026-11-15 10:00:00.123456Z\tnick\t",
                 logger_build_message (start, "\nline 2\n", 1));
}

/*
 * Test functions:
 *   logger_print_cb
 */

TEST(Logger, PrintCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   logger_timer_cb
 */

TEST(Logger, TimerCb)
{
    /* TODO: write tests */
}
