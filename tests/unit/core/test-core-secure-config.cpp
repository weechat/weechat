/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test secured data configuration functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include "src/core/weechat.h"
#include "src/core/core-config-file.h"
#include "src/core/core-crypto.h"
#include "src/core/core-dir.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-secure.h"
#include "src/plugins/plugin.h"
#include "src/core/core-secure-config.h"
#include "src/core/core-string.h"
#include "src/gui/gui-chat.h"
#include "src/gui/gui-window.h"

extern int secure_config_loading;
extern int secure_kdf_memory_cost;
extern struct t_secure_kdf_key secure_kdf_key_last;
extern struct t_config_section *secure_config_section_data;
extern char *secure_config_get_passphrase_from_command (const char *command);
extern int secure_config_reload_cb (const void *pointer, void *data,
                                    struct t_config_file *config_file);
extern int secure_config_check_crypt_option_cb (const void *pointer,
                                                void *data,
                                                struct t_config_option *option,
                                                const char *value);
extern int secure_config_data_read_cb (const void *pointer, void *data,
                                       struct t_config_file *config_file,
                                       struct t_config_section *section,
                                       const char *option_name,
                                       const char *value);
extern void secure_config_data_write_map_cb (void *data,
                                             struct t_hashtable *hashtable,
                                             const void *key,
                                             const void *value);
extern void secure_config_data_write_map_encrypted_cb (
    void *data, struct t_hashtable *hashtable,
    const void *key, const void *value);
}

#define TEST_PASSPHRASE "test_passphrase"

/*
 * Encrypt data with a passphrase and return it encoded in base16, as stored
 * in file sec.conf.
 *
 * Note: result must be freed after use.
 */

char *
test_secure_config_encrypt (const char *passphrase, const char *data)
{
    char *buffer, *buffer_base16;
    int length_buffer, rc;

    buffer = NULL;
    length_buffer = 0;
    rc = secure_encrypt_data (
        data, strlen (data) + 1,
        weecrypto_get_hash_algo (
            config_file_option_string (secure_config_crypt_hash_algo)),
        weecrypto_get_cipher (
            config_file_option_string (secure_config_crypt_cipher)),
        passphrase,
        &buffer,
        &length_buffer);
    if ((rc != 0) || !buffer)
        return NULL;

    buffer_base16 = (char *)malloc ((length_buffer * 2) + 1);
    if (buffer_base16)
        string_base16_encode (buffer, length_buffer, buffer_base16);
    free (buffer);

    return buffer_base16;
}

/*
 * Return content of file sec.conf.
 *
 * Note: result must be freed after use.
 */

char *
test_secure_config_get_file (void)
{
    char *path, *content;

    if (string_asprintf (&path, "%s/sec.conf", weechat_config_dir) < 0)
        return NULL;
    content = dir_file_get_content (path);
    free (path);

    return content;
}

TEST_GROUP(CoreSecureConfig)
{
    char *old_passphrase = NULL;

    void setup ()
    {
        /* The passphrase must never be asked to the user in tests. */
        CHECK(gui_init_ok);

        old_passphrase = (secure_passphrase) ?
            strdup (secure_passphrase) : NULL;
        free (secure_passphrase);
        secure_passphrase = NULL;
        hashtable_remove_all (secure_hashtable_data);
        hashtable_remove_all (secure_hashtable_data_encrypted);
        secure_data_encrypted = 0;
    }

    void teardown ()
    {
        record_stop ();
        hashtable_remove_all (secure_hashtable_data);
        hashtable_remove_all (secure_hashtable_data_encrypted);
        secure_data_encrypted = 0;
        free (secure_passphrase);
        secure_passphrase = old_passphrase;
        old_passphrase = NULL;
        config_file_option_reset (secure_config_crypt_cipher, 1);
        config_file_option_reset (secure_config_crypt_hash_algo, 1);
        config_file_option_reset (secure_config_crypt_passphrase_command, 1);
        config_file_option_reset (secure_config_crypt_salt, 1);
        secure_config_write ();
    }

    /* Call the read callback for a data in section "data". */

    int read_data (const char *name, const char *value)
    {
        return secure_config_data_read_cb (NULL, NULL,
                                           secure_config_file,
                                           secure_config_section_data,
                                           name, value);
    }
};

