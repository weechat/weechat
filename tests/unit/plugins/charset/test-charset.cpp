/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test charset functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-modifier.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/charset/charset.h"

extern struct t_config_file *charset_config_file;
extern struct t_config_option *charset_default_decode;
extern struct t_config_option *charset_default_encode;
extern struct t_config_section *charset_config_section_decode;
extern struct t_config_section *charset_config_section_encode;
extern char *charset_terminal;
extern char *charset_internal;

extern int charset_decode_is_allowed (const char *charset);
extern int charset_check_charset_decode_cb (const void *pointer, void *data,
                                            struct t_config_option *option,
                                            const char *value);
extern int charset_config_create_option (const void *pointer, void *data,
                                         struct t_config_file *config_file,
                                         struct t_config_section *section,
                                         const char *option_name,
                                         const char *value);
extern int charset_check (const char *charset);
extern const char *charset_get (struct t_config_section *section,
                                const char *name,
                                struct t_config_option *default_charset);
extern char *charset_decode_cb (const void *pointer, void *data,
                                const char *modifier,
                                const char *modifier_data,
                                const char *string);
extern char *charset_encode_cb (const void *pointer, void *data,
                                const char *modifier,
                                const char *modifier_data,
                                const char *string);
extern void charset_set (struct t_config_section *section, const char *type,
                         const char *name, const char *value);
extern void charset_display_charsets (void);
}

#define WEE_CHECK_MSG(__message)                                        \
    RECORD_CHECK_MSG("core.weechat", "", __message, NULL);

#define WEE_CHECK_MSG_ERROR(__message)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=", __message, NULL);

#define WEE_CHECK_OPTION(__section, __name, __value)                    \
    ptr_option = config_file_search_option (charset_config_file,       \
                                            __section, __name);         \
    if (__value)                                                        \
    {                                                                   \
        CHECK(ptr_option);                                              \
        STRCMP_EQUAL(__value, CONFIG_STRING(ptr_option));               \
    }                                                                   \
    else                                                                \
    {                                                                   \
        POINTERS_EQUAL(NULL, ptr_option);                               \
    }

#define MSG_UTF8_NOT_ALLOWED                                            \
    "charset: UTF-8 is not allowed in charset decoding options (it is " \
    "internal and default charset: decode of UTF-8 is OK even if you "  \
    "specify another charset to decode)"

TEST_GROUP(Charset)
{
    void teardown ()
    {
        record_stop ();
        config_file_section_free_options (charset_config_section_decode);
        config_file_section_free_options (charset_config_section_encode);
        run_cmd_quiet ("/mute /unset -mask charset.default.*");
    }
};

/*
 * Test functions:
 *   charset_decode_is_allowed
 *   charset_check_charset_decode_cb
 */

TEST(Charset, DecodeIsAllowed)
{
    record_start ();

    LONGS_EQUAL(1, charset_decode_is_allowed ("iso-8859-1"));
    LONGS_EQUAL(1, charset_decode_is_allowed ("utf-16"));
    LONGS_EQUAL(1, charset_check_charset_decode_cb (NULL, NULL, NULL,
                                                    "cp1252"));
    RECORD_CHECK_NO_MSG();

    LONGS_EQUAL(0, charset_decode_is_allowed ("utf-8"));
    WEE_CHECK_MSG_ERROR(MSG_UTF8_NOT_ALLOWED);
    record_stop ();
    record_start ();
    LONGS_EQUAL(0, charset_decode_is_allowed ("UTF-8"));
    LONGS_EQUAL(0, charset_decode_is_allowed ("utf8"));
    LONGS_EQUAL(0, charset_decode_is_allowed ("UTF8"));
    LONGS_EQUAL(0, charset_check_charset_decode_cb (NULL, NULL, NULL,
                                                    "Utf-8"));
    LONGS_EQUAL(4, record_count_messages ());
}

/*
 * Test functions:
 *   charset_config_reload
 */

