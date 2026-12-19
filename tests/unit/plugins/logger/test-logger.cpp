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

/* Test logger functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include "src/core/core-config-file.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/logger/logger.h"
#include "src/plugins/logger/logger-config.h"

extern int logger_has_dir_separator (const char *string,
                                     const char *dir_separator);
extern char *logger_get_mask_expanded (struct t_gui_buffer *buffer,
                                       const char *mask);
}

TEST_GROUP(Logger)
{
    void teardown ()
    {
        /* restore state if a test failed in the middle */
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
    /* TODO: write tests */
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

    /* empty mask */
    WEE_TEST_STR("", logger_get_mask_expanded (gui_buffers, ""));

    /* mask without any special char */
    WEE_TEST_STR("test.weechatlog",
                 logger_get_mask_expanded (gui_buffers, "test.weechatlog"));

    /* local variable of buffer is expanded (buffer "name" == "weechat") */
    WEE_TEST_STR("weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers, "$name.weechatlog"));

    /* directory separators of the mask itself are kept as directory levels */
    WEE_TEST_STR("dir1/dir2/weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/dir2/$name.weechatlog"));

    gui_buffer_set (gui_buffers, "localvar_set_testmask", "aaa/bbb");

    /*
     * a directory separator inside a local variable value is replaced and can
     * not add a directory level to the path
     */
    WEE_TEST_STR("aaa_bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "-", 1);
    WEE_TEST_STR("dir1/aaa-bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));

    /*
     * replacement char containing a directory separator: the directory
     * separators are replaced by "_"
     */
    config_file_option_set (logger_config_file_replacement_char, "/", 1);
    WEE_TEST_STR("dir1/aaa_bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    config_file_option_set (logger_config_file_replacement_char, "a/", 1);
    WEE_TEST_STR("dir1/aaa_bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));

    /* empty replacement char: the directory separators are removed */
    config_file_option_set (logger_config_file_replacement_char, "", 1);
    WEE_TEST_STR("dir1/aaabbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask.weechatlog"));
    config_file_option_reset (logger_config_file_replacement_char, 1);

#ifdef __CYGWIN__
    /*
     * on Cygwin, a backslash is also a directory separator: it is replaced
     * in each directory level, before the check of levels "." and ".."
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
     * path traversal: the char used internally to protect directory separators
     * (0x01) must not be turned into a directory separator when it comes from a
     * local variable value (it is kept as-is in the file name)
     */
    gui_buffer_set (gui_buffers, "localvar_set_testmask",
                    "aaa\001..\001..\001bbb");
    WEE_TEST_STR("aaa\001..\001..\001bbb.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask.weechatlog"));

    /*
     * a directory level which is "." or ".." after expansion of local
     * variables can not refer to the current or parent directory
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
     * level which becomes "." or ".." after the replacement of directory
     * separators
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

    /* other replacement char */
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "..");
    config_file_option_set (logger_config_file_replacement_char, "-", 1);
    WEE_TEST_STR("dir1/--/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1/$testmask/test.weechatlog"));

    /*
     * replacement char empty or containing a dot or a directory separator:
     * the dots are replaced by "_"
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
     * a directory level which is empty after expansion of local variables
     * is replaced (it would remove a level or make the path absolute)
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

    /* empty levels of the mask itself are kept */
    WEE_TEST_STR("dir1//weechat.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "dir1//$name.weechatlog"));

    /* conversion to lower case */
    config_file_option_set (logger_config_file_name_lower_case, "on", 1);
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "ABC");
    WEE_TEST_STR("dir1/abc/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "DIR1/$testmask/Test.weechatlog"));
    config_file_option_set (logger_config_file_name_lower_case, "off", 1);
    WEE_TEST_STR("DIR1/ABC/Test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "DIR1/$testmask/Test.weechatlog"));

    /* replacement char converted to lower case */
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
     * invalid UTF-8 (overlong encoding of "." and "/"): the checks are done
     * after the conversion to lower case, so the level can not refer to the
     * parent directory and can not add a directory level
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

    /* level which becomes empty after conversion to lower case */
    gui_buffer_set (gui_buffers, "localvar_set_testmask", "\xC0\x80");
    WEE_TEST_STR("_/test.weechatlog",
                 logger_get_mask_expanded (gui_buffers,
                                           "$testmask/test.weechatlog"));

    /*
     * replacement char which becomes a directory separator or a dot after
     * conversion to lower case: "_" is used instead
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

    /* "." and ".." in the mask itself are kept */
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

    /* path with a final directory separator */
    config_file_option_set (logger_config_file_path, "/tmp/logs/", 1);
    WEE_TEST_STR("/tmp/logs/core.weechat.weechatlog",
                 logger_get_filename (gui_buffers));

    /* empty path */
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