/* Number of signals SIGALRM received. */
volatile sig_atomic_t test_secure_config_sigalrm_count = 0;

/*
 * Callback for signal SIGALRM: count signals received.
 */

void
test_secure_config_sigalrm_cb (int signum)
{
    (void) signum;

    test_secure_config_sigalrm_count = test_secure_config_sigalrm_count + 1;
}

/*
 * Test functions:
 *   secure_config_get_passphrase_from_command
 */

TEST(CoreSecureConfig, GetPassphraseFromCommand)
{
    struct sigaction action, old_action;
    struct itimerval timer, old_timer;
    char *str;

    WEE_TEST_STR("secret",
                 secure_config_get_passphrase_from_command ("echo secret"));

    /* Only the first line is used, "\r" is ignored. */
    WEE_TEST_STR("abc",
                 secure_config_get_passphrase_from_command (
                     "printf 'abc\\r\\ndef\\n'"));

    /* Empty output. */
    WEE_TEST_STR(NULL, secure_config_get_passphrase_from_command ("true"));
    WEE_TEST_STR(NULL,
                 secure_config_get_passphrase_from_command ("printf '\\n'"));

    /* Passphrase is truncated to the max length. */
    str = secure_config_get_passphrase_from_command ("printf '%05000d' 1");
    CHECK(str);
    LONGS_EQUAL(SECURE_PASSPHRASE_MAX_LENGTH, strlen (str));
    LONGS_EQUAL('0', str[0]);
    LONGS_EQUAL('0', str[SECURE_PASSPHRASE_MAX_LENGTH - 1]);
    free (str);

    /*
     * Read interrupted by signals (handler without SA_RESTART): the read is
     * retried and the whole output is returned.
     */
    memset (&action, 0, sizeof (action));
    sigemptyset (&action.sa_mask);
    action.sa_flags = 0;
    action.sa_handler = &test_secure_config_sigalrm_cb;
    sigaction (SIGALRM, &action, &old_action);
    memset (&timer, 0, sizeof (timer));
    timer.it_interval.tv_usec = 100;
    timer.it_value.tv_usec = 100;
    test_secure_config_sigalrm_count = 0;
    setitimer (ITIMER_REAL, &timer, &old_timer);
    str = secure_config_get_passphrase_from_command (
        "i=0; while [ $i -lt 3000 ]; do i=$((i+1)); done; echo abc");
    setitimer (ITIMER_REAL, &old_timer, NULL);
    /*
     * Discard any signal SIGALRM still pending, possibly on another thread
     * (macOS), before restoring the old action (default action terminates
     * the process).
     */
    action.sa_handler = SIG_IGN;
    sigaction (SIGALRM, &action, NULL);
    sigaction (SIGALRM, &old_action, NULL);
    CHECK(test_secure_config_sigalrm_count > 0);
    STRCMP_EQUAL("abc", str);
    free (str);
}

/*
 * Test functions:
 *   secure_config_check_crypt_option_cb
 */

TEST(CoreSecureConfig, CheckCryptOptionCb)
{
    /* No encrypted data: any change is allowed. */
    LONGS_EQUAL(1, secure_config_check_crypt_option_cb (
                    NULL, NULL, secure_config_crypt_cipher, "aes128"));

    /* Encrypted data: changes are refused, except when reading the file. */
    hashtable_set (secure_hashtable_data_encrypted, "test", "0123");
    record_start ();
    LONGS_EQUAL(0, secure_config_check_crypt_option_cb (
                    NULL, NULL, secure_config_crypt_cipher, "aes128"));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Option sec.crypt.cipher cannot be changed because "
                     "there are still encrypted data",
                     NULL);
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_ERROR,
                config_file_option_set (secure_config_crypt_hash_algo,
                                        "sha512", 1));
    STRCMP_EQUAL("sha256",
                 config_file_option_string (secure_config_crypt_hash_algo));

    secure_config_loading = 1;
    LONGS_EQUAL(1, secure_config_check_crypt_option_cb (
                    NULL, NULL, secure_config_crypt_cipher, "aes128"));
    secure_config_loading = 0;
}

/*
 * Test functions:
 *   secure_config_data_read_cb
 */