TEST(Charset, ConfigReload)
{
    struct t_config_option *ptr_option;

    charset_set (charset_config_section_decode, "decode", "test.reload",
                 "iso-8859-1");
    charset_set (charset_config_section_encode, "encode", "test.reload",
                 "iso-8859-1");
    WEE_CHECK_OPTION(charset_config_section_decode, "test.reload",
                     "iso-8859-1");
    WEE_CHECK_OPTION(charset_config_section_encode, "test.reload",
                     "iso-8859-1");

    /* Options not saved in file are removed by the reload. */
    run_cmd_quiet ("/mute /reload charset");
    WEE_CHECK_OPTION(charset_config_section_decode, "test.reload", NULL);
    WEE_CHECK_OPTION(charset_config_section_encode, "test.reload", NULL);
}

/*
 * Test functions:
 *   charset_check
 */

TEST(Charset, Check)
{
    LONGS_EQUAL(0, charset_check (NULL));
    LONGS_EQUAL(0, charset_check (""));
    LONGS_EQUAL(0, charset_check ("invalid_charset"));

    LONGS_EQUAL(1, charset_check ("iso-8859-1"));
    LONGS_EQUAL(1, charset_check ("ISO-8859-15"));
    LONGS_EQUAL(1, charset_check ("UTF-8"));
}

/*
 * Test functions:
 *   charset_config_create_option
 */

TEST(Charset, ConfigCreateOption)
{
    struct t_config_option *ptr_option;

    record_start ();

    /* New option. */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_encode,
                                              "test.encode", "iso-8859-1"));
    WEE_CHECK_OPTION(charset_config_section_encode, "test.encode",
                     "iso-8859-1");
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_decode,
                                              "test.decode", "cp1252"));
    WEE_CHECK_OPTION(charset_config_section_decode, "test.decode", "cp1252");

    /* Update an existing option. */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_CHANGED,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_encode,
                                              "test.encode", "iso-8859-15"));
    WEE_CHECK_OPTION(charset_config_section_encode, "test.encode",
                     "iso-8859-15");
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_encode,
                                              "test.encode", "iso-8859-15"));
    RECORD_CHECK_NO_MSG();

    /* UTF-8 not allowed in decode section (new or existing option). */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_ERROR,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_decode,
                                              "test.decode2", "utf-8"));
    WEE_CHECK_MSG_ERROR(MSG_UTF8_NOT_ALLOWED);
    LONGS_EQUAL(1, record_count_messages ());
    WEE_CHECK_OPTION(charset_config_section_decode, "test.decode2", NULL);
    record_stop ();
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_ERROR,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_decode,
                                              "test.decode", "utf-8"));
    WEE_CHECK_MSG_ERROR(MSG_UTF8_NOT_ALLOWED);
    LONGS_EQUAL(1, record_count_messages ());
    WEE_CHECK_OPTION(charset_config_section_decode, "test.decode", "cp1252");

    /* UTF-8 allowed in encode section. */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_encode,
                                              "test.encode2", "utf-8"));
    WEE_CHECK_OPTION(charset_config_section_encode, "test.encode2", "utf-8");

    /* Empty value: option removed. */
    record_stop ();
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_encode,
                                              "test.encode", ""));
    WEE_CHECK_OPTION(charset_config_section_encode, "test.encode", NULL);
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_decode,
                                              "test.decode", NULL));
    WEE_CHECK_OPTION(charset_config_section_decode, "test.decode", NULL);

    /* Empty value for an option that does not exist: nothing done. */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                charset_config_create_option (NULL, NULL,
                                              charset_config_file,
                                              charset_config_section_decode,
                                              "test.decode3", ""));
    WEE_CHECK_OPTION(charset_config_section_decode, "test.decode3", NULL);
    RECORD_CHECK_NO_MSG();
}

/*
 * Test functions:
 *   charset_get
 */