TEST(CoreSecureConfig, DataReadCb)
{
    char *value;

    /* Invalid name or value: ignored. */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                read_data (NULL, "value"));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                read_data ("name", NULL));
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                read_data ("name", ""));
    LONGS_EQUAL(0, secure_hashtable_data->items_count);

    /* Data not encrypted. */
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE,
                read_data (SECURE_DATA_PASSPHRASE_FLAG, "off"));
    LONGS_EQUAL(0, secure_data_encrypted);
    read_data ("name1", "value1");
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));

    /* Data encrypted, passphrase is set: data is decrypted. */
    secure_passphrase = strdup (TEST_PASSPHRASE);
    read_data (SECURE_DATA_PASSPHRASE_FLAG, "on");
    LONGS_EQUAL(1, secure_data_encrypted);
    value = test_secure_config_encrypt (TEST_PASSPHRASE, "value2");
    CHECK(value);
    read_data ("name2", value);
    STRCMP_EQUAL("value2",
                 (const char *)hashtable_get (secure_hashtable_data, "name2"));
    POINTERS_EQUAL(NULL, hashtable_get (secure_hashtable_data_encrypted,
                                        "name2"));

    /* Data encrypted, passphrase not set: data is kept encrypted. */
    free (secure_passphrase);
    secure_passphrase = NULL;
    record_start ();
    read_data ("name3", value);
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Passphrase is not set, unable to decrypt data \"name3\"",
                     NULL);
    POINTERS_EQUAL(NULL, hashtable_get (secure_hashtable_data, "name3"));
    STRCMP_EQUAL(value,
                 (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                              "name3"));
    free (value);
}

/*
 * Test functions:
 *   secure_config_data_write_cb
 *   secure_config_data_write_map_cb
 *   secure_config_write
 *   secure_config_read
 */

TEST(CoreSecureConfig, WriteReadPlain)
{
    char *content;

    /* No data: no passphrase flag. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    POINTERS_EQUAL(NULL, strstr (content, SECURE_DATA_PASSPHRASE_FLAG));
    free (content);

    /* No passphrase: data is written as plain text. */
    hashtable_set (secure_hashtable_data, "name1", "value1");
    hashtable_set (secure_hashtable_data, "name2", "value 2");
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    CHECK(strstr (content,
                  "[data]\n"
                  SECURE_DATA_PASSPHRASE_FLAG " = off\n"
                  "name1 = \"value1\"\n"
                  "name2 = \"value 2\"\n"));
    free (content);

    hashtable_remove_all (secure_hashtable_data);
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK, secure_config_read ());
    LONGS_EQUAL(0, secure_data_encrypted);
    LONGS_EQUAL(2, secure_hashtable_data->items_count);
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    STRCMP_EQUAL("value 2",
                 (const char *)hashtable_get (secure_hashtable_data, "name2"));
    LONGS_EQUAL(0, secure_hashtable_data_encrypted->items_count);
}

/*
 * Test functions:
 *   secure_config_data_write_cb
 *   secure_config_data_write_map_cb
 *   secure_config_data_write_map_encrypted_cb
 *   secure_config_write
 *   secure_config_read
 */

TEST(CoreSecureConfig, WriteReadEncrypted)
{
    char *content, *content2;

    /* Passphrase set: data is encrypted. */
    secure_passphrase = strdup (TEST_PASSPHRASE);
    hashtable_set (secure_hashtable_data, "name1", "value1");
    hashtable_set (secure_hashtable_data, "name2", "value 2");
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    CHECK(strstr (content, SECURE_DATA_PASSPHRASE_FLAG " = on\n"));
    CHECK(strstr (content, "name1 = \""));
    CHECK(strstr (content, "name2 = \""));
    POINTERS_EQUAL(NULL, strstr (content, "value1"));
    POINTERS_EQUAL(NULL, strstr (content, "value 2"));

    /* Read file with the passphrase: data is decrypted. */
    hashtable_remove_all (secure_hashtable_data);
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK, secure_config_read ());
    LONGS_EQUAL(1, secure_data_encrypted);
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    STRCMP_EQUAL("value 2",
                 (const char *)hashtable_get (secure_hashtable_data, "name2"));
    LONGS_EQUAL(0, secure_hashtable_data_encrypted->items_count);

    /*
     * Read file with a wrong passphrase: data is kept encrypted and the last
     * key derived (with the wrong passphrase) is freed.
     */
    free (secure_passphrase);
    secure_passphrase = strdup ("wrong");
    hashtable_remove_all (secure_hashtable_data);
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK, secure_config_read ());
    record_stop ();
    LONGS_EQUAL(0, secure_hashtable_data->items_count);
    LONGS_EQUAL(2, secure_hashtable_data_encrypted->items_count);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    hashtable_remove_all (secure_hashtable_data_encrypted);

    /* Read file without passphrase: data is kept encrypted. */
    free (secure_passphrase);
    secure_passphrase = NULL;
    hashtable_remove_all (secure_hashtable_data);
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK, secure_config_read ());
    record_stop ();
    LONGS_EQUAL(0, secure_hashtable_data->items_count);
    LONGS_EQUAL(2, secure_hashtable_data_encrypted->items_count);

    /* Encrypted data is written as-is. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content2 = test_secure_config_get_file ();
    CHECK(content2);
    CHECK(strstr (content2, SECURE_DATA_PASSPHRASE_FLAG " = on\n"));
    CHECK(strstr (content2,
                  (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                               "name1")));
    CHECK(strstr (content2,
                  (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                               "name2")));
    free (content);
    free (content2);

    /* Decrypt data with the passphrase. */
    LONGS_EQUAL(2, secure_decrypt_data_not_decrypted (TEST_PASSPHRASE));
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    LONGS_EQUAL(0, secure_hashtable_data_encrypted->items_count);
}

/*
 * Test functions:
 *   secure_config_data_write_map_cb
 *   secure_config_data_write_map_encrypted_cb
 */

TEST(CoreSecureConfig, WriteMap)
{
    struct t_secure_config_data_write ctx;
    FILE *file;

    file = tmpfile ();
    CHECK(file);
    secure_config_file->file = file;
    ctx.config_file = secure_config_file;
    ctx.error = 0;
    ctx.count = 0;

    /* Plain text data. */
    secure_config_data_write_map_cb (&ctx, NULL, "name1", "value1");
    LONGS_EQUAL(0, ctx.error);
    LONGS_EQUAL(1, ctx.count);

    /* Encrypted data. */
    secure_passphrase = strdup (TEST_PASSPHRASE);
    secure_config_data_write_map_cb (&ctx, NULL, "name2", "value2");
    LONGS_EQUAL(0, ctx.error);
    LONGS_EQUAL(2, ctx.count);

    /* Data already encrypted. */
    secure_config_data_write_map_encrypted_cb (&ctx, NULL, "name3", "0123");
    LONGS_EQUAL(0, ctx.error);
    LONGS_EQUAL(3, ctx.count);

    /* After an error, no data is written. */
    ctx.error = 1;
    secure_config_data_write_map_cb (&ctx, NULL, "name4", "value4");
    secure_config_data_write_map_encrypted_cb (&ctx, NULL, "name5", "0123");
    LONGS_EQUAL(1, ctx.error);
    LONGS_EQUAL(3, ctx.count);

    secure_config_file->file = NULL;
    fclose (file);
}

/*
 * Test functions:
 *   secure_config_data_write_map_cb (write error)
 *   secure_config_data_write_map_encrypted_cb (write error)
 */

TEST(CoreSecureConfig, WriteMapError)
{
    struct t_secure_config_data_write ctx;

    /* The file is not opened: data cannot be written. */
    ctx.config_file = secure_config_file;
    ctx.count = 0;
    POINTERS_EQUAL(NULL, secure_config_file->file);

    /* Plain text data. */
    ctx.error = 0;
    secure_config_data_write_map_cb (&ctx, NULL, "name1", "value1");
    LONGS_EQUAL(1, ctx.error);

    /* Encrypted data. */
    secure_passphrase = strdup (TEST_PASSPHRASE);
    ctx.error = 0;
    secure_config_data_write_map_cb (&ctx, NULL, "name1", "value1");
    LONGS_EQUAL(1, ctx.error);

    /* Data already encrypted. */
    ctx.error = 0;
    secure_config_data_write_map_encrypted_cb (&ctx, NULL, "name1", "0123");
    LONGS_EQUAL(1, ctx.error);

    LONGS_EQUAL(0, ctx.count);
}

/*
 * Test functions:
 *   secure_config_data_write_cb (encrypt error)
 *   secure_config_data_write_map_cb (encrypt error)
 *   secure_config_write
 */