TEST(Charset, Get)
{
    charset_set (charset_config_section_decode, "decode", "irc",
                 "iso-8859-15");
    charset_set (charset_config_section_decode, "decode", "irc.libera",
                 "cp1252");
    charset_set (charset_config_section_decode, "decode",
                 "irc.libera.#test", "iso-8859-2");
    charset_set (charset_config_section_encode, "encode", "irc.oftc",
                 "iso-8859-1");
    run_cmd_quiet ("/mute /set charset.default.decode \"koi8-r\"");

    /* Most specific option first. */
    STRCMP_EQUAL("iso-8859-2",
                 charset_get (charset_config_section_decode,
                              "irc.libera.#test", charset_default_decode));
    STRCMP_EQUAL("cp1252",
                 charset_get (charset_config_section_decode,
                              "irc.libera.#other", charset_default_decode));
    STRCMP_EQUAL("cp1252",
                 charset_get (charset_config_section_decode,
                              "irc.libera", charset_default_decode));
    STRCMP_EQUAL("iso-8859-15",
                 charset_get (charset_config_section_decode,
                              "irc.oftc.#test", charset_default_decode));
    STRCMP_EQUAL("iso-8859-15",
                 charset_get (charset_config_section_decode,
                              "irc", charset_default_decode));

    /* Empty parts in name. */
    STRCMP_EQUAL("iso-8859-15",
                 charset_get (charset_config_section_decode,
                              "irc.", charset_default_decode));
    STRCMP_EQUAL("iso-8859-15",
                 charset_get (charset_config_section_decode,
                              "irc..#test", charset_default_decode));
    STRCMP_EQUAL("koi8-r",
                 charset_get (charset_config_section_decode,
                              ".irc", charset_default_decode));
    STRCMP_EQUAL("koi8-r",
                 charset_get (charset_config_section_decode,
                              "...", charset_default_decode));

    /* No option found: default charset. */
    STRCMP_EQUAL("koi8-r",
                 charset_get (charset_config_section_decode,
                              "xfer.test", charset_default_decode));
    STRCMP_EQUAL("koi8-r",
                 charset_get (charset_config_section_decode,
                              "", charset_default_decode));
    STRCMP_EQUAL("koi8-r",
                 charset_get (charset_config_section_decode,
                              "ir", charset_default_decode));

    /* Encode section. */
    STRCMP_EQUAL("iso-8859-1",
                 charset_get (charset_config_section_encode,
                              "irc.oftc.#test", charset_default_encode));
    POINTERS_EQUAL(NULL,
                   charset_get (charset_config_section_encode,
                                "irc.libera.#test", charset_default_encode));
    run_cmd_quiet ("/mute /set charset.default.encode \"cp1252\"");
    STRCMP_EQUAL("cp1252",
                 charset_get (charset_config_section_encode,
                              "irc.libera.#test", charset_default_encode));
}

/*
 * Test functions:
 *   charset_decode_cb
 *   charset_encode_cb
 */