TEST(CoreSecureConfig, WriteEncryptError)
{
    char *content, *content2;
    int old_memory_cost;

    secure_passphrase = strdup (TEST_PASSPHRASE);
    hashtable_set (secure_hashtable_data, "name1", "value1");
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    CHECK(strstr (content, "name1 = \""));

    /* Data cannot be encrypted: the file is not changed. */
    hashtable_set (secure_hashtable_data, "name2", "value2");
    old_memory_cost = secure_kdf_memory_cost;
    secure_kdf_memory_cost = SECURE_KDF_MAX_MEMORY_COST + 1;
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_ERROR, secure_config_write ());
    record_stop ();
    secure_kdf_memory_cost = old_memory_cost;
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Failed to encrypt data \"name1\" (-2)", NULL);
    content2 = test_secure_config_get_file ();
    CHECK(content2);
    STRCMP_EQUAL(content, content2);

    free (content);
    free (content2);
}

/*
 * Test functions:
 *   secure_config_read (file with version 1)
 *   secure_config_write
 */

TEST(CoreSecureConfig, ReadVersion1)
{
    /*
     * Data encrypted by WeeChat ≤ 4.10 (salt + hash/data, key = SHA512),
     * with passphrase "this_is_a_secret_passphrase".
     */
    const char *old_format = "8CB899DD2CC1C7910EB768C96CFF4679F2F1321C39B2"
        "88E30FBE29A22E44C4E87AE8231E97C09B8496F91E8C3FEFA6EF983DEB48EB837BA"
        "9643FB3E1C193DDFF4C4A";
    char *path, *content, *ptr_value;
    FILE *file;

    LONGS_EQUAL(SECURE_CONFIG_VERSION, secure_config_file->version);

    /* Write a file with version 1 (no "config_version"). */
    CHECK(string_asprintf (&path, "%s/sec.conf", weechat_config_dir) >= 0);
    file = fopen (path, "w");
    CHECK(file);
    fprintf (file,
             "[crypt]\n"
             "cipher = aes256\n"
             "hash_algo = sha256\n"
             "\n"
             "[data]\n"
             SECURE_DATA_PASSPHRASE_FLAG " = on\n"
             "name1 = \"%s\"\n",
             old_format);
    fclose (file);
    free (path);

    /* Data in old format is decrypted. */
    secure_passphrase = strdup ("this_is_a_secret_passphrase");
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK, secure_config_read ());
    record_stop ();
    RECORD_CHECK_MSG_REGEX("core.weechat",
                           "^Important: file .*sec\\.conf has been updated "
                           "from version 1 to 2");
    LONGS_EQUAL(1, secure_data_encrypted);
    STRCMP_EQUAL("this_is_a_secret_password",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    LONGS_EQUAL(0, secure_hashtable_data_encrypted->items_count);

    /* File is written with version 2, data in new format. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    CHECK(strstr (content, "\nconfig_version = 2\n"));
    POINTERS_EQUAL(NULL, strstr (content, old_format));
    ptr_value = strstr (content, "\nname1 = \"");
    CHECK(ptr_value);
    /* "WeeChat2" in base16. */
    CHECK(strncmp (ptr_value + 10, "5765654368617432", 16) == 0);
    free (content);

    /* File with version 2 is read without message. */
    hashtable_remove_all (secure_hashtable_data);
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK, secure_config_read ());
    record_stop ();
    RECORD_CHECK_NO_MSG();
    STRCMP_EQUAL("this_is_a_secret_password",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
}

/*
 * Test functions:
 *   secure_config_data_write_cb (plain text and encrypted data)
 *   secure_config_write
 */

TEST(CoreSecureConfig, WritePlainAndEncrypted)
{
    char *content, *content2;

    /* No passphrase: data is written as plain text. */
    hashtable_set (secure_hashtable_data, "name1", "value1");
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);

    /*
     * Data still encrypted cannot be written with data stored as plain
     * text: the file is not changed.
     */
    hashtable_set (secure_hashtable_data, "name2", "value2");
    hashtable_set (secure_hashtable_data_encrypted, "name3", "0123");
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_ERROR, secure_config_write ());
    record_stop ();
    content2 = test_secure_config_get_file ();
    CHECK(content2);
    STRCMP_EQUAL(content, content2);

    free (content);
    free (content2);
}