TEST(Charset, DecodeEncode)
{
    char *str;

    charset_set (charset_config_section_decode, "decode", "test.latin1",
                 "iso-8859-1");
    charset_set (charset_config_section_encode, "encode", "test.latin1",
                 "iso-8859-1");
    run_cmd_quiet ("/mute /set charset.default.decode \"iso-8859-15\"");

    /* Decode with a specific charset. */
    str = charset_decode_cb (NULL, NULL, "charset_decode", "test.latin1",
                             "caf\xe9 \xa4");
    STRCMP_EQUAL("café ¤", str);
    free (str);

    /* Decode with the default charset. */
    str = charset_decode_cb (NULL, NULL, "charset_decode", "test.other",
                             "caf\xe9 \xa4");
    STRCMP_EQUAL("café €", str);
    free (str);

    /* Valid UTF-8 is not decoded. */
    str = charset_decode_cb (NULL, NULL, "charset_decode", "test.latin1",
                             "café");
    STRCMP_EQUAL("café", str);
    free (str);

    /* No charset: nothing done. */
    run_cmd_quiet ("/mute /set charset.default.decode \"\"");
    POINTERS_EQUAL(NULL,
                   charset_decode_cb (NULL, NULL, "charset_decode",
                                      "test.other", "caf\xe9"));

    /* Encode with a specific charset. */
    str = charset_encode_cb (NULL, NULL, "charset_encode", "test.latin1",
                             "café");
    STRCMP_EQUAL("caf\xe9", str);
    free (str);

    /* No charset: nothing done. */
    POINTERS_EQUAL(NULL,
                   charset_encode_cb (NULL, NULL, "charset_encode",
                                      "test.other", "café"));

    /* Encode with the default charset. */
    run_cmd_quiet ("/mute /set charset.default.encode \"iso-8859-15\"");
    str = charset_encode_cb (NULL, NULL, "charset_encode", "test.other",
                             "café €");
    STRCMP_EQUAL("caf\xe9 \xa4", str);
    free (str);

    /* Debug messages. */
    record_start ();
    run_cmd_quiet ("/mute /debug set charset 1");
    str = charset_decode_cb (NULL, NULL, "charset_decode", "test.latin1",
                             "caf\xe9");
    STRCMP_EQUAL("café", str);
    free (str);
    WEE_CHECK_MSG("charset: debug: using 'decode' charset: iso-8859-1 "
                  "(modifier=\"charset_decode\", "
                  "modifier_data=\"test.latin1\", string=\"caf?\")");
    str = charset_encode_cb (NULL, NULL, "charset_encode", "test.latin1",
                             "café");
    STRCMP_EQUAL("caf\xe9", str);
    free (str);
    WEE_CHECK_MSG("charset: debug: using 'encode' charset: iso-8859-1 "
                  "(modifier=\"charset_encode\", "
                  "modifier_data=\"test.latin1\", string=\"café\")");
    run_cmd_quiet ("/mute /debug set charset 0");
    record_stop ();

    /* With modifiers. */
    str = hook_modifier_exec (NULL, "charset_encode", "test.latin1", "café");
    STRCMP_EQUAL("caf\xe9", str);
    free (str);
    str = hook_modifier_exec (NULL, "charset_decode", "test.latin1",
                              "caf\xe9");
    STRCMP_EQUAL("café", str);
    free (str);
}

/*
 * Test functions:
 *   charset_set
 */

TEST(Charset, Set)
{
    struct t_config_option *ptr_option;

    record_start ();

    charset_set (charset_config_section_encode, "encode", "test.set",
                 "iso-8859-1");
    WEE_CHECK_MSG("charset: encode, \"test.set\" => iso-8859-1");
    WEE_CHECK_OPTION(charset_config_section_encode, "test.set", "iso-8859-1");

    charset_set (charset_config_section_encode, "encode", "test.set",
                 "iso-8859-15");
    WEE_CHECK_MSG("charset: encode, \"test.set\" => iso-8859-15");
    WEE_CHECK_OPTION(charset_config_section_encode, "test.set",
                     "iso-8859-15");

    charset_set (charset_config_section_encode, "encode", "test.set", NULL);
    WEE_CHECK_MSG("charset: encode, \"test.set\": removed");
    WEE_CHECK_OPTION(charset_config_section_encode, "test.set", NULL);

    /* Remove a charset not set: nothing done. */
    record_stop ();
    record_start ();
    charset_set (charset_config_section_encode, "encode", "test.set", NULL);
    charset_set (charset_config_section_encode, "encode", "test.set", "");
    RECORD_CHECK_NO_MSG();

    /* Error: no message displayed. */
    record_stop ();
    record_start ();
    charset_set (charset_config_section_decode, "decode", "test.set",
                 "utf-8");
    WEE_CHECK_MSG_ERROR(MSG_UTF8_NOT_ALLOWED);
    LONGS_EQUAL(1, record_count_messages ());
    WEE_CHECK_OPTION(charset_config_section_decode, "test.set", NULL);
}

/*
 * Test functions:
 *   charset_display_charsets
 */

TEST(Charset, DisplayCharsets)
{
    char str_msg[1024];

    CHECK(charset_terminal);
    CHECK(charset_internal);
    STRCMP_EQUAL("UTF-8", charset_internal);

    snprintf (str_msg, sizeof (str_msg), "charset: terminal: %s, internal: UTF-8",
              charset_terminal);

    record_start ();
    charset_display_charsets ();
    WEE_CHECK_MSG(str_msg);
}

/*
 * Test functions:
 *   charset_command_cb
 */

TEST(Charset, Command)
{
    struct t_config_option *ptr_option;
    char str_msg[1024];

    record_start ();

    /* Display charsets. */
    snprintf (str_msg, sizeof (str_msg), "charset: terminal: %s, internal: UTF-8",
              charset_terminal);
    run_cmd ("/charset");
    WEE_CHECK_MSG(str_msg);

    /* Errors. */
    run_cmd ("/charset invalid_charset");
    WEE_CHECK_MSG_ERROR("charset: invalid charset: \"invalid_charset\"");
    run_cmd ("/charset decode");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/charset decode\" "
                        "(help on command: /help charset)");
    run_cmd ("/charset encode");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/charset encode\" "
                        "(help on command: /help charset)");
    run_cmd ("/charset decode invalid_charset");
    WEE_CHECK_MSG_ERROR("charset: invalid charset: \"invalid_charset\"");
    run_cmd ("/charset xxx iso-8859-1");
    WEE_CHECK_MSG_ERROR(
        "charset: wrong charset type (decode or encode expected)");
    WEE_CHECK_OPTION(charset_config_section_decode, "core.weechat", NULL);
    WEE_CHECK_OPTION(charset_config_section_encode, "core.weechat", NULL);

    /* Decode/encode charset. */
    record_stop ();
    record_start ();
    run_cmd ("/charset decode iso-8859-15");
    WEE_CHECK_MSG("charset: decode, \"core.weechat\" => iso-8859-15");
    WEE_CHECK_OPTION(charset_config_section_decode, "core.weechat",
                     "iso-8859-15");
    WEE_CHECK_OPTION(charset_config_section_encode, "core.weechat", NULL);
    run_cmd ("/charset encode cp1252");
    WEE_CHECK_MSG("charset: encode, \"core.weechat\" => cp1252");
    WEE_CHECK_OPTION(charset_config_section_decode, "core.weechat",
                     "iso-8859-15");
    WEE_CHECK_OPTION(charset_config_section_encode, "core.weechat", "cp1252");

    /* Both charsets. */
    run_cmd ("/charset iso-8859-1");
    WEE_CHECK_MSG("charset: decode, \"core.weechat\" => iso-8859-1");
    WEE_CHECK_MSG("charset: encode, \"core.weechat\" => iso-8859-1");
    WEE_CHECK_OPTION(charset_config_section_decode, "core.weechat",
                     "iso-8859-1");
    WEE_CHECK_OPTION(charset_config_section_encode, "core.weechat",
                     "iso-8859-1");

    /* Reset charsets. */
    record_stop ();
    record_start ();
    run_cmd ("/charset reset");
    WEE_CHECK_MSG("charset: decode, \"core.weechat\": removed");
    WEE_CHECK_MSG("charset: encode, \"core.weechat\": removed");
    WEE_CHECK_OPTION(charset_config_section_decode, "core.weechat", NULL);
    WEE_CHECK_OPTION(charset_config_section_encode, "core.weechat", NULL);

    /* Reset charsets: only the charsets set are removed. */
    record_stop ();
    record_start ();
    run_cmd ("/charset reset");
    RECORD_CHECK_NO_MSG();
    run_cmd ("/charset encode cp1252");
    record_stop ();
    record_start ();
    run_cmd ("/charset reset");
    WEE_CHECK_MSG("charset: encode, \"core.weechat\": removed");
    LONGS_EQUAL(1, record_count_messages ());

    /* Local variable "charset_modifier" in buffer. */
    record_stop ();
    record_start ();
    run_cmd_quiet ("/buffer setvar charset_modifier test.modifier");
    run_cmd ("/charset encode iso-8859-1");
    WEE_CHECK_MSG("charset: encode, \"test.modifier\" => iso-8859-1");
    WEE_CHECK_OPTION(charset_config_section_encode, "test.modifier",
                     "iso-8859-1");
    WEE_CHECK_OPTION(charset_config_section_encode, "core.weechat", NULL);
    run_cmd_quiet ("/buffer delvar charset_modifier");
}