/*
 * Test functions:
 *   secure_config_reload_cb
 */

TEST(CoreSecureConfig, ReloadCb)
{
    hashtable_set (secure_hashtable_data, "name1", "value1");
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());

    /* Reload: data is read again from file. */
    hashtable_set (secure_hashtable_data, "name2", "value2");
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK,
                secure_config_reload_cb (NULL, NULL, secure_config_file));
    LONGS_EQUAL(1, secure_hashtable_data->items_count);
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));

    /* Encrypted data: reload is refused. */
    hashtable_set (secure_hashtable_data_encrypted, "name3", "0123");
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_READ_FILE_NOT_FOUND,
                secure_config_reload_cb (NULL, NULL, secure_config_file));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Unable to reload file sec.conf because there is still "
                     "encrypted data (use /secure decrypt, see /help secure)",
                     NULL);
    LONGS_EQUAL(1, secure_hashtable_data->items_count);
}

/*
 * Test functions:
 *   secure_config_reload_cb (with a wrong passphrase)
 *   secure_config_data_read_cb
 */

TEST(CoreSecureConfig, ReloadCbWrongPassphrase)
{
    char *content;

    secure_passphrase = strdup (TEST_PASSPHRASE);
    hashtable_set (secure_hashtable_data, "name1", "value1");
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());

    /* Wrong passphrase: data is kept encrypted. */
    free (secure_passphrase);
    secure_passphrase = strdup ("wrong");
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK,
                secure_config_reload_cb (NULL, NULL, secure_config_file));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Wrong passphrase, unable to decrypt data \"name1\"",
                     NULL);
    LONGS_EQUAL(0, secure_hashtable_data->items_count);
    LONGS_EQUAL(1, secure_hashtable_data_encrypted->items_count);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);

    /* Encrypted data is not lost when the file is written. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    CHECK(strstr (content, "name1 = \""));
    free (content);

    /* Data can be decrypted with the right passphrase. */
    LONGS_EQUAL(1, secure_decrypt_data_not_decrypted (TEST_PASSPHRASE));
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    LONGS_EQUAL(0, secure_hashtable_data_encrypted->items_count);
}

/*
 * Test functions:
 *   secure_config_data_write_cb (data partially decrypted)
 *   secure_config_data_write_map_encrypted_cb
 */

TEST(CoreSecureConfig, WritePartiallyDecrypted)
{
    char *value2, *content;

    /*
     * Data "name2" is encrypted with another passphrase: it is still
     * encrypted after a partial decryption.
     */
    secure_passphrase = strdup (TEST_PASSPHRASE);
    hashtable_set (secure_hashtable_data, "name1", "value1");
    value2 = test_secure_config_encrypt ("other_passphrase", "value2");
    CHECK(value2);
    hashtable_set (secure_hashtable_data_encrypted, "name2", value2);

    /* Both data are written. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    CHECK(strstr (content, SECURE_DATA_PASSPHRASE_FLAG " = on\n"));
    CHECK(strstr (content, "name1 = \""));
    CHECK(strstr (content, value2));
    free (content);

    /* Read file: "name1" is decrypted, "name2" is still encrypted. */
    hashtable_remove_all (secure_hashtable_data);
    hashtable_remove_all (secure_hashtable_data_encrypted);
    record_start ();
    LONGS_EQUAL(WEECHAT_CONFIG_READ_OK, secure_config_read ());
    record_stop ();
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    STRCMP_EQUAL(value2,
                 (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                              "name2"));

    free (value2);
}

/*
 * Test functions:
 *   secure_config_data_read_cb (data partially decrypted on startup)
 *   secure_config_data_write_cb
 */

TEST(CoreSecureConfig, ReadPartiallyDecryptedOnStartup)
{
    char *value1, *value2, *content;
    int old_headless, rc1, rc2;

    secure_passphrase = strdup (TEST_PASSPHRASE);
    value1 = test_secure_config_encrypt (TEST_PASSPHRASE, "value1");
    CHECK(value1);
    value2 = test_secure_config_encrypt ("other_passphrase", "value2");
    CHECK(value2);

    /*
     * Read data like on startup in headless mode (GUI not initialized):
     * "name1" is decrypted, "name2" can not be decrypted with the
     * passphrase; the passphrase must not be asked again (in headless mode
     * it would be removed).
     */
    secure_data_encrypted = 1;
    old_headless = weechat_headless;
    weechat_headless = 1;
    gui_init_ok = 0;
    rc1 = read_data ("name1", value1);
    rc2 = read_data ("name2", value2);
    gui_init_ok = 1;
    weechat_headless = old_headless;
    record_start ();
    gui_chat_print_lines_waiting_buffer (NULL);
    record_stop ();
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE, rc1);
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE, rc2);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Wrong passphrase, unable to decrypt data \"name2\"",
                     NULL);
    STRCMP_EQUAL(TEST_PASSPHRASE, secure_passphrase);
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    STRCMP_EQUAL(value2,
                 (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                              "name2"));

    /* Data is still encrypted in file and no data is lost. */
    LONGS_EQUAL(WEECHAT_CONFIG_WRITE_OK, secure_config_write ());
    content = test_secure_config_get_file ();
    CHECK(content);
    CHECK(strstr (content, SECURE_DATA_PASSPHRASE_FLAG " = on\n"));
    CHECK(strstr (content, "name1 = \""));
    POINTERS_EQUAL(NULL, strstr (content, "value1"));
    CHECK(strstr (content, value2));
    free (content);

    free (value1);
    free (value2);
}

/*
 * Test functions:
 *   secure_config_data_read_cb (wrong passphrase for first data on startup)
 */

TEST(CoreSecureConfig, ReadWrongPassphraseFirstDataOnStartup)
{
    char *value1;
    int old_headless, rc;

    secure_passphrase = strdup (TEST_PASSPHRASE);
    value1 = test_secure_config_encrypt ("other_passphrase", "value1");
    CHECK(value1);

    /*
     * Read data like on startup in headless mode (GUI not initialized):
     * no data was decrypted yet, so the passphrase is asked again; in
     * headless mode the answer is " " (skip), so the passphrase is removed
     * and the data is kept encrypted.
     */
    secure_data_encrypted = 1;
    old_headless = weechat_headless;
    weechat_headless = 1;
    gui_init_ok = 0;
    rc = read_data ("name1", value1);
    gui_init_ok = 1;
    weechat_headless = old_headless;
    record_start ();
    gui_chat_print_lines_waiting_buffer (NULL);
    record_stop ();
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE, rc);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Passphrase is not set, unable to decrypt data \"name1\"",
                     NULL);
    POINTERS_EQUAL(NULL, secure_passphrase);
    POINTERS_EQUAL(NULL, hashtable_get (secure_hashtable_data, "name1"));
    STRCMP_EQUAL(value1,
                 (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                              "name1"));

    free (value1);
}

/*
 * Test functions:
 *   secure_config_data_read_cb (invalid parameters of Argon2id on startup)
 */

TEST(CoreSecureConfig, ReadInvalidParametersOnStartup)
{
    char *value1;
    int old_headless, rc;

    secure_passphrase = strdup (TEST_PASSPHRASE);
    value1 = test_secure_config_encrypt (TEST_PASSPHRASE, "value1");
    CHECK(value1);

    /* Time cost too high (after "WeeChat2" in base16). */
    memcpy (value1 + 16, "00000009", 8);

    /*
     * Read data like on startup in headless mode (GUI not initialized):
     * the data cannot be decrypted, whatever the passphrase, so the
     * passphrase is not asked again (in headless mode it would be removed)
     * and the data is kept encrypted.
     */
    secure_data_encrypted = 1;
    old_headless = weechat_headless;
    weechat_headless = 1;
    gui_init_ok = 0;
    rc = read_data ("name1", value1);
    gui_init_ok = 1;
    weechat_headless = old_headless;
    record_start ();
    gui_chat_print_lines_waiting_buffer (NULL);
    record_stop ();
    LONGS_EQUAL(WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE, rc);
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "Failed to decrypt data \"name1\" (decrypt error: key derivation)",
                     NULL);
    STRCMP_EQUAL(TEST_PASSPHRASE, secure_passphrase);
    POINTERS_EQUAL(NULL, hashtable_get (secure_hashtable_data, "name1"));
    STRCMP_EQUAL(value1,
                 (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                              "name1"));

    free (value1);
}
